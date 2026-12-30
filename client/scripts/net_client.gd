class_name NetClient
extends Node

# Client-side UDP (ENet) authority interface at fixed 60 Hz.
# Maintains a fixed-capacity circular buffer of the last 128 InputFrames for
# Client-Side Prediction & Server Reconciliation, plus estimated server tick
# tracking for Lag Compensation and 2-tick delayed remote interpolation.

const RING_SIZE: int = 128
const RECONCILIATION_TOLERANCE_M: float = 0.05
const INTERP_DELAY_TICKS: float = 2.0
const PROTOCOL_VERSION: int = 1
const DEFAULT_MAP_NAME: String = "test_arena"

signal remote_snapshot_received(peer_id: int, tick: int, pos: Vector3, vel: Vector3, yaw_rad: float, stance: int, alive: bool, anim_state: int, entity_kind: int)
signal reconciliation_applied(error_m: float, replayed_frames: int)
signal handshake_accepted()
signal handshake_rejected(reason_code: int, message: String)

@export var controller_path: NodePath
@export var active_map_name: String = DEFAULT_MAP_NAME

var _controller: FpsCharacterController
var _peer: ENetMultiplayerPeer = ENetMultiplayerPeer.new()
var _profile = null

# Circular buffer of predicted InputFrames (no dynamic resizing at 60 Hz).
var _ring_input: Array[Dictionary] = []
var _ring_env: Array[Dictionary] = []
var _ring_char_state: Array[Dictionary] = []
var _head: int = 0
var _count: int = 0

var _estimated_server_tick: float = 0.0
var _last_received_server_tick: int = 0
var _connected: bool = false
var _handshake_accepted: bool = false
var _map_version: int = 1
var _map_checksum_hex: String = ""
var _ping_timer: float = 0.0
var _has_rtt: bool = false
var _prev_rtt_ms: float = 0.0
var _ping_ms: float = 0.0
var _jitter_ms: float = 0.0

func _ready() -> void:
	_controller = get_node_or_null(controller_path) as FpsCharacterController
	if ClassDB.class_exists(&"MovementProfile"):
		_profile = ClassDB.instantiate(&"MovementProfile")

	_ring_input.resize(RING_SIZE)
	_ring_env.resize(RING_SIZE)
	_ring_char_state.resize(RING_SIZE)
	for i in RING_SIZE:
		_ring_input[i] = {}
		_ring_env[i] = {}
		_ring_char_state[i] = {}

	if _controller:
		_controller.input_frame_simulated.connect(_on_local_input_simulated)

	multiplayer.connected_to_server.connect(_on_connected_to_server)
	multiplayer.connection_failed.connect(_on_connection_failed)
	multiplayer.server_disconnected.connect(_on_server_disconnected)
	_load_map_manifest(active_map_name)

func connect_to_server(host: String, port: int) -> Error:
	_handshake_accepted = false
	if _map_checksum_hex.is_empty():
		_load_map_manifest(active_map_name)
	var err := _peer.create_client(host, port)
	if err != OK:
		push_error("[EOD NetClient] Failed to connect to %s:%d (err=%d)" % [host, port, err])
		return err
	multiplayer.multiplayer_peer = _peer
	_connected = true
	return OK

func is_connected_to_server() -> bool:
	return _connected and _handshake_accepted and multiplayer.has_multiplayer_peer()

func is_handshake_accepted() -> bool:
	return _handshake_accepted

func _load_map_manifest(p_map_name: String) -> bool:
	var manifest_path := "res://maps/%s/map_manifest.json" % p_map_name
	if not FileAccess.file_exists(manifest_path):
		push_error("[EOD NetClient] Missing map manifest: %s (run tools/sync_maps.py)" % manifest_path)
		_map_checksum_hex = ""
		return false
	var raw := FileAccess.get_file_as_string(manifest_path)
	var parsed: Variant = JSON.parse_string(raw)
	if not (parsed is Dictionary):
		push_error("[EOD NetClient] Invalid JSON in map manifest: %s" % manifest_path)
		_map_checksum_hex = ""
		return false
	var data: Dictionary = parsed
	active_map_name = str(data.get("map_name", p_map_name))
	_map_version = int(data.get("map_version", 1))
	_map_checksum_hex = str(data.get("collision_checksum", "")).to_lower()
	return not _map_checksum_hex.is_empty()

