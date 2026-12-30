class_name ServerMpMatchController
extends Node

# Headless server-authoritative BOCW-style Multiplayer controller:
# - 150 HP base with 5s out-of-combat health regeneration (35 HP/s)
# - Modes: TDM (100), Domination (200, flags A/B/C), Hardpoint (250, 60s rotation)
# - Persistent Scorestreaks (Spy Plane, Counter-Spy Plane, Artillery Strike)
# - Gunsmith loadout tracking (suppressor hides gunfire pings on mini-map)
# - Team-filtered mini-map radar snapshot generation

const MAX_HP: float = 150.0
const REGEN_DELAY_SEC: float = 5.0
const REGEN_PER_SEC: float = 35.0
const CAPTURE_DURATION_SEC: float = 5.0
const DOMINATION_TICK_SEC: float = 5.0
const HARDPOINT_ROTATE_SEC: float = 60.0
const GUNFIRE_PING_DURATION_SEC: float = 2.5
const ARTILLERY_RADIUS_M: float = 7.5
const ARTILLERY_MAX_DMG: float = 160.0
const ARTILLERY_MIN_DMG: float = 60.0

const STREAK_COSTS: Array[int] = [1000, 1200, 2400]
const STREAK_DURATIONS: Array[float] = [30.0, 30.0, 4.0]
const STREAK_COOLDOWNS: Array[float] = [90.0, 90.0, 90.0]

enum Mode {
	TDM = 0,
	DOMINATION = 1,
	HARDPOINT = 2,
}

enum Team {
	NONE = 0,
	ALPHA = 1,
	BRAVO = 2,
}

signal artillery_strike_triggered(shooter_id: int, hits: Array)

var mode: int = Mode.DOMINATION
var score_limit: int = 200
var match_time_remaining: float = 600.0
var match_over: bool = false
var winning_team: int = Team.NONE

var _team_scores: Array[int] = [0, 0]
var _spy_timers: Array[float] = [0.0, 0.0]
var _counter_spy_timers: Array[float] = [0.0, 0.0]

var _objectives: Array[Dictionary] = []
var _dom_tick_timer: float = 0.0
var _active_hp_idx: int = 0
var _hp_rotate_timer: float = HARDPOINT_ROTATE_SEC
var _hp_score_timer: float = 0.0

var _radar_pings: Array[Dictionary] = []
var _records: Dictionary = {} # peer_id -> Dictionary

func initialize(p_mode_name: String, map_root: Node3D) -> void:
	match p_mode_name.to_lower():
		"tdm":
			mode = Mode.TDM
			score_limit = 100
		"hardpoint":
			mode = Mode.HARDPOINT
			score_limit = 250
		_:
			mode = Mode.DOMINATION
			score_limit = 200
	_extract_objectives(map_root)

func get_mode_label() -> String:
	match mode:
		Mode.TDM: return "TDM"
		Mode.HARDPOINT: return "HARDPOINT"
		_: return "DOMINATION"

func register_player(peer_id: int) -> int:
	var alpha_cnt := 0
	var bravo_cnt := 0
	for pid in _records:
		var r: Dictionary = _records[pid]
		if int(r["team"]) == Team.ALPHA:
			alpha_cnt += 1
		else:
			bravo_cnt += 1
	var team := Team.ALPHA if alpha_cnt <= bravo_cnt else Team.BRAVO
	_records[peer_id] = {
		"team": team,
		"kills": 0,
		"deaths": 0,
		"killstreak": 0,
		"score": 0, # Persistent across deaths (BOCW)
		"cooldowns": [0.0, 0.0, 0.0],
		"next_unlocks": [STREAK_COSTS[0], STREAK_COSTS[1], STREAK_COSTS[2]],
		"suppressed": false,
		"loadout": {"weapon_id": 1, "optic": 0, "muzzle": 0, "barrel": 0, "underbarrel": 0, "magazine": 0},
	}
	return team

func remove_player(peer_id: int) -> void:
	_records.erase(peer_id)

