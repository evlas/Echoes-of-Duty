# Echoes of Duty

[English](README.md) | [Italiano](README.it.md)

Monorepo FPS tattico 3D multipiattaforma (Linux, Windows, macOS) basato su **Godot 4.8**, **Jolt Physics** e libreria condivisa deterministica **C++20 GDExtension**.

---

## Struttura del Monorepo

| Directory | Scopo |
| --- | --- |
| `shared/` | Core C++20 OS-indipendente (`eod::shared_core`) e binding GDExtension: costanti fisse a 60 Hz, 6 layer di collisione identici, pacchetti di rete serializzabili, `WeaponData`, `MovementProfile`, balistica ibrida, character controller deterministico e hitbox anatomiche a 8 capsule. |
| `server/` | Dedicated server headless autonomo (driver video/audio Dummy), stanze Jolt isolate (`SubViewport`), lag compensation (rewind ~200 ms), verifica checksum mappa, bot tattici `NavigationServer3D` e modalità ondate, e mappe solo-collisione in `server/maps/`. |
| `client/` | Client grafico Forward+ autonomo (Vulkan su Linux/Windows, Metal su macOS), doppia camera FPS con viewmodel procedurale, prediction e reconciliation, audio 3D stratificato, object pooling VFX, preset grafici scalabili e overlay di profiling. |
| `maps_src/` | Unica sorgente di verità (`maps_src/<map_name>/map.json`) con geometrie, materiali di superficie, spawn, obiettivi, trigger, NavMesh e impostazioni visive esclusive del client. |
| `tools/` | Pipeline automatizzata di sincronizzazione e verifica mappe (`sync_maps.py`, `godot_map_exporter.gd`) in sola stdlib Python 3 (nessun `pip` o `sudo` globale). |

---

## Sistemi Principali Implementati

### 1. Core Deterministico Condiviso (`shared/`)
- Tick rate fisico fisso a **60 Hz** disaccoppiato dal frame rate di rendering, gravità identica (`9.8 m/s²`) e 6 layer di collisione allineati tra server e client (`World`, `PlayerBody`, `Hitboxes`, `Viewmodel`, `Projectiles`, `Triggers`).
- Pacchetti di rete serializzabili little-endian con validazione strict di finitezza e intervalli:
  - `InputFrame` (28 B), `PlayerStateSnapshot` (38 B), `FireEventPacket` (44 B), `HitConfirmPacket` (52 B), `MapHandshakePacket` (48 B) e `SyntheticEntityState` (24 B).
- `WeaponData` e `MovementProfile` esposti sia a C++ che a GDScript tramite GDExtension.

### 2. Character Controller in Prima Persona
- Movimento a terra reattivo con accelerazione/decelerazione, **Walk**, **Tactical Walk**, **Sprint**, **Tactical Sprint**, **Crouch** e **Slide** (curva di decadimento velocità e transizione fluida della capsule con protezione anti-compenetrazione nel soffitto).
- Controllo air-strafe leggero, coyote time per il salto e **Mantle/Vault** automatico tramite doppio raycast frontale.
- Interpolazione visiva ad alti FPS disaccoppiata dal tick a 60 Hz con segnali `state_changed`, `landed` e `slide_started`.
- Identica funzione di step fisico eseguita sia dalla prediction del `client/` che dall'autorità del `server/`.

### 3. Doppia Camera FPS e Viewmodel Procedurale (`client/`)
- World FOV (`95°`) e Viewmodel FOV (`70°`) indipendenti con camera/layer dedicati e shader Reverse-Z per eliminare completamente il wall clipping.
- Sistema a molle smorzate (spring-damper) in `_process()` per weapon sway, head/weapon bobbing legato allo stato di movimento, rinculo visivo (kickback Z, pitch, roll), transizione ADS fluida, damage flinch e pattern di rinculo camera con recovery.

### 4. Balistica Ibrida, Hitbox Multi-Zona e Ragdoll
- Sotto `hitscan_threshold_m` (es. 25 m): raycast istantanei allocation-free; oltre la soglia: proiettili fisici in pool con bullet drop e drag quadratico.
- Penetrazione materiali (**wallbang**: legno, lamiera, cemento) tramite metadati comuni `metadata/surface_material` con riduzione del danno e velocità in base allo spessore attraversato.
- Gerarchia anatomica canonica a 8 capsule (`Head`, `Torso`, `Stomach`, `Arms`, `Legs`) identica tra server e client.
- `HitConfirmPacket` autoritativo (normale, headshot, kill, armor break, wallbang, direzione colpo) con hitmarker differenziato, indicatore direzionale del danno, vignetta di soppressione e transizione pulita dalla capsule alla **ragdoll Jolt `RigidBody3D`** con impulso nella direzione dell'ultimo colpo.

### 5. Networking UDP/ENet Autoritativo (60 Hz)
- **Client**: buffer circolare fisso da 128 `InputFrame`, Client-Side Prediction e Server Reconciliation con replay deterministico, interpolazione delle entità remote con delay di 2 tick e telemetria ping/jitter UDP.
- **Server**: mondi multi-stanza isolati via `SubViewport` (`own_world_3d = true`), storico circolare delle hitbox di ~200 ms per **Lag Compensation** (rewind) durante la validazione dei colpi e parità stretta su tutti i 10 RPC.

