@tool
extends EditorScript

# Godot Editor integration wrapper around tools/sync_maps.py.
# Run inside Godot Editor via File -> Run to regenerate server/maps and client/maps
# from maps_src/<map_name>/map.json with synchronized SHA-256 collision checksums.

func _run() -> void:
	var project_root := ProjectSettings.globalize_path("res://").simplify_path()
	var repo_root := project_root.get_base_dir()
	var script_path := repo_root.path_join("tools/sync_maps.py")

	if not FileAccess.file_exists(script_path):
		push_error("[EOD MapExporter] Could not locate sync_maps.py at: %s" % script_path)
		return

	var python_bin := "python" if OS.get_name() == "Windows" else "python3"
	var output: Array = []
	var exit_code := OS.execute(python_bin, [script_path], output, true)
	for line in output:
		print("[EOD MapExporter] %s" % str(line).strip_edges())

	if exit_code != 0:
		push_error("[EOD MapExporter] Map sync failed (exit code %d)" % exit_code)
		return

	var verify_out: Array = []
	var verify_code := OS.execute(python_bin, [script_path, "--verify"], verify_out, true)
	for line in verify_out:
		print("[EOD MapExporter] %s" % str(line).strip_edges())

	if verify_code != 0:
		push_error("[EOD MapExporter] Map verification failed (exit code %d)" % verify_code)
		return

	print("[EOD MapExporter] Synchronized and verified server/maps and client/maps successfully.")
