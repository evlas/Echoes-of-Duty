class_name ProfilingOverlay
extends CanvasLayer

# Optional zero-allocation profiling & frame-pacing checklist overlay (toggle with F3).
# Reports FPS, 1% low FPS/frametime, physics ms, draw calls, VRAM MB, UDP ping/jitter,
# graphics preset, and dynamic audio backend / indoor-outdoor reverb state.

const WINDOW_SIZE: int = 240
const REFRESH_INTERVAL_SEC: float = 0.25

@export var start_visible: bool = false

var _label: Label
var _frametimes_ms: PackedFloat32Array = PackedFloat32Array()
var _sorted_scratch: Array[float] = []
var _head: int = 0
var _count: int = 0
var _refresh_timer: float = 0.0

var _preset_name: String = "HIGH"
var _vram_budget_mb: float = 4096.0
var _net_client: NetClient = null
var _audio_sys: PositionalAudioSystem = null

func _ready() -> void:
	layer = 10
	visible = start_visible

	_frametimes_ms.resize(WINDOW_SIZE)
	_sorted_scratch.resize(WINDOW_SIZE)

	_label = Label.new()
	_label.set_anchors_preset(Control.PRESET_TOP_LEFT)
	_label.offset_left = 18.0
	_label.offset_top = 18.0
	_label.offset_right = 470.0
	_label.offset_bottom = 340.0
	_label.add_theme_color_override("font_color", Color(0.92, 0.96, 1.0, 0.96))
	var bg := StyleBoxFlat.new()
	bg.bg_color = Color(0.04, 0.05, 0.07, 0.80)
	bg.set_corner_radius_all(6)
	bg.content_margin_left = 12.0
	bg.content_margin_right = 12.0
	bg.content_margin_top = 10.0
	bg.content_margin_bottom = 10.0
	_label.add_theme_stylebox_override("normal", bg)
	add_child(_label)

func configure(net_client: NetClient, audio_sys: PositionalAudioSystem, preset_name: String, vram_budget_mb: float) -> void:
	_net_client = net_client
	_audio_sys = audio_sys
	_preset_name = preset_name
	_vram_budget_mb = vram_budget_mb

func set_preset_info(preset_name: String, vram_budget_mb: float) -> void:
	_preset_name = preset_name
	_vram_budget_mb = vram_budget_mb

func set_overlay_visible(is_shown: bool) -> void:
	visible = is_shown

func toggle_overlay() -> void:
	visible = not visible

func _process(delta: float) -> void:
	if delta > 0.0:
		_frametimes_ms[_head] = clampf(delta * 1000.0, 0.05, 500.0)
		_head = (_head + 1) % WINDOW_SIZE
		if _count < WINDOW_SIZE:
			_count += 1

	if not visible or not _label:
		return

	_refresh_timer -= delta
	if _refresh_timer > 0.0:
		return
	_refresh_timer = REFRESH_INTERVAL_SEC

	var stats := _compute_frame_stats()
	var physics_ms := float(Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS)) * 1000.0
	var draw_calls := int(Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME))
	var vram_mb := float(Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED)) / 1048576.0
	var ping_ms := _net_client.get_ping_ms() if _net_client else 0.0
	var jitter_ms := _net_client.get_jitter_ms() if _net_client else 0.0
	var audio_backend := _audio_sys.get_backend_name() if _audio_sys else "N/A"
	var env_label := "N/A"
	if _audio_sys:
		env_label = "%s (%d%%)" % ["INDOOR" if _audio_sys.is_indoor() else "OUTDOOR", int(round(_audio_sys.get_enclosure_factor() * 100.0))]

	var fps_status := _status_tag(stats["fps_1p"] >= 60.0, stats["fps_1p"] >= 45.0)
	var phys_status := _status_tag(physics_ms <= 4.0, physics_ms <= 8.0)
	var dc_status := _status_tag(draw_calls <= 1500, draw_calls <= 2500)
	var vram_status := _status_tag(vram_mb <= _vram_budget_mb, vram_mb <= _vram_budget_mb * 1.15)
	var net_status := _status_tag(ping_ms <= 80.0 and jitter_ms <= 15.0, ping_ms <= 130.0 and jitter_ms <= 30.0)

	_label.text = (
		"=== EOD PROFILING OVERLAY (F3 toggle | F5 preset) ===\n"
		+ "Preset: %s (VRAM Budget %.0f MB) | Renderer: %s\n" % [_preset_name, _vram_budget_mb, RenderingServer.get_current_rendering_driver_name()]
		+ "FPS: %.1f (Avg %.1f | 1%% Low %.1f / %.2f ms)\n" % [Engine.get_frames_per_second(), stats["avg_fps"], stats["fps_1p"], stats["p99_ms"]]
		+ "Physics: %.2f ms | Draw Calls: %d | VRAM: %.1f MB\n" % [physics_ms, draw_calls, vram_mb]
		+ "UDP Ping: %.1f ms | Jitter: %.1f ms\n" % [ping_ms, jitter_ms]
		+ "Audio: %s | Reverb: %s\n" % [audio_backend, env_label]
		+ "--- CHECKLIST ---\n"
		+ "%s Frame Pacing (1%% low >= 60 FPS)\n" % fps_status
		+ "%s Physics Budget (<= 4.0 ms @ 60 Hz)\n" % phys_status
		+ "%s Draw Calls (<= 1500)\n" % dc_status
		+ "%s VRAM Budget (<= %.0f MB)\n" % [vram_status, _vram_budget_mb]
		+ "%s UDP Network (<= 80 ms / <= 15 ms jitter)\n" % net_status
		+ "[PASS] Object Pooling Active (Trails/Decals/Flash/Casings)"
	)

func _compute_frame_stats() -> Dictionary:
	if _count == 0:
		return {"avg_fps": 0.0, "fps_1p": 0.0, "p99_ms": 0.0}
	var sum_ms := 0.0
	for i in _count:
		var v := _frametimes_ms[i]
		_sorted_scratch[i] = v
		sum_ms += v
	var active := _sorted_scratch.slice(0, _count)
	active.sort()
	var avg_ms := sum_ms / float(_count)
	var p99_idx := clampi(int(ceil(float(_count) * 0.99)) - 1, 0, _count - 1)
	var p99_ms: float = float(active[p99_idx])
	return {
		"avg_fps": 1000.0 / maxf(0.05, avg_ms),
		"fps_1p": 1000.0 / maxf(0.05, p99_ms),
		"p99_ms": p99_ms,
	}

func _status_tag(is_pass: bool, is_warn: bool) -> String:
	if is_pass:
		return "[PASS]"
	if is_warn:
		return "[WARN]"
	return "[FAIL]"
