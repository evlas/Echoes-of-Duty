class_name BotFsm
extends RefCounted

# Modular server-authoritative Finite State Machine mirroring server/src/bot_ai.cpp.
# States: PatrolObjective, AlertInvestigate, Combat, SeekCover, MeleeSwarm, Dead.

enum Archetype {
	TACTICAL_RIFLE = 0,
	MELEE_ZOMBIE = 1,
}

enum State {
	PATROL_OBJECTIVE = 0,
	ALERT_INVESTIGATE = 1,
	COMBAT = 2,
	SEEK_COVER = 3,
	MELEE_SWARM = 4,
	DEAD = 5,
}

enum SoundType {
	FOOTSTEP_CROUCH = 0,
	FOOTSTEP_WALK = 1,
	FOOTSTEP_SPRINT = 2,
	GUNSHOT_SUPPRESSED = 3,
	GUNSHOT_LOUD = 4,
}

enum AnimState {
	IDLE = 0,
	PATROL_WALK = 1,
	ALERT_MOVE = 2,
	COMBAT_RUN = 3,
	CROUCH_COVER = 4,
	FIRING = 5,
	MELEE_CHARGE = 6,
	MELEE_ATTACK = 7,
	DEAD = 8,
}

const GOLDEN_ANGLE_RAD: float = 2.39996323

# Vision & dynamic hearing radii
const VISION_RANGE_M: float = 45.0
const VISION_HALF_FOV_RAD: float = 1.05
const CROUCH_HEAR_M: float = 2.0
const WALK_HEAR_M: float = 6.5
const SPRINT_HEAR_M: float = 14.0
const SUPPRESSED_SHOT_HEAR_M: float = 16.0
const LOUD_SHOT_HEAR_M: float = 42.0
const ALERT_HEARING_MULT: float = 1.25

# Speeds (m/s)
const PATROL_SPEED: float = 2.8
const ALERT_SPEED: float = 4.0
const COMBAT_SPEED: float = 4.8
const COVER_SPRINT_SPEED: float = 5.8
const MELEE_CHASE_SPEED: float = 6.2

# Burst fire & dispersion
const BURST_MIN_SHOTS: int = 3
const BURST_MAX_SHOTS: int = 5
const SHOT_INTERVAL_SEC: float = 0.11
const BURST_PAUSE_SEC: float = 0.65
const BASE_DISPERSION_RAD: float = 0.035
const MOVING_DISPERSION_BONUS_RAD: float = 0.025

# Cover evaluation
const COVER_HP_THRESHOLD_RATIO: float = 0.45
const COVER_MIN_THREAT_DIST_M: float = 5.0
const COVER_MAX_SEARCH_DIST_M: float = 22.0
const COVER_HOLD_DURATION_SEC: float = 3.0
const COVER_ARRIVAL_DIST_M: float = 0.75

# Melee / Zombie swarm anti-stacking
const MELEE_RANGE_M: float = 1.85
const MELEE_DAMAGE: float = 22.0
const MELEE_COOLDOWN_SEC: float = 1.10
const SWARM_RING_RADIUS_M: float = 2.1
const SEPARATION_RADIUS_M: float = 1.25
const SEPARATION_WEIGHT: float = 1.8

const PATROL_ARRIVAL_DIST_M: float = 1.2
const INVESTIGATE_ARRIVAL_DIST_M: float = 1.5
const INVESTIGATE_TIMEOUT_SEC: float = 5.0
const LOS_MEMORY_SEC: float = 3.5

var entity_id: int = 0
var archetype: int = Archetype.TACTICAL_RIFLE
var state: int = State.PATROL_OBJECTIVE
var hp: float = 100.0
var max_hp: float = 100.0
var stance: int = 0 # 0=Standing, 1=Crouching
var anim_state: int = AnimState.IDLE

var patrol_waypoints: Array[Vector3] = []
var patrol_index: int = 0
var investigate_pos: Vector3 = Vector3.ZERO
var investigate_timer: float = 0.0
var scan_phase: float = 0.0

var target_entity_id: int = 0
var last_known_target_pos: Vector3 = Vector3.ZERO
var los_lost_timer: float = 0.0

