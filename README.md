# Apex Velocity

**A first-person arcade racer in C++17 and Qt 6, drawn entirely in software.**

[![CI](https://github.com/mukut02/qt-racing-game/actions/workflows/ci.yml/badge.svg)](https://github.com/mukut02/qt-racing-game/actions/workflows/ci.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C)
![Qt 6.4+](https://img.shields.io/badge/Qt-6.4%2B-41CD52)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

![Driving from the cockpit with a nitro burst](docs/media/drive.gif)

Pick a car, wait for the five start lights, and race a grid of rivals from behind the wheel. Earn coins, spend them in the garage, run a championship, or race friends on the same network. No graphics card and no game engine are needed. A lighter browser version is included.

[Features](#features) · [Screenshots](#screenshots) · [Controls](#controls) · [Build and run](#build-and-run) · [Project structure](#project-structure) · [Report](#project-report) · [Team](#team)

## Features

### Driving

- **Physics on a fixed 1/120 s step**, so the car behaves the same at any frame rate.
- **Nitro.** Hold `Alt` for extra acceleration and a higher top speed. Steering gets weaker while it burns, and an emptied bar locks until it has refilled a little.
- **Slipstream and drifting.** Tuck in behind a rival for more speed, or pull the handbrake through a bend and chain drifts for points.
- **Hills and jumps.** Crest a hill fast and the car takes off. A hard landing costs health.
- **Damage and penalties.** Hits hurt the car and its handling. Track cutting, ramming and false starts add time.

### Cars

14 cars with their own speed, acceleration, grip and armor, plus 5 engines, upgrades and paint. Four original designs are joined by **10 hypercars** with stats derived from real specifications, unlocked by winning races and bought with coins:

McLaren 720S · Porsche 911 Turbo S · Lamborghini Aventador SVJ · Porsche 918 Spyder · Ferrari SF90 Stradale · Ferrari LaFerrari · Koenigsegg Agera RS · Bugatti Veyron SS · Bugatti Chiron SS 300+ · Rimac Nevera

### Racing

- **1 to 5 laps** on four circuits: Pacific Coast Highway, Alpine Summit Ridge, Neo City Expressway and Red Rock Canyon.
- **Rival AI** that brakes for corners, follows, overtakes, defends, makes mistakes and uses nitro. Its pace follows your car, with bounded catch-up.
- **Three difficulty levels** with grids of 6, 10 and 16 cars.
- **Championship:** four rounds, one per circuit, scored 25-18-15-12-10-8-6-4-2-1.
- **More modes:** Time Trial, Elimination, Drift, Endurance and a daily challenge, with replays, a ghost car and 15 achievements.

### Look and feel

- First-person cockpit with a working dashboard and mirrors, or a chase camera.
- **Day, sunset and night** lighting, with clear, rain or fog weather.
- Engine sound, effects and music synthesized by the game itself.
- Key rebinding, audio mixer, graphics presets and accessibility options, including colour-blind guides and sound captions.

### Multiplayer

- **LAN rooms** found automatically on the same Wi-Fi, with no server.
- **Internet play** through the included relay server.
- **Ranked rooms** where the server decides the results and rates players, with spectator seats and leaderboards.

## Screenshots

| Cockpit | Chase camera |
|---|---|
| ![First-person cockpit view](docs/media/cockpit.png) | ![Chase camera at sunset](docs/media/chase.png) |

| Night racing | Sharp bends |
|---|---|
| ![Lit scenery at night](docs/screenshots/night_scenery_0.png) | ![Cornering through a curve](docs/screenshots/turn_negative_curve.png) |

| Championship | Garage |
|---|---|
| ![Championship standings after two rounds](docs/screenshots/championship_season.png) | ![Garage with car stats and upgrades](docs/report/figures/garage.jpg) |

| LAN lobby | LAN race |
|---|---|
| ![LAN multiplayer lobby](docs/report/figures/lan_lobby.jpg) | ![Two players racing over the local network](docs/report/figures/lan_race.jpg) |

The turn indicator and the nitro bar in each of their states:

![HUD turn indicator and nitro bar states](docs/screenshots/hud_nitro_turn_states.png)

## Controls

| Action | Keys |
|---|---|
| Accelerate / brake and reverse | `W` `S` or `Up` `Down` |
| Steer | `A` `D` or `Left` `Right` |
| Nitro (hold) | `Alt` |
| Handbrake (drift) | `Space` |
| Change camera | `C` or `V` |
| Look back / left / right | `B` / `Q` / `E` |
| Tilt the cockpit view (down / up / reset) | `PageDown` / `PageUp` / `Home` |
| Horn | `H` |
| Wipers | `X` |
| Steering assist / racing line | `G` / `F` |
| Standings and track map | `U` |
| Confirm / start race | `Enter` |
| Pause | `Esc` |
| Mute | `F8` |

Keys can be rebound in the settings. The full list, including the browser keys, is in [docs/controls.md](docs/controls.md).

## Build and run

### Requirements

- **Qt 6.4 or newer**: Core, Gui, Widgets, Multimedia, Network, Sql (with the SQLite driver) and Test
- **CMake 3.16+**, a **C++17** compiler, and **Ninja** (recommended)

| OS | Install the tools |
|---|---|
| Ubuntu / Debian | `sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-multimedia-dev libqt6sql6-sqlite libgl1-mesa-dev` |
| Fedora | `sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtmultimedia-devel` |
| Arch | `sudo pacman -S cmake ninja qt6-base qt6-multimedia` |
| macOS | `brew install qt cmake ninja` |
| Windows | [Qt Online Installer](https://www.qt.io/download-qt-installer): a Qt 6 *MinGW 64-bit* kit with *Qt Multimedia*, plus *CMake*, *Ninja* and *MinGW* under Developer Tools |

### Quick start (Linux and macOS)

```bash
git clone https://github.com/mukut02/qt-racing-game.git
cd qt-racing-game
./run.sh
```

`run.sh` configures, builds and launches the game. If Qt is not installed system-wide, point it at your Qt folder with `QT_PREFIX` (on macOS: `QT_PREFIX="$(brew --prefix qt)" ./run.sh`). Then press `Enter` twice to be on the grid.

### Manual build and tests

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ApexVelocity
ctest --test-dir build --output-on-failure
```

The Linux build is verified with Qt 6.4.2 (Ubuntu 24.04's packages). On macOS, add `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"` to the first command.

### Windows (PowerShell)

```powershell
./run.ps1 -QtPrefix C:\Qt\6.x.y\mingw_64
ctest --test-dir build --output-on-failure
```

`run.ps1` also finds Qt through `QT_PREFIX`, `qtpaths` on `PATH`, or the newest `C:\Qt\6.*` kit. It accepts `-BuildDir` and `-Config`.

### CMake options

| Option | Meaning |
|---|---|
| `-DCMAKE_BUILD_TYPE=Debug` | Debug build (the default is Release) |
| `-DAPEX_SANITIZE=ON` | AddressSanitizer and UndefinedBehaviorSanitizer (GCC / Clang) |

### Play over the LAN

1. On both computers (same game version), open **LAN MULTIPLAYER** from the home menu.
2. The host picks a car and track and creates a room.
3. The other player picks a car and joins with the same room ID and password.
4. The host starts the race.

If the room does not appear, enter the host's address under **Direct host address**, and allow TCP 7777 and UDP 7778 and 7779 through the host's firewall. Internet and ranked play are covered in [docs/multiplayer.md](docs/multiplayer.md).

### Browser version and server

```bash
python3 server/apex_relay_server.py
```

The server listens on port 7779 (set `PORT` to change it). It serves the browser version and runs the relay and the online rooms. See [docs/deploy.md](docs/deploy.md).

## Tech stack

| Part | Technology |
|---|---|
| Game | C++17, Qt 6 (Widgets, Multimedia, Network, Sql) |
| Graphics | Software renderer built on `QPainter` |
| Audio | Procedural synthesis |
| Data | JSON files for cars, engines, tracks and rivals; SQLite for profiles |
| Server | Python (HTTP, WebSocket, relay) |
| Browser client | HTML and JavaScript |
| Build and test | CMake, Ninja, Qt Test, pytest, GitHub Actions |

## Project structure

```text
qt-racing-game/
├── src/
│   ├── main.cpp        # Application entry point
│   ├── engine/         # Simulation: physics, track, rival AI, race rules, replays
│   ├── render/         # Software renderer and procedurally drawn art
│   ├── ui/             # Game window, menus, HUD and input
│   ├── audio/          # Engine, effects and music synthesis
│   ├── net/            # LAN, relay and ranked multiplayer client
│   └── profile/        # Local accounts and progress (SQLite)
├── data/               # Cars, engines, tracks, rivals, economy, key bindings
├── server/             # Python server and its tests
├── web/                # Browser version
├── tests/              # Qt Test suites and web physics tests
├── tools/              # Screenshot, media and checking scripts
├── docs/               # Design notes, guides, screenshots and the project report
├── CMakeLists.txt
├── run.sh              # Build and run (Linux, macOS)
└── run.ps1             # Build and run (Windows)
```

The simulation builds as its own library with no GUI dependency, so races can be tested headless. See [docs/architecture.md](docs/architecture.md).

## Project report

The full write-up of the design, implementation and testing is in **[Apex_Velocity_Report.pdf](docs/report/Apex_Velocity_Report.pdf)**.

More documentation: [Features](docs/features.md) · [Controls](docs/controls.md) · [Architecture](docs/architecture.md) · [Multiplayer](docs/multiplayer.md) · [Protocol](docs/protocol.md) · [Servers](docs/servers.md) · [Deploying](docs/deploy.md) · [Security](docs/security.md) · [Contributing](CONTRIBUTING.md) · [Progress and known issues](PROGRESS.md)

## Team

- Chitrak Betal
- Aritra Dutta
- Sayanaditya Das
- Mukut Chatterjee

## License

Released under the [MIT License](LICENSE). Qt 6 is used under the LGPL v3 and linked dynamically: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Car makes and model names are trademarks of their owners. This is an independent project, not affiliated with or endorsed by them.
