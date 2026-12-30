extends Node

const DEFAULT_HOST: String = "127.0.0.1"
const DEFAULT_PORT: int = 27015
const REMOTE_PLAYER_SCENE: PackedScene = preload("res://scenes/remote_player.tscn")

@onready var _player: FpsCharacterController = $PlayerFPS
@onready var _vfx_pool: BallisticVfxPool = $BallisticVfxPool
@onready var _ballistics: ClientBallistics = $ClientBallistics
@onready var _audio_sys: PositionalAudioSystem = $PositionalAudioSystem
@onready var _hud: CombatHud = $CombatHUD
@onready var _net_client: NetClient = $NetClient
@onready var _profiling_overlay: ProfilingOverlay = $ProfilingOverlay
@onready var _arena_visual: Node3D = $ArenaVisual

var _remote_players: Dictionary = {}
var _movement_profile = null
var _active_weapon = null
var _fire_seed: int = 1
var _current_preset: GraphicsSettings.QualityPreset = GraphicsSettings.QualityPreset.HIGH
var _gunsmith_preset_idx: int = 0
const GUNSMITH_PRESETS: Array[Dictionary] = [
	{"name": "STANDARD", "weapon_id": 1, "optic": 0, "muzzle": 0, "barrel": 0, "underbarrel": 0, "magazine": 0},
	{"name": "STEALTH SUPPRESSOR", "weapon_id": 1, "optic": 1, "muzzle": 1, "barrel": 2, "underbarrel": 1, "magazine": 2},
	{"name": "TASK FORCE", "weapon_id": 1, "optic": 2, "muzzle": 3, "barrel": 1, "underbarrel": 1, "magazine": 1},
]

func _ready() -> void:
	var world_env := _arena_visual.get_node_or_null("WorldEnvironment") as WorldEnvironment if _arena_visual else null
	var sun := _arena_visual.get_node_or_null("DirectionalLight3D") as DirectionalLight3D if _arena_visual else null
	var preset_info := GraphicsSettings.apply_preset(get_viewport(), world_env, sun, _current_preset, 0, false)

	if _vfx_pool and _audio_sys:
		_vfx_pool.set_positional_audio(_audio_sys)
	if _player and _audio_sys:
		var audio_drv := _player.get_node_or_null("ViewmodelAudioDriver") as ViewmodelAudioDriver
		if audio_drv:
			audio_drv.set_positional_audio(_audio_sys)
	if _profiling_overlay:
		_profiling_overlay.configure(_net_client, _audio_sys, str(preset_info["preset_name"]), float(preset_info["vram_budget_mb"]))

	if ClassDB.class_exists(&"MovementProfile"):
		_movement_profile = ClassDB.instantiate(&"MovementProfile")
	if ClassDB.class_exists(&"WeaponData"):
		_active_weapon = ClassDB.instantiate(&"WeaponData")

	var driver := RenderingServer.get_current_rendering_driver_name()
	print("[EOD Client] Renderer driver: %s | Physics tick: %d Hz | Interpolation: %s" % [
		driver,
		Engine.physics_ticks_per_second,
		str(Engine.physics_interpolation)
	])

	if _player:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
		_player.shot_fired.connect(_on_player_shot_fired)
	if _net_client:
		_net_client.remote_snapshot_received.connect(_on_remote_snapshot_received)
		_net_client.handshake_rejected.connect(_on_handshake_rejected)

func _process(_delta: float) -> void:
	if _player and _hud:
		_hud.set_local_transform(_player.global_position, _player.rotation.y)
	if _net_client:
		var render_tick := _net_client.get_render_server_tick()
		for pid in _remote_players:
			var rp: RemotePlayer = _remote_players[pid]
			if is_instance_valid(rp):
				rp.set_render_server_tick(render_tick)

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == KEY_F3 and _profiling_overlay:
			_profiling_overlay.toggle_overlay()
		elif event.keycode == KEY_F5:
			_cycle_graphics_preset()
		elif event.keycode == KEY_G:
			_cycle_gunsmith_preset()
		elif event.keycode == KEY_1:
			_activate_scorestreak(0)
		elif event.keycode == KEY_2:
			_activate_scorestreak(1)
		elif event.keycode == KEY_3:
			_activate_scorestreak(2)

