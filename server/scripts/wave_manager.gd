class_name ServerWaveManager
extends Node

# Manages wave progression, NavigationServer3D-aware bot spawning, map cover/patrol
# extraction from server/maps/, and acoustic stimulus dispatch to active bots.

const SERVER_BOT_SCENE: PackedScene = preload("res://scenes/server_bot.tscn")
const BOT_ID_BASE: int = 100000

enum Phase {
	IDLE = 0,
	INTERMISSION = 1,
	ACTIVE = 2,
	COMPLETED = 3,
}

signal wave_status_changed(wave_number: int, phase: int, bots_remaining: int, countdown_sec: float)
signal bot_fired_shot(bot_id: int, muzzle_origin: Vector3, direction: Vector3)
signal bot_melee_hit(bot_id: int, target_id: int, damage: float, hit_pos: Vector3, hit_dir: Vector3)
signal bot_killed(bot_id: int)

@export var intermission_sec: float = 5.0
@export var spawn_interval_sec: float = 1.25
@export var max_concurrent_bots: int = 10
@export var base_bots_per_wave: int = 4
@export var bots_per_wave_increment: int = 2
@export var enable_melee_zombies: bool = true
@export var bot_base_hp: float = 100.0
@export var bot_hp_per_wave: float = 12.0

var phase: int = Phase.IDLE
var wave_number: int = 0
var _remaining_to_spawn: int = 0
var _spawn_ordinal: int = 0
var _next_bot_id: int = BOT_ID_BASE
var _intermission_timer: float = 0.0
var _spawn_timer: float = 0.0
var _broadcast_accum: float = 0.0

var _world_root: Node3D
var _spawn_points: Array[Vector3] = []
var _patrol_points: Array[Vector3] = []
var _cover_points: Array[Dictionary] = []
var _bots: Dictionary = {} # bot_id -> ServerBot

func initialize(world_root: Node3D, map_root: Node3D) -> void:
	_world_root = world_root
	_extract_map_navigation_data(map_root)

func start_waves() -> void:
	if phase != Phase.IDLE:
		return
	phase = Phase.INTERMISSION
	_intermission_timer = intermission_sec
	_emit_status()

func get_bots() -> Dictionary:
	return _bots

func get_bot(bot_id: int) -> ServerBot:
	return _bots.get(bot_id, null)

func get_bots_remaining() -> int:
	return _remaining_to_spawn + _bots.size()

func notify_sound_stimulus(origin: Vector3, sound_type: int, source_entity_id: int) -> void:
	for bid in _bots:
		var bot: ServerBot = _bots[bid]
		if is_instance_valid(bot) and bot.is_alive:
			bot.notify_sound(origin, sound_type, source_entity_id)

func step(delta: float, players: Dictionary) -> void:
	if phase == Phase.IDLE or phase == Phase.COMPLETED:
		return

	var alive_players := 0
	for pid in players:
		var p: Node3D = players[pid]
		if is_instance_valid(p) and p.is_alive:
			alive_players += 1
	if alive_players == 0:
		return

	if phase == Phase.INTERMISSION:
		_intermission_timer -= delta
		_broadcast_accum += delta
		if _broadcast_accum >= 0.5:
			_broadcast_accum = 0.0
			_emit_status()
		if _intermission_timer <= 0.0:
			_intermission_timer = 0.0
			_begin_next_wave()
	elif phase == Phase.ACTIVE:
		if _remaining_to_spawn > 0 and _bots.size() < max_concurrent_bots:
			_spawn_timer -= delta
			while _spawn_timer <= 0.0 and _remaining_to_spawn > 0 and _bots.size() < max_concurrent_bots:
				_spawn_next_bot(players)
				_spawn_timer += maxf(0.1, spawn_interval_sec)

		for bid in _bots.keys():
			var bot: ServerBot = _bots.get(bid, null)
			if is_instance_valid(bot) and bot.is_alive:
				bot.step_ai(delta, players, _bots, _cover_points)

func _begin_next_wave() -> void:
	wave_number += 1
	phase = Phase.ACTIVE
	_spawn_ordinal = 0
	_remaining_to_spawn = base_bots_per_wave + (wave_number - 1) * bots_per_wave_increment
	_spawn_timer = 0.0
	_emit_status()

