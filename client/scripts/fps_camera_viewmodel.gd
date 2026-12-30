class_name FpsCameraViewmodel
extends Node

# Dedicated high-FPS visual driver (ALL visual transforms run strictly in _process()
# using the latest interpolated state from FpsCharacterController).
# Dual-camera setup eliminates weapon wall clipping while keeping World FOV (90-105 deg)
# and Viewmodel FOV (65-75 deg) completely independent.

@export_group("Scene References")
@export var controller_path: NodePath
@export var visual_pivot_path: NodePath
@export var camera_rig_path: NodePath
@export var camera_head_pivot_path: NodePath
@export var world_camera_path: NodePath
@export var viewmodel_root_path: NodePath
@export var viewmodel_subviewport_path: NodePath
@export var viewmodel_camera_path: NodePath

@export_group("Independent FOV (degrees)")
@export_range(90.0, 105.0, 0.5) var world_fov_hip: float = 95.0
@export var world_fov_ads: float = 72.0
@export_range(65.0, 75.0, 0.5) var viewmodel_fov_hip: float = 70.0
@export var viewmodel_fov_ads: float = 56.0
@export var tactical_sprint_fov_boost: float = 8.0
@export var slide_fov_boost: float = 6.0

@export_group("ADS & Weapon Pose")
@export var hip_position: Vector3 = Vector3(0.22, -0.20, -0.44)
@export var ads_position: Vector3 = Vector3(0.0, -0.145, -0.34)
@export var hip_rotation: Vector3 = Vector3.ZERO
@export var ads_rotation: Vector3 = Vector3.ZERO
@export_range(0.05, 1.0) var ads_sway_multiplier: float = 0.22
@export_range(0.05, 1.0) var ads_bob_multiplier: float = 0.20
@export_range(0.1, 1.0) var ads_recoil_multiplier: float = 0.65

@export_group("Sway Tuning")
@export var sway_pos_scale: float = 0.18
@export var sway_rot_scale: float = 0.45
@export var sway_max_pos: float = 0.045
@export var sway_max_rot: float = 0.12
@export var strafe_roll_rad: float = 0.045

var _controller: FpsCharacterController
var _visual_pivot: Node3D
var _camera_rig: Node3D
var _camera_head_pivot: Node3D
var _world_camera: Camera3D
var _viewmodel_root: Node3D
var _vm_subviewport: SubViewport
var _vm_camera: Camera3D

var _bob_phase: float = 0.0
var _idle_phase: float = 0.0

# Damped springs (mirroring client/src/procedural_viewmodel.cpp).
var _ads_spring := SpringDamper.SpringFloat.new(190.0, 26.0, 0.0)
var _world_fov_spring := SpringDamper.SpringFloat.new(150.0, 24.0, 95.0)
var _vm_fov_spring := SpringDamper.SpringFloat.new(150.0, 24.0, 70.0)

var _sway_pos_spring := SpringDamper.SpringVec3.new(140.0, 18.0)
var _sway_rot_spring := SpringDamper.SpringVec3.new(130.0, 17.0)

var _head_bob_pos_spring := SpringDamper.SpringVec3.new(120.0, 18.0)
var _head_bob_rot_spring := SpringDamper.SpringVec3.new(120.0, 18.0)

var _vm_bob_pos_spring := SpringDamper.SpringVec3.new(145.0, 20.0)
var _vm_bob_rot_spring := SpringDamper.SpringVec3.new(145.0, 20.0)

var _recoil_pos_spring := SpringDamper.SpringVec3.new(260.0, 22.0)
var _recoil_rot_spring := SpringDamper.SpringVec3.new(220.0, 20.0)
var _cam_recoil_rot_spring := SpringDamper.SpringVec3.new(180.0, 19.0)

var _landing_spring := SpringDamper.SpringFloat.new(140.0, 15.0, 0.0)

var _pose_pos_spring := SpringDamper.SpringVec3.new(130.0, 20.0)
var _pose_rot_spring := SpringDamper.SpringVec3.new(120.0, 19.0)
var _flinch_rot_spring := SpringDamper.SpringVec3.new(210.0, 18.0)
var _suppression_level: float = 0.0