func _on_connected_to_server() -> void:
	_connected = true
	_handshake_accepted = false
	print("[EOD NetClient] Connected; sending map handshake: %s v%d [%s]" % [
		active_map_name, _map_version, _map_checksum_hex.left(16)
	])
	get_parent().rpc_id(
		1,
		"submit_map_handshake",
		active_map_name,
		_map_checksum_hex,
		_map_version,
		PROTOCOL_VERSION
	)

func _on_connection_failed() -> void:
	_connected = false
	_handshake_accepted = false

func _on_server_disconnected() -> void:
	_connected = false
	_handshake_accepted = false

func handle_handshake_result(accepted: bool, reason_code: int, message: String) -> void:
	if accepted:
		_handshake_accepted = true
		print("[EOD NetClient] Map handshake accepted by server (%s)." % active_map_name)
		handshake_accepted.emit()
		return

	_handshake_accepted = false
	_connected = false
	push_error("[EOD NetClient] %s (reason=%d)" % [message, reason_code])
	if multiplayer.has_multiplayer_peer():
		multiplayer.multiplayer_peer = null
	_peer.close()
	handshake_rejected.emit(reason_code, message)

func get_render_server_tick() -> float:
	return _estimated_server_tick

func get_lag_comp_fire_tick() -> int:
	return maxi(0, int(round(_estimated_server_tick - INTERP_DELAY_TICKS)))

func _physics_process(delta: float) -> void:
	if _connected:
		_estimated_server_tick += 1.0
	if is_connected_to_server():
		_ping_timer -= delta
		if _ping_timer <= 0.0:
			_ping_timer = 0.5
			get_parent().rpc_id(1, "ping_server", Time.get_ticks_msec())

func handle_pong(sent_time_msec: int) -> void:
	var rtt := float(maxi(0, Time.get_ticks_msec() - sent_time_msec))
	if not _has_rtt:
		_has_rtt = true
		_prev_rtt_ms = rtt
		_ping_ms = rtt
		_jitter_ms = 0.0
		return
	var diff := absf(rtt - _prev_rtt_ms)
	_jitter_ms += (diff - _jitter_ms) / 16.0
	_prev_rtt_ms = rtt
	_ping_ms = _ping_ms * 0.75 + rtt * 0.25

func get_ping_ms() -> float:
	return _ping_ms

func get_jitter_ms() -> float:
	return _jitter_ms

func send_gunsmith_loadout(loadout: Dictionary) -> void:
	if not is_connected_to_server():
		return
	get_parent().rpc_id(
		1,
		"submit_gunsmith_loadout",
		int(loadout.get("weapon_id", 1)),
		int(loadout.get("optic", 0)),
		int(loadout.get("muzzle", 0)),
		int(loadout.get("barrel", 0)),
		int(loadout.get("underbarrel", 0)),
		int(loadout.get("magazine", 0))
	)

func request_scorestreak(slot: int, target_pos: Vector3) -> void:
	if not is_connected_to_server():
		return
	get_parent().rpc_id(1, "request_activate_scorestreak", slot, target_pos)

func _on_local_input_simulated(input_frame: Dictionary, env_query: Dictionary, char_state: Dictionary) -> void:
	# Push into circular buffer.
	var slot: int
	if _count < RING_SIZE:
		slot = (_head + _count) % RING_SIZE
		_count += 1
	else:
		slot = _head
		_head = (_head + 1) % RING_SIZE
	_ring_input[slot] = input_frame.duplicate()
	_ring_env[slot] = env_query.duplicate()
	_ring_char_state[slot] = char_state.duplicate(true)

	# Send InputFrame + claimed PlayerStateSnapshot over UDP unreliable_ordered.
	if not is_connected_to_server() or not ClassDB.class_exists(&"EodDeterministicValidator"):
		return
	var in_bytes: PackedByteArray = EodDeterministicValidator.encode_input_frame(input_frame)
	var snap_bytes: PackedByteArray = EodDeterministicValidator.encode_player_snapshot(char_state["snapshot"])
	if not in_bytes.is_empty() and not snap_bytes.is_empty():
		get_parent().rpc_id(1, "receive_client_input_frame", in_bytes, snap_bytes)

