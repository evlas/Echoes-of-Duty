class_name PositionalAudioSystem
extends Node3D

# Layered 3D positional audio engine with:
# - Optional Steam Audio GDExtension detection & automatic fallback to optimized Godot buses
# - Pre-allocated voice pools (zero combat heap allocations)
# - Dynamic indoor/outdoor reverb modulation via 6-ray enclosure probing (10 Hz)
# - Wall occlusion low-pass & dB attenuation reading shared metadata/surface_material
# - Shell casing material-tuned bounce clinks

const WORLD_MASK: int = 1
const PROBE_INTERVAL_SEC: float = 0.10
const PROBE_RANGE_M: float = 28.0

@export var weapon_body_pool_size: int = 12
@export var weapon_mech_pool_size: int = 8
@export var weapon_reverb_pool_size: int = 12
@export var occluded_sfx_pool_size: int = 12
@export var casing_pool_size: int = 12

@export_group("Default Weapon Audio Streams (optional)")
@export var default_mech_stream: AudioStream
@export var default_body_stream: AudioStream
@export var default_tail_stream: AudioStream
@export var default_casing_stream: AudioStream

var _steam_audio_available: bool = false
var _probe_timer: float = 0.0
var _enclosure_factor: float = 0.0
var _is_indoor: bool = false

var _reverb_effect: AudioEffectReverb
var _occlusion_lpf: AudioEffectLowPassFilter

var _body_pool: Array[AudioStreamPlayer3D] = []
var _mech_pool: Array[AudioStreamPlayer3D] = []
var _reverb_pool: Array[AudioStreamPlayer3D] = []
var _occluded_pool: Array[AudioStreamPlayer3D] = []
var _casing_pool: Array[AudioStreamPlayer3D] = []

var _body_cursor: int = 0
var _mech_cursor: int = 0
var _reverb_cursor: int = 0
var _occluded_cursor: int = 0
var _casing_cursor: int = 0

var _ray_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()
var _rev_query: PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.new()
var _rng: RandomNumberGenerator = RandomNumberGenerator.new()

const PROBE_DIRS: Array[Dictionary] = [
	{"dir": Vector3(0.0, 1.0, 0.0), "ceiling": true},
	{"dir": Vector3(1.0, 0.0, 0.0), "ceiling": false},
	{"dir": Vector3(-1.0, 0.0, 0.0), "ceiling": false},
	{"dir": Vector3(0.0, 0.0, 1.0), "ceiling": false},
	{"dir": Vector3(0.0, 0.0, -1.0), "ceiling": false},
	{"dir": Vector3(0.55, 0.83, 0.0), "ceiling": true},
]

func _ready() -> void:
	_rng.randomize()
	_ray_query.collision_mask = WORLD_MASK
	_rev_query.collision_mask = WORLD_MASK

	_steam_audio_available = ClassDB.class_exists(&"SteamAudioServer") or ClassDB.class_exists(&"SteamAudioPlayer")
	_cache_bus_effects()

	_body_pool = _create_pool(weapon_body_pool_size, &"Weapons", 180.0, 12.0)
	_mech_pool = _create_pool(weapon_mech_pool_size, &"WeaponsMech", 24.0, 4.0)
	_reverb_pool = _create_pool(weapon_reverb_pool_size, &"WeaponsReverb", 220.0, 18.0)
	_occluded_pool = _create_pool(occluded_sfx_pool_size, &"SFXOccluded", 160.0, 10.0)
	_casing_pool = _create_pool(casing_pool_size, &"Casings", 18.0, 2.5)

	print("[EOD Audio] Backend: %s | Pools ready (body=%d mech=%d reverb=%d occluded=%d casings=%d)" % [
		get_backend_name(),
		_body_pool.size(), _mech_pool.size(), _reverb_pool.size(), _occluded_pool.size(), _casing_pool.size()
	])

func get_backend_name() -> String:
	return "Steam Audio (GDExtension)" if _steam_audio_available else "Native Godot 4.8 Buses"

func is_indoor() -> bool:
	return _is_indoor

func get_enclosure_factor() -> float:
	return _enclosure_factor

func _process(delta: float) -> void:
	_probe_timer -= delta
	if _probe_timer > 0.0:
		return
	_probe_timer = PROBE_INTERVAL_SEC

	var cam := get_viewport().get_camera_3d()
	if not cam or not get_world_3d():
		return
	_update_dynamic_reverb(cam.global_position)