# Camera recoil pattern tracker (deterministic pitch/yaw + smooth recovery).
var _recoil_shot_index: int = 0
var _recoil_time_since_shot: float = 1.0
var _recoil_target_offset: Vector2 = Vector2.ZERO
var _recoil_current_offset: Vector2 = Vector2.ZERO
@export var recoil_recovery_speed: float = 10.0
@export var pattern_pitch_rad: float = 0.011
@export var pattern_yaw_rad: float = 0.004

func _ready() -> void:
	_controller = get_node_or_null(controller_path) as FpsCharacterController
	_visual_pivot = get_node_or_null(visual_pivot_path) as Node3D
	_camera_rig = get_node_or_null(camera_rig_path) as Node3D
	_camera_head_pivot = get_node_or_null(camera_head_pivot_path) as Node3D
	_world_camera = get_node_or_null(world_camera_path) as Camera3D
	_viewmodel_root = get_node_or_null(viewmodel_root_path) as Node3D
	_vm_subviewport = get_node_or_null(viewmodel_subviewport_path) as SubViewport
	_vm_camera = get_node_or_null(viewmodel_camera_path) as Camera3D

	if _visual_pivot:
		_visual_pivot.top_level = true

	_world_fov_spring.reset(world_fov_hip)
	_vm_fov_spring.reset(viewmodel_fov_hip)

	if _world_camera:
		_world_camera.fov = world_fov_hip
		# Exclude visual Layer 4 (bit 3, mask 8) from the world camera.
		_world_camera.cull_mask = 1048567

	if _vm_camera:
		_vm_camera.fov = viewmodel_fov_hip
		# Render exclusively visual Layer 4 (bit 3, mask 8) with tight near plane.
		_vm_camera.cull_mask = 8
		_vm_camera.near = 0.01
		_vm_camera.far = 10.0

	if _controller:
		_controller.landed.connect(_on_landed)
		_controller.slide_started.connect(_on_slide_started)
		_controller.shot_fired.connect(_on_shot_fired)

	_sync_subviewport_size()
	get_viewport().size_changed.connect(_sync_subviewport_size)

