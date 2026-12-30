class_name ClientBallistics
extends Node3D

# Predictive, allocation-free hybrid ballistics mirroring ServerBallistics.
# Hitscan under hitscan_threshold_m; pooled physical projectile with bullet drop beyond.
# Drives pooled Trail3D tracers, impact decals, and material-aware particles.

const BALLISTIC_MASK: int = 5 # World (1) | Hitboxes (4)
const MAX_POOL_SLOTS: int = 128
const EXIT_BIAS: float = 0.02

@export var vfx_pool_path: NodePath

var _vfx_pool: BallisticVfxPool
var _fwd_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()
var _rev_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()
var _slots: Array[Dictionary] = []

func _ready() -> void:
	_vfx_pool = get_node_or_null(vfx_pool_path) as BallisticVfxPool
	_fwd_query.collision_mask = BALLISTIC_MASK
	_rev_query.collision_mask = 1

	_slots.resize(MAX_POOL_SLOTS)
	for i in MAX_POOL_SLOTS:
		_slots[i] = {
			"active": false,
			"pos": Vector3.ZERO,
			"vel": Vector3.ZERO,
			"dist": 0.0,
			"age": 0.0,
			"drag": 0.0012,
			"grav": 9.8,
			"max_range": 300.0,
			"pen_power": 1.0,
			"dmg_ratio": 1.0,
			"pen_used": 0,
			"max_pens": 2,
		}

func fire_predictive_shot(muzzle_origin: Vector3, direction: Vector3, weapon = null) -> void:
	var dir := direction.normalized()
	if dir.length_squared() < 0.5:
		return

	var space := get_world_3d().direct_space_state
	var threshold: float = float(weapon.hitscan_threshold_m) if weapon != null else 25.0
	var max_range: float = float(weapon.max_range_m) if weapon != null else 300.0
	var muzzle_vel: float = float(weapon.muzzle_velocity) if weapon != null else 880.0
	var drag: float = float(weapon.drag_coefficient) if weapon != null else 0.0012
	var grav: float = 9.8 * (float(weapon.gravity_scale) if weapon != null else 1.0)
	var max_pens: int = int(weapon.max_penetrations) if weapon != null else 2

	var cursor := muzzle_origin
	var traveled: float = 0.0
	var pen_power: float = float(weapon.penetration_power) if weapon != null else 1.0
	var dmg_ratio: float = 1.0
	var pen_used: int = 0

	while traveled < threshold:
		var seg_end := cursor + dir * (threshold - traveled)
		_fwd_query.from = cursor
		_fwd_query.to = seg_end
		var hit := space.intersect_ray(_fwd_query)
		if hit.is_empty():
			if _vfx_pool:
				_vfx_pool.spawn_trail(cursor, seg_end, 0.065)
			cursor = seg_end
			traveled = threshold
			break

		var hit_pos: Vector3 = hit["position"]
		var hit_normal: Vector3 = hit["normal"]
		var collider: Object = hit["collider"]
		var hit_dist := traveled + cursor.distance_to(hit_pos)
		var mat_name: String = str(collider.get_meta("surface_material", "default")) if collider else "default"

		if _vfx_pool:
			_vfx_pool.spawn_trail(cursor, hit_pos, 0.075)
			_vfx_pool.spawn_impact(hit_pos, hit_normal, mat_name)

		if collider and collider.collision_layer == 4: # Hitboxes
			return

		var thickness := _measure_thickness(space, hit_pos, dir, collider)
		if pen_used >= max_pens:
			return

		var pen := _eval_penetration(mat_name, thickness, pen_power, dmg_ratio)
		if not bool(pen["penetrated"]):
			return

		# Exit impact VFX on wallbang.
		var exit_pos := hit_pos + dir * thickness
		if _vfx_pool:
			_vfx_pool.spawn_impact(exit_pos, dir, mat_name)

		pen_power = float(pen["remaining_penetration_power"])
		dmg_ratio = float(pen["remaining_damage_ratio"])
		pen_used += 1
		cursor = exit_pos + dir * EXIT_BIAS
		traveled = hit_dist + thickness + EXIT_BIAS

	if traveled < max_range and dmg_ratio > 0.05:
		_spawn_projectile(cursor, dir * muzzle_vel, traveled, drag, grav, max_range, pen_power, dmg_ratio, pen_used, max_pens)

