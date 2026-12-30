# Echoes of Duty

[English](README.md) | [Italiano](README.it.md)

Cross-platform 3D tactical FPS monorepo (Linux, Windows, macOS) built on **Godot 4.8**, **Jolt Physics**, and a shared deterministic **C++20 GDExtension** core.

---

## Monorepo Layout

| Directory | Purpose |
| --- | --- |
| `shared/` | OS-independent C++20 core (`eod::shared_core`) and GDExtension bindings: fixed 60 Hz constants, 6 shared collision layers, wire-serialized network packets, `WeaponData`, `MovementProfile`, hybrid ballistics, deterministic character controller, and 8-capsule anatomical hitboxes. |
| `server/` | Autonomous headless dedicated server (Dummy video/audio drivers), isolated multi-room Jolt worlds (`SubViewport`), lag compensation (~200 ms rewind), map checksum validation, `NavigationServer3D` tactical bots & wave mode, and collision-only `server/maps/`. |
| `client/` | Autonomous Forward+ graphical client (Vulkan on Linux/Windows, Metal on macOS), dual-camera procedural FPS viewmodel, prediction & reconciliation, layered 3D positional audio, VFX object pooling, scalable presets, and profiling overlay. |
| `maps_src/` | Single source of truth (`maps_src/<map_name>/map.json`) defining geometry, surface materials, spawns, objectives, triggers, NavMesh, and client-only visual settings. |
| `tools/` | Automated map synchronization & verification pipeline (`sync_maps.py`, `godot_map_exporter.gd`) using Python 3 stdlib only (no global `pip` or `sudo`). |

---

## Key Implemented Systems

### 1. Shared Deterministic Core (`shared/`)
- Fixed **60 Hz** simulation tick rate decoupled from client render FPS, identical gravity (`9.8 m/s²`), and 6 identical collision layers (`World`, `PlayerBody`, `Hitboxes`, `Viewmodel`, `Projectiles`, `Triggers`).
- Little-endian serializable network packets with strict finite/range checks:
  - `InputFrame` (28 B), `PlayerStateSnapshot` (38 B), `FireEventPacket` (44 B), `HitConfirmPacket` (52 B), `MapHandshakePacket` (48 B), and `SyntheticEntityState` (24 B).
- Shared `WeaponData` and `MovementProfile` exposed to both C++ and GDScript via GDExtension.

### 2. First-Person Character Controller
- Grounded responsive acceleration/deceleration with **Walk**, **Tactical Walk**, **Sprint**, **Tactical Sprint**, **Crouch**, and **Slide** (velocity decay curve and smooth capsule resize with ceiling anti-penetration).
- Light air-strafe control, coyote time for jumping, and automatic dual-raycast **Mantle/Vault**.
- High-FPS visual interpolation decoupled from the 60 Hz physics tick, driving `state_changed`, `landed`, and `slide_started` signals.
- Identical physics step executed on both `client/` prediction and `server/` authority.

### 3. Dual-Camera FPS & Procedural Viewmodel (`client/`)
- Independent World FOV (`95°`) and Viewmodel FOV (`70°`) via dedicated layer/camera setup with Reverse-Z shader support to eliminate wall clipping.
- Frame-rate-independent spring-damper solver running in `_process()` for weapon sway, state-linked head/weapon bobbing, visual recoil (Z kickback, pitch, roll), ADS transition, damage flinch, and camera recoil pattern recovery.

### 4. Hybrid Ballistics, Multi-Zone Hitboxes & Ragdolls
- Under `hitscan_threshold_m` (e.g., 25 m): allocation-free instant raycasts; beyond threshold: pooled physical projectiles with gravity drop and quadratic drag.
- Material wallbang penetration (`wood`, `sheet_metal`, `concrete`) driven by shared `metadata/surface_material` reducing residual damage and velocity by measured wall thickness.
- Canonical 8-capsule anatomical hierarchy (`Head`, `Torso`, `Stomach`, `Arms`, `Legs`) synced between server and client.
- Authoritative `HitConfirmPacket` (normal, headshot, kill, armor break, wallbang, hit direction) driving differentiated HUD hitmarkers, directional damage indicators, suppression vignette, and clean transition from active capsule to **Jolt `RigidBody3D` ragdoll** with directional death impulse.

### 5. Authoritative UDP/ENet Networking (60 Hz)
- **Client**: fixed 128-slot circular `InputFrame` buffer, Client-Side Prediction & Server Reconciliation replay, 2-tick delayed remote entity interpolation, and UDP RTT ping/jitter telemetry.
- **Server**: isolated multi-room `SubViewport` worlds (`own_world_3d = true`), ~200 ms circular hitbox history for **Lag Compensation** rewind during hit validation, and strict RPC parity across 10 synchronized RPCs.

