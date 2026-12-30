class_name BallisticVfxPool
extends Node3D

# Pre-allocated object pool for Trail3D tracers, impact decals, and material particles.
# Zero heap allocations during combat.

@export var trail_pool_size: int = 32
@export var decal_pool_size: int = 48
@export var particle_pool_size: int = 24
@export var muzzle_flash_pool_size: int = 12
@export var casing_pool_size: int = 24

var _trails: Array[Trail3D] = []
var _trail_cursor: int = 0

var _decals: Array[MeshInstance3D] = []
var _decal_mats: Array[StandardMaterial3D] = []
var _decal_cursor: int = 0

var _particles: Array[CPUParticles3D] = []
var _particle_mats: Array[StandardMaterial3D] = []
var _particle_cursor: int = 0

var _muzzle_flashes: Array[Dictionary] = []
var _flash_cursor: int = 0

var _casings: Array[Dictionary] = []
var _casing_cursor: int = 0
var _floor_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()
var _positional_audio: PositionalAudioSystem = null
var _rng: RandomNumberGenerator = RandomNumberGenerator.new()

func _ready() -> void:
	# 1. Trail3D pool
	_trails.resize(trail_pool_size)
	for i in trail_pool_size:
		var t := Trail3D.new()
		add_child(t)
		_trails[i] = t

	# 2. Impact decal quad pool (per-material albedo tint)
	var quad := QuadMesh.new()
	quad.size = Vector2(0.085, 0.085)
	_decals.resize(decal_pool_size)
	_decal_mats.resize(decal_pool_size)
	for i in decal_pool_size:
		var d := MeshInstance3D.new()
		d.mesh = quad
		var m := StandardMaterial3D.new()
		m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		m.albedo_color = Color(0.08, 0.08, 0.08, 0.92)
		m.roughness = 0.95
		d.material_override = m
		d.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		d.visible = false
		add_child(d)
		_decals[i] = d
		_decal_mats[i] = m

	# 3. Impact particle burst pool (wood splinters, metal sparks, concrete dust)
	var pmesh := BoxMesh.new()
	pmesh.size = Vector3(0.025, 0.025, 0.025)
	_particles.resize(particle_pool_size)
	_particle_mats.resize(particle_pool_size)
	for i in particle_pool_size:
		var p := CPUParticles3D.new()
		p.mesh = pmesh
		var pm := StandardMaterial3D.new()
		pm.albedo_color = Color(0.65, 0.63, 0.60, 1.0)
		p.material_override = pm
		p.one_shot = true
		p.explosiveness = 0.92
		p.amount = 8
		p.lifetime = 0.35
		p.initial_velocity_min = 1.8
		p.initial_velocity_max = 4.6
		p.spread = 48.0
		p.emitting = false
		add_child(p)
		_particles[i] = p
		_particle_mats[i] = pm

	# 4. Muzzle flash pool (shadowless OmniLight3D + emissive cross-quads)
	_rng.randomize()
	var flash_quad := QuadMesh.new()
	flash_quad.size = Vector2(0.22, 0.22)
	var flash_mat := StandardMaterial3D.new()
	flash_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	flash_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	flash_mat.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	flash_mat.albedo_color = Color(1.0, 0.78, 0.36, 0.92)

	_muzzle_flashes.resize(muzzle_flash_pool_size)
	for i in muzzle_flash_pool_size:
		var root := Node3D.new()
		root.visible = false
		var light := OmniLight3D.new()
		light.light_color = Color(1.0, 0.75, 0.38)
		light.omni_range = 4.5
		light.light_energy = 0.0
		light.shadow_enabled = false
		root.add_child(light)

		var q1 := MeshInstance3D.new()
		q1.mesh = flash_quad
		q1.material_override = flash_mat
		q1.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		root.add_child(q1)

		var q2 := MeshInstance3D.new()
		q2.mesh = flash_quad
		q2.material_override = flash_mat
		q2.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		q2.rotation.z = PI * 0.5
		q2.rotation.y = PI * 0.5
		root.add_child(q2)

		add_child(root)
		_muzzle_flashes[i] = {"root": root, "light": light, "timer": 0.0, "duration": 0.045, "peak_energy": 2.4}

	# 5. Shell casing pool (brass cylinder with analytic arc + floor bounce clinks)
	_floor_query.collision_mask = 1 # World
	var casing_mesh := CylinderMesh.new()
	casing_mesh.top_radius = 0.006
	casing_mesh.bottom_radius = 0.006
	casing_mesh.height = 0.036
	casing_mesh.radial_segments = 6
	var casing_mat := StandardMaterial3D.new()
	casing_mat.albedo_color = Color(0.86, 0.68, 0.28, 1.0)
	casing_mat.metallic = 0.92
	casing_mat.roughness = 0.28

	_casings.resize(casing_pool_size)
	for i in casing_pool_size:
		var cm := MeshInstance3D.new()
		cm.mesh = casing_mesh
		cm.material_override = casing_mat
		cm.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		cm.visible = false
		add_child(cm)
		_casings[i] = {
			"mesh": cm,
			"active": false,
			"pos": Vector3.ZERO,
			"vel": Vector3.ZERO,
			"ang_vel": Vector3.ZERO,
			"age": 0.0,
			"bounces": 0,
		}

