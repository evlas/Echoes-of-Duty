class_name ServerBot
extends CharacterBody3D

# Headless authoritative tactical/melee bot navigated via NavigationServer3D
# over the room's isolated NavMesh (server/maps/). Emits ONLY synthetic states
# (position, yaw, stance, anim_state, entity_kind, alive) to clients.

const WORLD_MASK: int = 1
const REPATH_INTERVAL_SEC: float = 0.20
const WAYPOINT_REACH_M: float = 0.65

signal bot_fired_shot(bot_id: int, muzzle_origin: Vector3, direction: Vector3)
signal bot_melee_hit(bot_id: int, target_id: int, damage: float, hit_pos: Vector3, hit_dir: Vector3)
signal bot_died(bot_id: int)

@onready var _collision_shape: CollisionShape3D = $CollisionShape3D
@onready var _hitbox_rig: ServerHitboxRig = $HitboxRig

var entity_id: int = 0
var archetype: int = BotFsm.Archetype.TACTICAL_RIFLE
var entity_kind: int = 1 # 1=TacticalBot, 2=MeleeZombieBot
var hp: float = 100.0
var armor: float = 0.0
var is_alive: bool = true

var _fsm: BotFsm = BotFsm.new()
var _path: PackedVector3Array = PackedVector3Array()
var _path_index: int = 0
var _repath_timer: float = 0.0
var _last_path_target: Vector3 = Vector3.ZERO
var _tick: int = 0

var _pending_sound: Dictionary = {}
var _took_damage_this_tick: bool = false
var _last_damage_origin: Vector3 = Vector3.ZERO
var _los_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()

func setup_bot(
	p_entity_id: int,
	p_archetype: int,
	p_max_hp: float,
	p_waypoints: Array[Vector3]
) -> void:
	entity_id = p_entity_id
	archetype = p_archetype
	entity_kind = 2 if p_archetype == BotFsm.Archetype.MELEE_ZOMBIE else 1
	hp = p_max_hp
	armor = 0.0
	is_alive = true
	_repath_timer = float(posmod(entity_id, 12)) * (REPATH_INTERVAL_SEC / 12.0)
	_los_query.collision_mask = WORLD_MASK
	_los_query.collide_with_areas = false
	_fsm.configure(entity_id, archetype, p_max_hp, p_waypoints)
	if _hitbox_rig:
		_hitbox_rig.set_owner_peer_id(entity_id)

func notify_sound(origin: Vector3, sound_type: int, source_entity_id: int) -> void:
	if not is_alive or source_entity_id == entity_id:
		return
	_pending_sound = {
		"origin": origin,
		"type": sound_type,
		"source_entity_id": source_entity_id,
	}

func step_ai(
	delta: float,
	players: Dictionary,
	all_bots: Dictionary,
	cover_points: Array[Dictionary]
) -> void:
	if not is_alive:
		return
	_tick += 1

	var space := get_world_3d().direct_space_state
	var perception := _build_perception(space, players, all_bots, cover_points)
	var action := _fsm.step(delta, _tick, global_position, rotation.y, perception)

	_took_damage_this_tick = false
	_pending_sound = {}

	# Update stance capsule & anatomical hitboxes.
	var desired_stance: int = int(action["desired_stance"])
	_update_capsule_for_stance(desired_stance)
	if _hitbox_rig:
		_hitbox_rig.set_stance(desired_stance)

	rotation.y = lerp_angle(rotation.y, float(action["desired_yaw"]), clampf(10.0 * delta, 0.0, 1.0))

	# Move along NavigationServer3D path on the room's isolated navigation map.
	var desired_speed: float = float(action["desired_speed"])
	var move_target: Vector3 = action["move_target"]
	_repath_timer -= delta
	if desired_speed > 0.05 and (_repath_timer <= 0.0 or _last_path_target.distance_to(move_target) > 1.25):
		var nav_map: RID = get_world_3d().navigation_map
		_path = NavigationServer3D.map_get_path(nav_map, global_position, move_target, true)
		_path_index = 1 if _path.size() > 1 else 0
		_last_path_target = move_target
		_repath_timer = REPATH_INTERVAL_SEC

	var horiz_vel := Vector3.ZERO
	if desired_speed > 0.05 and _path_index < _path.size():
		var wp := _path[_path_index]
		var to_wp := Vector3(wp.x - global_position.x, 0.0, wp.z - global_position.z)
		if to_wp.length() <= WAYPOINT_REACH_M and _path_index + 1 < _path.size():
			_path_index += 1
			wp = _path[_path_index]
			to_wp = Vector3(wp.x - global_position.x, 0.0, wp.z - global_position.z)
		if to_wp.length_squared() > 0.01:
			horiz_vel = to_wp.normalized() * desired_speed

	velocity.x = horiz_vel.x
	velocity.z = horiz_vel.z
	if not is_on_floor():
		velocity.y -= 9.8 * delta
	else:
		velocity.y = 0.0
	move_and_slide()

	if bool(action["fire_shot"]):
		bot_fired_shot.emit(entity_id, global_position + Vector3(0.0, 1.55, 0.0), action["fire_direction"])

	if bool(action["perform_melee_attack"]):
		var tid: int = int(action["melee_target_id"])
		if players.has(tid):
			var target: Node3D = players[tid]
			if is_instance_valid(target) and target.is_alive:
				var hit_pos := target.global_position + Vector3(0.0, 1.2, 0.0)
				var hit_dir := (hit_pos - (global_position + Vector3(0.0, 1.2, 0.0))).normalized()
				bot_melee_hit.emit(entity_id, tid, float(action["melee_damage"]), hit_pos, hit_dir)

