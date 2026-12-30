class_name RagdollController
extends Node3D

# Articulated Jolt Physics ragdoll activated cleanly on player death (0 HP).
# Applies a clamped linear impulse at the impact point & direction of the killing shot.

@onready var _pelvis: RigidBody3D = $Pelvis
@onready var _torso: RigidBody3D = $Torso
@onready var _head: RigidBody3D = $Head
@onready var _left_arm: RigidBody3D = $LeftArm
@onready var _right_arm: RigidBody3D = $RightArm
@onready var _left_leg: RigidBody3D = $LeftLeg
@onready var _right_leg: RigidBody3D = $RightLeg

var _bodies: Dictionary = {}

func _ready() -> void:
	_bodies = {
		"Pelvis": _pelvis,
		"Torso": _torso,
		"Head": _head,
		"LeftArm": _left_arm,
		"RightArm": _right_arm,
		"LeftLeg": _left_leg,
		"RightLeg": _right_leg,
	}

func activate_from_pose(
	feet_transform: Transform3D,
	stance: int,
	initial_velocity: Vector3,
	hitbox_zone: int,
	hit_pos: Vector3,
	hit_direction: Vector3,
	damage_applied: float,
	is_headshot: bool
) -> void:
	global_transform = feet_transform
	var crouch_offset := -0.45 if stance == 1 else 0.0

	# Align rigid bodies to the player's last pose and inherit momentum.
	_set_body_state(_pelvis, Vector3(0.0, 0.92 + crouch_offset * 0.65, 0.0), initial_velocity)
	_set_body_state(_torso, Vector3(0.0, 1.28 + crouch_offset * 0.85, 0.0), initial_velocity)
	_set_body_state(_head, Vector3(0.0, 1.62 + crouch_offset, 0.0), initial_velocity)
	_set_body_state(_left_arm, Vector3(-0.30, 1.22 + crouch_offset * 0.8, 0.0), initial_velocity)
	_set_body_state(_right_arm, Vector3(0.30, 1.22 + crouch_offset * 0.8, 0.0), initial_velocity)
	_set_body_state(_left_leg, Vector3(-0.14, 0.46 + crouch_offset * 0.35, 0.0), initial_velocity)
	_set_body_state(_right_leg, Vector3(0.14, 0.46 + crouch_offset * 0.35, 0.0), initial_velocity)

	var impulse := _compute_death_impulse(hitbox_zone, hit_pos, hit_direction, damage_applied, is_headshot)
	var target_body := _body_for_zone(hitbox_zone)
	if target_body:
		var local_hit_offset: Vector3 = hit_pos - target_body.global_position
		if local_hit_offset.length() > 0.6:
			local_hit_offset = Vector3.ZERO
		target_body.apply_impulse(impulse, local_hit_offset)

func _set_body_state(body: RigidBody3D, local_pos: Vector3, lin_vel: Vector3) -> void:
	if not body:
		return
	body.position = local_pos
	body.rotation = Vector3.ZERO
	body.freeze = false
	body.linear_velocity = lin_vel
	body.angular_velocity = Vector3.ZERO

func _body_for_zone(zone: int) -> RigidBody3D:
	match zone:
		1, 2:
			return _head
		3:
			return _torso
		4:
			return _pelvis
		5:
			return _left_arm
		6:
			return _right_arm
		7:
			return _left_leg
		8:
			return _right_leg
		_:
			return _torso

func _compute_death_impulse(zone: int, hit_pos: Vector3, hit_dir: Vector3, dmg: float, is_hs: bool) -> Vector3:
	if ClassDB.class_exists(&"EodDeterministicValidator"):
		var d: Dictionary = EodDeterministicValidator.compute_ragdoll_impulse(zone, hit_pos, hit_dir, dmg, is_hs)
		return d["linear_impulse"]
	var dir := hit_dir.normalized()
	if dir.length_squared() < 0.25:
		dir = Vector3(0.0, 0.15, -1.0).normalized()
	var lifted := (dir + Vector3(0.0, 0.22 if is_hs else 0.12, 0.0)).normalized()
	var mag := clampf(4.5 + maxf(dmg, 25.0) * (0.16 if is_hs else 0.10), 4.5, 22.0)
	return lifted * mag
