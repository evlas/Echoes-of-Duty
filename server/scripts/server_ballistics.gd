class_name ServerBallistics
extends Node3D

# Authoritative allocation-free hybrid ballistics for the headless dedicated server.
# Reads shared metadata/surface_material from server/maps/ colliders (no visual/audio nodes).

const BALLISTIC_MASK: int = 5 # World (1) | Hitboxes (4)
const MAX_POOL_SLOTS: int = 128
const HITSCAN_MAX_PENETRATIONS: int = 3
const EXIT_BIAS: float = 0.02

# Pre-allocated ray queries (reused every shot/tick to avoid heap churn).
var _fwd_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()
var _rev_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()

# Fixed-capacity pool of active projectiles beyond hitscan_threshold_m.
var _slots: Array[Dictionary] = []

signal authoritative_hit(report: Dictionary)

func _ready() -> void:
	_fwd_query.collision_mask = BALLISTIC_MASK
	_fwd_query.collide_with_areas = true
	_rev_query.collision_mask = 1 # World only for exit-point thickness measurement
	_slots.resize(MAX_POOL_SLOTS)
	for i in MAX_POOL_SLOTS:
		_slots[i] = {
			"active": false,
			"shooter_id": 0,
			"weapon": null,
			"pos": Vector3.ZERO,
			"vel": Vector3.ZERO,
			"dist": 0.0,
			"age": 0.0,
			"pen_power": 0.0,
			"dmg_ratio": 1.0,
			"pen_used": 0,
		}

func fire_hybrid_shot(shooter_id: int, muzzle_origin: Vector3, direction: Vector3, weapon) -> void:
	var dir := direction.normalized()
	if dir.length_squared() < 0.5:
		return

	var space := get_world_3d().direct_space_state
	var threshold: float = float(weapon.hitscan_threshold_m) if weapon != null else 25.0
	var max_range: float = float(weapon.max_range_m) if weapon != null else 300.0
	var muzzle_vel: float = float(weapon.muzzle_velocity) if weapon != null else 880.0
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
			cursor = seg_end
			traveled = threshold
			break

		var hit_pos: Vector3 = hit["position"]
		var collider: Object = hit["collider"]
		var hit_dist := traveled + cursor.distance_to(hit_pos)
		var mat_name: String = str(collider.get_meta("surface_material", "default")) if collider else "default"

		if collider and collider.collision_layer == 4: # Hitboxes layer
			var target_id: int = int(collider.get_meta("owner_peer_id", 0))
			if target_id == shooter_id:
				cursor = hit_pos + dir * 0.05
				traveled = hit_dist + 0.05
				continue
			var hitbox_zone: int = int(collider.get_meta("hitbox_zone", 3))
			authoritative_hit.emit({
				"is_player": true,
				"is_wallbang": pen_used > 0,
				"shooter_id": shooter_id,
				"target_id": target_id,
				"hitbox_zone": hitbox_zone,
				"material": "flesh",
				"position": hit_pos,
				"normal": hit["normal"],
				"direction": dir,
				"distance": hit_dist,
				"damage_ratio": dmg_ratio,
			})
			return

		var thickness := _measure_thickness(space, hit_pos, dir, collider)
		authoritative_hit.emit({
			"is_player": false,
			"is_wallbang": pen_used > 0,
			"shooter_id": shooter_id,
			"material": mat_name,
			"position": hit_pos,
			"normal": hit["normal"],
			"distance": hit_dist,
			"thickness": thickness,
		})

		if pen_used >= max_pens or not ClassDB.class_exists(&"EodDeterministicValidator"):
			return
		var pen: Dictionary = EodDeterministicValidator.evaluate_penetration(mat_name, thickness, pen_power, dmg_ratio)
		if not bool(pen.get("penetrated", false)):
			return
		pen_power = float(pen["remaining_penetration_power"])
		dmg_ratio = float(pen["remaining_damage_ratio"])
		pen_used += 1
		cursor = hit_pos + dir * (thickness + EXIT_BIAS)
		traveled = hit_dist + thickness + EXIT_BIAS

	if traveled < max_range and dmg_ratio > 0.05:
		_spawn_pooled_projectile(shooter_id, weapon, cursor, dir * muzzle_vel, traveled, pen_power, dmg_ratio, pen_used)