func get_player_team(peer_id: int) -> int:
	if _records.has(peer_id):
		return int(_records[peer_id]["team"])
	return Team.ALPHA

func set_player_loadout(peer_id: int, loadout: Dictionary) -> void:
	if not _records.has(peer_id):
		return
	_records[peer_id]["loadout"] = loadout.duplicate()
	_records[peer_id]["suppressed"] = (int(loadout.get("muzzle", 0)) == 1)

func on_player_fired(shooter_id: int, pos: Vector3) -> void:
	if not _records.has(shooter_id):
		return
	if bool(_records[shooter_id]["suppressed"]):
		return
	_radar_pings.append({
		"peer_id": shooter_id,
		"team": int(_records[shooter_id]["team"]),
		"pos": pos,
		"timer": GUNFIRE_PING_DURATION_SEC,
	})

func on_player_killed(killer_id: int, victim_id: int) -> void:
	if _records.has(victim_id):
		_records[victim_id]["deaths"] = int(_records[victim_id]["deaths"]) + 1
		_records[victim_id]["killstreak"] = 0 # Persistent score stays untouched!

	if _records.has(killer_id) and killer_id != victim_id:
		var kr: Dictionary = _records[killer_id]
		var streak := int(kr["killstreak"]) + 1
		kr["killstreak"] = streak
		kr["kills"] = int(kr["kills"]) + 1
		var bonus := 0
		if streak == 2: bonus = 50
		elif streak == 3: bonus = 100
		elif streak == 4: bonus = 150
		elif streak >= 5: bonus = 200
		kr["score"] = int(kr["score"]) + 50 + bonus
		if mode == Mode.TDM:
			var t_idx := int(kr["team"]) - 1
			if t_idx >= 0 and t_idx < 2:
				_team_scores[t_idx] += 1
				_check_victory()

func activate_scorestreak(peer_id: int, slot: int, target_pos: Vector3, players: Dictionary) -> bool:
	if slot < 0 or slot > 2 or not _records.has(peer_id):
		return false
	var rec: Dictionary = _records[peer_id]
	var cooldowns: Array = rec["cooldowns"]
	var unlocks: Array = rec["next_unlocks"]
	if int(rec["score"]) < int(unlocks[slot]) or float(cooldowns[slot]) > 0.0:
		return false

	cooldowns[slot] = STREAK_COOLDOWNS[slot]
	unlocks[slot] = int(unlocks[slot]) + STREAK_COSTS[slot]
	var team := int(rec["team"])
	var t_idx := 0 if team == Team.ALPHA else 1

	if slot == 0: # Spy Plane
		_spy_timers[t_idx] = maxf(_spy_timers[t_idx], STREAK_DURATIONS[0])
	elif slot == 1: # Counter-Spy Plane
		_counter_spy_timers[t_idx] = maxf(_counter_spy_timers[t_idx], STREAK_DURATIONS[1])
	elif slot == 2: # Artillery Strike
		var hits: Array = []
		for tid in players:
			var p: ServerPlayerController = players[tid]
			if not is_instance_valid(p) or not p.is_alive or not _records.has(tid):
				continue
			if int(_records[tid]["team"]) == team:
				continue
			var d := Vector2(p.global_position.x - target_pos.x, p.global_position.z - target_pos.z).length()
			if d <= ARTILLERY_RADIUS_M:
				var frac := 1.0 - (d / ARTILLERY_RADIUS_M)
				var dmg := lerpf(ARTILLERY_MIN_DMG, ARTILLERY_MAX_DMG, frac)
				hits.append({"target_id": int(tid), "damage": dmg, "pos": p.global_position})
		artillery_strike_triggered.emit(peer_id, hits)
	return true