func _process(delta: float) -> void:
	if not _controller:
		return

	var dt := clampf(delta, 0.0, SpringDamper.MAX_FRAME_DT)
	var vis := _controller.get_interpolated_visual_state()
	var origin: Vector3 = vis["origin"]
	var vel: Vector3 = vis["velocity"]
	var eye_height: float = float(vis["eye_height"])
	var yaw: float = float(vis["yaw"])
	var pitch: float = float(vis["pitch"])
	var move_state: int = int(vis["movement_state"])
	var is_ads: bool = bool(vis["is_ads"])
	var look_delta: Vector2 = vis["look_delta"]
	var strafe_input: float = float(vis["strafe_input"])
	var horiz_speed := Vector2(vel.x, vel.z).length()

	# 1. Interpolated base camera transform + pattern recoil recovery.
	_update_recoil_pattern_recovery(dt, look_delta)
	if _visual_pivot:
		_visual_pivot.global_position = origin
		_visual_pivot.rotation.y = yaw + _recoil_current_offset.x
	if _camera_rig:
		_camera_rig.position.y = eye_height
		_camera_rig.rotation.x = clampf(pitch + _recoil_current_offset.y, -1.55334303, 1.55334303)

	# 2. ADS spring transition (blocked during TacticalSprint/Slide/Mantle/Vault).
	var block_ads := move_state == FpsCharacterController.STATE_TACTICAL_SPRINT \
		or move_state == FpsCharacterController.STATE_SLIDE \
		or move_state == FpsCharacterController.STATE_MANTLE \
		or move_state == FpsCharacterController.STATE_VAULT
	var ads_alpha := clampf(_ads_spring.step(1.0 if (is_ads and not block_ads) else 0.0, dt), 0.0, 1.0)

	# 3. Independent World & Viewmodel FOV springs.
	var target_world_fov := lerpf(world_fov_hip, world_fov_ads, ads_alpha)
	var target_vm_fov := lerpf(viewmodel_fov_hip, viewmodel_fov_ads, ads_alpha)
	if move_state == FpsCharacterController.STATE_TACTICAL_SPRINT:
		target_world_fov += tactical_sprint_fov_boost
	elif move_state == FpsCharacterController.STATE_SLIDE:
		target_world_fov += slide_fov_boost

	var cur_world_fov := _world_fov_spring.step(target_world_fov, dt)
	var cur_vm_fov := _vm_fov_spring.step(target_vm_fov, dt)

	# 4. Weapon sway driven by camera look inertia (attenuated in ADS).
	var sway_scale := lerpf(1.0, ads_sway_multiplier, ads_alpha)
	var sway_pos_target := Vector3(
		clampf(-look_delta.x * sway_pos_scale, -sway_max_pos, sway_max_pos) * sway_scale,
		clampf(look_delta.y * sway_pos_scale, -sway_max_pos, sway_max_pos) * sway_scale,
		0.0
	)
	var sway_rot_target := Vector3(
		clampf(look_delta.y * sway_rot_scale, -sway_max_rot, sway_max_rot) * sway_scale,
		clampf(-look_delta.x * sway_rot_scale, -sway_max_rot, sway_max_rot) * sway_scale,
		clampf((-look_delta.x * 0.25 - strafe_input * strafe_roll_rad), -sway_max_rot, sway_max_rot) * sway_scale
	)

	# 5. State-linked head & weapon bobbing + stance pose.
	var bob_freq := 0.0
	var head_amp_x := 0.0
	var head_amp_y := 0.0
	var head_roll_amp := 0.0
	var vm_amp_x := 0.0
	var vm_amp_y := 0.0
	var vm_roll_amp := 0.0
	var target_head_roll := 0.0
	var pose_pos_target := Vector3.ZERO
	var pose_rot_target := Vector3.ZERO

	match move_state:
		FpsCharacterController.STATE_WALK:
			bob_freq = 8.8
			head_amp_x = 0.012
			head_amp_y = 0.022
			head_roll_amp = 0.008
			vm_amp_x = 0.010
			vm_amp_y = 0.012
			vm_roll_amp = 0.016
		FpsCharacterController.STATE_TACTICAL_WALK, FpsCharacterController.STATE_CROUCH:
			bob_freq = 6.2
			head_amp_x = 0.007
			head_amp_y = 0.012
			head_roll_amp = 0.005
			vm_amp_x = 0.006
			vm_amp_y = 0.008
			vm_roll_amp = 0.010
		FpsCharacterController.STATE_SPRINT:
			bob_freq = 12.2
			head_amp_x = 0.024
			head_amp_y = 0.042
			head_roll_amp = 0.018
			vm_amp_x = 0.020
			vm_amp_y = 0.024
			vm_roll_amp = 0.035
			pose_pos_target = Vector3(-0.03, -0.02, 0.02)
			pose_rot_target = Vector3(deg_to_rad(-6.0), deg_to_rad(10.0), deg_to_rad(6.0))
		FpsCharacterController.STATE_TACTICAL_SPRINT:
			bob_freq = 14.0
			head_amp_x = 0.032
			head_amp_y = 0.055
			head_roll_amp = 0.026
			vm_amp_x = 0.028
			vm_amp_y = 0.032
			vm_roll_amp = 0.048
			pose_pos_target = Vector3(-0.045, 0.045, 0.04)
			pose_rot_target = Vector3(deg_to_rad(14.0), deg_to_rad(8.0), deg_to_rad(14.0))
		FpsCharacterController.STATE_SLIDE:
			target_head_roll = deg_to_rad(-7.5)
			pose_pos_target = Vector3(0.035, -0.04, 0.025)
			pose_rot_target = Vector3(deg_to_rad(-4.0), deg_to_rad(6.0), deg_to_rad(-22.0))
		FpsCharacterController.STATE_MANTLE, FpsCharacterController.STATE_VAULT:
			pose_pos_target = Vector3(0.0, -0.09, 0.06)
			pose_rot_target = Vector3(deg_to_rad(-18.0), 0.0, deg_to_rad(8.0))
		FpsCharacterController.STATE_AIRBORNE:
			pose_pos_target = Vector3(0.0, -0.015, 0.01)

	_idle_phase += dt * 1.45
	if _idle_phase > TAU:
		_idle_phase -= TAU

	var bob_scale := lerpf(1.0, ads_bob_multiplier, ads_alpha)
	var head_bob_pos_target := Vector3(0.0, sin(_idle_phase) * 0.0025 * bob_scale, 0.0)
	var head_bob_rot_target := Vector3(0.0, 0.0, target_head_roll)
	var vm_bob_pos_target := Vector3(
		cos(_idle_phase * 0.5) * 0.0018 * bob_scale,
		sin(_idle_phase) * 0.0028 * bob_scale,
		0.0
	)
	var vm_bob_rot_target := Vector3.ZERO

	if bob_freq > 0.0 and horiz_speed > 0.1:
		var speed_weight := clampf(horiz_speed / 4.8, 0.25, 1.35)
		_bob_phase += dt * bob_freq
		if _bob_phase > TAU * 4.0:
			_bob_phase -= TAU * 4.0
		var s := sin(_bob_phase)
		var c := cos(_bob_phase * 0.5)

		head_bob_pos_target.x += c * head_amp_x * bob_scale * speed_weight
		head_bob_pos_target.y += s * head_amp_y * bob_scale * speed_weight
		head_bob_rot_target.z += c * head_roll_amp * bob_scale * speed_weight

		vm_bob_pos_target.x += c * vm_amp_x * bob_scale * speed_weight
		vm_bob_pos_target.y += absf(s) * vm_amp_y * bob_scale * speed_weight
		vm_bob_rot_target.z += c * vm_roll_amp * bob_scale * speed_weight

	# 6. Advance all damped springs.
	var sway_pos := _sway_pos_spring.step(sway_pos_target, dt)
	var sway_rot := _sway_rot_spring.step(sway_rot_target, dt)
	var head_bob_pos := _head_bob_pos_spring.step(head_bob_pos_target, dt)
	var head_bob_rot := _head_bob_rot_spring.step(head_bob_rot_target, dt)
	var vm_bob_pos := _vm_bob_pos_spring.step(vm_bob_pos_target, dt)
	var vm_bob_rot := _vm_bob_rot_spring.step(vm_bob_rot_target, dt)
	var recoil_pos := _recoil_pos_spring.step(Vector3.ZERO, dt)
	var recoil_rot := _recoil_rot_spring.step(Vector3.ZERO, dt)
	var cam_recoil_rot := _cam_recoil_rot_spring.step(Vector3.ZERO, dt)
	var land_dip := _landing_spring.step(0.0, dt)
	var pose_pos := _pose_pos_spring.step(pose_pos_target, dt)
	var pose_rot := _pose_rot_spring.step(pose_rot_target, dt)
	var flinch_rot := _flinch_rot_spring.step(Vector3.ZERO, dt)
	_suppression_level = clampf(_suppression_level - 1.6 * dt, 0.0, 1.0)

	# 7. Apply composed transforms to head pivot, weapon root, and dual cameras.
	if _camera_head_pivot:
		_camera_head_pivot.position = Vector3(head_bob_pos.x, head_bob_pos.y + land_dip * 0.65, head_bob_pos.z)
		_camera_head_pivot.rotation = head_bob_rot + cam_recoil_rot + flinch_rot

	if _viewmodel_root:
		var base_pos := hip_position.lerp(ads_position, ads_alpha)
		var base_rot := hip_rotation.lerp(ads_rotation, ads_alpha)
		_viewmodel_root.position = base_pos + pose_pos + sway_pos + vm_bob_pos + recoil_pos + Vector3(0.0, land_dip * 0.45, 0.0)
		_viewmodel_root.rotation = base_rot + pose_rot + sway_rot + vm_bob_rot + recoil_rot

	if _world_camera:
		_world_camera.fov = cur_world_fov - _suppression_level * 2.5
	if _vm_camera and _world_camera:
		_vm_camera.fov = cur_vm_fov
		_vm_camera.global_transform = _world_camera.global_transform

