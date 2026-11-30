# Apex Velocity

[![CI](https://github.com/mukut02/qt-racing-game/actions/workflows/ci.yml/badge.svg)](https://github.com/mukut02/qt-racing-game/actions/workflows/ci.yml)

An arcade racing game for the desktop and the browser. Pick a supercar, line up on a five-light start, race a grid of rivals down a four-lane circuit, bank coins for a clean race, and spend them in the garage. Play alone, or race friends in a room over the internet or your local network. It is built in C++17 and Qt 6 with a software renderer, so it runs without a graphics card.

- **Play in the browser:** run the server (`server/apex_relay_server.py`, see [docs/deploy.md](docs/deploy.md)) and open its address. A public demo link is not set up yet.
- **Play on the desktop:** build it below; press Enter twice to be on the grid.
- **Everything the game can do:** [docs/features.md](docs/features.md).

![Ten seconds from the cockpit, with a nitro burst](docs/media/drive.gif)

| Chase camera | Night |
|---|---|
| ![Chase camera at sunset](docs/media/chase.png) | ![Lit scenery at night](docs/media/night.png) |

These pictures come from the game itself: after a build, `tools/make_media.sh` (needs `ffmpeg`) makes them again.

## Basic controls

| Action | Keys |
|---|---|
| Accelerate / brake | `W` `S` or Up / Down |
| Steer | `A` `D` or Left / Right |
| Handbrake (drift) | `Space` |
| Camera | `C` |
| Pause | `Esc` |

The full list, with the browser keys, is in [docs/controls.md](docs/controls.md).

## Documentation

[Features](docs/features.md) · [Controls](docs/controls.md) · [Architecture](docs/architecture.md) · [Multiplayer](docs/multiplayer.md) · [Protocol](docs/protocol.md) · [Servers](docs/servers.md) · [Deploying](docs/deploy.md) · [Security](docs/security.md) · [Contributing](CONTRIBUTING.md) · [Progress and known issues](PROGRESS.md)

---

## 🏗️ Architecture & Codebase Structure

```text
qt-racing-game/
├── CMakeLists.txt            # CMake build configuration (Qt6 Core, Gui, Widgets, Multimedia, Network)
├── src/
│   ├── main.cpp                       # Application entry point
│   ├── ui/GameWindow.h / .cpp         # Main window, keyboard/mouse input, 60 FPS PreciseTimer, Main Menu overlay
│   ├── engine/GameEngine.h / .cpp     # Physics, 6/10/16-car starting grid, AI pack pacing, standings & collisions
│   ├── engine/Track.h / .cpp          # Procedural multi-sector circuit generator (curves, hills, 4 track themes)
│   ├── render/RasterRenderer.h / .cpp # Pure software raster renderer (1st/3rd person, 3D gantries, side track map, HUD)
│   ├── render/RasterAssets.h / .cpp   # Procedural raster bitmap generator (cockpit, steering wheel, vehicles, scenery)
│   ├── audio/AudioSynthesizer.h / .cpp# Real-time 44.1 kHz PCM procedural engine & synthwave music synthesizer
│   ├── net/NetworkManager.h / .cpp    # LAN and relay multiplayer client
│   └── profile/PlayerProfile.h / .cpp # Local accounts and progress (SQLite)
├── tools/capture_screenshots.cpp      # Offscreen screenshot generator (also exports the web assets)
├── tests/                             # Qt Test suites, run with ctest
├── server/                            # Python relay server and account API, plus its pytest suite
├── web/                               # Browser build: index.html and assets/
└── docs/                              # Baseline, security, deployment and server notes
```

---

## ⚙️ Requirements & Building

### Prerequisites
- **Qt 6.4 or newer** (`Core`, `Gui`, `Widgets`, `Multimedia`, `Network`, `Sql` with the SQLite driver, `Test`). 6.4.2 (Ubuntu 24.04's own packages) is the oldest version verified to build.
- **CMake 3.16+**, **Ninja** (recommended) and a **C++17** compiler.

### Install the tools

| OS | Command |
|---|---|
| **Ubuntu / Debian** | `sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-multimedia-dev libqt6sql6-sqlite libgl1-mesa-dev` |
| **Fedora** | `sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtmultimedia-devel` |
| **Arch** | `sudo pacman -S cmake ninja qt6-base qt6-multimedia` |
| **macOS** | `brew install qt cmake ninja` |
| **Windows** | Install Qt with the [Qt Online Installer](https://www.qt.io/download-qt-installer): a Qt 6 *MinGW 64-bit* kit, *Qt Multimedia*, and under Developer Tools *CMake*, *Ninja* and *MinGW*. |

### Build, run and test

**Linux** (verified on Ubuntu 24.04 with Qt 6.4.2)
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ApexVelocity
ctest --test-dir build --output-on-failure
```
`./run.sh` does the same configure, build and launch in one step (set `QT_PREFIX` if Qt is not installed system-wide).

**macOS**
```bash
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
./build/ApexVelocity
ctest --test-dir build --output-on-failure
```

**Windows (PowerShell)**
```powershell
./run.ps1 -QtPrefix C:\Qt\6.x.y\mingw_64
```
`run.ps1` also finds Qt through `QT_PREFIX`, `qtpaths` on `PATH`, or the newest `C:\Qt\6.*` kit. Other options: `-BuildDir`, `-Config`. To run the tests:
```powershell
ctest --test-dir build --output-on-failure
```

### Useful CMake options
| Option | Meaning |
|---|---|
| `-DCMAKE_BUILD_TYPE=Debug` | Debug build (the default is Release) |
| `-DAPEX_SANITIZE=ON` | AddressSanitizer + UndefinedBehaviorSanitizer (GCC/Clang) |

---

## 📜 License
MIT (see [LICENSE](LICENSE)). Built with Qt 6 under the LGPL v3, linked dynamically: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