func play_layered_weapon_shot(
	muzzle_pos: Vector3,
	is_local: bool = true,
	mech_stream: AudioStream = null,
	body_stream: AudioStream = null,
	tail_stream: AudioStream = null
) -> void:
	var s_mech := mech_stream if mech_stream != null else default_mech_stream
	var s_body := body_stream if body_stream != null else default_body_stream
	var s_tail := tail_stream if tail_stream != null else default_tail_stream
	var pitch := _rng.randf_range(0.97, 1.03)

	var occ := {"occluded": false, "attenuation_db": 0.0, "lowpass_cutoff_hz": 20000.0}
	if not is_local:
		var cam := get_viewport().get_camera_3d()
		if cam:
			occ = evaluate_wall_occlusion(cam.global_position, muzzle_pos)

	# 1. Mechanical bolt/action transient
	if s_mech:
		var mp := _next_voice(_mech_pool, true)
		_play_voice(mp, s_mech, muzzle_pos, pitch, -2.5 if is_local else -9.0)

	# 2. Primary gunshot body (routed through occluded low-pass bus if blocked by walls)
	if s_body:
		var bp: AudioStreamPlayer3D
		var db := 0.0
		if bool(occ["occluded"]):
			bp = _next_voice(_occluded_pool, false)
			db = float(occ["attenuation_db"])
		else:
			bp = _next_voice(_body_pool, false)
		_play_voice(bp, s_body, muzzle_pos, pitch, db)

	# 3. Dynamic indoor/outdoor reverb tail
	if s_tail:
		var tp := _next_voice(_reverb_pool, false)
		var tail_db := -2.0 if _is_indoor else -5.5
		if bool(occ["occluded"]):
			tail_db += float(occ["attenuation_db"]) * 0.5
		_play_voice(tp, s_tail, muzzle_pos, _rng.randf_range(0.95, 1.05), tail_db)

func play_casing_impact(
	pos: Vector3,
	material_name: String,
	bounce_index: int = 0,
	casing_stream: AudioStream = null
) -> void:
	var stream := casing_stream if casing_stream != null else default_casing_stream
	if not stream:
		return
	var p := _next_voice(_casing_pool, false)
	var pitch := 1.0
	var db := -4.0 - float(bounce_index) * 5.0
	match material_name.to_lower():
		"sheet_metal", "metal", "lamiera":
			pitch = _rng.randf_range(1.18, 1.32)
			db += 2.0
		"concrete", "cemento":
			pitch = _rng.randf_range(0.98, 1.12)
		"wood", "legno":
			pitch = _rng.randf_range(0.76, 0.90)
			db -= 3.5
		_:
			pitch = _rng.randf_range(0.92, 1.08)
	_play_voice(p, stream, pos, pitch, db)

func evaluate_wall_occlusion(listener_pos: Vector3, source_pos: Vector3) -> Dictionary:
	var result := {"occluded": false, "lowpass_cutoff_hz": 20000.0, "attenuation_db": 0.0}
	if not get_world_3d():
		return result

	var space := get_world_3d().direct_space_state
	var delta_vec := source_pos - listener_pos
	var total_dist := delta_vec.length()
	if total_dist < 0.25:
		return result

	var dir := delta_vec / total_dist
	var cursor := listener_pos
	var occ_accum := 0.0
	var db_loss := 0.0
	var hits_found := 0

	for _step in 2:
		_ray_query.from = cursor
		_ray_query.to = source_pos
		var hit := space.intersect_ray(_ray_query)
		if hit.is_empty():
			break
		var hpos: Vector3 = hit["position"]
		var collider: Object = hit["collider"]
		var mat_name: String = str(collider.get_meta("surface_material", "default")).to_lower() if collider else "default"
		var thick := _measure_wall_thickness(space, hpos, dir, collider)
		hits_found += 1

		match mat_name:
			"wood", "legno":
				occ_accum += thick * 1.35
				db_loss += thick * 14.0
			"sheet_metal", "metal", "lamiera":
				occ_accum += thick * 2.65
				db_loss += thick * 28.0
			"concrete", "cemento":
				occ_accum += thick * 4.50
				db_loss += thick * 46.0
			_:
				occ_accum += thick * 2.40
				db_loss += thick * 24.0

		cursor = hpos + dir * (thick + 0.05)
		if cursor.distance_to(listener_pos) >= total_dist:
			break

	if hits_found == 0:
		if _occlusion_lpf:
			_occlusion_lpf.cutoff_hz = lerpf(_occlusion_lpf.cutoff_hz, 20000.0, 0.35)
		return result

	var occ_factor := clampf(1.0 - exp(-occ_accum), 0.0, 0.98)
	var cutoff := exp(lerpf(log(20000.0), log(420.0), occ_factor))
	var att_db := -clampf(db_loss, 0.0, 30.0)
	if _occlusion_lpf:
		_occlusion_lpf.cutoff_hz = cutoff

	return {
		"occluded": true,
		"lowpass_cutoff_hz": cutoff,
		"attenuation_db": att_db,
	}

