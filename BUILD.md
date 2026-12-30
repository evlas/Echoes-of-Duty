# Echoes of Duty — Build & Test Guide

Monorepo multipiattaforma (Linux, Windows, macOS) basato su **Godot 4.8**, **Jolt Physics** e libreria condivisa C++20 (`shared/`).

## Prerequisiti

- **CMake >= 3.24**
- **Ninja** (consigliato) oppure Visual Studio 2022 su Windows / Xcode CLI Tools su macOS
- **Compilatore C++20**:
  - Linux: GCC 12+ o Clang 15+
  - Windows: MSVC (Visual Studio 2022 Build Tools)
  - macOS: Apple Clang 14+
- **Godot 4.8** (necessario solo per eseguire/esportare i progetti `server/` e `client/`, **non** per compilare e testare il core C++)
- **Nessuna installazione globale di `pip` o `sudo` richiesta.**

---

## 1. Compilazione e test del core C++ (offline, senza `godot-cpp`)

I preset `core-test` / `linux-core-test` / `windows-core-test` / `macos-core-test` compilano e testano `eod::shared_core` e la logica di autorità/prediction senza scaricare `godot-cpp`.

### Linux (GCC/Clang + Ninja)

```bash
# Shared core
cd shared
cmake --preset core-test
cmake --build --preset core-test
ctest --preset core-test --output-on-failure

# Dedicated Server (logica autorevole + test)
cd ../server
cmake --preset linux-core-test
cmake --build --preset linux-core-test
ctest --preset linux-core-test --output-on-failure

# Client (client-side prediction + test)
cd ../client
cmake --preset linux-core-test
cmake --build --preset linux-core-test
ctest --preset linux-core-test --output-on-failure
```

### Windows (MSVC Developer PowerShell)

```powershell
cd shared
cmake --preset windows-core-test
cmake --build --preset windows-core-test
ctest --preset windows-core-test --output-on-failure

cd ..\server
cmake --preset windows-core-test
cmake --build --preset windows-core-test
ctest --preset windows-core-test --output-on-failure

cd ..\client
cmake --preset windows-core-test
cmake --build --preset windows-core-test
ctest --preset windows-core-test --output-on-failure
```

### macOS (Apple Clang + Ninja)

```bash
cd shared
cmake --preset macos-core-test
cmake --build --preset macos-core-test
ctest --preset macos-core-test --output-on-failure
```

---

## 2. Compilazione delle GDExtension (`server/` e `client/`)

Per compilare le librerie dinamiche GDExtension caricate da Godot 4.8, `shared/cmake/FindOrFetchGodotCpp.cmake` risolve `godot-cpp` in questo ordine:

1. Variabile CMake `-DEOD_GODOT_CPP_DIR=/percorso/a/godot-cpp` oppure variabile d'ambiente `GODOT_CPP_DIR`.
2. Directory locale `third_party/godot-cpp` nella root del monorepo.
3. Fallback automatico via `FetchContent` (`https://github.com/godotengine/godot-cpp.git`, tag `EOD_GODOT_CPP_GIT_TAG`, default `4.8`).

Le librerie risultanti vengono copiate automaticamente in `server/bin/` e `client/bin/`.

### Linux

```bash
# Server GDExtension (Release)
cd server
cmake --preset linux-release
cmake --build --preset linux-release

# Client GDExtension (Debug)
cd ../client
cmake --preset linux-debug
cmake --build --preset linux-debug
```

Per usare una copia locale di `godot-cpp` (offline):

```bash
cmake --preset linux-release -DEOD_GODOT_CPP_DIR="/path/to/godot-cpp"
cmake --build --preset linux-release
```

### Windows (MSVC)

```powershell
cd server
cmake --preset windows-release
cmake --build --preset windows-release

cd ..\client
cmake --preset windows-debug
cmake --build --preset windows-debug
```

### macOS (Clang)

```bash
cd server
cmake --preset macos-release
cmake --build --preset macos-release

cd ../client
cmake --preset macos-debug
cmake --build --preset macos-debug
```

> Nota: su macOS il preset usa `arm64;x86_64` se vuoi produrre un Universal Binary tramite `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

---

## 3. Esecuzione con Godot 4.8

### Dedicated Server (headless, audio/video Dummy)

```bash
godot --path server --headless
```

### Client (Forward+, Vulkan su Linux/Windows, Metal su macOS)

```bash
godot --path client
```

---

## 4. Export con `export_presets.cfg`

Assicurati di avere installato gli export template ufficiali di Godot 4.8 e compilato i preset Release per ogni piattaforma target.

```bash
# Server Linux x86_64
godot --headless --path server --export-release "Linux Server" build/echoes_server.x86_64

# Client Linux x86_64
godot --headless --path client --export-release "Linux Client" build/echoes_client.x86_64
```

I preset equivalenti sono definiti in `server/export_presets.cfg` e `client/export_presets.cfg` per **Linux**, **Windows** e **macOS**.

---

## 5. Sincronizzazione mappe (`server/maps/` ↔ `client/maps/`)

Le mappe sorgente risiedono in `maps_src/<map_name>/map.json`. Lo script `tools/sync_maps.py` (solo stdlib Python 3, nessun `pip`/`sudo`) genera:
- `server/maps/<map_name>/<map_name>.tscn` e `map_manifest.json` (solo collisioni, spawn, obiettivi, trigger e NavMesh; zero asset grafici/audio).
- `client/maps/<map_name>/<map_name>_visual.tscn` e `map_manifest.json` (collisioni 1:1, materiali PBR, skybox, fog, `LightmapGI`, `ReflectionProbe`).
- Checksum SHA-256 canonico sulla geometria fisica verificato durante l'handshake di connessione.

### Esecuzione diretta (Linux / macOS / Windows)

```bash
# Esporta tutte le mappe da maps_src/
python3 tools/sync_maps.py

# Verifica allineamento checksum e purezza headless di server/maps/
python3 tools/sync_maps.py --verify
```

Su Windows è possibile sostituire `python3` con `python`.

### Tramite target CMake

```bash
cmake --build server/build/linux-core-test --target sync_maps
cmake --build server/build/linux-core-test --target verify_maps
```

### Dall'Editor Godot

Aprire `tools/godot_map_exporter.gd` ed eseguirlo tramite **File → Run**.
