class_name ServerRoomInstance
extends Node

# Isolated headless match room running its own Jolt Physics 3D world via SubViewport
# (own_world_3d = true), loading collision-only maps strictly from res://maps/.

const SERVER_PLAYER_SCENE: PackedScene = preload("res://scenes/server_player.tscn")

signal authoritative_hit(room_id: String, report: Dictionary)
signal snapshot_ready(room_id: String, server_tick: int, peer_ids: Array, entities: Array)
signal wave_status_changed(room_id: String, peer_ids: Array, wave_number: int, phase: int, bots_remaining: int, countdown_sec: float)

var room_id: String = ""
var map_name: String = ""
var map_version: int = 1
var collision_checksum_hex: String = ""
var max_players: int = 16
var current_tick: int = 0
var wave_mode_enabled: bool = true

var _viewport: SubViewport
var _world_root: Node3D
var _map_node: Node3D
var _ballistics: ServerBallistics
var _lag_comp: ServerLagCompensation
var _wave_manager: ServerWaveManager
var _default_bot_weapon = null
var _players: Dictionary = {}

func setup_room(p_room_id: String, p_map_name: String, p_max_players: int = 16) -> bool:
	room_id = p_room_id
	map_name = p_map_name
	max_players = p_max_players

	if not _is_valid_map_name(map_name):
		push_error("[EOD Room] Rejected invalid map name: %s" % map_name)
		return false

	var map_path := "res://maps/%s/%s.tscn" % [map_name, map_name]
	if not ResourceLoader.exists(map_path):
		push_error("[EOD Room] Missing collision map: %s" % map_path)
		return false

	if not _load_map_manifest(map_name):
		return false

	# Dedicated World3D ensures complete physics isolation between concurrent rooms.
	_viewport = SubViewport.new()
	_viewport.own_world_3d = true
	_viewport.size = Vector2i(1, 1)
	_viewport.render_target_update_mode = SubViewport.UPDATE_DISABLED
	add_child(_viewport)

	_world_root = Node3D.new()
	_world_root.name = "WorldRoot"
	_viewport.add_child(_world_root)

	var map_scene := load(map_path) as PackedScene
	_map_node = map_scene.instantiate() as Node3D
	_world_root.add_child(_map_node)

	_ballistics = ServerBallistics.new()
	_ballistics.name = "ServerBallistics"
	_ballistics.authoritative_hit.connect(_on_ballistics_hit)
	_world_root.add_child(_ballistics)

	_lag_comp = ServerLagCompensation.new()
	_lag_comp.name = "LagCompensation"
	add_child(_lag_comp)

	if ClassDB.class_exists(&"WeaponData"):
		_default_bot_weapon = ClassDB.instantiate(&"WeaponData")

	_wave_manager = ServerWaveManager.new()
	_wave_manager.name = "WaveManager"
	add_child(_wave_manager)
	_wave_manager.initialize(_world_root, _map_node)
	_wave_manager.wave_status_changed.connect(_on_wave_status_changed)
	_wave_manager.bot_fired_shot.connect(_on_bot_fired_shot)
	_wave_manager.bot_melee_hit.connect(_on_bot_melee_hit)
	_wave_manager.bot_killed.connect(_on_bot_killed)
	return true

func add_peer(peer_id: int) -> ServerPlayerController:
	var player := SERVER_PLAYER_SCENE.instantiate() as ServerPlayerController
	player.name = "Player_%d" % peer_id
	player.peer_id = peer_id
	player.position = Vector3(0.0, 0.0, -22.0 if _players.size() % 2 == 1 else 22.0)
	_world_root.add_child(player)
	_players[peer_id] = player
	if wave_mode_enabled and _wave_manager:
		_wave_manager.start_waves()
	return player

func remove_peer(peer_id: int) -> void:
	if _players.has(peer_id):
		var player: Node = _players[peer_id]
		if is_instance_valid(player):
			player.queue_free()
		_players.erase(peer_id)
	if _lag_comp:
		_lag_comp.remove_peer(peer_id)

func has_peer(peer_id: int) -> bool:
	return _players.has(peer_id)

func get_player(peer_id: int) -> ServerPlayerController:
	return _players.get(peer_id, null)

func get_combatant(entity_id: int) -> Node3D:
	if _players.has(entity_id):
		return _players[entity_id]
	if _wave_manager:
		return _wave_manager.get_bot(entity_id)
	return null

func get_peer_ids() -> Array:
	return _players.keys()

