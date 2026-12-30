class_name CombatHud
extends CanvasLayer

# Crisp vector HUD rendering differentiated hitmarkers (normal / headshot / kill),
# directional damage indicators, suppression vignette, and compact HP/Armor bars.

const FLAG_HEADSHOT: int = 1
const FLAG_KILL: int = 2
const FLAG_ARMOR_BREAK: int = 4

var _overlay: Control
var _hitmarker_timer: float = 0.0
var _hitmarker_duration: float = 0.20
var _hitmarker_flags: int = 0

var _damage_indicators: Array[Dictionary] = []
var _suppression_alpha: float = 0.0
var _hp: float = 100.0
var _armor: float = 100.0
var _error_banner: Label
var _error_message: String = ""
var _error_timer: float = 0.0
var _wave_label: Label

func _ready() -> void:
	layer = 2
	_overlay = Control.new()
	_overlay.set_anchors_preset(Control.PRESET_FULL_RECT)
	_overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_overlay.draw.connect(_on_draw_overlay)
	add_child(_overlay)

	_error_banner = Label.new()
	_error_banner.visible = false
	_error_banner.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_error_banner.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	_error_banner.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_error_banner.set_anchors_preset(Control.PRESET_TOP_WIDE)
	_error_banner.offset_left = 48.0
	_error_banner.offset_right = -48.0
	_error_banner.offset_top = 36.0
	_error_banner.offset_bottom = 112.0
	_error_banner.add_theme_color_override("font_color", Color(1.0, 0.92, 0.92, 1.0))
	var bg := StyleBoxFlat.new()
	bg.bg_color = Color(0.55, 0.08, 0.08, 0.92)
	bg.set_corner_radius_all(6)
	bg.content_margin_left = 14.0
	bg.content_margin_right = 14.0
	bg.content_margin_top = 10.0
	bg.content_margin_bottom = 10.0
	_error_banner.add_theme_stylebox_override("normal", bg)
	add_child(_error_banner)

	_wave_label = Label.new()
	_wave_label.visible = false
	_wave_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	_wave_label.set_anchors_preset(Control.PRESET_TOP_RIGHT)
	_wave_label.offset_left = -280.0
	_wave_label.offset_right = -24.0
	_wave_label.offset_top = 20.0
	_wave_label.offset_bottom = 56.0
	_wave_label.add_theme_color_override("font_color", Color(0.92, 0.96, 1.0, 0.95))
	add_child(_wave_label)

func set_wave_status(wave_number: int, phase: int, bots_remaining: int, countdown_sec: float) -> void:
	if not _wave_label:
		return
	if phase == 0: # IDLE
		_wave_label.visible = false
		return
	_wave_label.visible = true
	if phase == 1: # INTERMISSION
		_wave_label.text = "NEXT WAVE %d IN %.1fs" % [wave_number + 1, countdown_sec]
	elif phase == 2: # ACTIVE
		_wave_label.text = "WAVE %d | HOSTILES: %d" % [wave_number, bots_remaining]
	else:
		_wave_label.text = "ALL WAVES CLEARED"

func show_connection_error(message: String, duration_sec: float = 12.0) -> void:
	_error_message = message
	_error_timer = duration_sec
	if _error_banner:
		_error_banner.text = _error_message
		_error_banner.visible = true

func show_hitmarker(hit_flags: int) -> void:
	_hitmarker_flags = hit_flags
	_hitmarker_duration = 0.32 if (hit_flags & FLAG_KILL) != 0 else (0.26 if (hit_flags & FLAG_HEADSHOT) != 0 else 0.18)
	_hitmarker_timer = _hitmarker_duration

func show_damage_direction(camera_basis: Basis, incoming_hit_dir_world: Vector3, damage_amount: float) -> void:
	# incoming_hit_dir_world points from shooter toward victim; reverse to point toward shooter.
	var from_dir := (-incoming_hit_dir_world).normalized()
	if from_dir.length_squared() < 0.1:
		return
	var local := camera_basis.inverse() * from_dir
	var angle := atan2(local.x, -local.z)

	_damage_indicators.append({
		"angle": angle,
		"timer": 0.85,
		"max_time": 0.85,
		"intensity": clampf(damage_amount / 40.0, 0.45, 1.0),
	})
	if _damage_indicators.size() > 4:
		_damage_indicators.pop_front()

	_suppression_alpha = clampf(_suppression_alpha + clampf(damage_amount / 60.0, 0.2, 0.65), 0.0, 0.85)

func set_vitals(hp: float, armor: float) -> void:
	_hp = clampf(hp, 0.0, 100.0)
	_armor = clampf(armor, 0.0, 100.0)