var burst_shots_remaining: int = 0
var shot_cooldown_timer: float = 0.0
var burst_pause_timer: float = 0.0
var fire_counter: int = 0

var cover_target_pos: Vector3 = Vector3.ZERO
var cover_hold_timer: float = 0.0

var swarm_slot_index: int = 0
var melee_cooldown_timer: float = 0.0
var melee_anim_timer: float = 0.0

func configure(p_entity_id: int, p_archetype: int, p_max_hp: float, p_waypoints: Array[Vector3]) -> void:
	entity_id = p_entity_id
	archetype = p_archetype
	max_hp = maxf(1.0, p_max_hp)
	hp = max_hp
	patrol_waypoints = p_waypoints.duplicate()
	patrol_index = posmod(p_entity_id, maxi(1, patrol_waypoints.size())) if not patrol_waypoints.is_empty() else 0
	swarm_slot_index = p_entity_id

func apply_damage(amount: float) -> void:
	if state == State.DEAD or amount <= 0.0:
		return
	hp = maxf(0.0, hp - amount)
	if hp <= 0.0:
		state = State.DEAD
		anim_state = AnimState.DEAD

func is_alive() -> bool:
	return state != State.DEAD and hp > 0.0

static func compute_dynamic_hearing_radius(sound_type: int, fsm_state: int) -> float:
	var base := LOUD_SHOT_HEAR_M
	match sound_type:
		SoundType.FOOTSTEP_CROUCH: base = CROUCH_HEAR_M
		SoundType.FOOTSTEP_WALK: base = WALK_HEAR_M
		SoundType.FOOTSTEP_SPRINT: base = SPRINT_HEAR_M
		SoundType.GUNSHOT_SUPPRESSED: base = SUPPRESSED_SHOT_HEAR_M
		SoundType.GUNSHOT_LOUD: base = LOUD_SHOT_HEAR_M
	if fsm_state == State.ALERT_INVESTIGATE or fsm_state == State.COMBAT or fsm_state == State.SEEK_COVER:
		return base * ALERT_HEARING_MULT
	return base

static func evaluate_best_cover(bot_pos: Vector3, threat_pos: Vector3, candidates: Array) -> int:
	var best_idx := -1
	var best_score := INF
	for i in candidates.size():
		var c: Dictionary = candidates[i]
		if not bool(c.get("blocks_threat_los", false)):
			continue
		var cpos: Vector3 = c["position"]
		var d_bot := _horiz_dist(bot_pos, cpos)
		if d_bot > COVER_MAX_SEARCH_DIST_M:
			continue
		var d_threat := _horiz_dist(threat_pos, cpos)
		var score := d_bot
		if bool(c.get("occupied", false)):
			score += 18.0
		if d_threat < COVER_MIN_THREAT_DIST_M:
			score += (COVER_MIN_THREAT_DIST_M - d_threat) * 6.0 + 12.0
		score += absf(d_threat - 12.0) * 0.25
		if score < best_score:
			best_score = score
			best_idx = i
	return best_idx

static func compute_swarm_chase_target(slot_index: int, bot_pos: Vector3, target_pos: Vector3, nearby_positions: Array) -> Vector3:
	var dist := _horiz_dist(bot_pos, target_pos)
	var ring_scale := clampf((dist - MELEE_RANGE_M * 0.7) / maxf(0.5, MELEE_RANGE_M * 1.4), 0.0, 1.0)
	var angle := float(slot_index) * GOLDEN_ANGLE_RAD
	var goal := Vector3(
		target_pos.x + cos(angle) * SWARM_RING_RADIUS_M * ring_scale,
		target_pos.y,
		target_pos.z + sin(angle) * SWARM_RING_RADIUS_M * ring_scale
	)
	var sep := Vector3.ZERO
	for other_var in nearby_positions:
		var other: Vector3 = other_var
		var dx := bot_pos.x - other.x
		var dz := bot_pos.z - other.z
		var d := sqrt(dx * dx + dz * dz)
		if d > 0.0001 and d < SEPARATION_RADIUS_M:
			var push := (SEPARATION_RADIUS_M - d) / SEPARATION_RADIUS_M
			sep.x += (dx / d) * push
			sep.z += (dz / d) * push
	goal.x += sep.x * SEPARATION_WEIGHT
	goal.z += sep.z * SEPARATION_WEIGHT
	return goal