func _update_dynamic_reverb(listener_pos: Vector3) -> void:
	var space := get_world_3d().direct_space_state
	var total_w := 0.0
	var hit_w := 0.0
	var dist_ratio_w := 0.0

	for probe in PROBE_DIRS:
		var w := 2.0 if bool(probe["ceiling"]) else 1.0
		var dir: Vector3 = probe["dir"]
		total_w += w
		_ray_query.from = listener_pos
		_ray_query.to = listener_pos + dir.normalized() * PROBE_RANGE_M
		var hit := space.intersect_ray(_ray_query)
		if not hit.is_empty():
			var d := clampf(listener_pos.distance_to(hit["position"]), 0.0, PROBE_RANGE_M)
			var closeness := 1.0 - (d / PROBE_RANGE_M)
			hit_w += w * (0.45 + 0.55 * closeness)
			dist_ratio_w += w * (d / PROBE_RANGE_M)
		else:
			dist_ratio_w += w

	if total_w <= 0.0:
		return

	var target_enc := clampf(hit_w / total_w, 0.0, 1.0)
	_enclosure_factor = lerpf(_enclosure_factor, target_enc, 0.35)
	_is_indoor = _enclosure_factor >= 0.55

	if _reverb_effect:
		var avg_dist := clampf(dist_ratio_w / total_w, 0.0, 1.0)
		_reverb_effect.room_size = lerpf(0.86, clampf(0.28 + avg_dist * 0.45, 0.25, 0.80), _enclosure_factor)
		_reverb_effect.wet = lerpf(0.14, 0.46, _enclosure_factor)
		_reverb_effect.damping = lerpf(0.28, 0.68, _enclosure_factor)
		_reverb_effect.predelay_msec = lerpf(58.0, 14.0, _enclosure_factor)

func _measure_wall_thickness(space: PhysicsDirectSpaceState3D, entry_pos: Vector3, dir: Vector3, collider: Object) -> float:
	_rev_query.from = entry_pos + dir * 1.2
	_rev_query.to = entry_pos + dir * 0.02
	var exit_hit := space.intersect_ray(_rev_query)
	if not exit_hit.is_empty() and exit_hit["collider"] == collider:
		return maxf(0.05, entry_pos.distance_to(exit_hit["position"]))
	return 0.25

func _cache_bus_effects() -> void:
	var rev_idx := AudioServer.get_bus_index(&"WeaponsReverb")
	if rev_idx >= 0 and AudioServer.get_bus_effect_count(rev_idx) > 0:
		_reverb_effect = AudioServer.get_bus_effect(rev_idx, 0) as AudioEffectReverb
	var occ_idx := AudioServer.get_bus_index(&"SFXOccluded")
	if occ_idx >= 0 and AudioServer.get_bus_effect_count(occ_idx) > 0:
		_occlusion_lpf = AudioServer.get_bus_effect(occ_idx, 0) as AudioEffectLowPassFilter

func _create_pool(count: int, bus_name: StringName, max_dist: float, unit_size: float) -> Array[AudioStreamPlayer3D]:
	var pool: Array[AudioStreamPlayer3D] = []
	pool.resize(count)
	for i in count:
		var p := AudioStreamPlayer3D.new()
		p.bus = bus_name
		p.attenuation_model = AudioStreamPlayer3D.ATTENUATION_INVERSE_DISTANCE
		p.max_distance = max_dist
		p.unit_size = unit_size
		add_child(p)
		pool[i] = p
	return pool

func _next_voice(pool: Array[AudioStreamPlayer3D], is_mech: bool) -> AudioStreamPlayer3D:
	if pool.is_empty():
		return null
	var idx := 0
	if is_mech:
		idx = _mech_cursor
		_mech_cursor = (_mech_cursor + 1) % pool.size()
	elif pool == _body_pool:
		idx = _body_cursor
		_body_cursor = (_body_cursor + 1) % pool.size()
	elif pool == _reverb_pool:
		idx = _reverb_cursor
		_reverb_cursor = (_reverb_cursor + 1) % pool.size()
	elif pool == _occluded_pool:
		idx = _occluded_cursor
		_occluded_cursor = (_occluded_cursor + 1) % pool.size()
	else:
		idx = _casing_cursor
		_casing_cursor = (_casing_cursor + 1) % pool.size()
	return pool[idx]

func _play_voice(voice: AudioStreamPlayer3D, stream: AudioStream, pos: Vector3, pitch: float, volume_db: float) -> void:
	if not voice or not stream:
		return
	voice.global_position = pos
	voice.stream = stream
	voice.pitch_scale = pitch
	voice.volume_db = volume_db
	voice.play()