### 6. Pipeline di Sincronizzazione Mappe e Checksum di Handshake
- `tools/sync_maps.py` esporta `server/maps/<nome>/` (solo collisioni, spawn, obiettivi, trigger e NavMesh — zero asset grafici/audio) e `client/maps/<nome>/` (collisioni 1:1 + materiali PBR, occluder, skybox, fog, `LightmapGI`, `ReflectionProbe`) a partire da `maps_src/<nome>/map.json`.
- Checksum SHA-256 deterministico sulle sole geometrie fisiche/logiche (ignorando la sezione `visual`), verificato durante l'handshake (`submit_map_handshake` / `receive_handshake_result`). In caso di mismatch la connessione viene rifiutata con un messaggio esplicito che riporta sia il checksum atteso che quello ricevuto.

### 7. Bot Tattici e Modalità Ondate (`server/`)
- FSM modulare autoritativa basata su `NavigationServer3D` e sulla NavMesh di `server/maps/`:
  - **Patrol / Objective**: navigazione ciclica tra waypoint e obiettivi della mappa.
  - **Alert / Investigate**: raggi di ascolto dinamici (passi crouch/walk/sprint, spari silenziati/forti, amplificati in allerta).
  - **Combat**: verifica linea di vista via raycast, raffiche controllate con dispersione deterministica e ricerca coperture (`SeekCover` → `CrouchCover`) quando gli HP scendono sotto soglia.
  - **Variante Melee/Zombie**: offset angolare golden-angle e separazione boid per evitare che il gruppo si impili.
- **Wave Director**: ondate crescenti con intermission, tetto bot concorrenti e introduzione degli zombie melee dall'ondata 2.
- Il client riceve esclusivamente **stati sintetici** (posizione, yaw, stance, stato animazione, tipo entità, vivo/morto) più lo stato dell'ondata per l'HUD.

### 8. Audio 3D Stratificato, Ottimizzazione GPU e Overlay di Profiling (`client/`)
- Topologia bus ottimizzata (`Master` limiter, `Weapons` compressor, `WeaponsMech` HPF, `WeaponsReverb` riverbero dinamico, `SFXOccluded` LPF dinamico, `Casings` HPF) con rilevamento opzionale di Steam Audio GDExtension e fallback nativo automatico.
- Probe interni/esterni a 10 Hz (6 raycast) per il riverbero ambientale dinamico, occlusione sonora attraverso i muri pesata per materiale e rimbalzo acustico dei bossoli.
- Object pooling allocation-free per traccianti `Trail3D`, decal, particelle per materiale, muzzle flash senza ombre e bossoli.
- Preset grafici scalabili (`LOW`, `MEDIUM`, `HIGH`, `ULTRA`) che controllano upscaling FSR, AA, occlusion culling, mip bias/anisotropia VRAM, risoluzione atlas ombre, SSAO, SSIL e volumetric fog.
- **Overlay di Profiling opzionale (`F3`)** con checklist `[PASS]` / `[WARN]` / `[FAIL]`: FPS, 1% low / frametime p99, `physics_ms`, draw calls, VRAM rispetto al budget del preset, ping/jitter UDP, backend audio e percentuale riverbero interni/esterni.

---

## Avvio Rapido

Le istruzioni complete per Linux, Windows e macOS sono in [BUILD.md](BUILD.md).

### 1. Compilazione e Test del Core C++ (Offline)
```bash
# Shared core
cmake --preset core-test -S shared
cmake --build shared/build/core-test
ctest --test-dir shared/build/core-test --output-on-failure

# Core Dedicated Server
cmake --preset linux-core-test -S server
cmake --build server/build/linux-core-test
ctest --test-dir server/build/linux-core-test --output-on-failure

# Core Client
cmake --preset linux-core-test -S client
cmake --build client/build/linux-core-test
ctest --test-dir client/build/linux-core-test --output-on-failure
```

### 2. Sincronizzazione e Verifica Mappe
```bash
python3 tools/sync_maps.py
python3 tools/sync_maps.py --verify
```
Disponibili anche come target CMake (`sync_maps`, `verify_maps`) e da Godot Editor tramite `tools/godot_map_exporter.gd`.

### 3. Compilazione delle Librerie GDExtension
Indica una copia locale di `godot-cpp` tramite `-DEOD_GODOT_CPP_DIR=/percorso/a/godot-cpp` (oppure posizionandola in `third_party/godot-cpp`, ignorata da Git):
```bash
cmake --preset linux-debug -S server && cmake --build server/build/linux-debug
cmake --preset linux-debug -S client && cmake --build client/build/linux-debug
```

### 4. Esecuzione con Godot
```bash
# Dedicated server headless
godot --path server --headless -- --port=27015 --map=test_arena --waves=true

# Client Forward+
godot --path client
```

---

## Controlli Predefiniti

| Tasto / Input | Azione |
| --- | --- |
| `WASD` | Movimento |
| `Shift` | Sprint |
| `X` | Tactical Sprint |
| `Alt` | Tactical Walk |
| `C` | Crouch / Slide (in corsa) |
| `Space` | Salto (con coyote time) |
| `LMB` / `RMB` | Fuoco / Mirino (ADS) |
| `F3` | Mostra/nascondi Overlay di Profiling e Checklist |
| `F5` | Cambia preset grafico (`LOW` → `MEDIUM` → `HIGH` → `ULTRA`) |

---

## Note sullo Stato del Repository
- I target offline C++20 e i relativi test unitari (`shared`, `server`, `client`) compilano con zero warning e superano CTest al 100%.
- Le librerie dinamiche GDExtension Linux possono essere compilate localmente con `godot-cpp` (il branch release più recente su `godotengine/godot-cpp` è `4.5`). Per esportare eseguibili Godot standalone è necessario installare l'editor Godot e gli export template.