func send_fire_event(muzzle_origin: Vector3, aim_direction: Vector3, weapon_id: int, sequence_id: int, spread_seed: int) -> void:
	if not is_connected_to_server() or not ClassDB.class_exists(&"EodDeterministicValidator"):
		return
	var pkt := {
		"tick": get_lag_comp_fire_tick(),
		"sequence_id": sequence_id,
		"shooter_id": multiplayer.get_unique_id(),
		"weapon_id": weapon_id,
		"pellet_index": 0,
		"muzzle_origin": muzzle_origin,
		"aim_direction": aim_direction,
		"spread_seed": spread_seed,
	}
	var bytes: PackedByteArray = EodDeterministicValidator.encode_fire_event(pkt)
	if not bytes.is_empty():
		get_parent().rpc_id(1, "receive_fire_event", bytes)

# Invoked when server replies with authoritative state for acked_seq.
func handle_authoritative_correction(acked_seq: int, auth_snapshot: Dictionary) -> void:
	var found := false
	var predicted_pos := Vector3.ZERO

	while _count > 0 and int(_ring_input[_head].get("sequence_id", 0)) <= acked_seq:
		if int(_ring_input[_head].get("sequence_id", 0)) == acked_seq:
			predicted_pos = _ring_char_state[_head]["snapshot"]["position"]
			found = true
		_head = (_head + 1) % RING_SIZE
		_count -= 1

	var auth_pos: Vector3 = auth_snapshot["position"]
	if not found:
		if _controller:
			_controller.apply_reconciliation_state(auth_snapshot)
		reconciliation_applied.emit(0.0, 0)
		return

	var err_m := predicted_pos.distance_to(auth_pos)
	if err_m <= RECONCILIATION_TOLERANCE_M:
		return

	# Replay all remaining unacked InputFrames deterministically from authoritative snapshot.
	if not _controller or not ClassDB.class_exists(&"EodDeterministicValidator"):
		return

	var replay_state: Dictionary = EodDeterministicValidator.create_character_state(auth_pos, _profile)
	replay_state["snapshot"] = auth_snapshot.duplicate()

	for i in _count:
		var idx := (_head + i) % RING_SIZE
		var step_res: Dictionary = EodDeterministicValidator.step_character(
			replay_state,
			_ring_input[idx],
			_ring_env[idx],
			_profile
		)
		replay_state = step_res["next_state"]
		_ring_char_state[idx] = replay_state

	_controller.apply_reconciliation_state(replay_state["snapshot"], replay_state)
	reconciliation_applied.emit(err_m, _count)

func handle_world_snapshot(server_tick: int, entities: Array) -> void:
	if server_tick > _last_received_server_tick:
		_last_received_server_tick = server_tick
		# Smoothly keep estimated server tick synchronized without harsh snapping.
		if absf(_estimated_server_tick - float(server_tick)) > 6.0:
			_estimated_server_tick = float(server_tick)
		else:
			_estimated_server_tick = lerpf(_estimated_server_tick, float(server_tick), 0.25)

	var local_id := multiplayer.get_unique_id() if multiplayer.has_multiplayer_peer() else 1
	for entry in entities:
		var pid: int = int(entry.get("peer_id", 0))
		if pid == 0 or pid == local_id:
			continue
		remote_snapshot_received.emit(
			pid,
			server_tick,
			entry.get("position", Vector3.ZERO),
			entry.get("velocity", Vector3.ZERO),
			float(entry.get("yaw", 0.0)),
			int(entry.get("stance", 0)),
			bool(entry.get("alive", true)),
			int(entry.get("anim_state", 0)),
			int(entry.get("entity_kind", 0))
		)

func get_pending_input_count() -> int:
	return _count