func set_suppression(amount: float) -> void:
	_suppression_alpha = clampf(maxf(_suppression_alpha, amount), 0.0, 0.9)

func _process(delta: float) -> void:
	_hitmarker_timer = maxf(0.0, _hitmarker_timer - delta)
	_suppression_alpha = maxf(0.0, _suppression_alpha - 1.5 * delta)

	for i in range(_damage_indicators.size() - 1, -1, -1):
		var ind: Dictionary = _damage_indicators[i]
		ind["timer"] = float(ind["timer"]) - delta
		if float(ind["timer"]) <= 0.0:
			_damage_indicators.remove_at(i)

	if _error_timer > 0.0:
		_error_timer = maxf(0.0, _error_timer - delta)
		if _error_timer <= 0.0 and _error_banner:
			_error_banner.visible = false

	if _overlay:
		_overlay.queue_redraw()

func _on_draw_overlay() -> void:
	var size := _overlay.size
	var center := size * 0.5

	# 1. Suppression / damage vignette
	if _suppression_alpha > 0.01:
		var v_col := Color(0.75, 0.08, 0.08, _suppression_alpha * 0.35)
		var border := minf(size.x, size.y) * 0.14
		_overlay.draw_rect(Rect2(Vector2.ZERO, Vector2(size.x, border)), v_col, true)
		_overlay.draw_rect(Rect2(Vector2(0, size.y - border), Vector2(size.x, border)), v_col, true)
		_overlay.draw_rect(Rect2(Vector2.ZERO, Vector2(border, size.y)), v_col, true)
		_overlay.draw_rect(Rect2(Vector2(size.x - border, 0), Vector2(border, size.y)), v_col, true)

	# 2. Subtle tactical crosshair dot
	_overlay.draw_circle(center, 1.8, Color(0.95, 0.97, 1.0, 0.78))

	# 3. Differentiated hitmarker (normal = white, headshot = gold, kill = crimson)
	if _hitmarker_timer > 0.0:
		var alpha := clampf(_hitmarker_timer / maxf(0.01, _hitmarker_duration), 0.0, 1.0)
		var is_kill := (_hitmarker_flags & FLAG_KILL) != 0
		var is_hs := (_hitmarker_flags & FLAG_HEADSHOT) != 0
		var col := Color(1.0, 0.18, 0.18, alpha) if is_kill else (Color(1.0, 0.78, 0.18, alpha) if is_hs else Color(1.0, 1.0, 1.0, alpha))
		var inner := 6.0
		var outer := 18.0 if is_kill else (15.0 if is_hs else 12.0)
		var thick := 2.8 if is_kill else (2.4 if is_hs else 1.8)
		for dir in [Vector2(1, 1), Vector2(-1, 1), Vector2(-1, -1), Vector2(1, -1)]:
			var n: Vector2 = dir.normalized()
			_overlay.draw_line(center + n * inner, center + n * outer, col, thick, true)
			if is_hs or is_kill:
				_overlay.draw_line(center + n * (outer + 3.0), center + n * (outer + 8.0), col, 2.0, true)

	# 4. Directional damage indicators around center reticle
	for ind in _damage_indicators:
		var a := clampf(float(ind["timer"]) / float(ind["max_time"]), 0.0, 1.0) * float(ind["intensity"])
		var ang: float = float(ind["angle"])
		var radius := 92.0
		var fwd := Vector2(sin(ang), -cos(ang))
		var perp := Vector2(-fwd.y, fwd.x)
		var tip := center + fwd * (radius + 16.0)
		var left := center + fwd * radius - perp * 18.0
		var right := center + fwd * radius + perp * 18.0
		var pts := PackedVector2Array([tip, left, right])
		_overlay.draw_colored_polygon(pts, Color(0.95, 0.14, 0.14, a * 0.9))

	# 5. Compact bottom-left HP & Armor bars
	var bx := 28.0
	var by := size.y - 54.0
	var bw := 190.0
	_overlay.draw_rect(Rect2(bx, by, bw, 10.0), Color(0.05, 0.06, 0.07, 0.65), true)
	_overlay.draw_rect(Rect2(bx, by, bw * (_hp / 100.0), 10.0), Color(0.24, 0.85, 0.45, 0.9), true)
	_overlay.draw_rect(Rect2(bx, by + 14.0, bw, 7.0), Color(0.05, 0.06, 0.07, 0.65), true)
	_overlay.draw_rect(Rect2(bx, by + 14.0, bw * (_armor / 100.0), 7.0), Color(0.28, 0.68, 0.98, 0.9), true)
