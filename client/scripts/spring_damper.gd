class_name SpringDamper
extends RefCounted

# Frame-rate independent damped spring helpers mirroring eod::client::SpringDamper*.
const MAX_FRAME_DT: float = 0.05
const MAX_SUBSTEP_DT: float = 1.0 / 120.0

class SpringFloat:
	var stiffness: float
	var damping: float
	var value: float
	var velocity: float = 0.0

	func _init(p_stiffness: float = 120.0, p_damping: float = 18.0, p_initial: float = 0.0) -> void:
		stiffness = p_stiffness
		damping = p_damping
		value = p_initial

	func reset(p_value: float = 0.0) -> void:
		value = p_value
		velocity = 0.0

	func add_impulse(p_impulse: float) -> void:
		velocity += p_impulse

	func step(target: float, dt: float) -> float:
		if dt <= 0.0 or is_nan(dt) or is_inf(dt) or is_nan(target) or is_inf(target):
			return value
		var remaining := clampf(dt, 0.0, MAX_FRAME_DT)
		while remaining > 0.000001:
			var h := minf(remaining, MAX_SUBSTEP_DT)
			var force := (target - value) * stiffness - velocity * damping
			velocity += force * h
			value += velocity * h
			remaining -= h
		return value

class SpringVec3:
	var _x: SpringFloat
	var _y: SpringFloat
	var _z: SpringFloat

	func _init(p_stiffness: float = 120.0, p_damping: float = 18.0, p_initial: Vector3 = Vector3.ZERO) -> void:
		_x = SpringFloat.new(p_stiffness, p_damping, p_initial.x)
		_y = SpringFloat.new(p_stiffness, p_damping, p_initial.y)
		_z = SpringFloat.new(p_stiffness, p_damping, p_initial.z)

	func reset(p_value: Vector3 = Vector3.ZERO) -> void:
		_x.reset(p_value.x)
		_y.reset(p_value.y)
		_z.reset(p_value.z)

	func add_impulse(p_impulse: Vector3) -> void:
		_x.add_impulse(p_impulse.x)
		_y.add_impulse(p_impulse.y)
		_z.add_impulse(p_impulse.z)

	func step(target: Vector3, dt: float) -> Vector3:
		return Vector3(
			_x.step(target.x, dt),
			_y.step(target.y, dt),
			_z.step(target.z, dt)
		)

	func get_value() -> Vector3:
		return Vector3(_x.value, _y.value, _z.value)