func step(delta: float, players: Dictionary) -> void:
	if match_over or delta <= 0.0:
		return
	match_time_remaining = maxf(0.0, match_time_remaining - delta)
	for i in 2:
		_spy_timers[i] = maxf(0.0, _spy_timers[i] - delta)
		_counter_spy_timers[i] = maxf(0.0, _counter_spy_timers[i] - delta)

	for pid in _records:
		var cds: Array = _records[pid]["cooldowns"]
		for s in 3:
			cds[s] = maxf(0.0, float(cds[s]) - delta)

	for i in range(_radar_pings.size() - 1, -1, -1):
		_radar_pings[i]["timer"] = float(_radar_pings[i]["timer"]) - delta
		if float(_radar_pings[i]["timer"]) <= 0.0:
			_radar_pings.remove_at(i)

	if mode == Mode.DOMINATION:
		_update_domination(delta, players)
	elif mode == Mode.HARDPOINT:
		_update_hardpoint(delta, players)
	_check_victory()

func build_state_for_peer(peer_id: int, players: Dictionary) -> Dictionary:
	var rec: Dictionary = _records.get(peer_id, {"team": Team.ALPHA, "score": 0, "kills": 0, "deaths": 0, "cooldowns": [0.0, 0.0, 0.0], "next_unlocks": STREAK_COSTS})
	var my_team := int(rec["team"])
	var enemy_idx := 1 if my_team == Team.ALPHA else 0
	var my_idx := 0 if my_team == Team.ALPHA else 1
	var jammed := _counter_spy_timers[enemy_idx] > 0.0
	var spy_on := _spy_timers[my_idx] > 0.0

	var blips: Array = []
	if not jammed:
		for pid in players:
			var p: ServerPlayerController = players[pid]
			if not is_instance_valid(p) or not p.is_alive or not _records.has(pid):
				continue
			var pt := int(_records[pid]["team"])
			if pt == my_team:
				blips.append({"id": int(pid), "pos": p.global_position, "yaw": p.rotation.y, "friendly": true, "ping": false})
			elif spy_on:
				blips.append({"id": int(pid), "pos": p.global_position, "yaw": p.rotation.y, "friendly": false, "ping": false})
		if not spy_on:
			for ping in _radar_pings:
				if int(ping["team"]) != my_team:
					blips.append({"id": int(ping["peer_id"]), "pos": ping["pos"], "yaw": 0.0, "friendly": false, "ping": true})

	var obj_list: Array = []
	for obj in _objectives:
		obj_list.append({
			"label": obj["label"],
			"pos": obj["pos"],
			"owner": obj["owner"],
			"progress": obj["progress"],
			"contested": obj["contested"],
			"active": obj["active"],
		})

	return {
		"mode": get_mode_label(),
		"alpha_score": _team_scores[0],
		"bravo_score": _team_scores[1],
		"score_limit": score_limit,
		"time_left": match_time_remaining,
		"team": my_team,
		"score": int(rec["score"]),
		"kills": int(rec["kills"]),
		"deaths": int(rec["deaths"]),
		"streak_cooldowns": rec["cooldowns"].duplicate(),
		"streak_unlocks": rec["next_unlocks"].duplicate(),
		"streak_costs": STREAK_COSTS.duplicate(),
		"minimap_jammed": jammed,
		"spy_plane_active": spy_on,
		"blips": blips,
		"objectives": obj_list,
		"match_over": match_over,
		"winning_team": winning_team,
	}

