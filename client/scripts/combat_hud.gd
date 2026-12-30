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
var _hp: float = 150.0
var _max_hp: float = 150.0
var _armor: float = 0.0
var _local_pos: Vector3 = Vector3.ZERO
var _local_yaw: float = 0.0
var _mp_state: Dictionary = {}
var _gunsmith_label: String = "GUNSMITH: STANDARD"
var _jam_phase: float = 0.0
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

func set_vitals(hp: float, armor: float, max_hp: float = 150.0) -> void:
	_max_hp = maxf(1.0, max_hp)
	_hp = clampf(hp, 0.0, _max_hp)
	_armor = clampf(armor, 0.0, 100.0)

func set_local_transform(pos: Vector3, yaw_rad: float) -> void:
	_local_pos = pos
	_local_yaw = yaw_rad

func set_mp_match_state(state: Dictionary) -> void:
	_mp_state = state

func set_gunsmith_label(text: String) -> void:
	_gunsmith_label = text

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

	_jam_phase += delta * 18.0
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

	# 5. Compact bottom-left HP (150 HP BOCW) & Armor bars
	var bx := 28.0
	var by := size.y - 58.0
	var bw := 210.0
	_overlay.draw_rect(Rect2(bx, by, bw, 12.0), Color(0.05, 0.06, 0.07, 0.70), true)
	_overlay.draw_rect(Rect2(bx, by, bw * (_hp / maxf(1.0, _max_hp)), 12.0), Color(0.24, 0.85, 0.45, 0.92), true)
	if _armor > 0.1:
		_overlay.draw_rect(Rect2(bx, by + 16.0, bw, 6.0), Color(0.05, 0.06, 0.07, 0.65), true)
		_overlay.draw_rect(Rect2(bx, by + 16.0, bw * (_armor / 100.0), 6.0), Color(0.28, 0.68, 0.98, 0.9), true)
	var font := ThemeDB.fallback_font
	if font:
		_overlay.draw_string(font, Vector2(bx, by - 5.0), "HP %d / %d" % [int(round(_hp)), int(round(_max_hp))], HORIZONTAL_ALIGNMENT_LEFT, -1, 13, Color(0.92, 0.96, 1.0, 0.92))
		_overlay.draw_string(font, Vector2(bx, by + 36.0), _gunsmith_label, HORIZONTAL_ALIGNMENT_LEFT, -1, 12, Color(0.82, 0.88, 0.96, 0.85))

	# 6. BOCW Tactical Mini-Map (top-left) + Scoreboard (top-center) + Scorestreaks (bottom-right)
	_draw_minimap(font)
	if not _mp_state.is_empty():
		_draw_scoreboard(size, font)
		_draw_scorestreaks(size, font)

func _draw_minimap(font: Font) -> void:
	var map_rect := Rect2(20.0, 20.0, 156.0, 156.0)
	var map_center := map_rect.position + map_rect.size * 0.5
	var half := map_rect.size.x * 0.5
	var range_m := 34.0
	var scale := (half - 8.0) / range_m

	_overlay.draw_rect(map_rect, Color(0.04, 0.06, 0.09, 0.78), true)
	_overlay.draw_rect(map_rect, Color(0.45, 0.55, 0.68, 0.65), false, 1.5)

	if bool(_mp_state.get("minimap_jammed", false)):
		for i in 10:
			var y := map_rect.position.y + fposmod(_jam_phase * 23.0 + float(i) * 19.0, map_rect.size.y)
			_overlay.draw_line(Vector2(map_rect.position.x + 2.0, y), Vector2(map_rect.position.x + map_rect.size.x - 2.0, y), Color(0.88, 0.92, 0.96, 0.25), 2.0)
		if font:
			_overlay.draw_string(font, Vector2(map_center.x - 36.0, map_center.y + 5.0), "JAMMED", HORIZONTAL_ALIGNMENT_CENTER, -1, 14, Color(1.0, 0.30, 0.25, 0.95))
		return

	# Subtle tactical crosshairs
	_overlay.draw_line(Vector2(map_center.x, map_rect.position.y), Vector2(map_center.x, map_rect.position.y + map_rect.size.y), Color(0.5, 0.6, 0.7, 0.14), 1.0)
	_overlay.draw_line(Vector2(map_rect.position.x, map_center.y), Vector2(map_rect.position.x + map_rect.size.x, map_center.y), Color(0.5, 0.6, 0.7, 0.14), 1.0)

	var rot := _local_yaw
	var to_map := func(world_p: Vector3) -> Vector2:
		var rel := Vector2(world_p.x - _local_pos.x, world_p.z - _local_pos.z)
		var c := cos(rot)
		var s := sin(rot)
		var rx := rel.x * c - rel.y * s
		var rz := rel.x * s + rel.y * c
		return map_center + Vector2(clampf(rx * scale, -(half - 8.0), half - 8.0), clampf(rz * scale, -(half - 8.0), half - 8.0))

	# Objectives A / B / C
	var my_team: int = int(_mp_state.get("team", 1))
	for obj in _mp_state.get("objectives", []):
		if not bool(obj.get("active", true)):
			continue
		var mp: Vector2 = to_map.call(obj["pos"])
		var owner: int = int(obj.get("owner", 0))
		var contested: bool = bool(obj.get("contested", false))
		var ocol := Color(0.95, 0.72, 0.15, 0.95) if contested else (Color(0.25, 0.65, 1.0, 0.95) if owner == my_team else (Color(0.95, 0.28, 0.24, 0.95) if owner != 0 else Color(0.88, 0.90, 0.94, 0.85)))
		_overlay.draw_circle(mp, 8.0, Color(0.05, 0.06, 0.08, 0.85))
		_overlay.draw_arc(mp, 8.5, -PI * 0.5, -PI * 0.5 + TAU * clampf(float(obj.get("progress", 0.0)), 0.05, 1.0), 16, ocol, 2.0, true)
		if font:
			_overlay.draw_string(font, mp + Vector2(-4.0, 4.0), str(obj.get("label", "?")), HORIZONTAL_ALIGNMENT_CENTER, -1, 11, ocol)

	# Blips (friendly = blue, enemy gunfire ping / spy plane = red)
	for blip in _mp_state.get("blips", []):
		var bp: Vector2 = to_map.call(blip["pos"])
		var is_friendly := bool(blip.get("friendly", false))
		var bcol := Color(0.28, 0.72, 1.0, 0.95) if is_friendly else Color(1.0, 0.24, 0.22, 0.95)
		_overlay.draw_circle(bp, 4.0 if bool(blip.get("ping", false)) else 3.5, bcol)

	# Local player arrow pointing up at center
	var arrow := PackedVector2Array([
		map_center + Vector2(0.0, -7.0),
		map_center + Vector2(-5.0, 5.0),
		map_center + Vector2(5.0, 5.0),
	])
	_overlay.draw_colored_polygon(arrow, Color(0.98, 0.94, 0.45, 0.98))