func _physics_process(delta: float) -> void:
	current_tick += 1

	# Dispatch footstep acoustic stimuli to bots based on player speed & stance.
	if _wave_manager and (current_tick % 12) == 0:
		for pid in _players:
			var p: ServerPlayerController = _players[pid]
			if not is_instance_valid(p) or not p.is_alive:
				continue
			var horiz_spd := Vector2(p.velocity.x, p.velocity.z).length()
			if horiz_spd > 5.0:
				_wave_manager.notify_sound_stimulus(p.global_position, BotFsm.SoundType.FOOTSTEP_SPRINT, int(pid))
			elif horiz_spd > 1.2:
				var st_type := BotFsm.SoundType.FOOTSTEP_CROUCH if p.get_stance() == 1 else BotFsm.SoundType.FOOTSTEP_WALK
				_wave_manager.notify_sound_stimulus(p.global_position, st_type, int(pid))

	if wave_mode_enabled and _wave_manager:
		_wave_manager.step(delta, _players)

	var all_combatants := _collect_all_combatants()
	if _lag_comp:
		_lag_comp.record_tick(current_tick, all_combatants)

	if not _players.is_empty():
		var entities: Array = []
		for pid in _players:
			var p: ServerPlayerController = _players[pid]
			if is_instance_valid(p):
				entities.append({
					"peer_id": pid,
					"position": p.global_position,
					"velocity": p.velocity,
					"yaw": p.rotation.y,
					"stance": p.get_stance(),
					"anim_state": 0 if p.is_alive else 8,
					"entity_kind": 0,
					"alive": p.is_alive,
				})
		if _wave_manager:
			var bots := _wave_manager.get_bots()
			for bid in bots:
				var bot: ServerBot = bots[bid]
				if is_instance_valid(bot):
					# Synthetic state ONLY (position, yaw, stance, anim_state, entity_kind, alive).
					entities.append(bot.get_synthetic_state())
		snapshot_ready.emit(room_id, current_tick, _players.keys(), entities)

# Executes lag-compensated shot: rewind hitboxes to client tick -> validate -> restore present.
func process_lag_compensated_fire(shooter_id: int, fire_packet: Dictionary, weapon) -> void:
	if not _ballistics or not _lag_comp:
		return
	if _wave_manager:
		_wave_manager.notify_sound_stimulus(fire_packet["muzzle_origin"], BotFsm.SoundType.GUNSHOT_LOUD, shooter_id)
	var all_combatants := _collect_all_combatants()
	var estimated_tick: int = int(fire_packet.get("tick", current_tick))
	var saved := _lag_comp.rewind_players_to_tick(estimated_tick, current_tick, all_combatants)
	_ballistics.fire_hybrid_shot(
		shooter_id,
		fire_packet["muzzle_origin"],
		fire_packet["aim_direction"],
		weapon
	)
	_lag_comp.restore_players(saved, all_combatants)

func _collect_all_combatants() -> Dictionary:
	var all: Dictionary = _players.duplicate()
	if _wave_manager:
		var bots := _wave_manager.get_bots()
		for bid in bots:
			all[bid] = bots[bid]
	return all

func _on_bot_fired_shot(bot_id: int, muzzle_origin: Vector3, direction: Vector3) -> void:
	if _ballistics:
		_ballistics.fire_hybrid_shot(bot_id, muzzle_origin, direction, _default_bot_weapon)
	if _wave_manager:
		_wave_manager.notify_sound_stimulus(muzzle_origin, BotFsm.SoundType.GUNSHOT_LOUD, bot_id)

func _on_bot_melee_hit(bot_id: int, target_id: int, _damage: float, hit_pos: Vector3, hit_dir: Vector3) -> void:
	authoritative_hit.emit(room_id, {
		"is_player": true,
		"is_wallbang": false,
		"shooter_id": bot_id,
		"target_id": target_id,
		"hitbox_zone": 3, # UpperTorso
		"material": "flesh",
		"position": hit_pos,
		"normal": -hit_dir,
		"direction": hit_dir,
		"distance": 1.5,
		"damage_ratio": 0.85,
	})

func _on_bot_killed(bot_id: int) -> void:
	if _lag_comp:
		_lag_comp.remove_peer(bot_id)

func _on_wave_status_changed(wave_number: int, phase: int, bots_remaining: int, countdown_sec: float) -> void:
	if not _players.is_empty():
		wave_status_changed.emit(room_id, _players.keys(), wave_number, phase, bots_remaining, countdown_sec)

func _on_ballistics_hit(report: Dictionary) -> void:
	authoritative_hit.emit(room_id, report)

func _load_map_manifest(p_map_name: String) -> bool:
	var manifest_path := "res://maps/%s/map_manifest.json" % p_map_name
	if not FileAccess.file_exists(manifest_path):
		push_error("[EOD Room] Missing map manifest: %s (run tools/sync_maps.py)" % manifest_path)
		return false
	var raw := FileAccess.get_file_as_string(manifest_path)
	var parsed: Variant = JSON.parse_string(raw)
	if not (parsed is Dictionary):
		push_error("[EOD Room] Invalid JSON in map manifest: %s" % manifest_path)
		return false
	var data: Dictionary = parsed
	collision_checksum_hex = str(data.get("collision_checksum", "")).to_lower()
	map_version = int(data.get("map_version", 1))
	if collision_checksum_hex.length() < 16:
		push_error("[EOD Room] Missing collision_checksum in map manifest: %s" % manifest_path)
		return false
	return true

func _is_valid_map_name(name_str: String) -> bool:
	if name_str.is_empty():
		return false
	for i in name_str.length():
		var c := name_str.unicode_at(i)
		var is_alnum := (c >= 48 and c <= 57) or (c >= 65 and c <= 90) or (c >= 97 and c <= 122)
		if not is_alnum and c != 95 and c != 45: # '_' or '-'
			return false
	return true