func step(dt: float, tick: int, current_pos: Vector3, current_yaw: float, perception: Dictionary) -> Dictionary:
	var out := {
		"move_target": current_pos,
		"desired_speed": 0.0,
		"desired_yaw": current_yaw,
		"desired_stance": stance,
		"fire_shot": false,
		"fire_direction": Vector3.FORWARD,
		"perform_melee_attack": false,
		"melee_target_id": 0,
		"melee_damage": 0.0,
	}

	melee_cooldown_timer = maxf(0.0, melee_cooldown_timer - dt)
	melee_anim_timer = maxf(0.0, melee_anim_timer - dt)
	shot_cooldown_timer = maxf(0.0, shot_cooldown_timer - dt)
	burst_pause_timer = maxf(0.0, burst_pause_timer - dt)

	if not is_alive():
		state = State.DEAD
		anim_state = AnimState.DEAD
		return out

	match state:
		State.PATROL_OBJECTIVE:
			_step_patrol(current_pos, perception, out)
		State.ALERT_INVESTIGATE:
			_step_alert(dt, current_pos, current_yaw, perception, out)
		State.COMBAT:
			_step_combat(dt, tick, current_pos, perception, out)
		State.SEEK_COVER:
			_step_seek_cover(dt, current_pos, perception, out)
		State.MELEE_SWARM:
			_step_melee_swarm(current_pos, perception, out)

	out["desired_stance"] = stance
	return out

func _step_patrol(pos: Vector3, perception: Dictionary, out: Dictionary) -> void:
	stance = 0
	if bool(perception.get("has_target_los", false)):
		target_entity_id = int(perception.get("target_entity_id", 0))
		last_known_target_pos = perception.get("target_position", pos)
		los_lost_timer = 0.0
		state = State.MELEE_SWARM if archetype == Archetype.MELEE_ZOMBIE else State.COMBAT
		out["desired_yaw"] = _yaw_toward(pos, last_known_target_pos)
		anim_state = AnimState.MELEE_CHARGE if archetype == Archetype.MELEE_ZOMBIE else AnimState.COMBAT_RUN
		return

	if bool(perception.get("took_damage", false)):
		investigate_pos = perception.get("damage_origin", pos)
		investigate_timer = INVESTIGATE_TIMEOUT_SEC
		state = State.ALERT_INVESTIGATE
		out["move_target"] = investigate_pos
		out["desired_speed"] = ALERT_SPEED
		out["desired_yaw"] = _yaw_toward(pos, investigate_pos)
		anim_state = AnimState.ALERT_MOVE
		return

	if bool(perception.get("has_sound", false)) and _hears(pos, perception.get("sound", {})):
		investigate_pos = perception["sound"]["origin"]
		investigate_timer = INVESTIGATE_TIMEOUT_SEC
		state = State.ALERT_INVESTIGATE
		out["move_target"] = investigate_pos
		out["desired_speed"] = ALERT_SPEED
		out["desired_yaw"] = _yaw_toward(pos, investigate_pos)
		anim_state = AnimState.ALERT_MOVE
		return

	if patrol_waypoints.is_empty():
		anim_state = AnimState.IDLE
		return

	var wp := patrol_waypoints[patrol_index % patrol_waypoints.size()]
	if _horiz_dist(pos, wp) <= PATROL_ARRIVAL_DIST_M:
		patrol_index = (patrol_index + 1) % patrol_waypoints.size()
		wp = patrol_waypoints[patrol_index]
	out["move_target"] = wp
	out["desired_speed"] = PATROL_SPEED
	out["desired_yaw"] = _yaw_toward(pos, wp)
	anim_state = AnimState.PATROL_WALK