func _cycle_gunsmith_preset() -> void:
	_gunsmith_preset_idx = (_gunsmith_preset_idx + 1) % GUNSMITH_PRESETS.size()
	var preset: Dictionary = GUNSMITH_PRESETS[_gunsmith_preset_idx]
	if _hud:
		_hud.set_gunsmith_label("GUNSMITH: %s" % str(preset["name"]))
	if _net_client:
		_net_client.send_gunsmith_loadout(preset)
	if _active_weapon != null and ClassDB.class_exists(&"EodDeterministicValidator"):
		var base := ClassDB.instantiate(&"WeaponData")
		var stats: Dictionary = EodDeterministicValidator.apply_gunsmith_loadout(base, preset)
		_active_weapon.base_damage = float(stats["base_damage"])
		_active_weapon.muzzle_velocity = float(stats["muzzle_velocity"])
		_active_weapon.damage_falloff_start_m = float(stats["damage_falloff_start_m"])
		_active_weapon.damage_falloff_end_m = float(stats["damage_falloff_end_m"])
		_active_weapon.recoil_pitch_rad = float(stats["recoil_pitch_rad"])
		_active_weapon.recoil_yaw_rad = float(stats["recoil_yaw_rad"])
		_active_weapon.ads_spread_rad = float(stats["ads_spread_rad"])
		_active_weapon.move_spread_penalty_rad = float(stats["move_spread_penalty_rad"])
		_active_weapon.magazine_size = int(stats["magazine_size"])
	print("[EOD Client] Gunsmith preset -> %s" % str(preset["name"]))

func _activate_scorestreak(slot: int) -> void:
	if not _net_client or not _player:
		return
	var target_pos := _player.global_position
	var cam := _player.get_node_or_null("VisualPivot/CameraRig/CameraHeadPivot/WorldCamera") as Camera3D
	if slot == 2 and cam:
		# Artillery Strike targets where the player is aiming.
		var space := cam.get_world_3d().direct_space_state
		var fwd := -cam.global_transform.basis.z
		var q := PhysicsRayQueryParameters3D.create(cam.global_position, cam.global_position + fwd * 80.0, 1)
		var hit := space.intersect_ray(q)
		target_pos = hit["position"] if not hit.is_empty() else (cam.global_position + fwd * 25.0)
	_net_client.request_scorestreak(slot, target_pos)

func _cycle_graphics_preset() -> void:
	_current_preset = ((int(_current_preset) + 1) % 4) as GraphicsSettings.QualityPreset
	var world_env := _arena_visual.get_node_or_null("WorldEnvironment") as WorldEnvironment if _arena_visual else null
	var sun := _arena_visual.get_node_or_null("DirectionalLight3D") as DirectionalLight3D if _arena_visual else null
	var info := GraphicsSettings.apply_preset(get_viewport(), world_env, sun, _current_preset, 0, false)
	if _profiling_overlay:
		_profiling_overlay.set_preset_info(str(info["preset_name"]), float(info["vram_budget_mb"]))
	print("[EOD Client] Switched graphics preset -> %s (VRAM budget %.0f MB)" % [str(info["preset_name"]), float(info["vram_budget_mb"])])

func _on_player_shot_fired(_kick_z: float, _pitch_rad: float, _yaw_rad: float, _roll_rad: float) -> void:
	if not _ballistics or not _player:
		return
	var cam := _player.get_node_or_null("VisualPivot/CameraRig/CameraHeadPivot/WorldCamera") as Camera3D
	if cam:
		var fwd := -cam.global_transform.basis.z
		var right := cam.global_transform.basis.x
		var up := cam.global_transform.basis.y
		_ballistics.fire_predictive_shot(cam.global_position, fwd, _active_weapon)
		if _vfx_pool:
			var muzzle_pos := cam.global_position + fwd * 0.65 + right * 0.14 - up * 0.12
			var eject_pos := cam.global_position + fwd * 0.35 + right * 0.22 - up * 0.10
			_vfx_pool.spawn_muzzle_flash(muzzle_pos, fwd, true)
			_vfx_pool.spawn_shell_casing(eject_pos, right, up, _player.velocity)
		if _net_client:
			_fire_seed += 1
			var wid: int = int(_active_weapon.weapon_id) if _active_weapon != null else 1
			_net_client.send_fire_event(cam.global_position, fwd, wid, _player.get_sequence_id(), _fire_seed)

func connect_to_server(host: String = DEFAULT_HOST, port: int = DEFAULT_PORT) -> Error:
	return _net_client.connect_to_server(host, port) if _net_client else ERR_UNCONFIGURED

@rpc("any_peer", "reliable")
func submit_map_handshake(_map_name: String, _collision_checksum_hex: String, _map_version: int, _protocol_version: int) -> void:
	pass

@rpc("authority", "reliable")
func receive_handshake_result(accepted: bool, reason_code: int, message: String) -> void:
	if _net_client:
		_net_client.handle_handshake_result(accepted, reason_code, message)

@rpc("any_peer", "unreliable_ordered")
func receive_client_input_frame(_input_bytes: PackedByteArray, _claimed_snapshot_bytes: PackedByteArray) -> void:
	pass

@rpc("any_peer", "reliable")
func receive_fire_event(_fire_bytes: PackedByteArray) -> void:
	pass