func _update_domination(delta: float, players: Dictionary) -> void:
	for obj in _objectives:
		var alpha_in: Array[int] = []
		var bravo_in: Array[int] = []
		for pid in players:
			var p: ServerPlayerController = players[pid]
			if not is_instance_valid(p) or not p.is_alive or not _records.has(pid):
				continue
			var d := Vector2(p.global_position.x - obj["pos"].x, p.global_position.z - obj["pos"].z).length()
			if d <= float(obj["radius"]):
				if int(_records[pid]["team"]) == Team.ALPHA:
					alpha_in.append(int(pid))
				else:
					bravo_in.append(int(pid))

		if not alpha_in.is_empty() and not bravo_in.is_empty():
			obj["contested"] = true
			continue
		obj["contested"] = false
		if alpha_in.is_empty() and bravo_in.is_empty():
			continue

		var cap_team := Team.ALPHA if not alpha_in.is_empty() else Team.BRAVO
		if int(obj["owner"]) == cap_team:
			obj["capturing_team"] = Team.NONE
			obj["progress"] = 1.0
			continue
		if int(obj["capturing_team"]) != cap_team:
			obj["capturing_team"] = cap_team
			obj["progress"] = 0.0
		obj["progress"] = minf(1.0, float(obj["progress"]) + delta / CAPTURE_DURATION_SEC)
		if float(obj["progress"]) >= 1.0:
			obj["owner"] = cap_team
			obj["capturing_team"] = Team.NONE
			for pid in (alpha_in if cap_team == Team.ALPHA else bravo_in):
				if _records.has(pid):
					_records[pid]["score"] = int(_records[pid]["score"]) + 200

	_dom_tick_timer += delta
	while _dom_tick_timer >= DOMINATION_TICK_SEC:
		_dom_tick_timer -= DOMINATION_TICK_SEC
		for obj in _objectives:
			var ow := int(obj["owner"])
			if ow == Team.ALPHA:
				_team_scores[0] += 1
			elif ow == Team.BRAVO:
				_team_scores[1] += 1

func _update_hardpoint(delta: float, players: Dictionary) -> void:
	if _objectives.is_empty():
		return
	_hp_rotate_timer -= delta
	if _hp_rotate_timer <= 0.0:
		_hp_rotate_timer = HARDPOINT_ROTATE_SEC
		_objectives[_active_hp_idx]["active"] = false
		_objectives[_active_hp_idx]["owner"] = Team.NONE
		_objectives[_active_hp_idx]["contested"] = false
		_active_hp_idx = (_active_hp_idx + 1) % _objectives.size()
		_objectives[_active_hp_idx]["active"] = true

	var hp_obj: Dictionary = _objectives[_active_hp_idx]
	var has_a := false
	var has_b := false
	for pid in players:
		var p: ServerPlayerController = players[pid]
		if not is_instance_valid(p) or not p.is_alive or not _records.has(pid):
			continue
		var d := Vector2(p.global_position.x - hp_obj["pos"].x, p.global_position.z - hp_obj["pos"].z).length()
		if d <= float(hp_obj["radius"]):
			if int(_records[pid]["team"]) == Team.ALPHA:
				has_a = true
			else:
				has_b = true
	if has_a and has_b:
		hp_obj["contested"] = true
		return
	hp_obj["contested"] = false
	if has_a or has_b:
		hp_obj["owner"] = Team.ALPHA if has_a else Team.BRAVO
		_hp_score_timer += delta
		while _hp_score_timer >= 1.0:
			_hp_score_timer -= 1.0
			_team_scores[0 if has_a else 1] += 1
	else:
		hp_obj["owner"] = Team.NONE

func _check_victory() -> void:
	if _team_scores[0] >= score_limit:
		match_over = true
		winning_team = Team.ALPHA
	elif _team_scores[1] >= score_limit:
		match_over = true
		winning_team = Team.BRAVO
	elif match_time_remaining <= 0.0:
		match_over = true
		winning_team = Team.ALPHA if _team_scores[0] > _team_scores[1] else (Team.BRAVO if _team_scores[1] > _team_scores[0] else Team.NONE)

func _extract_objectives(map_root: Node3D) -> void:
	_objectives.clear()
	if not map_root:
		return
	var obj_group := map_root.get_node_or_null("Objectives")
	if not obj_group:
		return
	var labels := ["A", "B", "C", "D"]
	var idx := 0
	for child in obj_group.get_children():
		if child is Node3D:
			var label := labels[idx] if idx < labels.size() else str(idx + 1)
			_objectives.append({
				"label": label,
				"pos": Vector3(child.global_position.x, 0.0, child.global_position.z),
				"radius": 4.5,
				"owner": Team.NONE,
				"capturing_team": Team.NONE,
				"progress": 0.0,
				"contested": false,
				"active": (mode == Mode.DOMINATION) or (mode == Mode.HARDPOINT and idx == 0),
			})
			idx += 1