func _step_alert(dt: float, pos: Vector3, yaw: float, perception: Dictionary, out: Dictionary) -> void:
	stance = 0
	if bool(perception.get("has_target_los", false)):
		target_entity_id = int(perception.get("target_entity_id", 0))
		last_known_target_pos = perception.get("target_position", pos)
		los_lost_timer = 0.0
		state = State.MELEE_SWARM if archetype == Archetype.MELEE_ZOMBIE else State.COMBAT
		out["desired_yaw"] = _yaw_toward(pos, last_known_target_pos)
		anim_state = AnimState.MELEE_CHARGE if archetype == Archetype.MELEE_ZOMBIE else AnimState.COMBAT_RUN
		return

	if bool(perception.get("took_damage", false)):
		investigate_pos = perception.get("damage_origin", investigate_pos)
		investigate_timer = INVESTIGATE_TIMEOUT_SEC
	elif bool(perception.get("has_sound", false)) and _hears(pos, perception.get("sound", {})):
		investigate_pos = perception["sound"]["origin"]
		investigate_timer = INVESTIGATE_TIMEOUT_SEC

	investigate_timer -= dt
	if investigate_timer <= 0.0:
		state = State.PATROL_OBJECTIVE
		anim_state = AnimState.PATROL_WALK
		return

	if _horiz_dist(pos, investigate_pos) > INVESTIGATE_ARRIVAL_DIST_M:
		out["move_target"] = investigate_pos
		out["desired_speed"] = ALERT_SPEED
		out["desired_yaw"] = _yaw_toward(pos, investigate_pos)
		anim_state = AnimState.ALERT_MOVE
	else:
		scan_phase += dt * 1.8
		out["desired_yaw"] = yaw + sin(scan_phase) * 0.04
		anim_state = AnimState.IDLE

func _step_combat(dt: float, tick: int, pos: Vector3, perception: Dictionary, out: Dictionary) -> void:
	stance = 0
	var has_los := bool(perception.get("has_target_los", false))
	if has_los:
		target_entity_id = int(perception.get("target_entity_id", 0))
		last_known_target_pos = perception.get("target_position", pos)
		los_lost_timer = 0.0
	else:
		los_lost_timer += dt
		if los_lost_timer >= LOS_MEMORY_SEC:
			investigate_pos = last_known_target_pos
			investigate_timer = INVESTIGATE_TIMEOUT_SEC
			state = State.ALERT_INVESTIGATE
			anim_state = AnimState.ALERT_MOVE
			return

	var cover_candidates: Array = perception.get("cover_candidates", [])
	if (hp / max_hp) <= COVER_HP_THRESHOLD_RATIO and not cover_candidates.is_empty():
		var best_idx := evaluate_best_cover(pos, last_known_target_pos, cover_candidates)
		if best_idx >= 0:
			cover_target_pos = cover_candidates[best_idx]["position"]
			cover_hold_timer = COVER_HOLD_DURATION_SEC
			state = State.SEEK_COVER
			out["move_target"] = cover_target_pos
			out["desired_speed"] = COVER_SPRINT_SPEED
			out["desired_yaw"] = _yaw_toward(pos, cover_target_pos)
			anim_state = AnimState.COMBAT_RUN
			return

	out["desired_yaw"] = _yaw_toward(pos, last_known_target_pos)
	var dist := _horiz_dist(pos, last_known_target_pos)
	var is_moving := false
	if not has_los or dist > 20.0:
		out["move_target"] = last_known_target_pos
		out["desired_speed"] = COMBAT_SPEED
		is_moving = true
	elif dist < 7.0:
		var away := (pos - last_known_target_pos)
		away.y = 0.0
		if away.length_squared() > 0.001:
			out["move_target"] = pos + away.normalized() * 4.0
			out["desired_speed"] = PATROL_SPEED
			is_moving = true

	var fired := false
	if has_los:
		if burst_shots_remaining == 0 and burst_pause_timer <= 0.0:
			var span := maxi(1, BURST_MAX_SHOTS - BURST_MIN_SHOTS + 1)
			burst_shots_remaining = BURST_MIN_SHOTS + posmod(entity_id * 31 + tick * 17 + fire_counter, span)
		if burst_shots_remaining > 0 and shot_cooldown_timer <= 0.0:
			var muzzle := pos + Vector3(0.0, 1.55, 0.0)
			var chest := last_known_target_pos + Vector3(0.0, 1.25, 0.0)
			var dir := (chest - muzzle).normalized()
			fire_counter += 1
			var disp := BASE_DISPERSION_RAD + (MOVING_DISPERSION_BONUS_RAD if is_moving else 0.0)
			out["fire_shot"] = true
			out["fire_direction"] = _apply_spread(dir, disp, entity_id * 1103 + tick * 97 + fire_counter)
			fired = true
			burst_shots_remaining -= 1
			shot_cooldown_timer = SHOT_INTERVAL_SEC
			if burst_shots_remaining == 0:
				burst_pause_timer = BURST_PAUSE_SEC

	anim_state = AnimState.FIRING if fired else (AnimState.COMBAT_RUN if is_moving else AnimState.IDLE)