func apply_authoritative_damage(dmg_result: Dictionary) -> void:
	if not is_alive:
		return
	var hp_dmg := float(dmg_result.get("hp_damage", 0.0))
	var new_hp := float(dmg_result.get("new_hp", hp))
	hp = new_hp
	_fsm.apply_damage(hp_dmg)
	_took_damage_this_tick = true

	if bool(dmg_result.get("killed", false)) or hp <= 0.0 or not _fsm.is_alive():
		is_alive = false
		hp = 0.0
		if _collision_shape:
			_collision_shape.disabled = true
		if _hitbox_rig:
			_hitbox_rig.set_hitboxes_enabled(false)
		collision_layer = 0
		collision_mask = 0
		bot_died.emit(entity_id)

func set_last_damage_origin(origin: Vector3) -> void:
	_last_damage_origin = origin

func get_stance() -> int:
	return _fsm.stance

# STRICT CONTRACT: Returns ONLY synthetic replication state (no AI state/paths/cover scores).
func get_synthetic_state() -> Dictionary:
	return {
		"peer_id": entity_id,
		"position": global_position,
		"yaw": rotation.y,
		"stance": _fsm.stance,
		"anim_state": _fsm.anim_state,
		"entity_kind": entity_kind,
		"alive": is_alive,
	}

func _build_perception(
	space: PhysicsDirectSpaceState3D,
	players: Dictionary,
	all_bots: Dictionary,
	cover_points: Array[Dictionary]
) -> Dictionary:
	var best_pid := 0
	var best_pos := Vector3.ZERO
	var best_dist := INF
	var eye_pos := global_position + Vector3(0.0, 1.55, 0.0)

	for pid in players:
		var p: Node3D = players[pid]
		if not is_instance_valid(p) or not p.is_alive:
			continue
		var d := global_position.distance_to(p.global_position)
		if d > BotFsm.VISION_RANGE_M or d >= best_dist:
			continue
		if _has_line_of_sight(space, eye_pos, p.global_position + Vector3(0.0, 1.25, 0.0)):
			best_dist = d
			best_pid = int(pid)
			best_pos = p.global_position

	var nearby_bots: Array[Vector3] = []
	for bid in all_bots:
		if int(bid) == entity_id:
			continue
		var ob: ServerBot = all_bots[bid]
		if is_instance_valid(ob) and ob.is_alive:
			if global_position.distance_to(ob.global_position) <= 4.0:
				nearby_bots.append(ob.global_position)

	# Evaluate cover candidates lazily only when tactical rifle bot drops under HP threshold.
	var evaluated_covers: Array = []
	if archetype == BotFsm.Archetype.TACTICAL_RIFLE and (hp / maxf(1.0, _fsm.max_hp)) <= BotFsm.COVER_HP_THRESHOLD_RATIO and best_pid != 0:
		var threat_eye := best_pos + Vector3(0.0, 1.55, 0.0)
		for cp in cover_points:
			var cpos: Vector3 = cp["position"]
			if global_position.distance_to(cpos) > BotFsm.COVER_MAX_SEARCH_DIST_M:
				continue
			var blocks_los := not _has_line_of_sight(space, threat_eye, cpos + Vector3(0.0, 0.95, 0.0))
			var occupied := false
			for ob_pos in nearby_bots:
				if ob_pos.distance_to(cpos) < 1.2:
					occupied = true
					break
			evaluated_covers.append({
				"position": cpos,
				"blocks_threat_los": blocks_los,
				"occupied": occupied,
			})

	return {
		"has_target_los": best_pid != 0,
		"target_entity_id": best_pid,
		"target_position": best_pos,
		"has_sound": not _pending_sound.is_empty(),
		"sound": _pending_sound,
		"took_damage": _took_damage_this_tick,
		"damage_origin": _last_damage_origin,
		"cover_candidates": evaluated_covers,
		"nearby_bot_positions": nearby_bots,
	}

func _has_line_of_sight(space: PhysicsDirectSpaceState3D, from_pos: Vector3, to_pos: Vector3) -> bool:
	_los_query.from = from_pos
	_los_query.to = to_pos
	return space.intersect_ray(_los_query).is_empty()

func _update_capsule_for_stance(stance_val: int) -> void:
	if _collision_shape and _collision_shape.shape is CapsuleShape3D:
		var target_h := 1.20 if stance_val == 1 else 1.80
		var cap := _collision_shape.shape as CapsuleShape3D
		if absf(cap.height - target_h) > 0.01:
			cap.height = target_h
			_collision_shape.position.y = target_h * 0.5