func set_positional_audio(audio_sys: PositionalAudioSystem) -> void:
	_positional_audio = audio_sys

func _process(delta: float) -> void:
	# Update muzzle flash fade-outs
	for i in _muzzle_flashes.size():
		var mf: Dictionary = _muzzle_flashes[i]
		var t: float = float(mf["timer"])
		if t <= 0.0:
			continue
		t = maxf(0.0, t - delta)
		mf["timer"] = t
		var root: Node3D = mf["root"]
		var light: OmniLight3D = mf["light"]
		if t <= 0.0:
			root.visible = false
			light.light_energy = 0.0
		else:
			var frac := t / maxf(0.001, float(mf["duration"]))
			light.light_energy = float(mf["peak_energy"]) * frac
			root.scale = Vector3.ONE * lerpf(0.5, 1.15, frac)

	# Update active shell casings (analytic gravity + single-ray floor bounce)
	var space := get_world_3d().direct_space_state if get_world_3d() else null
	for i in _casings.size():
		var c: Dictionary = _casings[i]
		if not bool(c["active"]):
			continue
		var age: float = float(c["age"]) + delta
		c["age"] = age
		var mesh: MeshInstance3D = c["mesh"]
		if age >= 3.2:
			c["active"] = false
			mesh.visible = false
			continue

		var pos: Vector3 = c["pos"]
		var vel: Vector3 = c["vel"]
		vel.y -= 9.8 * delta
		var next_pos := pos + vel * delta

		if space and vel.y < 0.0 and int(c["bounces"]) < 2:
			_floor_query.from = pos + Vector3(0.0, 0.03, 0.0)
			_floor_query.to = next_pos - Vector3(0.0, 0.02, 0.0)
			var hit := space.intersect_ray(_floor_query)
			if not hit.is_empty():
				var hp: Vector3 = hit["position"]
				var col: Object = hit["collider"]
				var mat_name: String = str(col.get_meta("surface_material", "concrete")) if col else "concrete"
				next_pos = hp + Vector3(0.0, 0.012, 0.0)
				vel.y = -vel.y * 0.42
				vel.x *= 0.58
				vel.z *= 0.58
				var b_idx: int = int(c["bounces"])
				c["bounces"] = b_idx + 1
				if _positional_audio:
					_positional_audio.play_casing_impact(hp, mat_name, b_idx)

		c["pos"] = next_pos
		c["vel"] = vel
		mesh.global_position = next_pos
		mesh.rotation += (c["ang_vel"] as Vector3) * delta

func spawn_muzzle_flash(pos: Vector3, forward_dir: Vector3, is_viewmodel: bool = false) -> void:
	if _muzzle_flashes.is_empty():
		return
	var idx := _flash_cursor
	_flash_cursor = (_flash_cursor + 1) % _muzzle_flashes.size()
	var mf: Dictionary = _muzzle_flashes[idx]
	var root: Node3D = mf["root"]
	var light: OmniLight3D = mf["light"]
	var fwd := forward_dir.normalized()
	if fwd.length_squared() < 0.5:
		fwd = Vector3.FORWARD
	var up_ref := Vector3.UP if absf(fwd.y) < 0.98 else Vector3.RIGHT
	root.global_transform = Transform3D(Basis.looking_at(fwd, up_ref), pos)
	root.rotate_object_local(Vector3.FORWARD, _rng.randf_range(0.0, TAU))
	root.scale = Vector3.ONE * (0.75 if is_viewmodel else 1.15)
	root.visible = true
	mf["duration"] = 0.045
	mf["timer"] = 0.045
	mf["peak_energy"] = 2.0 if is_viewmodel else 2.8
	light.light_energy = float(mf["peak_energy"])

