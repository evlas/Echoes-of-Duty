class_name ServerHitboxRig
extends Node3D

# Builds the canonical 8-capsule anatomical hitbox hierarchy (Head, Torso, Stomach, Arms, Legs)
# on Collision Layer 3 (Hitboxes, mask bit 4) directly from shared/ definitions.
# Headless: no MeshInstance3D, materials, lights, or audio.

const HITBOX_LAYER_BIT: int = 4

@export var owner_peer_id: int = 0

var _areas: Array[Area3D] = []
var _shapes: Array[CollisionShape3D] = []
var _current_stance: int = -1

func _ready() -> void:
	_build_or_update_hitboxes(0)

func set_owner_peer_id(peer_id: int) -> void:
	owner_peer_id = peer_id
	for area in _areas:
		area.set_meta("owner_peer_id", peer_id)

func set_stance(stance: int) -> void:
	if stance == _current_stance:
		return
	_build_or_update_hitboxes(stance)

func set_hitboxes_enabled(enabled: bool) -> void:
	for i in _areas.size():
		_areas[i].monitorable = enabled
		_shapes[i].disabled = not enabled

func _build_or_update_hitboxes(stance: int) -> void:
	_current_stance = stance
	var defs := _get_defs_for_stance(stance)

	if _areas.is_empty():
		for d in defs:
			var area := Area3D.new()
			area.name = "Hitbox_%s_%d" % [str(d["group"]), int(d["zone"])]
			area.collision_layer = HITBOX_LAYER_BIT
			area.collision_mask = 0
			area.monitoring = false
			area.monitorable = true
			area.set_meta("hitbox_zone", int(d["zone"]))
			area.set_meta("hitbox_group", str(d["group"]))
			area.set_meta("owner_peer_id", owner_peer_id)

			var col := CollisionShape3D.new()
			var cap := CapsuleShape3D.new()
			cap.radius = float(d["radius"])
			cap.height = float(d["height"])
			col.shape = cap
			area.add_child(col)
			add_child(area)
			_areas.append(area)
			_shapes.append(col)

	for i in mini(defs.size(), _areas.size()):
		var d: Dictionary = defs[i]
		var area := _areas[i]
		var col := _shapes[i]
		var cap := col.shape as CapsuleShape3D
		cap.radius = float(d["radius"])
		cap.height = float(d["height"])

		var a: Vector3 = d["local_a"]
		var b: Vector3 = d["local_b"]
		var center: Vector3 = d["center"]
		area.position = center
		var seg := b - a
		if seg.length_squared() > 0.0001:
			var up_dir := seg.normalized()
			var ref := Vector3.FORWARD if absf(up_dir.z) < 0.9 else Vector3.RIGHT
			var right := up_dir.cross(ref).normalized()
			var fwd := right.cross(up_dir).normalized()
			area.basis = Basis(right, up_dir, fwd)
		else:
			area.basis = Basis.IDENTITY

		area.set_meta("hitbox_zone", int(d["zone"]))
		area.set_meta("hitbox_group", str(d["group"]))
		area.set_meta("owner_peer_id", owner_peer_id)

