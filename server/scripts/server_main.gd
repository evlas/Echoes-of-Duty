extends Node

const DEFAULT_PORT: int = 27015
const MAX_CLIENTS: int = 32
const DEFAULT_ROOM_ID: String = "room_alpha"
const DEFAULT_MAP_NAME: String = "test_arena"
const PROTOCOL_VERSION: int = 1

var _peer: ENetMultiplayerPeer = ENetMultiplayerPeer.new()
var _rooms: Dictionary = {}              # room_id -> ServerRoomInstance
var _peer_to_room: Dictionary = {}       # peer_id -> room_id
var _authenticated_peers: Dictionary = {} # peer_id -> true
var _default_weapon = null
var _game_mode: String = "domination"
var _waves_enabled: bool = false

func _ready() -> void:
	if ClassDB.class_exists(&"WeaponData"):
		_default_weapon = ClassDB.instantiate(&"WeaponData")

	var port := DEFAULT_PORT
	var map_name := DEFAULT_MAP_NAME
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--port="):
			port = int(arg.trim_prefix("--port="))
		elif arg.begins_with("--map="):
			map_name = arg.trim_prefix("--map=")
		elif arg.begins_with("--mode="):
			_game_mode = arg.trim_prefix("--mode=").to_lower()
			_waves_enabled = (_game_mode == "waves")
		elif arg.begins_with("--waves="):
			_waves_enabled = arg.trim_prefix("--waves=").to_lower() == "true"
			if _waves_enabled:
				_game_mode = "waves"

	create_room(DEFAULT_ROOM_ID, map_name, 16)

	var err := _peer.create_server(port, MAX_CLIENTS)
	if err != OK:
		push_error("[EOD Server] Failed to start ENet server on port %d (err=%d)" % [port, err])
		get_tree().quit(1)
		return

	multiplayer.multiplayer_peer = _peer
	multiplayer.peer_connected.connect(_on_peer_connected)
	multiplayer.peer_disconnected.connect(_on_peer_disconnected)
	print("[EOD Server] Headless multi-room server started on port %d | Tick rate: %d Hz | Default room: %s (%s)" % [
		port, Engine.physics_ticks_per_second, DEFAULT_ROOM_ID, map_name
	])

func create_room(room_id: String, map_name: String, max_players: int = 16) -> bool:
	if _rooms.has(room_id):
		return false
	var room := ServerRoomInstance.new()
	room.name = "Room_%s" % room_id
	room.game_mode = _game_mode
	room.wave_mode_enabled = _waves_enabled
	add_child(room)
	if not room.setup_room(room_id, map_name, max_players):
		room.queue_free()
		return false
	room.authoritative_hit.connect(_on_room_authoritative_hit)
	room.snapshot_ready.connect(_on_room_snapshot_ready)
	room.wave_status_changed.connect(_on_room_wave_status_changed)
	room.mp_state_ready.connect(_on_room_mp_state_ready)
	_rooms[room_id] = room
	return true

func _on_peer_connected(peer_id: int) -> void:
	# Do NOT spawn player or accept inputs until map collision checksum handshake passes.
	print("[EOD Server] Peer connected (awaiting map handshake): %d" % peer_id)

func _on_peer_disconnected(peer_id: int) -> void:
	print("[EOD Server] Peer disconnected: %d" % peer_id)
	_authenticated_peers.erase(peer_id)
	if _peer_to_room.has(peer_id):
		var rid: String = _peer_to_room[peer_id]
		if _rooms.has(rid):
			(_rooms[rid] as ServerRoomInstance).remove_peer(peer_id)
		_peer_to_room.erase(peer_id)

