class_name ServerPlayerController
extends CharacterBody3D

# Headless authoritative character controller running the exact same shared simulation step
# from EodDeterministicValidator (C++ shared/).

const WORLD_MASK: int = 1
const STANDING_HEIGHT: float = 1.80
const STANDING_EYE_HEIGHT: float = 1.62
const CAPSULE_RADIUS: float = 0.34
const CEILING_MARGIN: float = 0.05
const LOWER_RAY_HEIGHT: float = 0.55
const UPPER_RAY_HEIGHT: float = 1.55
const MANTLE_PROBE_DIST: float = 0.85

@onready var _collision_shape: CollisionShape3D = $CollisionShape3D
@onready var _hitbox_rig: ServerHitboxRig = $HitboxRig

var peer_id: int = 0
var team_id: int = 1
var max_hp: float = 150.0
var hp: float = 150.0
var armor: float = 0.0
var is_alive: bool = true
var time_since_damaged: float = 0.0
var _respawn_timer: float = 0.0
var _profile = null
var _char_state: Dictionary = {}
var _use_native: bool = false

func _ready() -> void:
	if _hitbox_rig:
		_hitbox_rig.set_owner_peer_id(peer_id)
	_use_native = ClassDB.class_exists(&"EodDeterministicValidator") and ClassDB.class_exists(&"MovementProfile")
	if _use_native:
		_profile = ClassDB.instantiate(&"MovementProfile")
		_char_state = EodDeterministicValidator.create_character_state(global_position, _profile)
	else:
		_char_state = {
			"snapshot": {
				"tick": 0,
				"position": global_position,
				"velocity": Vector3.ZERO,
				"stance": 0,
				"flags": 9,
				"hp": 100.0,
				"armor": 100.0,
			},
			"movement_state": 0,
			"current_capsule_height": STANDING_HEIGHT,
			"current_eye_height": STANDING_EYE_HEIGHT,
		}

func apply_and_validate_input(input_frame: Dictionary, claimed_snapshot: Dictionary) -> Dictionary:
	var yaw: float = float(input_frame.get("yaw", 0.0))
	var env := _query_environment(yaw)

	var result: Dictionary = {}
	if _use_native:
		# Exact same shared C++ step executed inside validate_character_step()
		result = EodDeterministicValidator.validate_character_step(
			_char_state,
			claimed_snapshot,
			input_frame,
			env,
			_profile
		)
		_char_state = result["authoritative_state"]
	else:
		push_warning("[EOD Server] Native EodDeterministicValidator missing; keeping authoritative snapshot unchanged.")
		result = {
			"valid": false,
			"reason": 1,
			"authoritative_state": _char_state,
		}
		return result

	var auth_snap: Dictionary = _char_state["snapshot"]
	var capsule_h: float = float(_char_state.get("current_capsule_height", STANDING_HEIGHT))
	_update_capsule_height(capsule_h)
	if _hitbox_rig:
		_hitbox_rig.set_stance(int(auth_snap.get("stance", 0)))

	var move_state: int = int(_char_state.get("movement_state", 0))
	if move_state == 8 or move_state == 9: # Mantle / Vault deterministic arc
		global_position = auth_snap["position"]
		velocity = auth_snap["velocity"]
	else:
		velocity = auth_snap["velocity"]
		move_and_slide()
		auth_snap["position"] = global_position
		auth_snap["velocity"] = velocity
		_char_state["snapshot"] = auth_snap

	return result

func get_stance() -> int:
	return int(_char_state.get("snapshot", {}).get("stance", 0))

func set_max_hp(val: float) -> void:
	max_hp = maxf(1.0, val)
	hp = minf(hp, max_hp)
	if is_alive:
		hp = max_hp
	var snap: Dictionary = _char_state.get("snapshot", {})
	snap["hp"] = hp
	_char_state["snapshot"] = snap

func step_health_regen(delta: float, delay_sec: float = 5.0, rate_per_sec: float = 35.0) -> void:
	if not is_alive or hp >= max_hp:
		return
	time_since_damaged += delta
	if time_since_damaged >= delay_sec:
		hp = minf(max_hp, hp + rate_per_sec * delta)
		var snap: Dictionary = _char_state.get("snapshot", {})
		snap["hp"] = hp
		_char_state["snapshot"] = snap

func respawn_at(spawn_pos: Vector3) -> void:
	global_position = spawn_pos
	velocity = Vector3.ZERO
	hp = max_hp
	armor = 0.0
	is_alive = true
	time_since_damaged = 0.0
	_respawn_timer = 0.0
	if _collision_shape:
		_collision_shape.disabled = false
	if _hitbox_rig:
		_hitbox_rig.set_hitboxes_enabled(true)
	collision_layer = 2
	collision_mask = 3
	var snap: Dictionary = _char_state.get("snapshot", {})
	snap["position"] = spawn_pos
	snap["velocity"] = Vector3.ZERO
	snap["hp"] = hp
	snap["armor"] = armor
	snap["flags"] = int(snap.get("flags", 0)) | 8 # Set kAlive
	_char_state["snapshot"] = snap

