class_name RemotePlayer
extends CharacterBody3D

# Represents a remote combatant with:
# - Fixed circular snapshot buffer interpolated with controlled 2-tick delay (~33.3 ms at 60 Hz)
# - Identical shared 8-capsule hitbox hierarchy
# - Clean transition from active capsule to Jolt Physics ragdoll on death

const RAGDOLL_SCENE: PackedScene = preload("res://scenes/tactical_ragdoll.tscn")
const MAX_BUFFER: int = 32
const INTERP_DELAY_TICKS: float = 2.0

signal anim_state_changed(new_state: int)

@export var peer_id: int = 0
@export var entity_kind: int = 0 # 0=Player, 1=TacticalBot, 2=MeleeZombieBot

@onready var _collision_shape: CollisionShape3D = $CollisionShape3D
@onready var _hitbox_rig: ClientHitboxRig = $HitboxRig
@onready var _body_mesh: MeshInstance3D = $BodyMesh

var is_alive: bool = true
var stance: int = 0
var anim_state: int = 0

# Fixed circular interpolation buffer.
var _ring: Array[Dictionary] = []
var _head: int = 0
var _count: int = 0
var _render_tick: float = 0.0

func _ready() -> void:
	_ring.resize(MAX_BUFFER)
	for i in MAX_BUFFER:
		_ring[i] = {}
	if _hitbox_rig:
		_hitbox_rig.set_owner_peer_id(peer_id)
		_hitbox_rig.set_stance(stance)
	_apply_entity_kind_tint()

func set_entity_kind(kind: int) -> void:
	if entity_kind != kind:
		entity_kind = kind
		_apply_entity_kind_tint()

func _apply_entity_kind_tint() -> void:
	if not _body_mesh or entity_kind == 0:
		return
	var mat := StandardMaterial3D.new()
	mat.roughness = 0.85
	mat.albedo_color = Color(0.55, 0.24, 0.20, 1.0) if entity_kind == 1 else Color(0.24, 0.42, 0.22, 1.0)
	_body_mesh.material_override = mat

func push_network_snapshot(
	server_tick: int,
	pos: Vector3,
	vel: Vector3,
	yaw_rad: float,
	new_stance: int,
	alive: bool,
	new_anim_state: int = 0,
	new_entity_kind: int = 0
) -> void:
	if new_entity_kind != entity_kind:
		set_entity_kind(new_entity_kind)
	if _count > 0:
		var newest_idx := (_head + _count - 1) % MAX_BUFFER
		var newest_tick: int = int(_ring[newest_idx]["tick"])
		if server_tick < newest_tick:
			return
		if server_tick == newest_tick:
			_ring[newest_idx] = {
				"tick": server_tick, "pos": pos, "vel": vel, "yaw": yaw_rad,
				"stance": new_stance, "alive": alive, "anim_state": new_anim_state
			}
			return

	var sample := {
		"tick": server_tick, "pos": pos, "vel": vel, "yaw": yaw_rad,
		"stance": new_stance, "alive": alive, "anim_state": new_anim_state
	}
	if _count < MAX_BUFFER:
		_ring[(_head + _count) % MAX_BUFFER] = sample
		_count += 1
	else:
		_ring[_head] = sample
		_head = (_head + 1) % MAX_BUFFER

func set_render_server_tick(server_tick: float) -> void:
	_render_tick = server_tick

func _process(_delta: float) -> void:
	if not is_alive or _count == 0:
		return
	var target_tick := _render_tick - INTERP_DELAY_TICKS
	var oldest: Dictionary = _ring[_head]
	var newest: Dictionary = _ring[(_head + _count - 1) % MAX_BUFFER]

	var interp_pos: Vector3
	var interp_vel: Vector3
	var interp_yaw: float
	var interp_stance: int
	var interp_anim: int

	if _count == 1 or target_tick <= float(oldest["tick"]):
		interp_pos = oldest["pos"]
		interp_vel = oldest["vel"]
		interp_yaw = float(oldest["yaw"])
		interp_stance = int(oldest["stance"])
		interp_anim = int(oldest.get("anim_state", 0))
	elif target_tick >= float(newest["tick"]):
		interp_pos = newest["pos"]
		interp_vel = newest["vel"]
		interp_yaw = float(newest["yaw"])
		interp_stance = int(newest["stance"])
		interp_anim = int(newest.get("anim_state", 0))
	else:
		interp_pos = newest["pos"]
		interp_vel = newest["vel"]
		interp_yaw = float(newest["yaw"])
		interp_stance = int(newest["stance"])
		interp_anim = int(newest.get("anim_state", 0))
		for i in range(_count - 1):
			var a: Dictionary = _ring[(_head + i) % MAX_BUFFER]
			var b: Dictionary = _ring[(_head + i + 1) % MAX_BUFFER]
			var ta := float(a["tick"])
			var tb := float(b["tick"])
			if target_tick >= ta and target_tick <= tb:
				var t := clampf((target_tick - ta) / maxf(0.0001, tb - ta), 0.0, 1.0)
				interp_pos = (a["pos"] as Vector3).lerp(b["pos"], t)
				interp_vel = (a["vel"] as Vector3).lerp(b["vel"], t)
				interp_yaw = lerp_angle(float(a["yaw"]), float(b["yaw"]), t)
				interp_stance = int(a["stance"]) if t < 0.5 else int(b["stance"])
				interp_anim = int(a.get("anim_state", 0)) if t < 0.5 else int(b.get("anim_state", 0))
				break

	global_position = interp_pos
	velocity = interp_vel
	rotation.y = interp_yaw
	if interp_stance != stance:
		stance = interp_stance
		if _hitbox_rig:
			_hitbox_rig.set_stance(stance)
	if interp_anim != anim_state:
		anim_state = interp_anim
		anim_state_changed.emit(anim_state)

func trigger_death_ragdoll(
	hitbox_zone: int,
	hit_pos: Vector3,
	hit_direction: Vector3,
	damage_applied: float,
	is_headshot: bool
) -> void:
	if not is_alive:
		return
	is_alive = false

	# Cleanly disable active capsule and hitboxes before spawning the Jolt ragdoll.
	if _collision_shape:
		_collision_shape.disabled = true
	if _hitbox_rig:
		_hitbox_rig.set_hitboxes_enabled(false)
	if _body_mesh:
		_body_mesh.visible = false
	collision_layer = 0
	collision_mask = 0

	var ragdoll := RAGDOLL_SCENE.instantiate() as RagdollController
	get_parent().add_child(ragdoll)
	ragdoll.activate_from_pose(
		global_transform,
		stance,
		velocity,
		hitbox_zone,
		hit_pos,
		hit_direction,
		damage_applied,
		is_headshot
	)
