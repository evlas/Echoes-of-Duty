#!/usr/bin/env python3
"""
Automated map synchronization pipeline for Echoes of Duty.

Reads canonical map source definitions from maps_src/<map_name>/map.json and exports:
  - server/maps/<map_name>/<map_name>.tscn       (collision-only, spawns, objectives, triggers, NavMesh; ZERO graphics/audio)
  - server/maps/<map_name>/map_manifest.json
  - client/maps/<map_name>/<map_name>_visual.tscn (1:1 collision + PBR materials, skybox, fog, LightmapGI, ReflectionProbes)
  - client/maps/<map_name>/map_manifest.json

Computes a deterministic SHA-256 checksum strictly over physical/logic geometry so client and
server reject mismatched map versions during the connection handshake.

Usage:
  python3 tools/sync_maps.py
  python3 tools/sync_maps.py --map test_arena
  python3 tools/sync_maps.py --verify
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import sys
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent
MAPS_SRC_DIR = REPO_ROOT / "maps_src"
SERVER_MAPS_DIR = REPO_ROOT / "server" / "maps"
CLIENT_MAPS_DIR = REPO_ROOT / "client" / "maps"

MAP_NAME_RE = re.compile(r"^[A-Za-z0-9_-]+$")
FORBIDDEN_SERVER_TOKENS = (
    "MeshInstance3D",
    "ext_resource",
    "StandardMaterial3D",
    "ShaderMaterial",
    "Shader",
    "Texture2D",
    "DirectionalLight3D",
    "OmniLight3D",
    "SpotLight3D",
    "WorldEnvironment",
    "Camera3D",
    "AudioStreamPlayer",
    "LightmapGI",
    "ReflectionProbe",
    "OccluderInstance3D",
)


def q(value: float, digits: int = 4) -> float:
    rounded = round(float(value), digits)
    return 0.0 if rounded == -0.0 else rounded


def q_vec(values: list[float], digits: int = 4) -> list[float]:
    return [q(v, digits) for v in values]


def fmt_num(value: float) -> str:
    val = q(value, 6)
    if abs(val - round(val)) < 1e-6:
        return str(int(round(val)))
    return f"{val:.6f}".rstrip("0").rstrip(".")


def fmt_vec3(v: list[float]) -> str:
    return f"Vector3({fmt_num(v[0])}, {fmt_num(v[1])}, {fmt_num(v[2])})"


def fmt_color(c: list[float]) -> str:
    return f"Color({fmt_num(c[0])}, {fmt_num(c[1])}, {fmt_num(c[2])}, {fmt_num(c[3])})"


def fmt_transform_yaw(pos: list[float], yaw_deg: float) -> str:
    rad = math.radians(float(yaw_deg))
    c = math.cos(rad)
    s = math.sin(rad)
    if abs(c) < 1e-6:
        c = 0.0
    if abs(s) < 1e-6:
        s = 0.0
    # Godot Basis columns: X=(c, 0, -s), Y=(0, 1, 0), Z=(s, 0, c)
    # Transform3D stores row-major 3x3 basis entries then origin.
    return (
        f"Transform3D({fmt_num(c)}, 0, {fmt_num(s)}, "
        f"0, 1, 0, "
        f"{fmt_num(-s)}, 0, {fmt_num(c)}, "
        f"{fmt_num(pos[0])}, {fmt_num(pos[1])}, {fmt_num(pos[2])})"
    )


def fmt_transform_basis(basis: list[float], pos: list[float]) -> str:
    b_str = ", ".join(fmt_num(x) for x in basis)
    return f"Transform3D({b_str}, {fmt_num(pos[0])}, {fmt_num(pos[1])}, {fmt_num(pos[2])})"


def validate_map_data(data: dict[str, Any], source_path: Path) -> str:
    map_name = str(data.get("map_name", ""))
    if not map_name or not MAP_NAME_RE.match(map_name):
        raise ValueError(f"{source_path}: invalid map_name '{map_name}'")
    if not isinstance(data.get("map_version"), int) or data["map_version"] < 1:
        raise ValueError(f"{source_path}: map_version must be an integer >= 1")
    for key in ("colliders", "spawns", "navmesh"):
        if key not in data:
            raise ValueError(f"{source_path}: missing required field '{key}'")
    return map_name


def compute_collision_checksum(data: dict[str, Any]) -> str:
    """Deterministic SHA-256 strictly over physical/logic geometry (ignores client 'visual')."""
    colliders_canon = []
    for c in sorted(data.get("colliders", []), key=lambda item: item["name"]):
        colliders_canon.append({
            "name": str(c["name"]),
            "shape": str(c.get("shape", "box")),
            "position": q_vec(c["position"]),
            "rotation_deg": q_vec(c.get("rotation_deg", [0.0, 0.0, 0.0])),
            "size": q_vec(c["size"]),
            "collision_layer": int(c.get("collision_layer", 1)),
            "collision_mask": int(c.get("collision_mask", 0)),
            "surface_material": str(c.get("surface_material", "concrete")),
        })

    objectives_canon = []
    for o in sorted(data.get("objectives", []), key=lambda item: item["name"]):
        objectives_canon.append({
            "name": str(o["name"]),
            "objective_id": str(o.get("objective_id", o["name"])),
            "shape": str(o.get("shape", "box")),
            "position": q_vec(o["position"]),
            "size": q_vec(o["size"]),
            "collision_layer": int(o.get("collision_layer", 32)),
            "collision_mask": int(o.get("collision_mask", 2)),
        })

    triggers_canon = []
    for t in sorted(data.get("triggers", []), key=lambda item: item["name"]):
        triggers_canon.append({
            "name": str(t["name"]),
            "trigger_type": str(t.get("trigger_type", "generic")),
            "shape": str(t.get("shape", "box")),
            "position": q_vec(t["position"]),
            "size": q_vec(t["size"]),
            "collision_layer": int(t.get("collision_layer", 32)),
            "collision_mask": int(t.get("collision_mask", 2)),
        })

    spawns_canon = []
    for s in sorted(data.get("spawns", []), key=lambda item: (item["team"], item["name"])):
        spawns_canon.append({
            "team": str(s["team"]),
            "name": str(s["name"]),
            "position": q_vec(s["position"]),
            "rotation_y_deg": q(s.get("rotation_y_deg", 0.0)),
        })

    nav = data.get("navmesh", {})
    nav_canon = {
        "vertices": [q_vec(v) for v in nav.get("vertices", [])],
        "polygons": [[int(idx) for idx in poly] for poly in nav.get("polygons", [])],
        "agent_height": q(nav.get("agent_height", 1.8)),
        "agent_radius": q(nav.get("agent_radius", 0.4)),
        "agent_max_climb": q(nav.get("agent_max_climb", 0.35)),
        "agent_max_slope": q(nav.get("agent_max_slope", 46.0)),
    }

    canonical_payload = {
        "map_name": str(data["map_name"]),
        "map_version": int(data["map_version"]),
        "colliders": colliders_canon,
        "objectives": objectives_canon,
        "triggers": triggers_canon,
        "spawns": spawns_canon,
        "navmesh": nav_canon,
    }
    encoded = json.dumps(canonical_payload, sort_keys=True, separators=(",", ":")).encode("utf-8")
    return hashlib.sha256(encoded).hexdigest()


def build_manifest(data: dict[str, Any], checksum_hex: str, role: str) -> dict[str, Any]:
    return {
        "map_name": str(data["map_name"]),
        "map_version": int(data["map_version"]),
        "role": role,
        "collision_checksum": checksum_hex,
        "collision_checksum_u64_hex": checksum_hex[:16],
        "collider_count": len(data.get("colliders", [])),
        "objective_count": len(data.get("objectives", [])),
        "trigger_count": len(data.get("triggers", [])),
        "spawn_count": len(data.get("spawns", [])),
    }


def sanitize_id(name: str) -> str:
    return re.sub(r"[^A-Za-z0-9_]", "_", name).lower()


def generate_server_scene(data: dict[str, Any], checksum_hex: str) -> str:
    lines: list[str] = [
        "[gd_scene format=3]",
        "",
        "; AUTO-GENERATED by tools/sync_maps.py — DO NOT EDIT MANUALLY.",
        "; Headless collision-only map. Zero graphics, textures, lights, or audio.",
        "",
    ]

    # Sub-resources: BoxShape3D for colliders, objectives, triggers, and NavigationMesh.
    for c in data.get("colliders", []):
        sid = f"BoxShape3D_{sanitize_id(c['name'])}"
        lines.append(f'[sub_resource type="BoxShape3D" id="{sid}"]')
        lines.append(f"size = {fmt_vec3(c['size'])}")
        lines.append("")

    for o in data.get("objectives", []):
        sid = f"BoxShape3D_{sanitize_id(o['name'])}"
        lines.append(f'[sub_resource type="BoxShape3D" id="{sid}"]')
        lines.append(f"size = {fmt_vec3(o['size'])}")
        lines.append("")

    for t in data.get("triggers", []):
        sid = f"BoxShape3D_{sanitize_id(t['name'])}"
        lines.append(f'[sub_resource type="BoxShape3D" id="{sid}"]')
        lines.append(f"size = {fmt_vec3(t['size'])}")
        lines.append("")

    nav = data["navmesh"]
    flat_verts = ", ".join(
        f"{fmt_num(v[0])}, {fmt_num(v[1])}, {fmt_num(v[2])}" for v in nav["vertices"]
    )
    poly_items = ", ".join(
        f"PackedInt32Array({', '.join(str(int(i)) for i in poly)})" for poly in nav["polygons"]
    )
    lines.extend([
        '[sub_resource type="NavigationMesh" id="NavigationMesh_arena"]',
        f"vertices = PackedVector3Array({flat_verts})",
        f"polygons = [{poly_items}]",
        f"agent_height = {fmt_num(nav.get('agent_height', 1.8))}",
        f"agent_radius = {fmt_num(nav.get('agent_radius', 0.4))}",
        f"agent_max_climb = {fmt_num(nav.get('agent_max_climb', 0.35))}",
        f"agent_max_slope = {fmt_num(nav.get('agent_max_slope', 46.0))}",
        "",
    ])

    root_name = "".join(part.capitalize() for part in data["map_name"].split("_")) + "Collision"
    lines.extend([
        f'[node name="{root_name}" type="Node3D"]',
        f'metadata/map_name = "{data["map_name"]}"',
        f'metadata/map_version = {int(data["map_version"])}',
        f'metadata/collision_checksum = "{checksum_hex}"',
        "",
    ])

    for c in data.get("colliders", []):
        cname = c["name"]
        sid = f"BoxShape3D_{sanitize_id(cname)}"
        yaw = c.get("rotation_deg", [0.0, 0.0, 0.0])[1]
        lines.extend([
            f'[node name="{cname}" type="StaticBody3D" parent="."]',
            f"transform = {fmt_transform_yaw(c['position'], yaw)}",
            f"collision_layer = {int(c.get('collision_layer', 1))}",
            f"collision_mask = {int(c.get('collision_mask', 0))}",
            f'metadata/surface_material = "{c.get("surface_material", "concrete")}"',
            "",
            f'[node name="CollisionShape3D" type="CollisionShape3D" parent="{cname}"]',
            f'shape = SubResource("{sid}")',
            "",
        ])

    objectives = data.get("objectives", [])
    if objectives:
        lines.extend(['[node name="Objectives" type="Node3D" parent="."]', ""])
        for o in objectives:
            oname = o["name"]
            sid = f"BoxShape3D_{sanitize_id(oname)}"
            lines.extend([
                f'[node name="{oname}" type="Area3D" parent="Objectives"]',
                f"transform = {fmt_transform_yaw(o['position'], 0.0)}",
                f"collision_layer = {int(o.get('collision_layer', 32))}",
                f"collision_mask = {int(o.get('collision_mask', 2))}",
                f'metadata/objective_id = "{o.get("objective_id", oname)}"',
                "",
                f'[node name="CollisionShape3D" type="CollisionShape3D" parent="Objectives/{oname}"]',
                f'shape = SubResource("{sid}")',
                "",
            ])

    triggers = data.get("triggers", [])
    if triggers:
        lines.extend(['[node name="Triggers" type="Node3D" parent="."]', ""])
        for t in triggers:
            tname = t["name"]
            sid = f"BoxShape3D_{sanitize_id(tname)}"
            lines.extend([
                f'[node name="{tname}" type="Area3D" parent="Triggers"]',
                f"transform = {fmt_transform_yaw(t['position'], 0.0)}",
                f"collision_layer = {int(t.get('collision_layer', 32))}",
                f"collision_mask = {int(t.get('collision_mask', 2))}",
                f'metadata/trigger_type = "{t.get("trigger_type", "generic")}"',
                "",
                f'[node name="CollisionShape3D" type="CollisionShape3D" parent="Triggers/{tname}"]',
                f'shape = SubResource("{sid}")',
                "",
            ])

    lines.extend([
        '[node name="NavigationRegion3D" type="NavigationRegion3D" parent="."]',
        'navigation_mesh = SubResource("NavigationMesh_arena")',
        "",
    ])

    teams: dict[str, list[dict[str, Any]]] = {}
    for s in data.get("spawns", []):
        teams.setdefault(str(s["team"]), []).append(s)

    for team in sorted(teams.keys()):
        group_node = f"Spawn{team.capitalize()}"
        lines.extend([f'[node name="{group_node}" type="Node3D" parent="."]', ""])
        for s in teams[team]:
            lines.extend([
                f'[node name="{s["name"]}" type="Marker3D" parent="{group_node}"]',
                f"transform = {fmt_transform_yaw(s['position'], s.get('rotation_y_deg', 0.0))}",
                "",
            ])

    return "\n".join(lines)


def generate_client_scene(data: dict[str, Any], checksum_hex: str) -> str:
    visual = data.get("visual", {})
    materials: list[str] = []
    mat_to_id: dict[str, str] = {}
    for c in data.get("colliders", []):
        mpath = str(c.get("client_material", "res://assets/materials/concrete_tactical.tres"))
        if mpath not in mat_to_id:
            mid = f"{len(materials) + 1}_mat"
            mat_to_id[mpath] = mid
            materials.append(mpath)

    sub_res_lines: list[str] = []
    sky = visual.get("skybox", {})
    env = visual.get("environment", {})

    sub_res_lines.extend([
        '[sub_resource type="ProceduralSkyMaterial" id="ProceduralSkyMaterial_tactical"]',
        f"sky_top_color = {fmt_color(sky.get('sky_top_color', [0.28, 0.39, 0.56, 1.0]))}",
        f"sky_horizon_color = {fmt_color(sky.get('sky_horizon_color', [0.68, 0.72, 0.76, 1.0]))}",
        f"ground_bottom_color = {fmt_color(sky.get('ground_bottom_color', [0.18, 0.19, 0.21, 1.0]))}",
        "",
        '[sub_resource type="Sky" id="Sky_tactical"]',
        'sky_material = SubResource("ProceduralSkyMaterial_tactical")',
        "",
        '[sub_resource type="Environment" id="Environment_tactical"]',
        "background_mode = 2",
        'sky = SubResource("Sky_tactical")',
        f"tonemap_mode = {int(env.get('tonemap_mode', 3))}",
        f"tonemap_exposure = {fmt_num(env.get('tonemap_exposure', 1.0))}",
        f"ssao_enabled = {'true' if env.get('ssao_enabled', True) else 'false'}",
        f"ssao_radius = {fmt_num(env.get('ssao_radius', 1.2))}",
        f"ssao_intensity = {fmt_num(env.get('ssao_intensity', 1.4))}",
        f"glow_enabled = {'true' if env.get('glow_enabled', True) else 'false'}",
        f"glow_intensity = {fmt_num(env.get('glow_intensity', 0.35))}",
        f"fog_enabled = {'true' if env.get('fog_enabled', True) else 'false'}",
        f"fog_light_color = {fmt_color(env.get('fog_light_color', [0.72, 0.75, 0.79, 1.0]))}",
        f"fog_density = {fmt_num(env.get('fog_density', 0.0045))}",
        f"volumetric_fog_enabled = {'true' if env.get('volumetric_fog_enabled', True) else 'false'}",
        f"volumetric_fog_density = {fmt_num(env.get('volumetric_fog_density', 0.006))}",
        f"volumetric_fog_albedo = {fmt_color(env.get('volumetric_fog_albedo', [0.82, 0.84, 0.86, 1.0]))}",
        "",
    ])

    for c in data.get("colliders", []):
        slug = sanitize_id(c["name"])
        mpath = str(c.get("client_material", "res://assets/materials/concrete_tactical.tres"))
        mid = mat_to_id[mpath]
        sub_res_lines.extend([
            f'[sub_resource type="BoxShape3D" id="BoxShape3D_{slug}"]',
            f"size = {fmt_vec3(c['size'])}",
            "",
            f'[sub_resource type="BoxMesh" id="BoxMesh_{slug}"]',
            f'material = ExtResource("{mid}")',
            f"size = {fmt_vec3(c['size'])}",
            "",
        ])
        if c.get("occluder", False):
            sub_res_lines.extend([
                f'[sub_resource type="BoxOccluder3D" id="BoxOccluder3D_{slug}"]',
                f"size = {fmt_vec3(c['size'])}",
                "",
            ])

    for o in data.get("objectives", []):
        slug = sanitize_id(o["name"])
        sub_res_lines.extend([
            f'[sub_resource type="BoxShape3D" id="BoxShape3D_{slug}"]',
            f"size = {fmt_vec3(o['size'])}",
            "",
        ])

    for t in data.get("triggers", []):
        slug = sanitize_id(t["name"])
        sub_res_lines.extend([
            f'[sub_resource type="BoxShape3D" id="BoxShape3D_{slug}"]',
            f"size = {fmt_vec3(t['size'])}",
            "",
        ])

    lines: list[str] = [
        "[gd_scene format=3]",
        "",
        "; AUTO-GENERATED by tools/sync_maps.py — DO NOT EDIT MANUALLY.",
        "; Client visual map with 1:1 synchronized collision geometry.",
        "",
    ]

    for mpath in materials:
        mid = mat_to_id[mpath]
        lines.append(f'[ext_resource type="Material" path="{mpath}" id="{mid}"]')
    lines.append("")
    lines.extend(sub_res_lines)

    root_name = "".join(part.capitalize() for part in data["map_name"].split("_")) + "Visual"
    lines.extend([
        f'[node name="{root_name}" type="Node3D"]',
        f'metadata/map_name = "{data["map_name"]}"',
        f'metadata/map_version = {int(data["map_version"])}',
        f'metadata/collision_checksum = "{checksum_hex}"',
        "",
        '[node name="WorldEnvironment" type="WorldEnvironment" parent="."]',
        'environment = SubResource("Environment_tactical")',
        "",
    ])

    sun = visual.get("sun", {})
    sun_basis = sun.get("basis", [0.866025, -0.353553, 0.353553, 0.0, 0.707107, 0.707107, -0.5, -0.612372, 0.612372])
    sun_pos = sun.get("position", [0.0, 20.0, 0.0])
    lines.extend([
        '[node name="DirectionalLight3D" type="DirectionalLight3D" parent="."]',
        f"transform = {fmt_transform_basis(sun_basis, sun_pos)}",
        f"shadow_enabled = {'true' if sun.get('shadow_enabled', True) else 'false'}",
        f"directional_shadow_mode = {int(sun.get('directional_shadow_mode', 2))}",
        f"directional_shadow_max_distance = {fmt_num(sun.get('directional_shadow_max_distance', 120.0))}",
        "",
    ])

    lm = visual.get("lightmap_gi", {})
    if lm.get("enabled", True):
        lines.extend([
            '[node name="LightmapGI" type="LightmapGI" parent="."]',
            f"quality = {int(lm.get('quality', 2))}",
            f"interior = {'true' if lm.get('interior', False) else 'false'}",
            f"bounces = {int(lm.get('bounces', 3))}",
            "",
        ])

    for probe in visual.get("reflection_probes", []):
        pname = probe["name"]
        lines.extend([
            f'[node name="{pname}" type="ReflectionProbe" parent="."]',
            f"transform = {fmt_transform_yaw(probe['position'], 0.0)}",
            f"size = {fmt_vec3(probe['size'])}",
            f"intensity = {fmt_num(probe.get('intensity', 0.85))}",
            f"box_projection = {'true' if probe.get('box_projection', True) else 'false'}",
            "",
        ])

    for c in data.get("colliders", []):
        cname = c["name"]
        slug = sanitize_id(cname)
        yaw = c.get("rotation_deg", [0.0, 0.0, 0.0])[1]
        lines.extend([
            f'[node name="{cname}" type="StaticBody3D" parent="."]',
            f"transform = {fmt_transform_yaw(c['position'], yaw)}",
            f"collision_layer = {int(c.get('collision_layer', 1))}",
            f"collision_mask = {int(c.get('collision_mask', 0))}",
            f'metadata/surface_material = "{c.get("surface_material", "concrete")}"',
            "",
            f'[node name="CollisionShape3D" type="CollisionShape3D" parent="{cname}"]',
            f'shape = SubResource("BoxShape3D_{slug}")',
            "",
            f'[node name="MeshInstance3D" type="MeshInstance3D" parent="{cname}"]',
            f'mesh = SubResource("BoxMesh_{slug}")',
            "",
        ])
        if c.get("occluder", False):
            lines.extend([
                f'[node name="OccluderInstance3D" type="OccluderInstance3D" parent="{cname}"]',
                f'occluder = SubResource("BoxOccluder3D_{slug}")',
                "",
            ])

    objectives = data.get("objectives", [])
    if objectives:
        lines.extend(['[node name="Objectives" type="Node3D" parent="."]', ""])
        for o in objectives:
            oname = o["name"]
            slug = sanitize_id(oname)
            lines.extend([
                f'[node name="{oname}" type="Area3D" parent="Objectives"]',
                f"transform = {fmt_transform_yaw(o['position'], 0.0)}",
                f"collision_layer = {int(o.get('collision_layer', 32))}",
                f"collision_mask = {int(o.get('collision_mask', 2))}",
                f'metadata/objective_id = "{o.get("objective_id", oname)}"',
                "",
                f'[node name="CollisionShape3D" type="CollisionShape3D" parent="Objectives/{oname}"]',
                f'shape = SubResource("BoxShape3D_{slug}")',
                "",
            ])

    triggers = data.get("triggers", [])
    if triggers:
        lines.extend(['[node name="Triggers" type="Node3D" parent="."]', ""])
        for t in triggers:
            tname = t["name"]
            slug = sanitize_id(tname)
            lines.extend([
                f'[node name="{tname}" type="Area3D" parent="Triggers"]',
                f"transform = {fmt_transform_yaw(t['position'], 0.0)}",
                f"collision_layer = {int(t.get('collision_layer', 32))}",
                f"collision_mask = {int(t.get('collision_mask', 2))}",
                f'metadata/trigger_type = "{t.get("trigger_type", "generic")}"',
                "",
                f'[node name="CollisionShape3D" type="CollisionShape3D" parent="Triggers/{tname}"]',
                f'shape = SubResource("BoxShape3D_{slug}")',
                "",
            ])

    return "\n".join(lines)


def write_text(path: Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8", newline="\n")


def export_map(source_path: Path) -> str:
    data = json.loads(source_path.read_text(encoding="utf-8"))
    map_name = validate_map_data(data, source_path)
    checksum_hex = compute_collision_checksum(data)

    srv_dir = SERVER_MAPS_DIR / map_name
    cli_dir = CLIENT_MAPS_DIR / map_name

    write_text(srv_dir / f"{map_name}.tscn", generate_server_scene(data, checksum_hex))
    write_text(
        srv_dir / "map_manifest.json",
        json.dumps(build_manifest(data, checksum_hex, "server"), indent=2) + "\n",
    )

    write_text(cli_dir / f"{map_name}_visual.tscn", generate_client_scene(data, checksum_hex))
    write_text(
        cli_dir / "map_manifest.json",
        json.dumps(build_manifest(data, checksum_hex, "client"), indent=2) + "\n",
    )
    print(f"[SYNC OK] {map_name} v{data['map_version']} | checksum={checksum_hex[:16]}... ({checksum_hex})")
    return checksum_hex


def verify_map(source_path: Path) -> list[str]:
    errors: list[str] = []
    data = json.loads(source_path.read_text(encoding="utf-8"))
    map_name = validate_map_data(data, source_path)
    expected_checksum = compute_collision_checksum(data)
    expected_version = int(data["map_version"])

    srv_manifest_path = SERVER_MAPS_DIR / map_name / "map_manifest.json"
    cli_manifest_path = CLIENT_MAPS_DIR / map_name / "map_manifest.json"
    srv_scene_path = SERVER_MAPS_DIR / map_name / f"{map_name}.tscn"
    cli_scene_path = CLIENT_MAPS_DIR / map_name / f"{map_name}_visual.tscn"

    for label, path in (
        ("server manifest", srv_manifest_path),
        ("client manifest", cli_manifest_path),
        ("server scene", srv_scene_path),
        ("client scene", cli_scene_path),
    ):
        if not path.is_file():
            errors.append(f"[{map_name}] missing {label}: {path}")
            return errors

    srv_manifest = json.loads(srv_manifest_path.read_text(encoding="utf-8"))
    cli_manifest = json.loads(cli_manifest_path.read_text(encoding="utf-8"))

    for label, manifest in (("server", srv_manifest), ("client", cli_manifest)):
        if manifest.get("map_name") != map_name:
            errors.append(f"[{map_name}] {label} manifest map_name mismatch: {manifest.get('map_name')}")
        if manifest.get("map_version") != expected_version:
            errors.append(f"[{map_name}] {label} manifest map_version mismatch: {manifest.get('map_version')} != {expected_version}")
        if manifest.get("collision_checksum") != expected_checksum:
            errors.append(
                f"[{map_name}] {label} manifest checksum mismatch: {manifest.get('collision_checksum')} != {expected_checksum}"
            )

    srv_text = srv_scene_path.read_text(encoding="utf-8")
    cli_text = cli_scene_path.read_text(encoding="utf-8")
    expected_meta = f'metadata/collision_checksum = "{expected_checksum}"'
    if expected_meta not in srv_text:
        errors.append(f"[{map_name}] server scene missing or outdated metadata/collision_checksum")
    if expected_meta not in cli_text:
        errors.append(f"[{map_name}] client scene missing or outdated metadata/collision_checksum")

    # Enforce strict headless purity on server scene.
    non_comment_lines = [line for line in srv_text.splitlines() if not line.lstrip().startswith(";")]
    srv_body = "\n".join(non_comment_lines)
    for token in FORBIDDEN_SERVER_TOKENS:
        if token in srv_body:
            errors.append(f"[{map_name}] server scene violates headless purity (contains '{token}')")

    if not errors:
        print(f"[VERIFY OK] {map_name} v{expected_version} | checksum={expected_checksum[:16]}... | server pure")
    return errors


def discover_map_sources(only_map: str | None) -> list[Path]:
    if only_map:
        if not MAP_NAME_RE.match(only_map):
            raise ValueError(f"Invalid map name filter: {only_map}")
        target = MAPS_SRC_DIR / only_map / "map.json"
        if not target.is_file():
            raise FileNotFoundError(f"Source map not found: {target}")
        return [target]
    return sorted(MAPS_SRC_DIR.glob("*/map.json"))


def main() -> int:
    parser = argparse.ArgumentParser(description="Echoes of Duty server/client map synchronization tool")
    parser.add_argument("--map", dest="map_name", default=None, help="Sync or verify a single map name")
    parser.add_argument("--verify", action="store_true", help="Verify exported maps and checksums without modifying files")
    args = parser.parse_args()

    sources = discover_map_sources(args.map_name)
    if not sources:
        print(f"[ERROR] No map.json sources found under {MAPS_SRC_DIR}", file=sys.stderr)
        return 1

    if args.verify:
        all_errors: list[str] = []
        for src in sources:
            all_errors.extend(verify_map(src))
        if all_errors:
            for err in all_errors:
                print(f"[VERIFY FAIL] {err}", file=sys.stderr)
            return 1
        return 0

    for src in sources:
        export_map(src)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