func _physics_process(delta: float) -> void:
	var space := get_world_3d().direct_space_state
	for i in MAX_POOL_SLOTS:
		var s: Dictionary = _slots[i]
		if not bool(s["active"]):
			continue

		var w = s["weapon"]
		var drag: float = float(w.drag_coefficient) if w != null else 0.0012
		var grav: float = 9.8 * (float(w.gravity_scale) if w != null else 1.0)
		var max_range: float = float(w.max_range_m) if w != null else 300.0

		var pos: Vector3 = s["pos"]
		var vel: Vector3 = s["vel"]
		var spd := vel.length()
		var accel := vel * (-drag * spd) + Vector3(0.0, -grav, 0.0)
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
			var is_player := collider != null and collider.collision_layer == 4
			var target_id: int = int(collider.get_meta("owner_peer_id", 0)) if is_player else 0
			if is_player and target_id == int(s["shooter_id"]):
				s["pos"] = hit_pos + delta_pos.normalized() * 0.05
				s["dist"] = total_dist + 0.05
				continue
			var hitbox_zone: int = int(collider.get_meta("hitbox_zone", 3)) if is_player else 0
			var travel_dir := delta_pos.normalized()
			authoritative_hit.emit({
				"is_player": is_player,
				"is_wallbang": int(s["pen_used"]) > 0,
				"shooter_id": int(s["shooter_id"]),
				"target_id": target_id,
				"hitbox_zone": hitbox_zone,
				"material": "flesh" if is_player else mat_name,
				"position": hit_pos,
				"normal": hit["normal"],
				"direction": travel_dir,
				"distance": total_dist,
				"damage_ratio": float(s["dmg_ratio"]),
			})
			if is_player:
				s["active"] = false
				continue

			var max_pens: int = int(w.max_penetrations) if w != null else 2
			if int(s["pen_used"]) >= max_pens:
				s["active"] = false
				continue

			var thickness := _measure_thickness(space, hit_pos, travel_dir, collider)
			var pen := _eval_penetration(mat_name, thickness, float(s["pen_power"]), float(s["dmg_ratio"]))
			if not bool(pen["penetrated"]):
				s["active"] = false
				continue

			s["pen_power"] = float(pen["remaining_penetration_power"])
			s["dmg_ratio"] = float(pen["remaining_damage_ratio"])
			s["vel"] = next_vel * float(pen["velocity_multiplier"])
			s["pos"] = hit_pos + travel_dir * (thickness + EXIT_BIAS)
			s["dist"] = total_dist + thickness + EXIT_BIAS
			s["age"] = float(s["age"]) + delta
			s["pen_used"] = int(s["pen_used"]) + 1
			continue

		s["pos"] = next_pos
		s["vel"] = next_vel
		s["dist"] = float(s["dist"]) + delta_pos.length()
		s["age"] = float(s["age"]) + delta
		if float(s["dist"]) >= max_range or float(s["age"]) >= 3.0:
			s["active"] = false

func _spawn_pooled_projectile(shooter_id: int, weapon, pos: Vector3, vel: Vector3, dist: float, pen_power: float, dmg_ratio: float, pen_used: int) -> void:
	for i in MAX_POOL_SLOTS:
		if not bool(_slots[i]["active"]):
			var s: Dictionary = _slots[i]
			s["active"] = true
			s["shooter_id"] = shooter_id
			s["weapon"] = weapon
			s["pos"] = pos
			s["vel"] = vel
			s["dist"] = dist
			s["age"] = 0.0
			s["pen_power"] = pen_power
			s["dmg_ratio"] = dmg_ratio
			s["pen_used"] = pen_used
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