func spawn_shell_casing(ejection_pos: Vector3, right_dir: Vector3, up_dir: Vector3, inherited_vel: Vector3 = Vector3.ZERO) -> void:
	if _casings.is_empty():
		return
	var idx := _casing_cursor
	_casing_cursor = (_casing_cursor + 1) % _casings.size()
	var c: Dictionary = _casings[idx]
	var mesh: MeshInstance3D = c["mesh"]
	c["active"] = true
	c["pos"] = ejection_pos
	c["vel"] = inherited_vel + right_dir.normalized() * _rng.randf_range(2.0, 3.2) + up_dir.normalized() * _rng.randf_range(1.4, 2.3)
	c["ang_vel"] = Vector3(_rng.randf_range(14.0, 26.0), _rng.randf_range(-10.0, 10.0), _rng.randf_range(18.0, 32.0))
	c["age"] = 0.0
	c["bounces"] = 0
	mesh.global_position = ejection_pos
	mesh.visible = true

func spawn_trail(start_pos: Vector3, end_pos: Vector3, duration: float = 0.075, width: float = 0.014) -> void:
	if _trails.is_empty():
		return
	var t := _trails[_trail_cursor]
	_trail_cursor = (_trail_cursor + 1) % _trails.size()
	t.spawn_segment(start_pos, end_pos, duration, width)

func spawn_impact(hit_pos: Vector3, hit_normal: Vector3, material_name: String) -> void:
	var n := hit_normal.normalized()
	if n.length_squared() < 0.5:
		n = Vector3.UP
	var up_ref := Vector3.UP if absf(n.y) < 0.98 else Vector3.RIGHT
	var basis := Basis.looking_at(-n, up_ref)

	# Decal placement (offset slightly along normal to avoid z-fighting).
	if not _decals.is_empty():
		var idx := _decal_cursor
		_decal_cursor = (_decal_cursor + 1) % _decals.size()
		var decal := _decals[idx]
		var dmat := _decal_mats[idx]
		decal.global_transform = Transform3D(basis, hit_pos + n * 0.004)
		decal.visible = true
		dmat.albedo_color = _decal_color_for_material(material_name)

	# Particle burst placement.
	if not _particles.is_empty():
		var pidx := _particle_cursor
		_particle_cursor = (_particle_cursor + 1) % _particles.size()
		var p := _particles[pidx]
		var pmat := _particle_mats[pidx]
		p.global_transform = Transform3D(basis, hit_pos + n * 0.015)
		p.direction = Vector3(0.0, 0.0, -1.0)
		pmat.albedo_color = _particle_color_for_material(material_name)
		pmat.emission_enabled = (material_name == "sheet_metal")
		if pmat.emission_enabled:
			pmat.emission = Color(1.0, 0.72, 0.25)
			pmat.emission_energy_multiplier = 3.0
		p.restart()
		p.emitting = true

func _decal_color_for_material(mat_name: String) -> Color:
	match mat_name.to_lower():
		"wood", "legno":
			return Color(0.18, 0.11, 0.06, 0.92)
		"sheet_metal", "metal", "lamiera":
			return Color(0.05, 0.05, 0.06, 0.95)
		"concrete", "cemento":
			return Color(0.12, 0.12, 0.13, 0.90)
		_:
			return Color(0.08, 0.08, 0.08, 0.90)

func _particle_color_for_material(mat_name: String) -> Color:
	match mat_name.to_lower():
		"wood", "legno":
			return Color(0.56, 0.36, 0.20, 1.0)
		"sheet_metal", "metal", "lamiera":
			return Color(1.0, 0.82, 0.38, 1.0)
		"concrete", "cemento":
			return Color(0.68, 0.68, 0.66, 1.0)
		_:
			return Color(0.55, 0.55, 0.55, 1.0)