func _on_landed(impact_speed: float) -> void:
	_landing_spring.add_impulse(-clampf(impact_speed, 0.0, 14.0) * 0.18)

func _on_slide_started(_direction: Vector3, _initial_speed: float) -> void:
	_landing_spring.add_impulse(-0.65)

func _on_shot_fired(kick_z: float, pitch_rad: float, yaw_rad: float, roll_rad: float) -> void:
	var ads_scale := lerpf(1.0, ads_recoil_multiplier, clampf(_ads_spring.value, 0.0, 1.0))
	var k := clampf(kick_z, 0.0, 0.15) * ads_scale
	var p := clampf(pitch_rad, -0.25, 0.25) * ads_scale
	var y := clampf(yaw_rad, -0.15, 0.15) * ads_scale
	var r := clampf(roll_rad, -0.20, 0.20) * ads_scale

	_recoil_pos_spring.add_impulse(Vector3(0.0, k * 0.18, k * 22.0))
	_recoil_rot_spring.add_impulse(Vector3(p * 18.0, y * 10.0, r * 16.0))
	_cam_recoil_rot_spring.add_impulse(Vector3(p * 9.0, y * 4.5, r * 4.0))

	# Deterministic camera recoil pattern kick (pitch/yaw climb across burst).
	var pitch_ramp := 1.0 if _recoil_shot_index < 3 else (0.85 if _recoil_shot_index < 12 else 0.45)
	var yaw_wave := 0.0 if _recoil_shot_index < 2 else sin((float(_recoil_shot_index) - 1.5) * 0.58)
	_recoil_target_offset.x = clampf(_recoil_target_offset.x + yaw_wave * pattern_yaw_rad * ads_scale, -0.35, 0.35)
	_recoil_target_offset.y = clampf(_recoil_target_offset.y + pitch_ramp * pattern_pitch_rad * ads_scale, -0.05, 0.45)
	_recoil_time_since_shot = 0.0
	_recoil_shot_index += 1