### 6. Automated Map Sync Pipeline & Handshake Checksum
- `tools/sync_maps.py` exports `server/maps/<name>/` (collision-only, spawns, objectives, triggers, NavMesh — zero graphics/audio) and `client/maps/<name>/` (1:1 collision + PBR materials, occluders, skybox, fog, `LightmapGI`, `ReflectionProbe`) from `maps_src/<name>/map.json`.
- Deterministic SHA-256 collision checksum (ignoring client-only `visual` properties) verified on connection via `submit_map_handshake` / `receive_handshake_result`. Mismatched clients are explicitly rejected and disconnected with both expected and received checksums.

### 7. Tactical Bots & Wave Mode (`server/`)
- Modular server-authoritative FSM navigating via `NavigationServer3D` on the NavMesh from `server/maps/`:
  - **Patrol / Objective**: cycles through map waypoints and objectives.
  - **Alert / Investigate**: dynamic hearing radii (crouch/walk/sprint footsteps, suppressed/loud gunshots, amplified in alert state).
  - **Combat**: raycast LOS verification, controlled burst fire with deterministic dispersion, and low-HP cover evaluation (`SeekCover` → `CrouchCover`).
  - **Melee / Zombie Variant**: golden-angle swarm ring offsets plus inverse-distance separation so groups surround without stacking.
- **Wave Director**: escalating waves with intermissions, concurrent bot caps, and melee/zombie spawns starting on wave 2.
- Clients receive only **synthetic entity states** (position, yaw, stance, animation state, entity kind, alive flag) plus wave HUD status.

### 8. Layered 3D Audio, GPU Optimization & Profiling (`client/`)
- Optimized bus topology (`Master` limiter, `Weapons` compressor, `WeaponsMech` HPF, `WeaponsReverb` dynamic reverb, `SFXOccluded` dynamic LPF, `Casings` HPF) with optional Steam Audio GDExtension detection and native fallback.
- Dynamic indoor/outdoor reverb probing (6-ray enclosure check at 10 Hz), material-weighted wall audio occlusion, and pooled shell casing bounce clinks.
- Full zero-allocation object pooling for `Trail3D` tracers, impact decals, material particles, shadowless muzzle flash lights/quads, and bouncing brass casings.
- Scalable presets (`LOW`, `MEDIUM`, `HIGH`, `ULTRA`) controlling FSR upscaling, AA, occlusion culling, VRAM mip bias/anisotropy, shadow atlas resolution, SSAO, SSIL, and volumetric fog.
- Optional **Profiling Overlay (`F3`)** with live `[PASS]` / `[WARN]` / `[FAIL]` checklist: FPS, 1% low / p99 frametime, `physics_ms`, draw calls, VRAM vs preset budget, UDP ping/jitter, audio backend, and indoor/outdoor reverb percentage.

---

## Quickstart

Detailed instructions for Linux, Windows, and macOS are available in [BUILD.md](BUILD.md).

### 1. Build & Test C++ Core (Offline)
```bash
# Shared core
cmake --preset core-test -S shared
cmake --build shared/build/core-test
ctest --test-dir shared/build/core-test --output-on-failure

# Dedicated server core
cmake --preset linux-core-test -S server
cmake --build server/build/linux-core-test
ctest --test-dir server/build/linux-core-test --output-on-failure

# Client core
cmake --preset linux-core-test -S client
cmake --build client/build/linux-core-test
ctest --test-dir client/build/linux-core-test --output-on-failure
```

### 2. Sync & Verify Maps
```bash
python3 tools/sync_maps.py
python3 tools/sync_maps.py --verify
```
Also exposed as CMake targets (`sync_maps`, `verify_maps`) and inside Godot Editor via `tools/godot_map_exporter.gd`.

### 3. Build GDExtension Libraries
Provide a local `godot-cpp` checkout via `-DEOD_GODOT_CPP_DIR=/path/to/godot-cpp` (or place it in `third_party/godot-cpp`, which is gitignored):
```bash
cmake --preset linux-debug -S server && cmake --build server/build/linux-debug
cmake --preset linux-debug -S client && cmake --build client/build/linux-debug
```

### 4. Run with Godot
```bash
# Headless dedicated server
godot --path server --headless -- --port=27015 --map=test_arena --waves=true

# Forward+ client
godot --path client
```

---

## Default Controls

| Key / Input | Action |
| --- | --- |
| `WASD` | Move |
| `Shift` | Sprint |
| `X` | Tactical Sprint |
| `Alt` | Tactical Walk |
| `C` | Crouch / Slide (from sprint) |
| `Space` | Jump (with coyote time) |
| `LMB` / `RMB` | Fire / Aim Down Sights (ADS) |
| `F3` | Toggle Profiling Overlay & Checklist |
| `F5` | Cycle Graphics Preset (`LOW` → `MEDIUM` → `HIGH` → `ULTRA`) |

---

## Repository Status Notes
- The offline C++20 core targets and unit tests (`shared`, `server`, `client`) compile cleanly with zero warnings and pass CTest.
- GDExtension Linux shared libraries can be built locally against `godot-cpp` (branch `4.5` is the highest release branch available on upstream `godotengine/godot-cpp`). Exporting standalone Godot executables requires installing the Godot editor and export templates.