func _spawn_next_bot(players: Dictionary) -> void:
	if not _world_root:
		return
	var bot_id := _next_bot_id
	_next_bot_id += 1

	var archetype := BotFsm.Archetype.TACTICAL_RIFLE
	if enable_melee_zombies and wave_number >= 2:
		var period := 2 if wave_number >= 4 else 3
		if (_spawn_ordinal % period) == 1:
			archetype = BotFsm.Archetype.MELEE_ZOMBIE
	_spawn_ordinal += 1
	_remaining_to_spawn -= 1

	var bot := SERVER_BOT_SCENE.instantiate() as ServerBot
	bot.name = "Bot_%d" % bot_id
	bot.position = _pick_spawn_position(players)
	_world_root.add_child(bot)

	var max_hp := bot_base_hp + float(maxi(0, wave_number - 1)) * bot_hp_per_wave
	bot.setup_bot(bot_id, archetype, max_hp, _patrol_points)
	bot.bot_fired_shot.connect(_on_bot_fired_shot)
	bot.bot_melee_hit.connect(_on_bot_melee_hit)
	bot.bot_died.connect(_on_bot_died)
	_bots[bot_id] = bot
	_emit_status()

func _on_bot_fired_shot(bot_id: int, muzzle_origin: Vector3, direction: Vector3) -> void:
	bot_fired_shot.emit(bot_id, muzzle_origin, direction)

func _on_bot_melee_hit(bot_id: int, target_id: int, damage: float, hit_pos: Vector3, hit_dir: Vector3) -> void:
	bot_melee_hit.emit(bot_id, target_id, damage, hit_pos, hit_dir)

func _on_bot_died(bot_id: int) -> void:
	if _bots.has(bot_id):
		var bot: ServerBot = _bots[bot_id]
		_bots.erase(bot_id)
		if is_instance_valid(bot):
			bot.queue_free()
	bot_killed.emit(bot_id)

	if phase == Phase.ACTIVE and _remaining_to_spawn == 0 and _bots.is_empty():
		phase = Phase.INTERMISSION
		_intermission_timer = intermission_sec
	_emit_status()

func _emit_status() -> void:
	wave_status_changed.emit(wave_number, phase, get_bots_remaining(), maxf(0.0, _intermission_timer))

func _pick_spawn_position(players: Dictionary) -> Vector3:
	if _spawn_points.is_empty():
		return Vector3(0.0, 0.0, -22.0)

	# Prefer the spawn marker furthest from players to avoid spawn-popping.
	var best_pt := _spawn_points[0]
	var best_min_dist := -1.0
	for sp in _spawn_points:
		var min_d := INF
		for pid in players:
			var p: Node3D = players[pid]
			if is_instance_valid(p) and p.is_alive:
				min_d = minf(min_d, sp.distance_to(p.global_position))
		if min_d > best_min_dist:
			best_min_dist = min_d
			best_pt = sp
	return best_pt

func _extract_map_navigation_data(map_root: Node3D) -> void:
	_spawn_points.clear()
	_patrol_points.clear()
	_cover_points.clear()
	if not map_root:
		return

	var defenders := map_root.get_node_or_null("SpawnDefenders")
	if defenders:
		for child in defenders.get_children():
			if child is Marker3D:
				_spawn_points.append(child.global_position)
				_patrol_points.append(child.global_position)

	var attackers := map_root.get_node_or_null("SpawnAttackers")
	if attackers:
		for child in attackers.get_children():
			if child is Marker3D:
				if _spawn_points.is_empty():
					_spawn_points.append(child.global_position)
				_patrol_points.append(child.global_position)

	var objectives := map_root.get_node_or_null("Objectives")
	if objectives:
		for child in objectives.get_children():
			if child is Node3D:
				var pt := Vector3(child.global_position.x, 0.0, child.global_position.z)
				_patrol_points.append(pt)

	# Auto-generate tactical cover candidates around BoxShape3D cover obstacles.
	var nav_map: RID = _world_root.get_world_3d().navigation_map if _world_root else RID()
	for child in map_root.get_children():
		if child is StaticBody3D and str(child.name).begins_with("Cover"):
			var col := child.get_node_or_null("CollisionShape3D") as CollisionShape3D
			if not col or not (col.shape is BoxShape3D):
				continue
			var half := (col.shape as BoxShape3D).size * 0.5
			var cpos: Vector3 = child.global_position
			var offsets := [
				Vector3(half.x + 0.85, 0.0, 0.0),
				Vector3(-(half.x + 0.85), 0.0, 0.0),
				Vector3(0.0, 0.0, half.z + 0.85),
				Vector3(0.0, 0.0, -(half.z + 0.85)),
			]
			for off in offsets:
				var raw_pt := Vector3(cpos.x + off.x, 0.0, cpos.z + off.z)
				var snapped := raw_pt
				if nav_map.is_valid() and NavigationServer3D.map_get_iteration_id(nav_map) > 0:
					snapped = NavigationServer3D.map_get_closest_point(nav_map, raw_pt)
				_cover_points.append({"position": snapped})