func _draw_scoreboard(size: Vector2, font: Font) -> void:
	if not font:
		return
	var cx := size.x * 0.5
	var mode_lbl := str(_mp_state.get("mode", "DOMINATION"))
	var a_score := int(_mp_state.get("alpha_score", 0))
	var b_score := int(_mp_state.get("bravo_score", 0))
	var limit := maxi(1, int(_mp_state.get("score_limit", 200)))
	var t_left := maxi(0, int(_mp_state.get("time_left", 600.0)))
	var mins := t_left / 60
	var secs := t_left % 60

	_overlay.draw_rect(Rect2(cx - 170.0, 14.0, 340.0, 44.0), Color(0.04, 0.05, 0.08, 0.78), true)
	_overlay.draw_rect(Rect2(cx - 160.0, 42.0, 140.0 * clampf(float(a_score) / float(limit), 0.0, 1.0), 6.0), Color(0.24, 0.65, 1.0, 0.95), true)
	_overlay.draw_rect(Rect2(cx + 20.0, 42.0, 140.0 * clampf(float(b_score) / float(limit), 0.0, 1.0), 6.0), Color(0.95, 0.28, 0.24, 0.95), true)
	_overlay.draw_string(font, Vector2(cx - 155.0, 34.0), "ALPHA %d" % a_score, HORIZONTAL_ALIGNMENT_LEFT, -1, 14, Color(0.45, 0.78, 1.0, 0.98))
	_overlay.draw_string(font, Vector2(cx - 32.0, 33.0), "%02d:%02d" % [mins, secs], HORIZONTAL_ALIGNMENT_CENTER, -1, 13, Color(0.95, 0.97, 1.0, 0.95))
	_overlay.draw_string(font, Vector2(cx + 80.0, 34.0), "%d BRAVO" % b_score, HORIZONTAL_ALIGNMENT_RIGHT, -1, 14, Color(1.0, 0.42, 0.38, 0.98))
	_overlay.draw_string(font, Vector2(cx - 46.0, 72.0), mode_lbl, HORIZONTAL_ALIGNMENT_CENTER, -1, 11, Color(0.85, 0.90, 0.98, 0.85))

func _draw_scorestreaks(size: Vector2, font: Font) -> void:
	if not font:
		return
	var names := ["SPY PLANE", "COUNTER-SPY", "ARTILLERY"]
	var score := int(_mp_state.get("score", 0))
	var unlocks: Array = _mp_state.get("streak_unlocks", [1000, 1200, 2400])
	var cds: Array = _mp_state.get("streak_cooldowns", [0.0, 0.0, 0.0])

	var bx := size.x - 210.0
	var by := size.y - 120.0
	_overlay.draw_string(font, Vector2(bx, by - 8.0), "SCORE: %d" % score, HORIZONTAL_ALIGNMENT_LEFT, -1, 13, Color(1.0, 0.85, 0.35, 0.96))
	for i in 3:
		var ry := by + float(i) * 28.0
		var need := int(unlocks[i]) if i < unlocks.size() else 1000
		var cd := float(cds[i]) if i < cds.size() else 0.0
		var ready := score >= need and cd <= 0.0
		var col := Color(0.98, 0.82, 0.25, 0.95) if ready else Color(0.75, 0.80, 0.88, 0.72)
		var bg_col := Color(0.28, 0.22, 0.06, 0.82) if ready else Color(0.04, 0.05, 0.08, 0.70)
		_overlay.draw_rect(Rect2(bx, ry, 186.0, 22.0), bg_col, true)
		var status := "READY" if ready else ("CD %ds" % int(ceil(cd)) if cd > 0.0 else "%d" % need)
		_overlay.draw_string(font, Vector2(bx + 8.0, ry + 15.0), "[%d] %s  %s" % [i + 1, names[i], status], HORIZONTAL_ALIGNMENT_LEFT, -1, 11, col)