func _update_recoil_pattern_recovery(dt: float, look_delta: Vector2) -> void:
	# Reduce recovery target when the player manually pulls down against recoil.
	var comp_pitch := -look_delta.y
	if comp_pitch < 0.0 and _recoil_target_offset.y > 0.0:
		var cancel := -comp_pitch
		_recoil_target_offset.y = maxf(0.0, _recoil_target_offset.y - cancel)
		_recoil_current_offset.y = maxf(0.0, _recoil_current_offset.y - cancel)

	_recoil_time_since_shot += dt
	if _recoil_time_since_shot > 0.08:
		var rec := 1.0 - exp(-clampf(recoil_recovery_speed, 0.5, 40.0) * dt)
		_recoil_target_offset = _recoil_target_offset.lerp(Vector2.ZERO, rec)
		if _recoil_target_offset.length_squared() < 0.000001:
			_recoil_target_offset = Vector2.ZERO
			_recoil_shot_index = 0

	var snap := 1.0 - exp(-24.0 * dt)
	_recoil_current_offset = _recoil_current_offset.lerp(_recoil_target_offset, snap)

func apply_damage_flinch(hit_world_dir: Vector3, damage_amount: float, is_headshot: bool) -> void:
	var weight := clampf(damage_amount / 35.0, 0.25, 1.8) * (1.5 if is_headshot else 1.0)
	var basis_inv := _world_camera.global_transform.basis.inverse() if _world_camera else Basis.IDENTITY
	var dir := (basis_inv * hit_world_dir).normalized()
	_flinch_rot_spring.add_impulse(Vector3(
		(-0.55 if dir.z >= 0.0 else 0.65) * weight,
		dir.x * 0.35 * weight,
		-dir.x * 0.85 * weight
	))
	apply_suppression(clampf(0.28 * weight, 0.15, 0.9))

func apply_suppression(intensity: float) -> void:
	_suppression_level = clampf(_suppression_level + intensity, 0.0, 1.0)

func _sync_subviewport_size() -> void:
	if _vm_subviewport:
		var main_size := get_viewport().get_visible_rect().size
		_vm_subviewport.size = Vector2i(maxi(1, int(main_size.x)), maxi(1, int(main_size.y)))