func _step_seek_cover(dt: float, pos: Vector3, perception: Dictionary, out: Dictionary) -> void:
	if bool(perception.get("has_target_los", false)):
		last_known_target_pos = perception.get("target_position", last_known_target_pos)

	if _horiz_dist(pos, cover_target_pos) > COVER_ARRIVAL_DIST_M:
		stance = 0
		out["move_target"] = cover_target_pos
		out["desired_speed"] = COVER_SPRINT_SPEED
		out["desired_yaw"] = _yaw_toward(pos, cover_target_pos)
		anim_state = AnimState.COMBAT_RUN
		return

	stance = 1 # Crouch behind cover
	out["desired_yaw"] = _yaw_toward(pos, last_known_target_pos)
	anim_state = AnimState.CROUCH_COVER
	cover_hold_timer -= dt
	if bool(perception.get("has_target_los", false)) or cover_hold_timer <= 0.0:
		stance = 0
		state = State.COMBAT

func _step_melee_swarm(pos: Vector3, perception: Dictionary, out: Dictionary) -> void:
	stance = 0
	if bool(perception.get("has_target_los", false)):
		target_entity_id = int(perception.get("target_entity_id", target_entity_id))
		last_known_target_pos = perception.get("target_position", last_known_target_pos)
	elif bool(perception.get("took_damage", false)):
		last_known_target_pos = perception.get("damage_origin", last_known_target_pos)

	out["desired_yaw"] = _yaw_toward(pos, last_known_target_pos)
	if _horiz_dist(pos, last_known_target_pos) <= MELEE_RANGE_M:
		if melee_cooldown_timer <= 0.0:
			out["perform_melee_attack"] = true
			out["melee_target_id"] = target_entity_id
			out["melee_damage"] = MELEE_DAMAGE
			melee_cooldown_timer = MELEE_COOLDOWN_SEC
			melee_anim_timer = 0.35
		anim_state = AnimState.MELEE_ATTACK if melee_anim_timer > 0.0 else AnimState.MELEE_CHARGE
		return

	out["move_target"] = compute_swarm_chase_target(
		swarm_slot_index,
		pos,
		last_known_target_pos,
		perception.get("nearby_bot_positions", [])
	)
	out["desired_speed"] = MELEE_CHASE_SPEED
	anim_state = AnimState.MELEE_ATTACK if melee_anim_timer > 0.0 else AnimState.MELEE_CHARGE

func _hears(pos: Vector3, sound: Dictionary) -> bool:
	if sound.is_empty():
		return false
	if int(sound.get("source_entity_id", 0)) == entity_id:
		return false
	var r := compute_dynamic_hearing_radius(int(sound.get("type", SoundType.GUNSHOT_LOUD)), state)
	return _horiz_dist(pos, sound["origin"]) <= r

static func _apply_spread(dir: Vector3, spread_rad: float, seed_val: int) -> Vector3:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_val
	var angle := rng.randf() * TAU
	var radius := sqrt(rng.randf()) * spread_rad
	var ref := Vector3.UP if absf(dir.y) < 0.9 else Vector3.RIGHT
	var right := dir.cross(ref).normalized()
	var up := right.cross(dir).normalized()
	return (dir + right * (cos(angle) * radius) + up * (sin(angle) * radius)).normalized()

static func _horiz_dist(a: Vector3, b: Vector3) -> float:
	var dx := b.x - a.x
	var dz := b.z - a.z
	return sqrt(dx * dx + dz * dz)

static func _yaw_toward(from: Vector3, to: Vector3) -> float:
	var dx := to.x - from.x
	var dz := to.z - from.z
	if dx * dx + dz * dz < 0.0001:
		return 0.0
	return atan2(-dx, -dz)