func _physics_process(delta: float) -> void:
	var space := get_world_3d().direct_space_state
	for i in MAX_POOL_SLOTS:
		var s: Dictionary = _slots[i]
		if not bool(s["active"]):
			continue

		var pos: Vector3 = s["pos"]
		var vel: Vector3 = s["vel"]
		var spd := vel.length()
		var accel := vel * (-float(s["drag"]) * spd) + Vector3(0.0, -float(s["grav"]), 0.0)
		var next_vel := vel + accel * delta
		var delta_pos := (vel + next_vel) * (0.5 * delta)
		var next_pos := pos + delta_pos

		_fwd_query.from = pos
		_fwd_query.to = next_pos
		var hit := space.intersect_ray(_fwd_query)
		if not hit.is_empty():
			var hit_pos: Vector3 = hit["position"]
			var collider: Object = hit["collider"]
			var total_dist := float(s["dist"]) + pos.distance_to(hit_pos)
			var mat_name: String = str(collider.get_meta("surface_material", "default")) if collider else "default"
			if _vfx_pool:
				_vfx_pool.spawn_trail(pos, hit_pos, 0.085, 0.018)
				_vfx_pool.spawn_impact(hit_pos, hit["normal"], mat_name)

			if collider and collider.collision_layer == 4: # Hitboxes
				s["active"] = false
				continue

			if int(s["pen_used"]) >= int(s["max_pens"]):
				s["active"] = false
				continue

			var travel_dir := delta_pos.normalized()
			var thickness := _measure_thickness(space, hit_pos, travel_dir, collider)
			var pen := _eval_penetration(mat_name, thickness, float(s["pen_power"]), float(s["dmg_ratio"]))
			if not bool(pen["penetrated"]):
				s["active"] = false
				continue

			var exit_pos := hit_pos + travel_dir * thickness
			if _vfx_pool:
				_vfx_pool.spawn_impact(exit_pos, travel_dir, mat_name)

			s["pen_power"] = float(pen["remaining_penetration_power"])
			s["dmg_ratio"] = float(pen["remaining_damage_ratio"])
			s["vel"] = next_vel * float(pen["velocity_multiplier"])
			s["pos"] = exit_pos + travel_dir * EXIT_BIAS
			s["dist"] = total_dist + thickness + EXIT_BIAS
			s["age"] = float(s["age"]) + delta
			s["pen_used"] = int(s["pen_used"]) + 1
			continue

		if _vfx_pool:
			_vfx_pool.spawn_trail(pos, next_pos, 0.05, 0.016)

		s["pos"] = next_pos
		s["vel"] = next_vel
		s["dist"] = float(s["dist"]) + delta_pos.length()
		s["age"] = float(s["age"]) + delta
		if float(s["dist"]) >= float(s["max_range"]) or float(s["age"]) >= 3.0:
			s["active"] = false

func _spawn_projectile(pos: Vector3, vel: Vector3, dist: float, drag: float, grav: float, max_range: float, pen_power: float, dmg_ratio: float, pen_used: int, max_pens: int) -> void:
	for i in MAX_POOL_SLOTS:
		if not bool(_slots[i]["active"]):
			var s: Dictionary = _slots[i]
			s["active"] = true
			s["pos"] = pos
			s["vel"] = vel
			s["dist"] = dist
			s["age"] = 0.0
			s["drag"] = drag
			s["grav"] = grav
			s["max_range"] = max_range
			s["pen_power"] = pen_power
			s["dmg_ratio"] = dmg_ratio
			s["pen_used"] = pen_used
			s["max_pens"] = max_pens
			return

func _measure_thickness(space: PhysicsDirectSpaceState3D, entry_pos: Vector3, dir: Vector3, collider: Object) -> float:
	_rev_query.from = entry_pos + dir * 1.2
	_rev_query.to = entry_pos + dir * 0.01
	var exit_hit := space.intersect_ray(_rev_query)
	if not exit_hit.is_empty() and exit_hit["collider"] == collider:
		return maxf(0.02, entry_pos.distance_to(exit_hit["position"]))
	return 1.0

func _eval_penetration(mat_name: String, thickness: float, pen_power: float, dmg_ratio: float) -> Dictionary:
	if ClassDB.class_exists(&"EodDeterministicValidator"):
		return EodDeterministicValidator.evaluate_penetration(mat_name, thickness, pen_power, dmg_ratio)
	# Mirror shared defaults when GDExtension is not compiled yet.
	var cost_per_m := 4.0
	var dmg_loss_per_m := 2.5
	var max_thick := 0.20
	var vel_ret := 0.55
	match mat_name.to_lower():
		"wood", "legno":
			cost_per_m = 1.4
			dmg_loss_per_m = 0.90
			max_thick = 0.55
			vel_ret = 0.78
		"sheet_metal", "metal", "lamiera":
			cost_per_m = 3.6
			dmg_loss_per_m = 2.10
			max_thick = 0.18
			vel_ret = 0.62
		"concrete", "cemento":
			cost_per_m = 5.5
			dmg_loss_per_m = 3.20
			max_thick = 0.28
			vel_ret = 0.45
	var safe_t := maxf(0.01, thickness)
	if safe_t > max_thick or safe_t * cost_per_m >= pen_power:
		return {"penetrated": false, "remaining_penetration_power": 0.0, "remaining_damage_ratio": 0.0, "velocity_multiplier": 0.0}
	var next_dmg := dmg_ratio * (1.0 - clampf(safe_t * dmg_loss_per_m, 0.0, 0.95))
	return {
		"penetrated": next_dmg > 0.05,
		"remaining_penetration_power": pen_power - safe_t * cost_per_m,
		"remaining_damage_ratio": next_dmg,
		"velocity_multiplier": vel_ret,
	}
