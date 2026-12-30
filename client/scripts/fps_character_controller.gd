class_name FpsCharacterController
extends CharacterBody3D

# Signals consumed by FpsCameraViewmodel and ViewmodelAudioDriver.
signal state_changed(previous_state: int, new_state: int)
signal landed(impact_speed: float)
signal slide_started(direction: Vector3, initial_speed: float)
signal shot_fired(kick_z: float, pitch_rad: float, yaw_rad: float, roll_rad: float)
signal input_frame_simulated(input_frame: Dictionary, env_query: Dictionary, char_state: Dictionary)

# Bitflags mirroring eod::InputButton in shared/include/eod/net_packets.hpp.
const BTN_JUMP: int = 1 << 0
const BTN_CROUCH: int = 1 << 1
const BTN_SPRINT: int = 1 << 2
const BTN_WALK: int = 1 << 3
const BTN_FIRE: int = 1 << 4
const BTN_ADS: int = 1 << 5
const BTN_TACTICAL_SPRINT: int = 1 << 10

# Enum values mirroring eod::MovementState.
const STATE_IDLE: int = 0
const STATE_WALK: int = 1
const STATE_TACTICAL_WALK: int = 2
const STATE_SPRINT: int = 3
const STATE_TACTICAL_SPRINT: int = 4
const STATE_CROUCH: int = 5
const STATE_SLIDE: int = 6
const STATE_AIRBORNE: int = 7
const STATE_MANTLE: int = 8
const STATE_VAULT: int = 9

const WORLD_MASK: int = 1
const MAX_PITCH_RAD: float = 1.55334303
const RAGDOLL_SCENE: PackedScene = preload("res://scenes/tactical_ragdoll.tscn")

@export_group("Camera & Feel")
@export var mouse_sensitivity: float = 0.0022

@export_group("Weapon Fire Preview")
@export var fire_interval_sec: float = 0.092
@export var recoil_kick_z: float = 0.048
@export var recoil_pitch_rad: float = 0.022
@export var recoil_yaw_jitter_rad: float = 0.007
@export var recoil_roll_jitter_rad: float = 0.018

@onready var _collision_shape: CollisionShape3D = $CollisionShape3D
@onready var _hitbox_rig: ClientHitboxRig = $HitboxRig
@onready var _viewmodel_layer: CanvasLayer = $ViewmodelLayer

var max_hp: float = 150.0
var hp: float = 150.0
var armor: float = 0.0
var is_alive: bool = true

# Profile mirror defaults (matches eod::MovementProfileData::make_tactical_default()).
var _standing_height: float = 1.80
var _crouching_height: float = 1.22
var _sliding_height: float = 0.92
var _standing_eye_height: float = 1.62
var _crouching_eye_height: float = 1.05
var _sliding_eye_height: float = 0.72
var _ceiling_margin: float = 0.05
var _lower_ray_height: float = 0.55
var _upper_ray_height: float = 1.55
var _mantle_probe_dist: float = 0.85

var _use_native: bool = false
var _profile = null
var _char_state: Dictionary = {}
var _sequence_id: int = 0

var _yaw: float = 0.0
var _pitch: float = 0.0

# Visual interpolation state decoupled from 60 Hz physics tick.
var _prev_origin: Vector3 = Vector3.ZERO
var _curr_origin: Vector3 = Vector3.ZERO
var _prev_velocity: Vector3 = Vector3.ZERO
var _curr_velocity: Vector3 = Vector3.ZERO
var _prev_eye_height: float = 1.62
var _curr_eye_height: float = 1.62
var _current_movement_state: int = STATE_IDLE
var _is_ads_active: bool = false
var _strafe_input: float = 0.0
var _pending_look_delta: Vector2 = Vector2.ZERO
var _fire_cooldown: float = 0.0
var _shot_counter: int = 0

func _ready() -> void:
	_prev_origin = global_position
	_curr_origin = global_position
	_yaw = rotation.y

	_use_native = ClassDB.class_exists(&"EodDeterministicValidator") and ClassDB.class_exists(&"MovementProfile")
	if _use_native:
		_profile = ClassDB.instantiate(&"MovementProfile")
		_standing_height = float(_profile.standing_height)
		_crouching_height = float(_profile.crouching_height)
		_sliding_height = float(_profile.sliding_height)
		_standing_eye_height = float(_profile.standing_eye_height)
		_crouching_eye_height = float(_profile.crouching_eye_height)
		_sliding_eye_height = float(_profile.sliding_eye_height)
		_ceiling_margin = float(_profile.ceiling_clearance_margin)
		_lower_ray_height = float(_profile.mantle_lower_ray_height)
		_upper_ray_height = float(_profile.mantle_upper_ray_height)
		_mantle_probe_dist = float(_profile.mantle_probe_distance)
		_char_state = EodDeterministicValidator.create_character_state(global_position, _profile)
	else:
		_char_state = _make_fallback_state(global_position)

	_prev_eye_height = _standing_eye_height
	_curr_eye_height = _standing_eye_height

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		var dx := event.relative.x * mouse_sensitivity
		var dy := event.relative.y * mouse_sensitivity
		_yaw -= dx
		_pitch = clampf(_pitch - dy, -MAX_PITCH_RAD, MAX_PITCH_RAD)
		_pending_look_delta += Vector2(dx, dy)
	elif event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	elif event is InputEventMouseButton and event.pressed and Input.mouse_mode != Input.MOUSE_MODE_CAPTURED:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED

func _physics_process(delta: float) -> void:
	_prev_origin = _curr_origin
	_prev_velocity = _curr_velocity
	_prev_eye_height = _curr_eye_height

	_sequence_id += 1
	var input_frame := _sample_input_frame(delta)
	_is_ads_active = (int(input_frame["buttons"]) & BTN_ADS) != 0
	_strafe_input = float(input_frame["move_axis"].x)
	var env := _query_environment(_yaw)

	var step_result: Dictionary
	if _use_native:
		step_result = EodDeterministicValidator.step_character(_char_state, input_frame, env, _profile)
	else:
		step_result = _fallback_step(_char_state, input_frame, env)

	_char_state = step_result["next_state"]
	var events: Dictionary = step_result["events"]
	var snap: Dictionary = _char_state["snapshot"]

	# Smooth ceiling-safe capsule update.
	var cap_h: float = float(_char_state.get("current_capsule_height", _standing_height))
	_update_capsule_height(cap_h)

	if bool(step_result.get("override_position", false)):
		global_position = snap["position"]
		velocity = snap["velocity"]
	else:
		velocity = snap["velocity"]
		move_and_slide()
		snap["position"] = global_position
		snap["velocity"] = velocity
		_char_state["snapshot"] = snap

	_curr_origin = global_position
	_curr_velocity = velocity
	_curr_eye_height = float(_char_state.get("current_eye_height", _standing_eye_height))
	_current_movement_state = int(_char_state.get("movement_state", STATE_IDLE))
	if _hitbox_rig:
		_hitbox_rig.set_stance(int(snap.get("stance", 0)))

	input_frame_simulated.emit(input_frame, env, _char_state)

	# Emit high-level events for camera, viewmodel animations and audio.
	if bool(events.get("state_changed", false)):
		state_changed.emit(int(events["previous_state"]), int(events["new_state"]))
	if bool(events.get("landed", false)):
		landed.emit(float(events["landing_impact_speed"]))
	if bool(events.get("slide_started", false)):
		slide_started.emit(events["slide_direction"], float(events["slide_initial_speed"]))

	# Fire cadence signal driving visual recoil springs & weapon SFX.
	_fire_cooldown = maxf(0.0, _fire_cooldown - delta)
	var firing := (int(input_frame["buttons"]) & BTN_FIRE) != 0
	var block_fire := _current_movement_state == STATE_TACTICAL_SPRINT or _current_movement_state == STATE_MANTLE or _current_movement_state == STATE_VAULT
	if firing and not block_fire and _fire_cooldown <= 0.0:
		_fire_cooldown = fire_interval_sec
		_shot_counter += 1
		var sign_toggle := -1.0 if (_shot_counter % 2 == 0) else 1.0
		var yaw_kick := sin(float(_shot_counter) * 1.7) * recoil_yaw_jitter_rad
		var roll_kick := sign_toggle * recoil_roll_jitter_rad
		shot_fired.emit(recoil_kick_z, recoil_pitch_rad, yaw_kick, roll_kick)

# Returns interpolated state for FpsCameraViewmodel._process() at uncapped FPS.
func get_interpolated_visual_state() -> Dictionary:
	var alpha: float = Engine.get_physics_interpolation_fraction()
	var look := _pending_look_delta
	_pending_look_delta = Vector2.ZERO
	return {
		"origin": _prev_origin.lerp(_curr_origin, alpha),
		"velocity": _prev_velocity.lerp(_curr_velocity, alpha),
		"eye_height": lerpf(_prev_eye_height, _curr_eye_height, alpha),
		"yaw": _yaw,
		"pitch": _pitch,
		"movement_state": _current_movement_state,
		"is_ads": _is_ads_active,
		"look_delta": look,
		"strafe_input": _strafe_input,
	}

func get_movement_state() -> int:
	return _current_movement_state

func get_sequence_id() -> int:
	return _sequence_id

