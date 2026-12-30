class_name Trail3D
extends MeshInstance3D

# Pool-friendly ballistic tracer rendered as an additive stretched beam.
var _active: bool = false
var _life: float = 0.0
var _max_life: float = 0.08
var _base_color: Color = Color(1.0, 0.86, 0.55, 0.92)
var _mat: StandardMaterial3D

func _init() -> void:
	var box := BoxMesh.new()
	box.size = Vector3(0.014, 0.014, 1.0)
	mesh = box

	_mat = StandardMaterial3D.new()
	_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	_mat.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	_mat.albedo_color = _base_color
	_mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	material_override = _mat
	cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	visible = false

func spawn_segment(start_pos: Vector3, end_pos: Vector3, duration: float = 0.075, width: float = 0.014) -> void:
	var diff := end_pos - start_pos
	var dist := diff.length()
	if dist < 0.01:
		return

	_active = true
	_life = 0.0
	_max_life = maxf(0.02, duration)
	visible = true

	var mid := (start_pos + end_pos) * 0.5
	var up_ref := Vector3.UP if absf(diff.normalized().y) < 0.98 else Vector3.RIGHT
	global_transform = Transform3D(Basis.looking_at(diff.normalized(), up_ref), mid)
	scale = Vector3(width / 0.014, width / 0.014, dist)
	_mat.albedo_color = _base_color

func is_active() -> bool:
	return _active

func deactivate() -> void:
	_active = false
	visible = false

func _process(delta: float) -> void:
	if not _active:
		return
	_life += delta
	if _life >= _max_life:
		deactivate()
		return
	var alpha := (1.0 - (_life / _max_life)) * _base_color.a
	_mat.albedo_color = Color(_base_color.r, _base_color.g, _base_color.b, alpha)