func _get_defs_for_stance(stance: int) -> Array:
	if ClassDB.class_exists(&"EodDeterministicValidator"):
		return EodDeterministicValidator.get_stance_hitbox_definitions(stance)
	# Exact 1:1 mirror of shared/src/hitboxes.cpp when GDExtension is not compiled yet.
	if stance == 1: # Crouching
		return [
			{"zone": 1, "group": "Head", "local_a": Vector3(0.0, 1.02, -0.06), "local_b": Vector3(0.0, 1.12, -0.06), "center": Vector3(0.0, 1.07, -0.06), "radius": 0.125, "height": 0.35},
			{"zone": 3, "group": "Torso", "local_a": Vector3(0.0, 0.72, -0.02), "local_b": Vector3(0.0, 0.94, -0.04), "center": Vector3(0.0, 0.83, -0.03), "radius": 0.21, "height": 0.641},
			{"zone": 4, "group": "Stomach", "local_a": Vector3(0.0, 0.48, 0.02), "local_b": Vector3(0.0, 0.70, 0.0), "center": Vector3(0.0, 0.59, 0.01), "radius": 0.19, "height": 0.601},
			{"zone": 2, "group": "Head", "local_a": Vector3(0.0, 0.94, -0.04), "local_b": Vector3(0.0, 1.02, -0.05), "center": Vector3(0.0, 0.98, -0.045), "radius": 0.075, "height": 0.231},
			{"zone": 5, "group": "Arms", "local_a": Vector3(-0.26, 0.72, -0.05), "local_b": Vector3(-0.28, 0.92, -0.18), "center": Vector3(-0.27, 0.82, -0.115), "radius": 0.085, "height": 0.409},
			{"zone": 6, "group": "Arms", "local_a": Vector3(0.26, 0.72, -0.05), "local_b": Vector3(0.28, 0.92, -0.18), "center": Vector3(0.27, 0.82, -0.115), "radius": 0.085, "height": 0.409},
			{"zone": 7, "group": "Legs", "local_a": Vector3(-0.14, 0.06, 0.04), "local_b": Vector3(-0.14, 0.48, 0.0), "center": Vector3(-0.14, 0.27, 0.02), "radius": 0.105, "height": 0.632},
			{"zone": 8, "group": "Legs", "local_a": Vector3(0.14, 0.06, 0.04), "local_b": Vector3(0.14, 0.48, 0.0), "center": Vector3(0.14, 0.27, 0.02), "radius": 0.105, "height": 0.632},
		]
	# Standing
	return [
		{"zone": 1, "group": "Head", "local_a": Vector3(0.0, 1.56, 0.0), "local_b": Vector3(0.0, 1.68, 0.0), "center": Vector3(0.0, 1.62, 0.0), "radius": 0.125, "height": 0.37},
		{"zone": 2, "group": "Head", "local_a": Vector3(0.0, 1.46, 0.0), "local_b": Vector3(0.0, 1.55, 0.0), "center": Vector3(0.0, 1.505, 0.0), "radius": 0.075, "height": 0.24},
		{"zone": 3, "group": "Torso", "local_a": Vector3(0.0, 1.12, 0.0), "local_b": Vector3(0.0, 1.44, 0.0), "center": Vector3(0.0, 1.28, 0.0), "radius": 0.21, "height": 0.74},
		{"zone": 4, "group": "Stomach", "local_a": Vector3(0.0, 0.86, 0.0), "local_b": Vector3(0.0, 1.10, 0.0), "center": Vector3(0.0, 0.98, 0.0), "radius": 0.19, "height": 0.62},
		{"zone": 5, "group": "Arms", "local_a": Vector3(-0.28, 1.02, 0.0), "local_b": Vector3(-0.28, 1.40, 0.0), "center": Vector3(-0.28, 1.21, 0.0), "radius": 0.085, "height": 0.55},
		{"zone": 6, "group": "Arms", "local_a": Vector3(0.28, 1.02, 0.0), "local_b": Vector3(0.28, 1.40, 0.0), "center": Vector3(0.28, 1.21, 0.0), "radius": 0.085, "height": 0.55},
		{"zone": 7, "group": "Legs", "local_a": Vector3(-0.13, 0.08, 0.0), "local_b": Vector3(-0.13, 0.84, 0.0), "center": Vector3(-0.13, 0.46, 0.0), "radius": 0.105, "height": 0.97},
		{"zone": 8, "group": "Legs", "local_a": Vector3(0.13, 0.08, 0.0), "local_b": Vector3(0.13, 0.84, 0.0), "center": Vector3(0.13, 0.46, 0.0), "radius": 0.105, "height": 0.97},
	]