@rpc("authority", "unreliable_ordered")
func receive_authoritative_correction(acked_seq: int, snapshot_bytes: PackedByteArray) -> void:
	if not _net_client or not ClassDB.class_exists(&"EodDeterministicValidator"):
		return
	var auth_snap: Dictionary = EodDeterministicValidator.decode_player_snapshot(snapshot_bytes)
	if not auth_snap.is_empty():
		_net_client.handle_authoritative_correction(acked_seq, auth_snap)

@rpc("authority", "unreliable_ordered")
func receive_world_snapshot(server_tick: int, entities: Array) -> void:
	if _net_client:
		_net_client.handle_world_snapshot(server_tick, entities)

@rpc("authority", "reliable")
func receive_hit_confirm(hit_confirm_bytes: PackedByteArray) -> void:
	if not ClassDB.class_exists(&"EodDeterministicValidator"):
		return
	var pkt: Dictionary = EodDeterministicValidator.decode_hit_confirm(hit_confirm_bytes)
	if pkt.is_empty():
		return

	var local_id := multiplayer.get_unique_id() if multiplayer.has_multiplayer_peer() else 1
	var shooter_id: int = int(pkt["shooter_id"])
	var target_id: int = int(pkt["target_id"])
	var flags: int = int(pkt["hit_flags"])
	var is_hs := (flags & 1) != 0
	var is_kill := (flags & 2) != 0
	var dmg_applied: float = float(pkt["damage_applied"])
	var hit_pos: Vector3 = pkt["hit_position"]
	var hit_dir: Vector3 = pkt["hit_direction"]
	var zone: int = int(pkt["hitbox_zone"])

	if shooter_id == local_id and _hud:
		_hud.show_hitmarker(flags)

	if target_id == local_id and _player:
		_player.hp = float(pkt["remaining_hp"])
		_player.armor = float(pkt["remaining_armor"])
		if _hud:
			_hud.set_vitals(_player.hp, _player.armor)
			var cam := _player.get_node_or_null("VisualPivot/CameraRig/CameraHeadPivot/WorldCamera") as Camera3D
			if cam:
				_hud.show_damage_direction(cam.global_transform.basis, hit_dir, dmg_applied)
		var cam_vm := _player.get_node_or_null("FpsCameraViewmodel") as FpsCameraViewmodel
		if cam_vm:
			cam_vm.apply_damage_flinch(hit_dir, dmg_applied, is_hs)
		if is_kill:
			_player.trigger_death_ragdoll(zone, hit_pos, hit_dir, dmg_applied, is_hs)
	elif is_kill and _remote_players.has(target_id):
		var rp: RemotePlayer = _remote_players[target_id]
		if is_instance_valid(rp):
			rp.trigger_death_ragdoll(zone, hit_pos, hit_dir, dmg_applied, is_hs)

func _on_handshake_rejected(_reason_code: int, message: String) -> void:
	if _hud:
		_hud.show_connection_error(message)

@rpc("authority", "reliable")
func receive_wave_status(wave_number: int, phase: int, bots_remaining: int, countdown_sec: float) -> void:
	if _hud:
		_hud.set_wave_status(wave_number, phase, bots_remaining, countdown_sec)

@rpc("any_peer", "unreliable")
func ping_server(_client_time_msec: int) -> void:
	pass

@rpc("authority", "unreliable")
func pong_client(client_time_msec: int) -> void:
	if _net_client:
		_net_client.handle_pong(client_time_msec)

@rpc("any_peer", "reliable")
func submit_gunsmith_loadout(_weapon_id: int, _optic: int, _muzzle: int, _barrel: int, _underbarrel: int, _magazine: int) -> void:
	pass

@rpc("any_peer", "reliable")
func request_activate_scorestreak(_streak_slot: int, _target_pos: Vector3) -> void:
	pass

@rpc("authority", "unreliable_ordered")
func receive_mp_match_state(state: Dictionary) -> void:
	if _hud:
		_hud.set_mp_match_state(state)

func _on_remote_snapshot_received(
	peer_id: int,
	server_tick: int,
	pos: Vector3,
	vel: Vector3,
	yaw_rad: float,
	stance: int,
	alive: bool,
	anim_state: int = 0,
	entity_kind: int = 0
) -> void:
	if not _remote_players.has(peer_id):
		var rp := REMOTE_PLAYER_SCENE.instantiate() as RemotePlayer
		rp.name = "Remote_%d" % peer_id
		rp.peer_id = peer_id
		rp.entity_kind = entity_kind
		rp.global_position = pos
		add_child(rp)
		_remote_players[peer_id] = rp
	var remote: RemotePlayer = _remote_players[peer_id]
	if is_instance_valid(remote):
		remote.push_network_snapshot(server_tick, pos, vel, yaw_rad, stance, alive, anim_state, entity_kind)