@rpc("any_peer", "reliable")
func submit_map_handshake(map_name: String, collision_checksum_hex: String, map_version: int, protocol_version: int) -> void:
	var sender_id := multiplayer.get_remote_sender_id()
	if not _rooms.has(DEFAULT_ROOM_ID):
		_reject_peer_handshake(sender_id, 2, "Connection rejected: default room is unavailable.")
		return

	var room: ServerRoomInstance = _rooms[DEFAULT_ROOM_ID]
	var accepted := false
	var reason_code := 3
	var msg := ""

	if ClassDB.class_exists(&"EodDeterministicValidator"):
		var client_pkt := {
			"protocol_version": protocol_version,
			"map_name": map_name,
			"map_version": map_version,
			"collision_checksum_hex": collision_checksum_hex,
		}
		var res: Dictionary = EodDeterministicValidator.validate_map_handshake(
			client_pkt,
			room.map_name,
			room.collision_checksum_hex,
			room.map_version
		)
		accepted = bool(res.get("accepted", false))
		reason_code = int(res.get("reason", 3))
		msg = str(res.get("message", "Connection rejected: invalid map handshake."))
	else:
		var srv_short := room.collision_checksum_hex.left(16).to_lower()
		var cli_short := collision_checksum_hex.left(16).to_lower()
		if protocol_version != PROTOCOL_VERSION:
			reason_code = 1
			msg = "Connection rejected: protocol version mismatch (expected %d, got %d)." % [PROTOCOL_VERSION, protocol_version]
		elif map_name != room.map_name:
			reason_code = 2
			msg = "Connection rejected: map mismatch (server '%s', client '%s')." % [room.map_name, map_name]
		elif map_version != room.map_version or cli_short != srv_short:
			reason_code = 3
			msg = "Connection rejected: collision geometry checksum mismatch for map '%s' (expected v%d [%s], got v%d [%s])." % [
				room.map_name, room.map_version, srv_short, map_version, cli_short
			]
		else:
			accepted = true
			reason_code = 0
			msg = "OK"

	if accepted and room.get_peer_ids().size() >= room.max_players:
		accepted = false
		reason_code = 4
		msg = "Connection rejected: room '%s' is full." % room.room_id

	if not accepted:
		_reject_peer_handshake(sender_id, reason_code, msg)
		return

	_authenticated_peers[sender_id] = true
	room.add_peer(sender_id)
	_peer_to_room[sender_id] = DEFAULT_ROOM_ID
	print("[EOD Server] Handshake OK for peer %d | map=%s v%d [%s]" % [
		sender_id, room.map_name, room.map_version, room.collision_checksum_hex.left(16)
	])
	rpc_id(sender_id, "receive_handshake_result", true, 0, "OK")

func _reject_peer_handshake(peer_id: int, reason_code: int, message: String) -> void:
	push_warning("[EOD Server] Rejecting peer %d (reason=%d): %s" % [peer_id, reason_code, message])
	rpc_id(peer_id, "receive_handshake_result", false, reason_code, message)
	if multiplayer.multiplayer_peer:
		multiplayer.multiplayer_peer.disconnect_peer(peer_id, false)

@rpc("authority", "reliable")
func receive_handshake_result(_accepted: bool, _reason_code: int, _message: String) -> void:
	pass

@rpc("any_peer", "unreliable_ordered")
func receive_client_input_frame(input_bytes: PackedByteArray, claimed_snapshot_bytes: PackedByteArray) -> void:
	var sender_id := multiplayer.get_remote_sender_id()
	if not _authenticated_peers.has(sender_id):
		return
	var room := _get_peer_room(sender_id)
	if not room or not ClassDB.class_exists(&"EodDeterministicValidator"):
		return
	var input_frame: Dictionary = EodDeterministicValidator.decode_input_frame(input_bytes)
	var claimed_snap: Dictionary = EodDeterministicValidator.decode_player_snapshot(claimed_snapshot_bytes)
	if input_frame.is_empty() or claimed_snap.is_empty():
		return

	var player := room.get_player(sender_id)
	if not player:
		return
	var validation := player.apply_and_validate_input(input_frame, claimed_snap)
	if not bool(validation.get("valid", false)):
		var auth_snap: Dictionary = validation["authoritative_state"]["snapshot"]
		var corr_bytes: PackedByteArray = EodDeterministicValidator.encode_player_snapshot(auth_snap)
		rpc_id(sender_id, "receive_authoritative_correction", int(input_frame["sequence_id"]), corr_bytes)

@rpc("any_peer", "reliable")
func receive_fire_event(fire_bytes: PackedByteArray) -> void:
	var sender_id := multiplayer.get_remote_sender_id()
	if not _authenticated_peers.has(sender_id):
		return
	var room := _get_peer_room(sender_id)
	if not room or not ClassDB.class_exists(&"EodDeterministicValidator"):
		return
	var fire_packet: Dictionary = EodDeterministicValidator.decode_fire_event(fire_bytes)
	if fire_packet.is_empty():
		return
	room.process_lag_compensated_fire(sender_id, fire_packet, _default_weapon)

@rpc("authority", "unreliable_ordered")
func receive_authoritative_correction(_acked_seq: int, _snapshot_bytes: PackedByteArray) -> void:
	pass

@rpc("authority", "unreliable_ordered")
func receive_world_snapshot(_server_tick: int, _entities: Array) -> void:
	pass

@rpc("authority", "reliable")
func receive_hit_confirm(_hit_confirm_bytes: PackedByteArray) -> void:
	pass

@rpc("authority", "reliable")
func receive_wave_status(_wave_number: int, _phase: int, _bots_remaining: int, _countdown_sec: float) -> void:
	pass

@rpc("any_peer", "unreliable")
func ping_server(client_time_msec: int) -> void:
	var sender_id := multiplayer.get_remote_sender_id()
	rpc_id(sender_id, "pong_client", client_time_msec)

