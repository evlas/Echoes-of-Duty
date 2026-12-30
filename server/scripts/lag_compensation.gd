class_name ServerLagCompensation
extends Node

# Circular hitbox history (~266 ms total, max rewind clamped to 12 ticks = 200 ms at 60 Hz).
const HISTORY_TICKS: int = 16
const MAX_REWIND_TICKS: int = 12

# peer_id -> { "samples": Array[Dictionary], "head": int, "count": int }
var _histories: Dictionary = {}

func record_tick(tick: int, players: Dictionary) -> void:
	for peer_id in players:
		var player: Node3D = players[peer_id]
		if not is_instance_valid(player):
			continue
		if not _histories.has(peer_id):
			var arr: Array[Dictionary] = []
			arr.resize(HISTORY_TICKS)
			for i in HISTORY_TICKS:
				arr[i] = {}
			_histories[peer_id] = {"samples": arr, "head": 0, "count": 0}

		var h: Dictionary = _histories[peer_id]
		var samples: Array[Dictionary] = h["samples"]
		var stance_val: int = player.get_stance() if player.has_method("get_stance") else 0
		var sample := {
			"tick": tick,
			"position": player.global_position,
			"yaw": player.rotation.y,
			"stance": stance_val,
			"alive": bool(player.get("is_alive")),
		}

		var count: int = int(h["count"])
		var head: int = int(h["head"])
		if count < HISTORY_TICKS:
			samples[(head + count) % HISTORY_TICKS] = sample
			h["count"] = count + 1
		else:
			samples[head] = sample
			h["head"] = (head + 1) % HISTORY_TICKS

func remove_peer(peer_id: int) -> void:
	_histories.erase(peer_id)

# Temporarily rewinds all players' hitboxes to target_tick (clamped to max 200 ms).
# Returns a dictionary of saved present transforms to pass into restore_players().
func rewind_players_to_tick(target_tick: int, current_tick: int, players: Dictionary) -> Dictionary:
	var min_tick := maxi(0, current_tick - MAX_REWIND_TICKS)
	var clamped_tick := clampi(target_tick, min_tick, current_tick)
	var saved: Dictionary = {}

	for peer_id in players:
		var player: Node3D = players[peer_id]
		if not is_instance_valid(player) or not bool(player.get("is_alive")):
			continue
		saved[peer_id] = {
			"position": player.global_position,
			"yaw": player.rotation.y,
			"stance": player.get_stance() if player.has_method("get_stance") else 0,
		}
		var sample := _sample_peer(peer_id, clamped_tick)
		if not sample.is_empty():
			player.global_position = sample["position"]
			player.rotation.y = float(sample["yaw"])
			var rig = player.get("_hitbox_rig")
			if rig:
				rig.set_stance(int(sample["stance"]))
				rig.force_update_transform()

	return saved

func restore_players(saved_state: Dictionary, players: Dictionary) -> void:
	for peer_id in saved_state:
		if not players.has(peer_id):
			continue
		var player: Node3D = players[peer_id]
		if not is_instance_valid(player):
			continue
		var st: Dictionary = saved_state[peer_id]
		player.global_position = st["position"]
		player.rotation.y = float(st["yaw"])
		var rig = player.get("_hitbox_rig")
		if rig:
			rig.set_stance(int(st["stance"]))

func _sample_peer(peer_id: int, target_tick: int) -> Dictionary:
	if not _histories.has(peer_id):
		return {}
	var h: Dictionary = _histories[peer_id]
	var count: int = int(h["count"])
	if count == 0:
		return {}
	var head: int = int(h["head"])
	var samples: Array[Dictionary] = h["samples"]

	var oldest: Dictionary = samples[head]
	var newest: Dictionary = samples[(head + count - 1) % HISTORY_TICKS]
	if target_tick <= int(oldest["tick"]):
		return oldest
	if target_tick >= int(newest["tick"]):
		return newest

	for i in range(count - 1):
		var a: Dictionary = samples[(head + i) % HISTORY_TICKS]
		var b: Dictionary = samples[(head + i + 1) % HISTORY_TICKS]
		var ta: int = int(a["tick"])
		var tb: int = int(b["tick"])
		if target_tick == ta:
			return a
		if target_tick == tb:
			return b
		if target_tick > ta and target_tick < tb:
			var t := float(target_tick - ta) / float(tb - ta)
			return {
				"tick": target_tick,
				"position": (a["position"] as Vector3).lerp(b["position"], t),
				"yaw": lerp_angle(float(a["yaw"]), float(b["yaw"]), t),
				"stance": int(a["stance"]) if t < 0.5 else int(b["stance"]),
				"alive": bool(a["alive"]) and bool(b["alive"]),
			}
	return newest