func apply_reconciliation_state(auth_snapshot: Dictionary, full_char_state: Dictionary = {}) -> void:
	if not full_char_state.is_empty():
		_char_state = full_char_state.duplicate(true)
	else:
		_char_state["snapshot"] = auth_snapshot.duplicate()
	global_position = auth_snapshot["position"]
	velocity = auth_snapshot["velocity"]
	_prev_origin = global_position
	_curr_origin = global_position
	_prev_velocity = velocity
	_curr_velocity = velocity
	if _hitbox_rig:
		_hitbox_rig.set_stance(int(auth_snapshot.get("stance", 0)))

func trigger_death_ragdoll(
	hitbox_zone: int,
	hit_pos: Vector3,
	hit_direction: Vector3,
	damage_applied: float,
	is_headshot: bool
) -> void:
	if not is_alive:
		return
	is_alive = false
	hp = 0.0
	set_physics_process(false)

	if _collision_shape:
		_collision_shape.disabled = true
	if _hitbox_rig:
		_hitbox_rig.set_hitboxes_enabled(false)
	if _viewmodel_layer:
		_viewmodel_layer.visible = false
	collision_layer = 0
	collision_mask = 0

	var stance_val: int = int(_char_state.get("snapshot", {}).get("stance", 0))
	var ragdoll := RAGDOLL_SCENE.instantiate() as RagdollController
	get_parent().add_child(ragdoll)
	ragdoll.activate_from_pose(
		global_transform,
		stance_val,
		velocity,
		hitbox_zone,
		hit_pos,
		hit_direction,
		damage_applied,
		is_headshot
	)

func _sample_input_frame(delta: float) -> Dictionary:
	var axis := Input.get_vector("move_left", "move_right", "move_backward", "move_forward")
	var buttons: int = 0
	if Input.is_action_pressed("jump"):
		buttons |= BTN_JUMP
	if Input.is_action_pressed("crouch"):
		buttons |= BTN_CROUCH
	if Input.is_action_pressed("sprint"):
		buttons |= BTN_SPRINT
	if Input.is_action_pressed("tactical_sprint"):
		buttons |= BTN_TACTICAL_SPRINT
	if Input.is_action_pressed("walk"):
		buttons |= BTN_WALK
	if Input.is_action_pressed("ads"):
		buttons |= BTN_ADS
	if Input.is_action_pressed("fire"):
		buttons |= BTN_FIRE

	return {
		"sequence_id": _sequence_id,
		"delta": delta,
		"move_axis": axis,
		"yaw": _yaw,
		"pitch": _pitch,
		"buttons": buttons,
	}

func _update_capsule_height(height: float) -> void:
	if _collision_shape and _collision_shape.shape is CapsuleShape3D:
		var cap := _collision_shape.shape as CapsuleShape3D
		cap.height = maxf(height, cap.radius * 2.0 + 0.02)
		_collision_shape.position.y = cap.height * 0.5

func _query_environment(yaw_rad: float) -> Dictionary:
	var space := get_world_3d().direct_space_state
	var cur_h: float = float(_char_state.get("current_capsule_height", _standing_height))
	var env := {
		"is_grounded": is_on_floor(),
		"floor_normal": get_floor_normal() if is_on_floor() else Vector3.UP,
		"floor_y": global_position.y,
		"use_external_collision": true,
		"ceiling_blocked": false,
		"max_available_height": _standing_height,
		"lower_ray_hit": false,
		"lower_ray_point": Vector3.ZERO,
		"lower_ray_normal": Vector3.BACK,
		"upper_ray_hit": false,
		"has_ledge_top": false,
		"ledge_top_y": 0.0,
		"ledge_is_thin_vault": false,
	}

	# Ceiling clearance check prevents capsule penetration into low ceilings when standing up.
	if cur_h < _standing_height - 0.02:
		var ceil_hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(
			global_position + Vector3(0.0, cur_h * 0.5, 0.0),
			global_position + Vector3(0.0, _standing_height + _ceiling_margin, 0.0),
			WORLD_MASK
		))
		if not ceil_hit.is_empty():
			env["ceiling_blocked"] = true
			env["max_available_height"] = maxf(_sliding_height, float(ceil_hit["position"].y) - global_position.y)

	# Dual frontal raycast probes for automatic Mantle / Vault.
	var fwd := Vector3(-sin(yaw_rad), 0.0, -cos(yaw_rad))
	var lower_origin := global_position + Vector3(0.0, _lower_ray_height, 0.0)
	var upper_origin := global_position + Vector3(0.0, _upper_ray_height, 0.0)

	var lower_hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(
		lower_origin,
		lower_origin + fwd * _mantle_probe_dist,
		WORLD_MASK
	))
	var upper_hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(
		upper_origin,
		upper_origin + fwd * (_mantle_probe_dist + 0.15),
		WORLD_MASK
	))

	if not lower_hit.is_empty():
		env["lower_ray_hit"] = true
		env["lower_ray_point"] = lower_hit["position"]
		env["lower_ray_normal"] = lower_hit["normal"]
	env["upper_ray_hit"] = not upper_hit.is_empty()

	if env["lower_ray_hit"] and not env["upper_ray_hit"]:
		var top_probe_start: Vector3 = lower_hit["position"] + fwd * 0.25 + Vector3(0.0, _upper_ray_height - _lower_ray_height, 0.0)
		var top_probe_end: Vector3 = lower_hit["position"] + fwd * 0.25 - Vector3(0.0, 0.2, 0.0)
		var top_hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(top_probe_start, top_probe_end, WORLD_MASK))
		if not top_hit.is_empty():
			env["has_ledge_top"] = true
			env["ledge_top_y"] = float(top_hit["position"].y)
			var far_probe := space.intersect_ray(PhysicsRayQueryParameters3D.create(
				top_probe_start + fwd * 0.65,
				top_probe_end + fwd * 0.65,
				WORLD_MASK
			))
			env["ledge_is_thin_vault"] = far_probe.is_empty()

	return env