@rpc("authority", "unreliable")
func pong_client(_client_time_msec: int) -> void:
	pass

@rpc("any_peer", "reliable")
func submit_gunsmith_loadout(weapon_id: int, optic: int, muzzle: int, barrel: int, underbarrel: int, magazine: int) -> void:
	var sender_id := multiplayer.get_remote_sender_id()
	if not _authenticated_peers.has(sender_id):
		return
	var room := _get_peer_room(sender_id)
	if room:
		room.set_peer_gunsmith_loadout(sender_id, {
			"weapon_id": weapon_id,
			"optic": optic,
			"muzzle": muzzle,
			"barrel": barrel,
			"underbarrel": underbarrel,
			"magazine": magazine,
		})

@rpc("any_peer", "reliable")
func request_activate_scorestreak(streak_slot: int, target_pos: Vector3) -> void:
	var sender_id := multiplayer.get_remote_sender_id()
	if not _authenticated_peers.has(sender_id):
		return
	var room := _get_peer_room(sender_id)
	if room:
		room.activate_peer_scorestreak(sender_id, streak_slot, target_pos)

@rpc("authority", "unreliable_ordered")
func receive_mp_match_state(_state: Dictionary) -> void:
	pass

func _on_room_mp_state_ready(_room_id: String, peer_id: int, state: Dictionary) -> void:
	rpc_id(peer_id, "receive_mp_match_state", state)

func _on_room_snapshot_ready(_room_id: String, server_tick: int, peer_ids: Array, entities: Array) -> void:
	for pid in peer_ids:
		rpc_id(int(pid), "receive_world_snapshot", server_tick, entities)

func _on_room_wave_status_changed(_room_id: String, peer_ids: Array, wave_number: int, phase: int, bots_remaining: int, countdown_sec: float) -> void:
	for pid in peer_ids:
		rpc_id(int(pid), "receive_wave_status", wave_number, phase, bots_remaining, countdown_sec)

func _on_room_authoritative_hit(room_id: String, report: Dictionary) -> void:
	if not bool(report.get("is_player", false)) or not _rooms.has(room_id):
		return
	if not ClassDB.class_exists(&"EodDeterministicValidator"):
		return

	var room: ServerRoomInstance = _rooms[room_id]
	var target_id: int = int(report.get("target_id", 0))
	var shooter_id: int = int(report.get("shooter_id", 0))
	var target := room.get_combatant(target_id)
	if not target or not bool(target.get("is_alive")):
		return

	var zone: int = int(report.get("hitbox_zone", 3))
	var dist: float = float(report.get("distance", 0.0))
	var wb_ratio: float = float(report.get("damage_ratio", 1.0))
	var dmg: Dictionary = EodDeterministicValidator.compute_hybrid_damage(
		_default_weapon, zone, dist, wb_ratio, float(target.get("hp")), float(target.get("armor"))
	)
	if target.has_method("set_last_damage_origin"):
		var shooter := room.get_combatant(shooter_id)
		if shooter:
			target.set_last_damage_origin(shooter.global_position)
	target.apply_authoritative_damage(dmg)

	var flags: int = 0
	if zone == 1: # Head
		flags |= 1
	if bool(dmg.get("killed", false)):
		flags |= 2
		room.notify_mp_kill(shooter_id, target_id)
	if bool(dmg.get("armor_broken", false)):
		flags |= 4
	if bool(report.get("is_wallbang", false)):
		flags |= 8

	var pkt := {
		"tick": room.current_tick,
		"shooter_id": shooter_id,
		"target_id": target_id,
		"weapon_id": int(_default_weapon.weapon_id) if _default_weapon != null else 1,
		"hitbox_zone": zone,
		"hit_flags": flags,
		"damage_applied": float(dmg["hp_damage"]),
		"remaining_hp": float(dmg["new_hp"]),
		"remaining_armor": float(dmg["new_armor"]),
		"hit_position": report["position"],
		"hit_direction": report.get("direction", Vector3.FORWARD),
	}
	var bytes: PackedByteArray = EodDeterministicValidator.encode_hit_confirm(pkt)
	if bytes.is_empty():
		return

	if (flags & 2) != 0:
		for pid in room.get_peer_ids():
			rpc_id(int(pid), "receive_hit_confirm", bytes)
	else:
		if room.has_peer(shooter_id):
			rpc_id(shooter_id, "receive_hit_confirm", bytes)
		if target_id != shooter_id and room.has_peer(target_id):
			rpc_id(target_id, "receive_hit_confirm", bytes)

func _get_peer_room(peer_id: int) -> ServerRoomInstance:
	if not _peer_to_room.has(peer_id):
		return null
	return _rooms.get(_peer_to_room[peer_id], null)