func apply_authoritative_damage(dmg_result: Dictionary) -> void:
	if not is_alive:
		return
	time_since_damaged = 0.0
	hp = float(dmg_result.get("new_hp", hp))
	armor = float(dmg_result.get("new_armor", armor))
	var snap: Dictionary = _char_state.get("snapshot", {})
	snap["hp"] = hp
	snap["armor"] = armor
	if bool(dmg_result.get("killed", false)) or hp <= 0.0:
		is_alive = false
		hp = 0.0
		snap["hp"] = 0.0
		snap["flags"] = int(snap.get("flags", 0)) & (~8) # Clear kAlive
		if _collision_shape:
			_collision_shape.disabled = true
		if _hitbox_rig:
			_hitbox_rig.set_hitboxes_enabled(false)
		collision_layer = 0
		collision_mask = 0
	_char_state["snapshot"] = snap

func _update_capsule_height(height: float) -> void:
	if _collision_shape and _collision_shape.shape is CapsuleShape3D:
		var cap := _collision_shape.shape as CapsuleShape3D
		cap.height = maxf(height, cap.radius * 2.0 + 0.02)
		_collision_shape.position.y = cap.height * 0.5

func _query_environment(yaw_rad: float) -> Dictionary:
	var space := get_world_3d().direct_space_state
	var cur_h: float = float(_char_state.get("current_capsule_height", STANDING_HEIGHT))
	var env := {
		"is_grounded": is_on_floor(),
		"floor_normal": get_floor_normal() if is_on_floor() else Vector3.UP,
		"floor_y": global_position.y,
		"use_external_collision": true,
		"ceiling_blocked": false,
		"max_available_height": STANDING_HEIGHT,
		"lower_ray_hit": false,
		"lower_ray_point": Vector3.ZERO,
		"lower_ray_normal": Vector3.BACK,
		"upper_ray_hit": false,
		"has_ledge_top": false,
		"ledge_top_y": 0.0,
		"ledge_is_thin_vault": false,
	}

	# Ceiling clearance shapecast (prevents standing up into overhead geometry).
	if cur_h < STANDING_HEIGHT - 0.02:
		var ceil_ray := PhysicsRayQueryParameters3D.create(
			global_position + Vector3(0.0, cur_h * 0.5, 0.0),
			global_position + Vector3(0.0, STANDING_HEIGHT + CEILING_MARGIN, 0.0),
			WORLD_MASK
		)
		var ceil_hit := space.intersect_ray(ceil_ray)
		if not ceil_hit.is_empty():
			env["ceiling_blocked"] = true
			env["max_available_height"] = maxf(0.92, float(ceil_hit["position"].y) - global_position.y)

	# Dual frontal raycast probes for automatic Mantle / Vault.
	var fwd := Vector3(-sin(yaw_rad), 0.0, -cos(yaw_rad))
	var lower_origin := global_position + Vector3(0.0, LOWER_RAY_HEIGHT, 0.0)
	var upper_origin := global_position + Vector3(0.0, UPPER_RAY_HEIGHT, 0.0)

	var lower_hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(
		lower_origin,
		lower_origin + fwd * MANTLE_PROBE_DIST,
		WORLD_MASK
	))
	var upper_hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(
		upper_origin,
		upper_origin + fwd * (MANTLE_PROBE_DIST + 0.15),
		WORLD_MASK
	))

	if not lower_hit.is_empty():
		env["lower_ray_hit"] = true
		env["lower_ray_point"] = lower_hit["position"]
		env["lower_ray_normal"] = lower_hit["normal"]
	env["upper_ray_hit"] = not upper_hit.is_empty()

	if env["lower_ray_hit"] and not env["upper_ray_hit"]:
		var top_probe_start: Vector3 = lower_hit["position"] + fwd * 0.25 + Vector3(0.0, UPPER_RAY_HEIGHT - LOWER_RAY_HEIGHT, 0.0)
		var top_probe_end: Vector3 = lower_hit["position"] + fwd * 0.25 - Vector3(0.0, 0.2, 0.0)
		var top_hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(top_probe_start, top_probe_end, WORLD_MASK))
		if not top_hit.is_empty():
			env["has_ledge_top"] = true
			env["ledge_top_y"] = float(top_hit["position"].y)
			# Probe slightly beyond obstacle to detect thin walls for Vault vs Mantle.
			var far_probe := space.intersect_ray(PhysicsRayQueryParameters3D.create(
				top_probe_start + fwd * 0.65,
				top_probe_end + fwd * 0.65,
				WORLD_MASK
			))
			env["ledge_is_thin_vault"] = far_probe.is_empty()

	return env