func _make_fallback_state(spawn_pos: Vector3) -> Dictionary:
	return {
		"snapshot": {
			"tick": 0,
			"position": spawn_pos,
			"velocity": Vector3.ZERO,
			"stance": 0,
			"flags": 9,
			"hp": 100.0,
			"armor": 100.0,
		},
		"movement_state": STATE_IDLE,
		"current_capsule_height": _standing_height,
		"current_eye_height": _standing_eye_height,
		"coyote_timer": 0.0,
		"prev_jump_pressed": false,
		"prev_crouch_pressed": false,
		"was_grounded": true,
	}

# Minimal fallback used only when the native GDExtension library has not been compiled yet.
func _fallback_step(state: Dictionary, input: Dictionary, env: Dictionary) -> Dictionary:
	var dt: float = float(input["delta"])
	var snap: Dictionary = state["snapshot"].duplicate()
	var vel: Vector3 = snap["velocity"]
	var prev_state: int = int(state["movement_state"])
	var axis: Vector2 = input["move_axis"]
	var yaw: float = float(input["yaw"])
	var buttons: int = int(input["buttons"])
	var fwd := Vector3(-sin(yaw), 0.0, -cos(yaw))
	var right := Vector3(cos(yaw), 0.0, -sin(yaw))
	var wish := (fwd * axis.y + right * axis.x).normalized()
	var crouching := (buttons & BTN_CROUCH) != 0
	var speed := 2.6 if crouching else (8.4 if (buttons & BTN_TACTICAL_SPRINT) != 0 else (7.2 if (buttons & BTN_SPRINT) != 0 else 4.8))
	vel.x = move_toward(vel.x, wish.x * speed, 28.0 * dt)
	vel.z = move_toward(vel.z, wish.z * speed, 28.0 * dt)
	var grounded := bool(env["is_grounded"])
	var coyote: float = 0.12 if grounded else maxf(0.0, float(state["coyote_timer"]) - dt)
	var landing := not bool(state["was_grounded"]) and grounded and vel.y < -1.0
	var impact := -vel.y if landing else 0.0
	if (buttons & BTN_JUMP) != 0 and not bool(state["prev_jump_pressed"]) and (grounded or coyote > 0.0):
		vel.y = 4.8
		coyote = 0.0
		grounded = false
	elif not grounded:
		vel.y -= 9.8 * dt
	else:
		vel.y = 0.0
	snap["velocity"] = vel
	snap["tick"] = int(snap["tick"]) + 1
	var target_h := _crouching_height if crouching else _standing_height
	var target_eye := _crouching_eye_height if crouching else _standing_eye_height
	if bool(env["ceiling_blocked"]):
		target_h = minf(target_h, float(env["max_available_height"]) - _ceiling_margin)
	var new_state := STATE_AIRBORNE if not grounded else (STATE_CROUCH if crouching else (STATE_IDLE if Vector2(vel.x, vel.z).length() < 0.15 else STATE_WALK))
	var next := state.duplicate()
	next["snapshot"] = snap
	next["movement_state"] = new_state
	next["current_capsule_height"] = move_toward(float(state["current_capsule_height"]), target_h, 10.0 * dt)
	next["current_eye_height"] = move_toward(float(state["current_eye_height"]), target_eye, 10.0 * dt)
	next["coyote_timer"] = coyote
	next["prev_jump_pressed"] = (buttons & BTN_JUMP) != 0
	next["prev_crouch_pressed"] = crouching
	next["was_grounded"] = grounded
	return {
		"next_state": next,
		"events": {
			"state_changed": new_state != prev_state,
			"previous_state": prev_state,
			"new_state": new_state,
			"landed": landing,
			"landing_impact_speed": impact,
			"slide_started": false,
			"slide_direction": Vector3.ZERO,
			"slide_initial_speed": 0.0,
		},
		"override_position": false,
	}
