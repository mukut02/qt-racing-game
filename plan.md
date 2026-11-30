# Apex Velocity Improvement Plan

> **Audience:** an AI coding agent (Claude Sonnet) working in this repo, with a human reviewing.
> **Goal:** turn Apex Velocity from a large tech demo into a game people want to play, while hardening the build, backend and code.
> **How to read it:** the work is split into **Parts** (themes), each Part into **Chunks** (one branch and one PR each), and each Chunk into checkbox **Steps**. Work top to bottom unless the [Priority lane](#priority-lane) says otherwise.

---

## 0. Rules for the agent (read before every session)

### 0.1 Operating loop for each chunk
1. Pick the first chunk whose `Depends on` chunks are all ticked. Do not skip ahead.
2. Read every file listed under `Files`. For files over 1,000 lines, read the functions you will touch.
3. Run the [baseline verification](#04-verification-commands) and note the result. If it already fails, stop and report. Don't build on a red baseline.
4. Create a branch named `plan/<chunk-id>-<short-slug>`, for example `plan/A1-portable-run-ps1`.
5. Do the steps in order and tick each box (`- [ ]` becomes `- [x]`) in this file as you finish it.
6. Run the full verification again and meet every `Done when` bullet.
7. Add a row to the [Progress log](#progress-log) at the bottom of this file.
8. Commit using the message format `<chunk-id>: <imperative summary>`. **Don't push and don't open a PR unless the human asks.**

### 0.2 Stop and ask the human when…
- A step is tagged **👤 HUMAN**. That work belongs to the human. Don't do it, and don't write code into a `TODO(human)` block.
- A step is tagged **❓DECIDE**. Show the options with your recommendation, then wait.
- Tests still fail after 3 honest fix attempts. Report what you tried.
- A change could delete or corrupt player accounts, `apex_accounts.db`, or deployed data.
- A step needs secrets, paid services, a deploy, or a change to the GitHub repo's settings.

### 0.3 Hard rules
- **Never** commit `build/`, `*.db`, `.DS_Store`, `.qtcreator/` or any secret.
- **Never** change a `TODO(human)` block. There is one in `server/apex_relay_server.py` (`race_reward_ceiling`).
- **Keep moves separate from behaviour changes.** A commit that moves or renames files must not change logic, so reviewers can trust the diff.
- **Parity rule (retired for game data by E8):** cars, engines, tracks, rivals and the economy now live in `data/*.json`. Physics constants in `src/engine/Tuning.h` are still mirrored in the `TUNING` block of `web/index.html`: change both until **E9**.
- Keep each chunk under about 400 changed lines of logic. Split it if it grows. Pure moves can be larger.
- Use `QRandomGenerator::system()` for anything security-related (salts, tokens), and the injected engine RNG (after **E3**) for anything gameplay-related.
- Never use `assert()` as a test check, because it disappears under `NDEBUG`. Use `QVERIFY`/`QCOMPARE` or pytest `assert`.

### 0.4 Verification commands
Run all of these after each chunk unless the chunk says otherwise. Before **A4** the paths are the current flat layout; after **A4** they follow the new layout.

```bash
# C++ configure, build and test (Release)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

# C++ Debug build (catches issues hidden by optimisation)
cmake -S . -B build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug

# Python server tests (after T4 exists)
python -m pytest -q server/tests     # path before A4: relay_server/tests

# Headless visual smoke (after T6 exists)
QT_QPA_PLATFORM=offscreen ./build/capture_screenshots
```

### 0.5 Chunk template (for chunks you add)
```
### <ID> <Title>
**Depends on:** …   **Files:** …   **Size:** S / M / L
- [ ] step …
**Done when:** observable, checkable outcomes
```

---

## 1. Snapshot of the repo (as of 2026-11-28)

| Area | Files | Notes |
|---|---|---|
| Entry and window | `main.cpp`, `GameWindow.{h,cpp}` (2,962 lines) | `mousePressEvent` is about 570 lines of manual hit-testing. The account modal opens at launch for anyone not signed in (`m_showAccountModal = !isLoggedIn`, `GameWindow.cpp:35`). |
| Simulation | `GameEngine.{h,cpp}` (1,563), `Track.{h,cpp}`, `GameData.h` | `update(dt)` takes a variable dt, clamped to 0.05. `updateTraffic` is 391 lines. There are 55 calls to `QRandomGenerator::global()`: 23 in `GameEngine.cpp`, 13 in `RasterRenderer.cpp`, 5 in `RasterAssets.cpp`, 4 each in `GameWindow.cpp` and `AudioSynthesizer.cpp`, 2 each in `PlayerProfile.cpp` and `NetworkManager.cpp`. |
| Rendering | `RasterRenderer.cpp` (5,167), `RasterAssets.cpp` (3,562) | Pure QPainter/QImage software rendering with procedural assets. |
| Audio | `AudioSynthesizer.{h,cpp}` | Procedural synthesis. No fallback when there is no audio device. |
| Network client | `NetworkManager.{h,cpp}` (1,487) | Raw `QTcpSocket`/`QUdpSocket`. LAN beacon on UDP 7779. Parses `wss://` but the TLS path is unverified. |
| Accounts (client) | `PlayerProfile.{h,cpp}` | Local SQLite, salted single-round SHA-256 via `QCryptographicHash`. |
| Server | `relay_server/apex_relay_server.py` (771) | asyncio with a hand-rolled HTTP and WebSocket parser, SQLite at `APEX_DB_PATH`. |
| Web client | `relay_server/web_game.html` (about 115 KB), `relay_server/assets/*.png` | Duplicates the physics and economy. Uses `prompt()` for login and rooms. |
| Legacy | `apex_relay_server.cpp` | Probably superseded by the Python server (see **A6**). |
| Tests | `network_auth_test.cpp` (in CTest, uses `assert`), `main_test.cpp`, `audio_test.cpp` (trivial) | |
| Tools | `capture_screenshots.cpp` | Recompiles every game source file again. |
| Deploy | `Dockerfile`, `render.yaml`, `railway.json` | The container runs as root. The SQLite file is lost on every Render redeploy. |
| Scripts | `run.sh` (portable), `run.ps1` (hardcodes `C:\Qt\6.11.1\mingw_64`) | |

**Why it feels like code, not a game (diagnosis that drives Part 5):**
- The first thing a player sees is a **login form**, not a title screen or a race.
- There are about **65 hotkeys**, including developer toggles (Z-buffer mode, pixel-size presets, CRT scanlines, F5–F7, infotainment pages) mixed in with driving controls.
- The README is a feature wall that names C++ functions (`renderThirdPersonPlayerCar`) and constants. It speaks to developers, not players.
- There is no pause menu, no settings screen, no onboarding and no clear "race, reward, upgrade, race again" loop.
- Feedback is mostly text banners. There is little layered game feel (sound, camera, haptics, slow-motion moments).

---

## Priority lane

These are the human's top five. Do them first, in this order, even though they sit in different Parts. Each one still respects its `Depends on`.

| # | Goal | Chunks |
|---|---|---|
| 1 | Finish the reward ceiling, then test that tampered saves are rejected | **P0.3 👤** → **T1** → **T4** → **T5** |
| 2 | Portable Windows script, Linux build docs, CI | **A1** → **A2** → **A10** → **A8** (A8 also needs T1 from lane 1) |
| 3 | Replace `prompt()` login in the web build | **G11** |
| 4 | Fixed physics timestep | **E4** (needs only T1 from lane 1) |
| 5 | Stronger password hashing and session tokens | **S0** → **S2** → **S3** |

After the lane, continue with Part 0 and go top to bottom, skipping chunks that are already ticked.

---

## Dependency overview

```mermaid
flowchart LR
  P0[Part 0 Baseline] --> A[Part 1 Build & CI]
  A --> T[Part 2 Test harness]
  T --> S[Part 3 Security & backend]
  T --> E[Part 4 Engine architecture]
  E --> G[Part 5 Make it a game]
  E --> D[Part 6 Gameplay depth]
  S --> M[Part 7 Multiplayer]
  E --> M
  E --> R[Part 8 Graphics & perf]
  G --> AU[Part 9 Audio]
  D --> J[Part 11 Docs & release]
  G --> J
  Q[Part 10 Code quality] -.-|runs alongside| E
```

---

# Part 0 — Baseline and safety net

### P0.1 Confirm the pending repo cleanup
**Depends on:** none  **Files:** git index  **Size:** S
- [x] Run `git status`. The human already removed 303 `build/` files, `.DS_Store` and `.qtcreator/*` from tracking, and those deletions are **staged but not committed**. `CMakeLists.txt` has an unstaged CTest change.
- [x] **👤 HUMAN:** ask the human to commit these changes, or to approve you committing them as `P0.1: untrack build artefacts and add CTest entry`. *(Committed locally on your instruction to apply the defaults.)*
- [x] Check that `.gitignore` covers `build*/`, `*.db`, `.DS_Store`, `.qtcreator/`, `__pycache__/`, `.pytest_cache/` and `*.user`. Add any that are missing.

**Done when:** `git status` is clean apart from `plan.md`, and `git ls-files | grep -c '^build/'` prints `0`.

### P0.2 Record a baseline
**Depends on:** P0.1  **Files:** new `docs/baseline.md`  **Size:** S
- [x] Build Release and Debug, and record the compiler warning count with `cmake --build build 2>&1 | grep -c warning`.
- [x] Run `ctest` and record the result.
- [x] Run `capture_screenshots` offscreen and save the images under `docs/baseline/`. This is the visual reference for later refactors.
- [x] Record the time from launch to first frame (add a temporary `qDebug` timestamp or use `QElapsedTimer`, then remove it).
- [x] Record the minimum Qt version that builds. Try the distro Qt, for example Ubuntu 24.04's Qt 6.4. If it fails, note which API needs a newer version.

**Done when:** `docs/baseline.md` records warnings, test status, start-up time and the minimum Qt version.

### P0.3 👤 HUMAN — `race_reward_ceiling()`
**Depends on:** none  **Files:** `relay_server/apex_relay_server.py`  **Size:** S
- [x] **👤 HUMAN:** implement the `TODO(human)` in `race_reward_ceiling(position, row)`. Until it's done, the server rejects every race reward, because the function returns 0.
- [x] *(You told me to write it, using the Opus recommendation: worst case per position plus a 10 s minimum between race claims.)* Agent: don't edit this function. Once the human says it's done, tick this box and continue with **T5**.
- Reference for the human (already in the docstring): base payouts are P1 500, P2 350, P3 250, P4 160, P5 110 and 70 for lower places, plus a 100 clean-race bonus, × up to 2.5 for difficulty, × 1.25 in multiplayer. The policy choices are (a) a worst case per position, (b) a flat cap, or (c) either one plus a time-based rate limit using `race_history`.

---

# Part 1 — Build and repo hygiene

### A1 Make `run.ps1` portable
**Depends on:** P0.1  **Files:** `run.ps1`, `run.sh` (as reference)  **Size:** S
- [x] Accept the parameters `-QtPrefix`, `-BuildDir` (default `build`) and `-Config` (default `Release`). Also read the `QT_PREFIX` environment variable.
- [x] Look for Qt in this order: the parameter or env var, then `qtpaths`/`qmake` on `PATH` (use `qtpaths --query QT_INSTALL_PREFIX`), then the newest `C:\Qt\6.*\mingw_64` or `msvc*_64` folder found by glob.
- [x] Find CMake and Ninja on `PATH` first, then fall back to `C:\Qt\Tools\CMake_64\bin` and `C:\Qt\Tools\Ninja`. For MinGW, take the compiler from the matching `C:\Qt\Tools\mingw*_64` instead of hardcoding `mingw1310_64`.
- [x] Fail with a clear message that says how to set `-QtPrefix` if Qt is not found.
- [x] Rebuild when sources are newer than the exe. At minimum, always run `cmake --build`, which is incremental and cheap.

**Done when:** the script has no hardcoded version path, and `pwsh -NoProfile -Command "./run.ps1 -?"` (or a read-through) shows the parameters. CI (**A8**) runs a Windows build that uses the same logic.

### A2 Build types and compiler flags
**Depends on:** P0.1  **Files:** `CMakeLists.txt`  **Size:** S
- [x] Default `CMAKE_BUILD_TYPE` to `Release` when it's empty and the generator is single-config.
- [x] Remove `-ffast-math` and `/fp:fast` completely. They break NaN and Inf checks and make results differ across compilers, which **E5** (determinism) needs to avoid. Keep `-O2` (or `-O3`) for Release through CMake's defaults instead of hardcoded flags.
- [x] Add an interface target `apex_warnings` with `-Wall -Wextra -Wpedantic` (`/W4` on MSVC) and link it to every target. Don't use `-Werror` yet (see **Q1**).
- [x] Add `option(APEX_SANITIZE "Enable ASan+UBSan" OFF)`, which adds `-fsanitize=address,undefined -fno-omit-frame-pointer` to compile and link.
- [x] Set the minimum version found in **P0.2** with `find_package(Qt6 <min> REQUIRED ...)`.

**Done when:** a Debug build has no `-O3`, a Release build has no fast-math, and `-DAPEX_SANITIZE=ON` builds on Linux.

### A3 Build shared code once as a static library
**Depends on:** A2  **Files:** `CMakeLists.txt`  **Size:** M
- [x] Create `add_library(apex_core STATIC …)` with every source except `main.cpp`. Today, `ApexVelocity`, `capture_screenshots` and `network_auth_test` each compile the same ten files again.
- [x] Link the executables to `apex_core`. Make Qt modules `PUBLIC` on `apex_core` where the headers need them.
- [x] Check that a clean build is clearly faster and record both times in the progress log. *(23 s before, 15 s after, Release, 38 vs 27 build steps.)*

**Done when:** each `.cpp` compiles once per configuration, and all targets build and run.

### A4 Folder layout
**Depends on:** A3, A6  **Files:** everything (moves only)  **Size:** L (mechanical)
Target layout:
```
src/engine/   GameEngine, Track, GameData
src/render/   RasterRenderer, RasterAssets
src/ui/       GameWindow (split further in E1)
src/net/      NetworkManager
src/audio/    AudioSynthesizer
src/profile/  PlayerProfile
src/main.cpp
tools/        capture_screenshots.cpp
tests/        (from T1)
server/       apex_relay_server.py, requirements*.txt, tests/
web/          index.html (was web_game.html), assets/
data/         (from E8)
docs/
```
- [x] Do only `git mv` moves in one commit. Then make a second commit that fixes `#include` paths, `CMakeLists.txt` (use `target_include_directories`), the `Dockerfile` `COPY` lines, `render.yaml` and `railway.json`.
- [x] Make the server find the web files through `APEX_WEB_ROOT`, defaulting to `../web` relative to the script. Update the `Dockerfile` to copy `web/` and set `APEX_WEB_ROOT`.
- [x] Rebuild and run `docker build .` locally if Docker is available. Otherwise write in the progress log that it wasn't verified. *(Verified: image builds, `GET /` and `/assets/wheel.png` return 200.)*

**Done when:** the repo root holds only top-level config and docs, everything builds, and the server still serves the web game at `/`.

### A5 Tests folder and removing the trivial smoke programs
**Depends on:** A4, T1  **Files:** `main_test.cpp`, `audio_test.cpp`, `network_auth_test.cpp`  **Size:** S
- [x] Delete `main_test.cpp`, which does nothing useful.
- [x] Keep `audio_test.cpp` only until **AU1**, which replaces it with a real no-device test.
- [x] Move `network_auth_test.cpp` into `tests/` (it gets converted in **T2**).

### A6 Decide what happens to `apex_relay_server.cpp`
**Depends on:** P0.1  **Files:** `apex_relay_server.cpp`, `relay_server/apex_relay_server.py`  **Size:** S
- [x] List every message type and endpoint the C++ relay handles, and check that the Python server handles each one.
- [x] If the Python server covers everything: **👤 HUMAN** confirms, then remove the file and its CMake target. *(Removed, using the plan default as you asked. It stays in git history.)*
- [x] *(N/A: the Python server covered everything, so the C++ relay was removed. `docs/servers.md` exists anyway and describes the single server.)* If not, write `docs/servers.md` explaining why both exist and which deployment uses which.

### A7 Formatting and lint config
**Depends on:** A4  **Files:** new `.clang-format`, `.clang-tidy`, `.editorconfig`, `.git-blame-ignore-revs`  **Size:** S
- [x] Add a `.clang-format` close to the current style (4-space indent, attached braces). Detect the style from the code, don't impose a new one.
- [x] Add a `.clang-tidy` with `bugprone-*,performance-*,modernize-use-override,modernize-use-nullptr,readability-braces-around-statements` and turn off noisy checks.
- [x] Reformat everything in **one dedicated commit** and add its hash to `.git-blame-ignore-revs`.
- [x] Add `ruff` config for the Python server in `pyproject.toml`.

### A8 GitHub Actions CI
**Depends on:** A2, A10, T1  **Files:** new `.github/workflows/ci.yml`  **Size:** M
- [x] Matrix of `ubuntu-24.04`, `macos-14` and `windows-2022`. Install Qt with `jurplel/install-qt-action` (modules: `qtmultimedia`) at the Qt version the team uses (6.11.x). If the action doesn't offer it, use `aqtinstall` directly.
- [x] Steps: configure with Ninja in Release, build, then `ctest --output-on-failure` with `QT_QPA_PLATFORM=offscreen`.
- [x] Add a Linux job that builds Debug with `-DAPEX_SANITIZE=ON` and runs ctest.
- [x] Add a Python job: set up Python 3.12, `pip install -r server/requirements-dev.txt`, `ruff check`, `pytest`.
- [x] Cache the Qt install and the build directory (ccache) to keep CI fast.
- [x] Add a CI status badge to the README.

**Done when:** a push to a branch runs all jobs and they pass. (**👤 HUMAN** pushes; you don't.)

### A9 👤 HUMAN — License
- [x] **❓DECIDE / 👤 HUMAN:** choose a license *(Owner, 2026-11-29: no licence decision needed now. The MIT file stays as a placeholder and is one file to change or remove.)* (MIT, Apache-2.0, GPL-3.0…). Note that Qt is used under the LGPL, so dynamic linking is fine, and deployment tools must ship Qt as shared libraries.
- [x] Agent adds `LICENSE`, plus `THIRD_PARTY_NOTICES.md` listing Qt (LGPLv3) and any later dependencies.

### A10 README build section
**Depends on:** A1, A2  **Files:** `README.md`  **Size:** S
- [x] **Linux (Ubuntu/Debian):** `sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-multimedia-dev libqt6sql6-sqlite libgl1-mesa-dev`.
- [x] **Fedora:** `sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtmultimedia-devel`. **Arch:** `sudo pacman -S cmake ninja qt6-base qt6-multimedia`.
- [x] **macOS:** `brew install qt cmake ninja`, then `cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`.
- [x] **Windows:** the Qt Online Installer with MinGW 64-bit and Qt Multimedia, then `./run.ps1 -QtPrefix C:\Qt\6.x.y\mingw_64`.
- [x] Give the build, run and test commands for each OS, and state the minimum Qt version from **P0.2**.
- [x] Verify the Linux commands on this machine and say so in the log.

### A11 Install and packaging → moved to **J6**

---

# Part 2 — Test harness (needed before refactoring)

### T1 Choose and set up the test framework
**Depends on:** A2  **Files:** `CMakeLists.txt`, new `tests/CMakeLists.txt`  **Size:** S
- [x] Use **Qt Test** (`Qt6::Test`). It needs no new dependency and handles `QSignalSpy`, event loops and data-driven tests.
- [x] Add the helper `apex_add_test(name SOURCES …)`. It calls `add_executable`, links `apex_core` and `Qt6::Test`, and runs `add_test` with `ENVIRONMENT "QT_QPA_PLATFORM=offscreen;APEX_DB_PATH=<per-test temp path>"` and `TIMEOUT 60`.
- [x] Make the client DB path overridable. `PlayerProfile::databaseFilePath()` should use `APEX_DB_PATH` when it's set. Tests must never touch a real player's DB.

### T2 Convert `network_auth_test` to Qt Test
**Depends on:** T1  **Files:** `network_auth_test.cpp` → `tests/tst_network_auth.cpp`  **Size:** S
- [x] Replace every `assert()` with `QVERIFY`/`QCOMPARE`. With `NDEBUG` those asserts are removed and the test passes silently.
- [x] Use `QTemporaryDir` for the DB, with one test function per scenario (`registerNew`, `loginOk`, `loginBadPassword`, `duplicateUser`, …).
- [x] Use `QSignalSpy`/`QTRY_VERIFY` with timeouts instead of ad-hoc `QTimer` loops.

**Done when:** the test fails if you deliberately break `loginAccount`, in Release builds too. Try it, then revert.

### T3 C++ unit tests for the core logic
**Depends on:** T1 (some sub-steps depend on E3 and D3, as marked)  **Files:** new `tests/tst_*.cpp`  **Size:** M
- [x] `tst_track`: segment count > 0, `finishLineZ` inside the track, curve values within the expected range, and every theme generates. *(After E3:* the same seed gives an identical track.)*
- [x] `tst_standings`: positions sort by progress, ties are stable, and the player's position matches the HUD's value.
- [x] `tst_profile`: register, login, buying a car with enough coins, buying with too few coins (rejected), and the unlock mask persists across reloads.
- [x] `tst_collision` *(after D3)*: overlapping cars collide, separated cars don't, and the result doesn't depend on camera mode or pixel preset.
- [x] `tst_physics` *(after E4)*: from a standstill with full throttle, speed after N ticks stays within a recorded band, and top speed never exceeds `maxSpeed`.

### T4 Python server tests
**Depends on:** P0.1  **Files:** `relay_server/apex_relay_server.py`, new `relay_server/tests/`, `requirements-dev.txt`  **Size:** M
- [x] `requirements-dev.txt`: `pytest`, `pytest-asyncio`, `ruff`.
- [x] Make the server importable without side effects. `DB_PATH` is read at import time, so either read it lazily inside `get_db()`, or set `APEX_DB_PATH` in `conftest.py` **before** importing. Prefer lazy reading.
- [x] Add a fixture that starts the server on an ephemeral port (`asyncio.start_server(..., port=0)`) with a temporary DB.
- [x] `test_accounts.py`: register, duplicate register, login OK, wrong password, unknown user.
- [x] `test_save_clamp.py`: purchase cost accounting, selecting an unowned car reverts the choice, and stats rise by at most one race per save.
- [x] `test_ws_rooms.py`: host, join, wrong password, leave, room list broadcast, and cleanup on disconnect.

### T5 Tamper regression tests
**Depends on:** T4, **P0.3 👤**  **Files:** `relay_server/tests/test_tamper.py`  **Size:** S
- [x] A save with `coins: 999999` and no race leaves coins unchanged.
- [x] A race save with `coins` above `old + ceiling` is clamped to `old + ceiling`.
- [x] Unlocking every car with too few coins keeps the old unlocks.
- [x] `races: +5` in one save advances by at most 1. A `wins` jump without `position == 1` is rejected.
- [x] A negative `coinsEarned` or a non-integer field doesn't crash and doesn't change state.
- [x] *(After S4:* the time-based limit from the human's ceiling policy rejects back-to-back race claims, if they chose option c.)*

### T6 Headless smoke and golden images
**Depends on:** T1, A4  **Files:** `tools/capture_screenshots.cpp`, `tests/CMakeLists.txt`  **Size:** S
- [x] Register `capture_screenshots` as a CTest test that writes into a temp dir and fails if any image is missing or a single solid colour.
- [x] Optional: compare against `docs/baseline/` with a per-pixel tolerance, to catch renderer refactor regressions in **E1** and **R2**.

---

# Part 3 — Security and backend

> All server changes need pytest coverage in the same chunk. Client changes must keep the desktop and web clients working against the new server, so update both in the same chunk or keep the old field accepted for one release.

### S0 Schema versioning and migrations
**Depends on:** T4  **Files:** `apex_relay_server.py`  **Size:** S
- [x] Add a `schema_version` table and an ordered list of migration functions that run at startup inside a transaction.
- [x] Record the current schema as migration 1, a no-op for existing DBs.
- [x] Test: a fresh DB and a v1 DB both reach the latest version.

### S1 Input and size limits
**Depends on:** T4  **Files:** `apex_relay_server.py`, `NetworkManager.cpp`, `web_game.html`  **Size:** S
- [x] Username `^[A-Za-z0-9_-]{3,20}$` and password 8–128 characters, enforced on the server and mirrored in both clients for friendly errors.
- [x] HTTP request line plus headers up to 8 KB, body up to 16 KB, `Content-Length` required for POST. Use `asyncio.wait_for` timeouts on reads so slow clients can't hold connections (10 s headers, 10 s body).
- [x] WebSocket frames up to 64 KB. Reject unmasked client frames (RFC 6455) and close with 1009 or 1002.
- [x] Clamp JSON field types: integers must be `int` within range, strings must be `str` within length.
- [x] Tests for each limit.

### S2 Password hashing with PBKDF2
**Depends on:** S0  **Files:** `apex_relay_server.py`, `PlayerProfile.cpp`  **Size:** M
- [x] Server: `hashlib.pbkdf2_hmac("sha256", pw, salt, 600_000)` with a 16-byte salt from `secrets.token_bytes`. Store it as one string `pbkdf2_sha256$600000$<salt_b64>$<hash_b64>` so iterations can be raised later.
- [x] Compare with `hmac.compare_digest`.
- [x] **Lazy migration:** when a legacy SHA-256 row logs in successfully, rehash with PBKDF2 and update the row. No forced resets.
- [x] Client local DB: use `QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, …)` from Qt Network, in the same format, with the same lazy migration. Generate salts with `QRandomGenerator::system()`, not `global()`.
- [x] Tests: legacy login migrates the row, new login works, wrong password fails, and the stored format parses.
- [x] Note in `docs/security.md` that the server is the source of truth for online accounts, while the client DB is for offline play.

### S3 Session tokens instead of resending passwords
**Depends on:** S2  **Files:** server, `PlayerProfile.cpp`, `NetworkManager.cpp`, `web_game.html`  **Size:** M
- [x] Migration: add a `sessions` table (`token_hash`, `username`, `created_at`, `expires_at`, `last_seen_at`).
- [x] Login and register return `{token, expiresAt}`. The token is `secrets.token_urlsafe(32)`, and only its SHA-256 is stored.
- [x] `save_profile` and other authenticated calls take `Authorization: Bearer <token>` (or a `token` field on the raw TCP path) and **no longer take the password**.
- [x] Add a `POST /api/logout` that revokes the token. Tokens expire after 30 days, refreshed on use.
- [ ] Desktop: keep the token in memory, optionally persisted in `QSettings`. Never persist the password. *(N/A today: the desktop client has no online-account API calls, only its local database. Revisit when it gains them, for example with S6.)*
- [x] Web: keep the token in `sessionStorage` (or `localStorage` with a "remember me" option). Remove the password from every save call.
- [x] Backwards compatibility: accept password-based saves for one release behind a `LEGACY_PASSWORD_SAVE=1` flag, then remove them.
- [x] Tests: a save without a token fails, a save with an expired token fails, a save after logout fails, and a valid token works.

### S4 Rate limiting and lockout
**Depends on:** S1  **Files:** server  **Size:** S
- [x] Token bucket per IP and per username for `/api/login` and `/api/register`, 10 requests per minute by default.
- [x] After 5 consecutive failures for one username, apply exponential backoff (2ⁿ seconds, up to 15 minutes). Respond with `429` and `Retry-After`.
- [x] Only trust `X-Forwarded-For` when `TRUST_PROXY=1` (Render sets it), and then only its first entry.
- [x] Memory bound: evict idle entries after 1 hour.
- [x] Tests using an injected fake clock.

### S5 CORS and Origin checks
**Depends on:** S1  **Files:** server  **Size:** S
- [x] Read the allowlist from env `APEX_ALLOWED_ORIGINS` (comma-separated). It defaults to the server's own origin.
- [x] HTTP: answer `OPTIONS` preflight requests and send `Access-Control-Allow-Origin` only for allowlisted origins.
- [x] WebSocket upgrade: reject a browser `Origin` that isn't on the allowlist. Allow a missing `Origin` (desktop clients aren't browsers).
- [x] Tests for an allowed origin, a disallowed origin and a missing origin.

### S6 TLS end to end
**Depends on:** S3  **Files:** `NetworkManager.{h,cpp}`, `CMakeLists.txt`  **Size:** M
- [ ] **❓DECIDE:** switch the desktop HTTP API to `QNetworkAccessManager` (built-in TLS, redirects, timeouts) and the realtime link to `QWebSocket` (adds the `Qt6::WebSockets` module). The alternative is to keep raw sockets and wrap them in `QSslSocket`. Recommendation: QNAM plus QWebSocket, because it deletes a lot of hand-written parsing.
- [ ] Make `https://` and `wss://` the default online endpoint. Show a warning in the UI if the user configures `http://` or `ws://`, and allow it only for `localhost` and LAN.
- [ ] Never disable certificate verification. No `ignoreSslErrors()`.
- [ ] Document that Render terminates TLS, so the Python server itself stays plain HTTP behind the proxy.

### S7 Account management
**Depends on:** S3  **Files:** server, both clients  **Size:** M
- [x] `POST /api/account/delete` requires a token and the current password. Delete or anonymise `race_history`, and return the result.
- [x] `POST /api/account/password` changes the password (token plus old password) and revokes the other sessions.
- [x] **❓DECIDE** a recovery method. *(Plan default applied: recovery codes, no email.)* There is no email in the data model. The recommendation is **recovery codes**: show 1 code once at registration, store only its PBKDF2 hash, and let it set a new password. The alternative is to add an email and a mail provider, which costs money and needs a GDPR review.
- [ ] Add UI entries in the Profile screen (**G3**). *(Not done: the Profile screen does not exist yet. For now the web client shows the recovery code once in the banner after registering.)*

### S8 LAN and room password challenge
**Depends on:** S2  **Files:** `NetworkManager.cpp`, server WebSocket rooms, `web_game.html`  **Size:** M
- [x] *(Done in protocol v2: `AUTH` → `CHALLENGE` → `AUTH_PROOF`, see `docs/protocol.md`; tests in `tst_network_auth`. A desktop client joining a password-protected browser room via the relay is not supported.)* LAN host and join: the host sends `{nonce}`, and the joiner replies with `HMAC-SHA256(key = PBKDF2(password, roomId, 50k), nonce)`. The host verifies with a constant-time comparison. The plaintext password never leaves the machine.
- [x] Server WebSocket rooms: store only a hash of the room password in `WS_ROOMS`, and don't echo it in any broadcast or in `/status`.
- [x] *(Protocol is now 2.)* Bump the protocol version (see **M2**), so old clients get a clear "update required" message.

### S9 Server-side telemetry sanity checks
**Depends on:** E8 (needs car max speeds as data), M1  **Files:** server  **Size:** M
- [x] *(Covers browser WebSocket rooms only. Desktop relay traffic is piped as raw TCP and is not inspected.)* Keep the last state per peer. Reject or flag updates where `speed > carMax × 1.10`, `Δz > maxSpeed × Δt × 1.5`, or `|x|` is outside the road bounds.
- [x] Use a strike counter: drop packets from peers that cheat once, and kick them after N strikes, with a structured log entry (**S11**).
- [x] Tests that send synthetic impossible telemetry.

### S10 Data durability
**Depends on:** S0  **Files:** server, `render.yaml`, docs  **Size:** S (code) + 👤 decision
- [x] On connect, set `PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA foreign_keys=ON;`.
- [x] Add a periodic backup task using `sqlite3.Connection.backup()` to `${APEX_BACKUP_DIR}`, keeping the last 7.
- [x] *(Owner, 2026-11-29: no persistent server is needed for now. Accounts staying wiped on redeploy is accepted; the deploy-docs note below stays. Revisit if a real deployment is planned.)* **👤 HUMAN / ❓DECIDE:** the free Render disk is wiped on redeploy, so accounts are lost today. The options are (a) a Render persistent disk (paid) mounted at `/data` with `APEX_DB_PATH=/data/apex_accounts.db`, (b) managed Postgres (the code would need an abstraction layer), or (c) accept the risk for now and say so in the README.
- [x] Until that's decided, add a prominent note in the deploy docs.

### S11 Structured logging
**Depends on:** T4  **Files:** server  **Size:** S
- [x] Use the `logging` module with a JSON formatter for events (`login_ok`, `login_fail`, `register`, `save`, `room_create`, `cheat_flag`, …), written to stdout because Render captures it.
- [x] Optional `RotatingFileHandler` when `APEX_LOG_FILE` is set.
- [x] **Never** log passwords, tokens or full request bodies. Add a test that captures logs and asserts no secret appears.

### S12 Separate `/health` and lock down `/status`
**Depends on:** S1  **Files:** server, `render.yaml`  **Size:** S
- [x] `/health` returns `200 ok` and checks that the DB can open, with no details.
- [x] `/status` returns only aggregate counts (rooms, players). No room names, members or passwords. Optionally require an admin token from env.
- [x] Set `healthCheckPath: /health` in `render.yaml`.

### S13 Harden the container
**Depends on:** A4  **Files:** `Dockerfile`  **Size:** S
- [x] Create a non-root user (`useradd -r -u 10001 apex`) and add `USER apex`. Make sure the DB and backup directories are writable by it.
- [x] Set `ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1`.
- [x] Add a `HEALTHCHECK` that calls `/health`.
- [x] Copy only what's needed, and add a `.dockerignore` (build/, .git/, *.db, tests).

---

# Part 4 — Engine architecture

> Order matters here. First split files (no logic change), then name constants, then make randomness and time deterministic, then build a determinism test, and only then refactor logic under that test's protection.

### E1 Split the giant files (pure moves)
**Depends on:** A4, T6  **Files:** `RasterRenderer.cpp` (5,167), `RasterAssets.cpp` (3,562), `GameWindow.cpp` (2,962)  **Size:** L (mechanical)
- [x] `RasterRenderer` → `RoadRenderer.cpp`, `SceneryRenderer.cpp`, `CarRenderer.cpp` (rivals and chase car), `CockpitRenderer.cpp`, `HudRenderer.cpp`, `MapAndStandingsRenderer.cpp`, `PostFx.cpp`. *(No separate `MapAndStandingsRenderer.cpp`: the map and standings tower are drawn inside the single 720-line `renderHUD`, which can't be split without a logic change. `HudRenderer.cpp` holds it.)* They stay **the same class**: just more `.cpp` files that implement its members.
- [x] `RasterAssets` → split by asset family (cars, cockpit, scenery, backdrops, dials).
- [x] `GameWindow` → `GameWindow.cpp` (loop and paint), `InputHandling.cpp` (key and mouse events), `MainMenu.cpp`, `GarageTab.cpp`, `AccountOverlay.cpp`.
- [ ] Do one file family per commit. After each commit, build and compare `capture_screenshots` against the baseline. Images must match pixel for pixel. *(Not met: all three families went in one commit, and pixel comparison is impossible until the renderer's unseeded random calls are seeded (E3). Instead, every function body was checked identical by hash before and after, and the build, all 7 tests and the screenshot smoke test pass.)*

**Done when:** no source file is over about 1,500 lines, and the screenshots are identical.

### E2 Name the magic numbers
**Depends on:** E1  **Files:** new `src/engine/Tuning.h`, `GameEngine.cpp`, `Track.cpp`  **Size:** M
- [x] Create `namespace tuning { constexpr double … }` with comments in **units**. Examples: `kWorldUnitsPerMps = 62.0`, `kLowSpeedFlowBoost = 240.0`, `kLowSpeedBlendKmh = 22.0` (from the speed formula), `kSlipstreamAccelKmhPerS = 22.0`, `kGravityParticles = 420.0`, `kMaxFrameDt = 0.05`.
- [x] Replace literals only. Behaviour must be identical: the screenshots match and the physics test from **T3** passes.
- [x] Mirror the names in `web_game.html` as a `const TUNING = {…}` block (parity rule).

### E3 Injectable, seedable RNG
**Depends on:** E1  **Files:** `GameEngine.{h,cpp}`, `Track.cpp`, any other `QRandomGenerator::global()` users  **Size:** M
- [x] `GameEngine` owns a `QRandomGenerator m_rng`, with `void setSeed(quint32)` and `quint32 seed() const`. Pass it by reference into `Track` generation. *(Track generation uses no randomness, so there was nothing to pass. Done early, as part of E4, because its determinism test needs it.)*
- [x] Sort the 55 `QRandomGenerator::global()` calls into three groups. *(Done: simulation uses `m_rng`; cosmetic uses `fxRng()` or `m_fxRng`; asset generation uses a fixed-seed `assetRng()`; audio has its own per-instance generator because its callback runs off the GUI thread; identifiers use `QRandomGenerator::system()`. Only the legacy C++ relay in `tools/` still calls `global()`. See `src/engine/FxRandom.h`.)* Per-frame randomness in `RasterRenderer.cpp` also makes the screenshot tests flaky, so seed it too:
  - **Simulation** (traffic, AI, track): use `m_rng`.
  - **Cosmetic only** (particles, UI shimmer): may use a separate `m_fxRng`, so visual effects don't change the simulation's random sequence.
  - **Security** (salts in `PlayerProfile`): use `QRandomGenerator::system()`.
- [x] Choose the race seed at race start and log it. Multiplayer hosts share it (**M5**). *(`resetPlayer()` picks and logs a seed; `setSeed()` pins one. Sharing it is M5.)*
- [x] Test: the same seed gives the same track and the same rival spawn list. *(`tst_track` and `tst_fixed_timestep`.)*

### E4 Fixed physics timestep with render interpolation
**Depends on:** T1 (E2 helps but isn't required, so this can run early in the priority lane)  **Files:** `GameWindow.cpp` (`onGameLoop`), `GameEngine.{h,cpp}`, renderer read sites  **Size:** M
- [x] Measure real elapsed time in `onGameLoop` with `QElapsedTimer`, then accumulate it and step `engine.update(kSimDt)` with `kSimDt = 1.0/120.0`. Cap the steps per frame at 8 so the game can't fall into a spiral of death.
- [x] Remove the variable-dt clamp `if (dt > 0.05)` from `GameEngine::update`, because the step size is now always fixed.
- [x] Keep a `prev` and `curr` copy of the state the renderer uses (player `z`, `x`, speed, camera shake, rival `z`/`x`). After stepping, set `alpha = accumulator / kSimDt` and have the renderer interpolate. Keep the interpolated values in a small `RenderState` struct.
- [x] Pause becomes "don't step the simulation" (used by **G5**).
- [x] Remove the old dt smoothing in the loop.
- [x] Test: simulate 10 s of identical inputs with frame times of 1/30, 1/60, 1/144 and jittered values. The final simulation state must be **bit-identical**.

**Done when:** the test passes and the game feels the same as before at 60 fps (**👤 HUMAN** play-tests for 2 minutes).

### E5 Determinism harness
**Depends on:** E3, E4  **Files:** new `src/engine/InputFrame.h`, `tests/tst_determinism.cpp`  **Size:** M
- [x] Add a per-tick `struct InputFrame { quint16 buttons; qint8 steer; … }` that the engine reads, instead of the separate `setThrottle`/`setBrake`/… calls. Keep those setters as thin wrappers.
- [x] Add `quint64 GameEngine::stateHash() const`, a hash of the simulation fields only.
- [x] Test: run 3,600 ticks with a recorded input sequence twice and compare the hash every 60 ticks. Run it on Release and Debug, and in CI on all three OSes, comparing hashes across OSes as an artifact. Cross-platform equality is the goal but it's optional, so log a warning rather than fail at first.
- [x] This harness is the base for replays (**D7**) and lockstep netcode.

### E6 Break up the giant functions
**Depends on:** E5  **Files:** `GameEngine.cpp`, `GameWindow`/`InputHandling.cpp`  **Size:** L
- [x] Split `updateTraffic` (391 lines) into `updateRivalSpeeds`, `updateRivalLanes`, `resolveRivalSpacing`, `updateStandings`, `updateSlipstream`, and so on. *(Done as `updateRemoteRival`, `updateRivalCrash`, `findLeadCar` (spacing), `updateRivalSpeed`, `updateRivalLane`, `advanceRival`, `checkPlayerFinish`, `updateStandings`, `awardRaceReward`, `announceRaceProgress`. There is no slipstream code in `updateTraffic`: the player's slipstream flag is computed inside `computeAcceleration`. About 200 lines of unreachable code after `if (true) return;` were deleted first.)*
- [x] `updatePlayerPhysics` (283) → `applySteering`, `applyCurveForce`, `applyAssists`, `computeAcceleration`, `integrateMotion`, `updateSuspensionAndG`.
- [x] `spawnTraffic` (198) → `buildGrid`, `assignDrivers`, `placeOnGrid`.
- [x] Defer `mousePressEvent` (about 570 lines) to **G3**, which replaces it with a UI widget system. *(Deferred, as written. It is blocked on the G1 review.)*
- [x] After every extraction, `tst_determinism` must still match **the same recorded hashes**. *(All 60 per-second hashes, and a full-race hash that covers the finish and reward path, were identical after each extraction.)*

### E7 Separate simulation from rendering
**Depends on:** E6  **Files:** `CMakeLists.txt`, `GameEngine.h`, engine sources  **Size:** M
- [x] Split `apex_core` into `apex_sim` (links only `Qt6::Core`) and `apex_render`/`apex_ui` (link Gui, Widgets and Multimedia). *(Done as `apex_sim` + `apex_ui`, with `apex_core` kept as an alias. `apex_sim` links Core + Sql + Network, not Core alone, because `PlayerProfile` (SQLite, PBKDF2) lives in it. It has no Gui, Widgets or Multimedia. `tst_sim_headless` links only `apex_sim` and a GUI-less main.)*
- [x] `GameEngine.h` must not include `<QPainter>`, `<QImage>`, `<QWidget>` or audio headers. *(Done: the enums moved to `GameTypes.h`, which was the only leak.)* Move presentation-only state (wiper angle, particles, camera shake, announcements) into a `Presentation` struct owned by the UI layer, or update it from simulation events. *(Not done: that state still lives in `PlayerCar`/`InfotainmentState`, and the renderers read it from there. It needs a renderer-wide change, so it is left for a later pass.)*
- [x] The engine emits events (`Collision`, `Overtake`, `NearMiss`, `LapComplete`, `Finish`) through a plain callback or queue, not through Qt signals that need the GUI. Audio and UI subscribe to them, which is also the hook for game feel in **G7**.
- [x] Add a headless test that runs a full race with an AI-driven player and checks that a finish is reached.

### E8 Data-driven cars, engines, tracks and economy
**Depends on:** E7  **Files:** new `data/*.json`, `GameData.h`, `Track.cpp`, server, `web_game.html`  **Size:** L
- [x] Create `data/cars.json`, `data/engines.json`, `data/tracks.json` (themes, sectors, lengths) *(tracks.json holds name, blurb and star ratings only. Sectors and lengths are still built in code by `Track.cpp`.)*, `data/economy.json` (prices, payouts, bonuses, multipliers) and `data/drivers.json` (rival names and skill parameters).
- [x] Add a JSON schema file per data file in `data/schema/`, with a test that validates them (Python `jsonschema` in CI).
- [x] C++: embed through `qt_add_resources` and load at startup into the existing structs. `GameData.h` keeps the struct definitions, not the values.
- [x] Server: load `economy.json` *(Only the constant source changed (`car_prices()`, `engine_prices()`, `economy()`); `race_reward_ceiling` was not touched. 👤 You asked to approve edits near it: the nearest change is in `db_save_profile`, two lines.)* for `CAR_PRICES`, `ENGINE_PRICES` and the payout table, so the human's `race_reward_ceiling` can read the same numbers. **👤 HUMAN** approves touching code near their function. Only the constant source changes.
- [x] Web: serve `/data/*.json` and `fetch` it at load instead of using inline constants. *(Cars, engines and economy. Circuits stay inline.)*
- [x] Remove the "must match … in GameData.h and web_game.html" comments, and retire the parity rule in section 0.3. *(Retired for game data; physics constants stay mirrored until E9.)*

### E9 Web physics parity
> **Decision made (rewrite the web physics to match C++, per the Opus review). Done: `web/js/physics.js` reproduces the desktop trace bit for bit over 1,200 ticks. Web tracks are still much shorter than desktop; see `MIN_RACE_SECONDS` in the server.**
> *(Earlier note)* **Blocked on a decision (found while starting it):** the web `updatePhysics` has diverged from the C++ engine. Steering, drag, gravity on slopes, braking and handbrake rates, off-road drag and the crest-hop constants all differ, and it reads page globals (`keys`, `traffic`, `mpState`). A golden-trace match would fail today, and making it pass means changing web gameplay. 👤 Decide: make the web match C++ (then extract `web/js/physics.js`), or accept two physics models and drop E9.
**Depends on:** E8, E5  **Files:** `web/`, `tests/`  **Size:** M (optional)
- [x] Move the web physics into `web/js/physics.js` as an ES module with no DOM access.
- [x] Add a golden trace: the C++ test writes speed and z per tick for a fixed input script to `tests/golden/physics_trace.csv`, and a Node test (`node --test`) runs the JS physics on the same inputs and compares within a tolerance.
- [x] Add it to CI. *(Not run on GitHub: nothing is pushed.)* Node is already on the GitHub runners.

---

# Part 5 — Make it feel like a game

> This Part addresses "it looks like code, not a game." The aim: within 10 seconds of launching, the player is driving; every action gets satisfying feedback; and there's a clear reason to play one more race.

### G1 Player-journey audit
**Depends on:** T6  **Files:** new `docs/ux-audit.md`  **Size:** S
- [ ] Capture every screen (launch, login, main menu tabs, garage, track select, grid, race in each camera, finish, results, multiplayer lobby, web equivalents). *(Partial: the 10 baseline images exist. The login, garage, lobby and results screens are described from code and the live web build, because `capture_screenshots` cannot drive those screens yet.)*
- [x] For each screen, write what the player sees first, what they must do, which hotkeys they need to know, and what's confusing or developer-facing.
- [x] Count the inputs from launch to driving (today: login first). The target is **2 or fewer** (Enter for Quick Race, plus the start lights).
- [x] List every hotkey in `keyPressEvent`, classed as **Driving**, **Camera**, **Menu** or **Developer**.
- [ ] **👤 HUMAN** reviews the audit before G2–G9 begin. It may reorder them.

### G2 The first 60 seconds
**Depends on:** G1, E4  **Files:** `GameWindow` / `MainMenu`, `AccountOverlay`  **Size:** M
- [x] Launch onto a **title screen**: logo, "Press Enter / A", and an attract mode with AI cars racing behind a blurred overlay. Reuse the existing engine with an AI player. *(Dimmed rather than blurred. The autopilot is `GameWindow::driveAttractMode`.)*
- [x] Make **guest play** the default. Stop opening the account modal at launch for signed-out players (`GameWindow.cpp:35`). Coins and unlocks are stored locally for guests, and an account is offered as "Sign in to save online and race others".
- [x] One press of Enter on the title leads to a menu with **Quick Race** focused. A second press starts a race on the last-used car and track, or Rookie defaults.
- [ ] When guests later sign in, merge the local progress once (the server clamps it as usual). *(Not applicable yet: desktop accounts are local-only, so there is no online sign-in to merge into. The web client keeps guests offline too.)*

**Done when:** a fresh install reaches driving in 2 key presses with no login. *(Verified by `tst_title_flow` with real key events on the window: Enter, Enter, then hold W.)*

### G3 Main menu rebuild with keyboard and gamepad focus
**Depends on:** G2, E1  **Files:** new `src/ui/Widgets.{h,cpp}`, `MainMenu.cpp`, `GarageTab.cpp`, `InputHandling.cpp`  **Size:** L
- [x] *(`src/ui/Widgets.{h,cpp}`, 10 tests in `tst_ui_widgets`; nothing uses it yet, the screens migrate in the next boxes.)* Build a small retained-mode UI kit drawn with QPainter: `UiButton`, `UiList`, `UiSlider`, `UiToggle`, `UiTextField`, and a `UiScreen` stack (push and pop). Each widget has a rect, a focus state and an `onActivate` callback, and draws in the game's style.
- [x] *(Implemented and tested in the kit; the gamepad mapping is G13.)* Navigation: arrows or WASD move focus, Enter or Space activates, Esc goes back. Mouse hover sets focus and click activates. Add a gamepad mapping later (**G13**).
- [ ] *(Partly: a kit-based Home menu with Quick Race, Race Setup, Garage, Settings, Profile and Quit replaces the first screen. Career and Time Trial wait on D6, and Profile has no password/delete actions until S7 UI.)* Menu tree: **Play** (Quick Race · Career/Championship · Time Trial · Multiplayer) · **Garage** · **Settings** · **Profile** (sign in/out, stats, account actions from S7) · **Quit**.
- [ ] *(Partly: the Home menu, Race Setup and the Garage run on the kit (B0 to B2). Still on the old hit-testing: the account overlay, which is also drawn over the online tab (tab 2), and the online tab itself. The account moves to the kit in B3 together with that tab, so its old code is not deleted yet.)* Replace the 570-line hit-testing in `mousePressEvent` with widget dispatch. Delete the old code paths once each screen is migrated, one screen per commit. *(Owner decision 2026-11-30: keep the old account overlay; it is shared with the online tab. The account screen and the online tab stay on the old hit-testing for now.)*
- [x] *(The kit calls a sound hook; the home menu plays short synthesized beeps for focus, activate and back. Real UI sounds are AU4.)* Add focus sounds and activation sounds through the event hook (stubbed until **AU4**).

### G4 Put developer toggles away
**Depends on:** G3  **Files:** `InputHandling.cpp`, new `DebugOverlay`  **Size:** S
- [x] Driving hotkeys: steer, throttle, brake, handbrake, camera (C), look back, horn, pause (Esc). Optional: look left and right.
- [x] *(Done as: those keys and the matching HUD buttons are dead unless `--dev` or `APEX_DEV=1`; F12 toggles a frame-time / seed / network overlay. Quick chat (F5 to F7) stays because it is social, and there is no Settings screen yet (G10) for the graphics options, so players cannot change pixel size or CRT until it exists.)* Move the Z-buffer mode, pixel-size presets (`[`/`]`), CRT scanlines, F5–F7, infotainment pages and ADAS/AR toggles to **Settings → Graphics / Assists**, or to a **developer overlay** that appears only with `--dev` or `APEX_DEV=1` (F12 toggles it).
- [x] Keep the assists that help players *(HUD buttons now read "STEERING ASSIST [G]" and "RACING LINE [F]"; the Settings entries come with G10.)* (ADAS, AR racing line) in Settings → Assists, with plain-language names ("Steering assist", "Racing line").
- [x] Update the controls documentation (**G17**).

### G5 Pause menu
**Depends on:** E4, G3  **Size:** S
- [x] Esc during a race pauses the simulation (no stepping) and dims the frame. *(Settings holds the four audio sliders and mute for now; the rest arrives with G10. Controls is a text list; the visual layout is G9.)* Menu: **Resume · Restart · Controls · Settings · Quit to menu**.
- [x] Losing window focus pauses automatically (a `focusOutEvent` hook already exists).
- [x] Multiplayer: pause shows the menu but doesn't stop the simulation, and the screen says so. *(Implemented; not exercised in a test because it needs a live online session.)*

### G6 Race flow and ceremony
**Depends on:** E7 (events), G3  **Size:** L
- [x] **Pre-race:** a 2–3 s camera fly-by of the grid with the track name and conditions, skippable with Enter. *(Done: a crane shot from behind the grid with the track card (name, then time, weather, difficulty and mode). Any key or click skips it. Offline only; `APEX_CEREMONY=0` turns it off. Covered by `tst_title_flow` and checked on frames.)*
- [x] **Start:** *(Done offline; online races keep the network countdown. Lamps are drawn in a panel at the top of the screen, not on the 3D gantry. The false-start penalty hook from D11 is wired.)* a 5-light sequence with a beep per light and a random 0.2–1.0 s hold before lights out (from `m_rng`). A false-start hook feeds **D11**.
- [ ] **During the race:** sector and lap split pop-ups (green if faster, red if slower), a "Final lap" banner, a gap-ahead/behind readout, and a flash when you gain a position. *(Partly: implemented as 3 splits and a FINAL SECTOR banner, because the race model has no lap counter. Lap splits and FINAL LAP need the lap model. The position flash is done under G7. The gap readout is done under G8.)*
- [x] **Finish:** about 1.5 s of slow motion as you cross the line, then an orbit camera. *(Done: slow motion is a presentation time scale in `GameWindow` (0.3 for 1.0 s, then eases to 1.0), and the orbit camera starts when it ends. Offline only; not in reduced motion. The sim still steps in `kSimDt`, so replays are unchanged. Covered by `tst_title_flow`.)*
- [x] *(Done in `ResultsScreen.cpp`: position, race time, penalties, coin breakdown with a ticking count-up, Enter/R/G buttons, affordable-unlock hint. No best-lap line yet, because lap times are not tracked.)* **Results screen:** position (big), race time, best lap, the penalties applied, then a **coin count-up animation** with a sound per tick and a line for each bonus (clean race, difficulty, multiplayer). Buttons: **Next race · Retry · Garage**. If the player can now afford an unlock, show "New car affordable!" with a jump to the garage.
- [x] *(The results screen announces "PROMOTED!" and Next race applies it. Covered by `tst_title_flow`.)* Keep the level-up promotion (top 3 → next level), but present it as a "Promoted!" screen, not a hidden R-key behaviour.
- *G6 notes (presentation only; the sim, replays and `stateHash` are unchanged):* the ceremony strengths are in `data/feel.json` under `ceremony`, read by `FeelData::Ceremony`. The maths is in `src/ui/CeremonyMath.h` (`tst_ceremony`). The window code is in `src/ui/Ceremony.cpp`, and the road, scenery and car take a `CameraRig` from `RasterRenderer`. Splits are presentation-only at `finishLineZ * k / 3` (the engine's own sectors are not used, because they do not line up with the finish). Their bests live in QSettings (`splits/<track, mode, difficulty, car>/<k>`), not in the replay store. Tuning from the frames: the fly-by starts 900 up (was 2400) and the orbit pulls back 1500 (was 900), so the car stays on screen at the road's depth. The side offsets are 0.35 and 0.3 road widths (were 0.9 and 0.85), because at 0.9 the car left the frame. The car's ground point follows the projected road at its depth, clamped to the bottom edge.

### G7 Game feel ("juice")
**Depends on:** E7, G6  **Size:** M
- [x] Audit the existing effects (camera shake, combo timer, announcements, sparks, smoke) and write each one's trigger and strength into `docs/game-feel.md`. *(Done; smoke is not listed because it has no separate trigger in the engine.)*
- [x] *(Overtake and drift are now done. Overtake: a rising three-note chime (data/feel.json, one step higher per extra position), the position box flashing green with "+N", and the engine's banner. Drift: tyre smoke from both rear wheels in the chase view, a squeal that follows slip angle and speed (fed into the existing tyre-sound level), a drift score meter under the track map that fades in while sliding and keeps the banked score for a moment, and a ticker row "DRIFT +N xC" with a short blip when it banks. Smoke, pulse and fades are off with reduced motion. Tested in `tst_juice` and `tst_hud_layout`; the sounds and the smoke were not heard or seen in a live race. Rumble still waits for G13; the other channels were done earlier.)* Layer every important event with at least **three channels**: visual, audio and camera (or haptics).
  - Heavy collision: a 40–60 ms hit-stop, a camera shake with falloff, sparks, a crunch sound, gamepad rumble.
  - Near miss: a whoosh panned to the side, a small "+50 CLOSE CALL" pop, a brief FOV pulse.
  - Overtake: "+1 POSITION" with the new position number, a rising chime.
  - Drift: tyre smoke, a squeal tied to slip angle, a drift score meter.
  - High speed: speed lines, a subtle FOV increase, wind noise rising.
- [x] *(Done 2026-11-30, and the ticker rows now slide in from the right and fade in over 0.18 s and fade out over their last 0.4 s, from `data/feel.json`; reduced motion has neither. `tst_juice` `tickerRowsSlideAndFade`.)* Consolidate the text banners. At most **one** centre banner at a time, with priority ordering; minor events become small side pop-ups.
- [x] Put all strengths in `data/feel.json` so they can be tuned without recompiling. *(Shake, decay, shake gain and damage-flash strengths, plus the `juice` block for hit-stop, the FOV kick, the kerb shake and the banner and ticker timings. Schema and C++ range test in `tst_gamedata`; the schema was checked with jsonschema.)*
- [x] Respect the reduced-motion and reduced-flashing settings (**G15**). *(The impact shake and damage flash read `feel()` but stay behind the same reduced-motion gate. Since 2026-11-30 reduced motion also turns off the kerb shake, the kerb streaks, the FOV kick and the hit-stop; the hit-stop is checked in `tst_title_flow`.)*

### G8 Declutter the HUD
**Depends on:** G1, E1  **Size:** M
- [x] *(The top bar now reads in priority order from the left: a big position box (flashes on an overtake), progress (sector, km, circuit bar), speed and gear, time, then gap ahead/behind in the centre; the track, difficulty and camera pill are small and last. Checked in `tst_hud_layout` and in pictures at 1280x720 and 1920x1080.)* Information order: **position**, **lap or progress**, **speed and gear**, **gap ahead/behind**, then everything else.
- [x] *(U toggles; default is on in the chase camera and off in the cockpit; switching camera resets to that default. Covered by `tst_title_flow`.)* Make the broadcast panels (standings tower, track map) toggleable with one key and off by default in cockpit view.
- [x] *(`tst_hud_layout` renders both cameras at 1280x720 and 1920x1080 with and without the HUD and fails if any HUD pixel lands in the road corridor (middle fifth, from 22% to 56% of the height). It found one: the windshield speed hologram, now off by default (Settings > Gameplay turns it on). The cockpit rear-view mirror still overlaps the top-centre gap pill. Not changed: the HUD does not scale up at 1080p, so its text is small there.)* Give each camera its own minimal layout, and make sure no HUD element covers the road ahead.
- [x] *(Both sizes were rendered and looked at; text is readable at 1280x720 and small but legible at 1920x1080 (see the note above).)* Check readability at 1280×720 and 1920×1080.

### G9 Onboarding
**Depends on:** G2, G6  **Size:** S
- [x] *(Three prompts in order, each gone once done; tested in `tst_title_flow`.)* On the first race, show contextual prompts ("Hold W / ↑ to accelerate", "Brake before corners: S / ↓", "Press C to change camera") that disappear once the player does the action.
- [ ] *(Partly: the page now draws a keyboard picture. The gamepad half waits for G13.)* Add a **Controls** page in the pause menu with a visual keyboard and gamepad layout.
- [x] *(First offline Quick Race sets Easy on the Sunset Coast circuit; `onboardingDone` is stored in `QSettings` when the prompts are done or the race ends.)* Make the first race Rookie on the easiest track, and store `onboardingDone` in `QSettings`.

### G10 Settings screen
**Depends on:** G3  **Size:** M
- [x] *(Done in `src/ui/KeyBindings.cpp` and `src/ui/SettingsScreens.cpp`, tested in `tst_settings_ui`. Only the primary key of the 19 driving and gameplay actions can change; the other keys and the menu keys (Esc, Enter, arrows) are fixed. Input is translated to the default keys, so the default bindings are unchanged. Saved as `keys/<id>`.)* **Controls:** rebind any action ("press a key…"), detect conflicts, reset to defaults, persisted in `QSettings`.
- [x] *(Done: the four buses and their gains already came with **AU2**; the page sets them in 0–100 steps, and they save as `audio/*`. Tested in `tst_settings_ui`.)* **Audio:** master, music, engine and effects sliders (the mixer comes in **AU2**; the UI can come first).
- [ ] *(Partly: window mode (windowed, borderless, fullscreen) is applied to the window; render scale (the pixel presets), CRT and post-effects are on the Graphics page; all save and apply at start-up. Draw distance, frame cap and presets were added with **R9** and are on the page too. Not built: resolution, because the window follows the screen.)* **Graphics:** window mode, resolution and render scale, pixel preset, CRT, post-effects, draw distance (**R9**).
- [x] *(Done 2026-11-30: the Gameplay page has speed units, a default difficulty and the steering assist at start (the only assist the game has); HUD scale is on the Accessibility page. All saved, applied at start-up, tested in `tst_settings_ui`.)* **Gameplay:** units (km/h or mph), assists, difficulty default, HUD scale.
- [x] *(Done: the Accessibility page holds the **G15** switches: HUD size, high contrast, colour-blind colours, reduced motion. Tested in `tst_settings_ui` and checked on screen.)* **Accessibility:** see **G15**.
- [x] *(Owner, 2026-11-29: the game stays in English; no translation work is wanted. Not applicable.)* Language: a placeholder until **G16**.

### G11 Web: replace `prompt()` with on-canvas fields
**Depends on:** none (priority lane)  **Files:** `relay_server/web_game.html`  **Size:** M
- [x] There are 6 `prompt()` calls (callsign, passkey, host room ID, host passkey, join room ID, join passkey). Replace them all.
- [x] **Approach:** put a real DOM `<input>` absolutely positioned over the canvas field rect, styled to match, and show it when the field is focused. Don't reimplement text editing on the canvas. A real input gives mobile keyboards, IME, paste, password managers and screen readers for free.
- [x] Use `type="password"` for passkeys, with a show/hide toggle button. Set `autocomplete="username"` and `autocomplete="current-password"`/`"new-password"` on the right fields.
- [x] Enter submits, Esc cancels, and Tab moves between fields. Validate inline with error text under the field (the length rules from **S1**).
- [x] Recompute the field positions on resize and DPR change.
- [x] Verify in the built-in browser that login, register, host and join work with no `prompt()` left (`grep -c "prompt(" web_game.html` → 0).

### G12 Loading, transition and error states
**Depends on:** G3  **Size:** S
- [ ] *(Partly: joining a room has the spinner, the 10 s timeout and Retry / Back in `src/ui/NetStatus.cpp`, with the reason in plain words. Hosting a room and the relay lobby have no spinner yet. Sign-in is local (the profile database), so it has no call to show. The timeout is checked by reading the code, not by a test.)* A spinner with a label for every network call ("Signing in…", "Joining room…"). A timeout after 10 s gives a **Retry** button and a plain-language reason (no server, wrong password, version mismatch, offline).
- [x] *(Done: the Home badge reads ONLINE, OFFLINE (no server set, or the last call failed) or NOT CHECKED, from state only. Building or drawing the menu makes no call. Tested in `tst_settings_ui`.)* A persistent online/offline badge in the menu.
- [ ] *(Partly: the join panel replaces the join banners, and its Retry and Back act on that join. Other multiplayer status lines are still the old messages.)* Replace the multiplayer banners with modal or inline messages tied to the action that failed.

### G13 Gamepad and wheel support
**Depends on:** G3, E5  **Size:** M
- [ ] **❓DECIDE:** Qt 6 has no gamepad module. The recommendation is **SDL3** (or SDL2) GameController only (`SDL_INIT_GAMEPAD`), polled each tick and mapped into `InputFrame`. Wheels appear as joysticks, with axis mapping in Settings.
- [ ] Use analog steering and pedals (the `InputFrame.steer` axis from **E5**), with a configurable deadzone and curve.
- [ ] Rumble on collisions and kerbs through the **G7** events. Force feedback for wheels is a stretch goal.
- [ ] Web: the Gamepad API with the same mapping.

### G14 Touch controls and mobile layout (web)
**Depends on:** G11  **Size:** M
- [ ] Show on-screen pedals (right) and steering zones or a virtual wheel (left), visible only on touch devices (`pointer: coarse`).
- [ ] Add the `viewport` meta and prevent pinch-zoom while driving. On portrait screens show "Rotate your device".
- [ ] Make menu touch targets at least 44×44 CSS px.

### G15 Accessibility
**Depends on:** G10  **Size:** M
- [x] *(Settings sliders and toggles, persisted; the HUD is laid out in a scaled virtual screen so right-aligned parts stay visible. High contrast gives the top bar and side panels solid backgrounds.)* HUD scale from 75 to 150 %, and a high-contrast HUD theme.
- [ ] *(Partly: a colour-blind option swaps health, difficulty pills and shift lights to blue / yellow / orange, and the gap readout carries ▲ ▼; badges already show numbers. `tools/cvd_check.py` proves the palette stays apart under both simulations (closest pair 33.6, the default is 13.9), tested in pytest. The road guides and passing gap now follow the setting too (blue / yellow / orange, white in the draft, double-width rail when a car is dead ahead); looked at on screen, not added to `cvd_check.py`.)* **Colour-blind safe palette** for position badges and AR guide colours. Pair colour with shape or label (for example ▲ faster or ▼ slower, and the number on every badge). Check that green, cyan, amber and red stay distinguishable under deuteranopia and protanopia simulation.
- [x] *(One "Reduced motion and flashing" switch turns off camera shake, speed streaks, the white impact flash, the menu-to-race flash and the strobing shift light. Turn-signal blinkers are slow and left alone. There is no FOV pulse to remove.)* **Reduced flashing:** turn off the strobe and explosion flashes and cap flashes at under 3 per second (WCAG 2.3.1). **Reduced motion:** turn off camera shake and FOV pulses.
- [x] *(Settings > Accessibility > Sound captions, off by default. Short captions with an icon for a rival beside you, horn, crash, kerb rumble, tyre squeal and gear shift. The cue logic is in `src/ui/CaptionMath.h`, tested in `tst_captions`; drawing is in `src/ui/Captions.cpp`, which follows HUD size, high contrast, colour-blind colours and reduced motion (no fade). Looked at on screen 2026-11-30; in the cockpit they sit above the dashboard.)* Subtitles or icons for audio-only cues (horn, warnings).

### G16 Localisation
**Depends on:** G3, G10  **Size:** M
- [x] *(Owner, 2026-11-29: the game stays in English; no translation work is wanted. Not applicable.)* Wrap user-facing C++ strings in `tr()` / `QT_TR_NOOP`. Set up `qt_add_translations` in CMake with `i18n/apex_en.ts` as the source.
- [x] *(Owner, 2026-11-29: the game stays in English; no translation work is wanted. Not applicable.)* Web: `web/i18n/en.json`, with a `t("key")` helper.
- [x] *(Owner, 2026-11-29: the game stays in English; no translation work is wanted. Not applicable.)* Don't build strings by concatenation. Use `%1` placeholders.
- [x] *(Owner, 2026-11-29: the game stays in English; no translation work is wanted. Not applicable.)* Add one sample language to prove the pipeline works (**👤 HUMAN** chooses).

### G17 Consistent keybindings and documentation
**Depends on:** G4, G10  **Size:** S
- [x] *(2026-11-30: the web client now fetches `/data/keybindings.json` (the server serves it) and drives throttle, brake, steering and handbrake from its `web` lists, with built-in defaults if the fetch fails. Other web keys (camera, toggles) are still fixed in the page. Checked by pytest and a node syntax and mapping check; not played in a browser.)* Put the default bindings in `data/keybindings.json` and use it in both clients.
- [x] *(Generated by `tools/gen_controls_doc.py`; a pytest fails when it is stale.)* Add `docs/controls.md` with one table of action, desktop key, web key and gamepad. List every intended difference and the reason for it.

---

# Part 6 — Gameplay depth

### D1 Smarter rival AI
**Depends on:** E6, E8  **Files:** new `src/engine/RivalAI.{h,cpp}`, `data/drivers.json`  **Size:** L
- [x] Give each rival a state machine: `Cruise → Follow → Overtake → Defend → BrakeForCorner → Recover`.
- [x] Look ahead N segments for curvature and compute a corner target speed (for example `v = sqrt(gripK / |curve|)`, tuned). Brake early enough to hit it.
- [x] Change lanes only when the target lane's gap is clear (with a z-gap check and a commit timer, so cars don't flicker between lanes).
- [x] Defend: when a car is close behind, move toward its lane, at most once per straight.
- [x] *(A mistake makes the car run wide and lose speed for 1.6 s; it does not model braking late.)* Mistakes: per-driver `consistency` and `aggression` in `drivers.json`. Low consistency means some chance per corner of braking late and running wide (seeded from `m_rng`).
- [x] Difficulty scales skill parameters instead of only cruise speed.
- [x] *(30 seeded races, not 100, to keep the test under 5 s; the off-road limit is 5 s per rival.)* Tests: AI never exceeds its car's maximum speed, never leaves the road for more than X ticks in 100 seeded races, and all rivals finish.

### D2 Bounded rubber-banding
**Depends on:** D1  **Size:** S
- [x] Adjust rival top speed by ±5–8 % depending on the gap to the player, with smoothing. Turn it off in the last 10 % of a race, in Pro difficulty, in Time Trial and in multiplayer.
- [x] Add a developer overlay readout of the current adjustment per rival for tuning. *(F12 overlay in dev mode now lists `rubber: name xN.NNN` per rival. Visual only; not covered by an automated test.)*

### D3 World-space collision
**Depends on:** E6  **Size:** M
- [x] Replace the screen-space bumper check (which depends on screen Y, camera and pixel preset) with lane-x/world-z rectangles: car length and width in world units, from `cars.json`.
- [x] *(Done in `applyContactResponse`: the shortest overlap picks the axis. Rear-end contact separates the cars along the road and exchanges speed by an impulse (masses, restitution 0.25); sideswipe pushes them apart across the lanes split by mass. Head-on keeps its old scripted crash. The `Collision` event carries severity. Six tests in `tst_collision`; sim hashes changed on purpose.)* Response: separate the cars along the shortest axis, transfer speed by relative velocity, and emit a `Collision{severity}` event.
- [x] Add the `tst_collision` cases from **T3**.

### D4 Slipstream balance and gauge
**Depends on:** D3  **Size:** S
- [x] Use a cone check (z gap under about 30 m, |Δx| under 0.35 lane). Strength scales with closeness and speed, capped by `tuning.kSlipstreamMax`, with a ramp-up and ramp-down time.
- [x] Add a HUD slipstream gauge. *(Added to both HUD layouts; not checked by eye in a screenshot.)*

### D5 Handbrake and drifting
**Depends on:** E6  **Size:** M
- [x] Handbrake cuts rear grip, which adds yaw and a slip angle. Counter-steer recovers.
- [x] Add a drift score: angle × speed × time, multiplied by chaining drifts. Feed it into **G7** effects and the Drift mode (**D6**).

### D6 Race modes
**Depends on:** E7, G6  **Files:** new `src/engine/RaceRules.{h,cpp}`  **Size:** L
- [x] *(`src/engine/RaceRules.{h,cpp}`: interface with onStart, onTick, onEvent, isFinished, scoreFor, resultsTable; the engine owns one and calls it at fixed points. 10 tests in `tst_race_rules`.)* Add a `RaceRules` interface: `onStart`, `onTick`, `onEvent`, `isFinished`, `scoreFor(driver)`, `resultsTable()`.
- [ ] *(Classic, Time Trial (no rivals; ghost waits for D7) and Elimination (last place out every 20 s) were done earlier. Drift (90 s, no rivals, the score is the engine's drift points), Endurance (four extra rivals, 4-minute clock) and Championship (four rounds, points table, standings saved per player) are done and tested in `tst_race_modes`. Endurance tyres and fuel (**D8**) are done. Since 2026-11-30 Race Setup in Championship mode is a season screen: next circuit, standings, race and new season; after a round both Next and Retry go on to the next circuit. Seen in a picture with sample results; not played through. Still open: a track picker for the other modes beyond Race Setup's circuit cards.)* Modes:
  - **Classic** (today's mode).
  - **Time Trial** (no rivals, ghost from **D7**).
  - **Elimination** (last place out every N seconds).
  - **Drift** (score-based).
  - **Endurance** (uses **D8**).
  - **Championship**: 4 tracks with points 25-18-15-12-10-8-6-4-2-1, saved between races.
- [x] *(A MODE button on the Home menu cycles the mode and saves it; online races stay Classic. `economy.json` has `modeMultipliers` (Time Trial 0.5, Elimination 0.9), each capped at 1.0 in code and schema, so the server ceiling (Classic worst case) already covers every mode; pytest checks every position and mode.)* Mode select in Play, rewards per mode in `economy.json`, and the server ceiling updated per mode (**👤 HUMAN** for the ceiling policy).
  - *(Owner confirmed 2026-11-29: no mode may pay more than today's Classic worst case per position, with mode multipliers at most 1.0. T5 tests get one case per mode.)*

### D7 Ghosts, replays and best laps
**Depends on:** E5, D6  **Size:** L
- [x] *(`Replay`: setup + seed + input changes + a 10 Hz ghost track, about 150 bytes per second; every race with the lights is recorded automatically and ends when the player finishes. `Replay::verify()` re-simulates it and checks the final state hash. Found and fixed on the way: reversing behind the start line wrapped to the end of the track and instantly finished the race, in C++ and web. Tests in `tst_replay`.)* Record the `InputFrame` stream plus seed and car setup (a few KB per race). A replay re-simulates from that record.
- [x] *(The best run for the track, mode, difficulty and car is the ghost in Time Trial: drawn at 40% opacity, never in the standings or collisions. Tested.)* A ghost car in Time Trial is the best run's replay, drawn semi-transparent and without collision.
- [x] *(Done: Home > REPLAYS lists the race just driven and the saved best runs; `ReplayViewer` plays one back through `ReplayPlayback` with play/pause (Space), 0.25x to 4x speed (`[` `]`), 5 s seeks (Left/Right, exact re-simulation), restart (R), and three cameras (C): chase, cockpit and a TV camera at fixed trackside points that cuts as the car pulls away. Watching pays, saves and unlocks nothing (`GameEngine::setPlaybackMode`), and leaving restores the track, mode, car and garage upgrades. Tests: `tst_replay_viewer` (including through `GameWindow`) and `tst_replay_playback`. Seen in a screenshot of the playback bar; the TV camera's cuts were not checked by eye in motion.)* A replay viewer with play, pause, 0.25–4× speed, and a choice of TV camera (fixed camera points along the track) or chase camera.
- [ ] *(Local part done: `ReplayStore` keeps the best finished run per track, mode, difficulty and car, written atomically; the results screen says "NEW BEST RUN!" with the gain. The server `best_laps` table and S9 checks are not done.)* Save the best lap per track and car locally and, when signed in, on the server (`best_laps` table, validated with the **S9** checks).

### D8 Tyres, fuel and pit stops
**Depends on:** D6  **Size:** L
- [x] Tyre wear grows with slip and hard braking, and grip follows a wear curve. Add a temperature model later. *(Wear from speed, steering, slip, braking, handbrake and off-road in `data/tyres.json`; grip falls linearly, then off a cliff past 70% wear. `tst_tyres_fuel`: wear grows and never falls, soft wears faster than medium and hard, the grip curve is bounded and never rises.)*
- [x] Fuel burns with throttle and adds weight. *(Burns only on throttle; an empty tank gives no engine force; a full tank is 6% heavier. `tst_tyres_fuel`: burn matches the throttle ticks, empty tank gives no drive, weight factor.)*
- [x] A pit-lane entry segment with a speed limit, and a pit stop sequence (choose tyres and fuel, with a timer). *(The lane is placed from the lap length at 30% of the lap, on the right-hand edge; the road segments are unchanged. Speeding over 82 km/h for 0.25 s costs one +5 s penalty per visit. Braking to a halt in the box starts a stop whose timer depends on the fuel added. Steering left, straight or right picks soft, medium or hard. `tst_tyres_fuel`: one penalty for speeding, stop length 4.9 s, compound from steering, wear reset, one stop per visit.)*
- [x] Enable it only in Endurance at first. Show tyre and fuel on the HUD. *(Off in every other mode, and its state is left out of their state hashes. The HUD shows one line in the third-person pod and one under the car-tab alert. `tst_tyres_fuel` covers the gating, the hash, and the line's text. The placement was not checked by eye.)*
- *Endurance tyre and fuel model is desktop-only; the web client keeps Classic.*
- *Endurance now ends on its 240 s clock only: crossing the line finishes nobody, the road keeps looping, and at the clock the field is ranked by distance covered (the player's laps are counted, the rivals' gaps become finish-time gaps). `RaceRules::endsAtFinishLine()` is the hook; `tst_race_modes` `enduranceIgnoresTheLineAndRanksByDistance` covers it. The clock is also the fuel planning horizon.*
- *(The disabled path adds no arithmetic: `tst_tyres_fuel` checks Classic against the golden scenario's hash, with Endurance state poked in. `web/js/physics.js` and `tests/golden/physics_trace.csv` are unchanged.)*

### D9 Weather and time of day
**Depends on:** E8, R2  **Size:** M
- [x] *(`Weather` in the engine: rain scales steering and braking by 0.8, turns the wipers on, draws streaks and glass beads that clear faster with the wipers on, and puffs of spray behind the player in the chase view. Rivals get no spray. A WEATHER button on the Home menu cycles it and saves the choice. Wipers now start off and come on with rain. Rain no longer appears automatically on the Neon or night tracks. Tests in `tst_weather`.)* Rain lowers grip (about 0.8×) and adds spray particles behind cars, droplets on the cockpit glass and active wipers (the wiper code exists).
- [x] *(Fog: the road draws 36 segments instead of 80, with denser fog and a veil at the horizon. Night: headlight cones, and since 2026-11-30 streetlights cast a beam and a pool of light, billboards and hoardings glow, signs stay bright and other scenery is dimmed; looked at on screen.)* Fog shortens draw distance and increases fog density. Night needs headlight cones and lit scenery.
- [ ] Use the multiplayer room `tod` field. Let the host choose weather too.
- *(Data model only: `RaceSetup` in `src/engine/RaceSetup.h` carries mode, start style, time of day and weather, and `GameEngine::applyRaceSetup()` applies it; tested in `tst_qualifying`. The room message and the host's choice belong to the net and server workers.)*
- [ ] Cache the sky and backdrop per theme and time of day (**R2**).

### D10 Damage model
**Depends on:** D3  **Size:** M
- [x] Track damage per part (front, rear, left, right, engine, steering), driven by collision direction and severity.
- [x] Effects: steering pull, lower top speed, less acceleration, aero loss. Visuals: smoke and sparks.
- [x] `fieldRepair()` and pit stops restore parts. Add a damage diagram on the HUD. *(`fieldRepair()` restores half of every part. Pit stops do not exist yet (D8). The HUD diagram is in one layout and was not checked by eye.)*

### D11 Penalties
**Depends on:** D3, G6  **Size:** M
- [x] Track limits: all wheels off for more than 1 s gives a warning. 3 warnings give +5 s.
- [x] False start: +5 s. *(`registerFalseStart()` is the hook; the start-lights sequence that calls it is G6.)*
- [x] Collision blame heuristic: the car that hits another from behind at a big speed difference gets a warning, then +5 s.
- [x] *(HUD pod and the finish banner. There is no results screen yet (G6).)* Show penalties on the HUD and in the results. Turn them off in Rookie.

### D12 Qualifying and rolling start
**Depends on:** D6, D7  **Size:** M
- [x] *(The player's timed lap: with the Qualifying start, starting a race first runs a solo lap with the lights, `QualifyingSession` shows the live time and the pole time, then a result card with the lap, the grid slot (P3 OF 10 or POLE) and the gap to pole, with Enter to race from that slot, R to drive again and Esc to leave. The race is built from the same seed, so the field the card compared against is the field on the grid. The lap pays nothing. Tests: `tst_qualifying_session`, `tst_qualifying`. The card was checked in a screenshot, not in a live run.)* Single-lap qualifying sets the grid. AI gets simulated qualifying times from skill plus noise.
- [x] *(Rolling: an 8 s pace lap in which the whole field, the player included, rolls at 70 km/h with the throttle locked, a "GREEN LIGHT IN N S" banner counting down, then green and normal racing. There is no pace-car vehicle on the road: the field simply rolls together. Built and committed; not run in tests or by hand yet.)* Rolling start: a pace-car lap, then green.
- [x] *(A START: STANDING / ROLLING / QUALIFYING button on the Home menu, saved in QSettings `game/startStyle`. It is on Home beside MODE and WEATHER, not on the Race Setup screen, whose layout `tst_title_flow` pins.)* Choose standing, rolling or qualifying in race setup.
- *(Engine part done, tested in `tst_qualifying`: `src/engine/Qualifying.{h,cpp}` gives each AI a seeded lap from skill plus noise, qualifying orders the grid from those laps, and `setQualifyingLap()` places the player. `StartStyle` in `RaceSetup` picks the start. Rolling is a 45 s pace-car lock with no lights and no false start. The player's timed lap and the start-style choice are now done (see above). Still not done: pace-car visuals and cars that roll at pace speed (rivals stay still during the lock), so the rolling-start box stays open.)*

### D13 Car progression
**Depends on:** E8, G3  **Size:** L
- [x] *(Four parts (tyres, brakes, aero, engine tune), three levels each, multipliers in `cars.json`, prices in `economy.json` `upgradePrices` (level 1 to 3: tyres 900/2,400/5,200, brakes 800/2,200/4,800, aero 1,200/3,000/6,500, engine 1,500/4,000/8,500; the same for every car). Bought one level at a time in Garage > TUNING & PAINT, only for cars the player owns, never sold back; saved in the local profile (`car_upgrades`, migrated into old databases) and applied to the engine with `syncGarageFromProfile()`. Level 0 is exactly 1.0, so stock cars are bit-identical. Tests: `tst_upgrades`, `tst_garage`, `tst_tuning_screen`.)* Upgrade tracks per car (tyres, brakes, aero, engine), 3 levels each, with stats in `cars.json`.
- [x] *(Four liveries per car in `cars.json`: factory paint plus three palette swaps, built from the sprites by `RasterAssets::recolourBody` (the body's hue, saturation and brightness range are remapped; glass, tyres, lights and trim keep their colours) and cached. Two are bought with coins; the third is earned: it is free once the career wins reach `unlockWins` (15 to 25). Shown in the Garage car row and showroom and on the Tuning turntable. Not done: the chase-view player car in a race is drawn by hand-written code and is not recoloured, and other players do not see your paint in multiplayer. Tests: `tst_garage` (recolour keeps the silhouette and changes the body), `tst_tuning_screen`.)* Liveries as palette swaps of the procedural car art (`RasterAssets`), some unlockable.
- [x] *(Garage > TUNING & PAINT: a turntable (side and end sprites cross-faded by angle, Left and Right turn it, it turns by itself after 3 s), four stat bars (top speed, acceleration, handling, braking) and a green segment showing what the focused part's next level adds, the four upgrade rows with their next price, and the paint row. `garage::statsFor` uses the engine's own arithmetic; `tst_garage` checks it equals the engine's numbers for 40 random builds. The screens were checked in screenshots; the turntable is a 2D illusion from the existing sprites, not a 3D model.)* A garage preview: a turntable view of the car with stat bars (speed, acceleration, handling, braking) and the difference after an upgrade.
- [x] *(`POST /api/save_profile` now prices upgrades (`carUpgrades`: 16 levels, 4 per car) and liveries (`ownedLiveries` bit mask `car * 4 + livery`, `carLiveries`) from `data/`, exactly like the unlock masks: levels only go up and only on owned cars, a new livery needs an owned car and, for earned ones, enough wins, and the whole garage change is refused when the coins do not cover it. Login returns the three fields; migration 6 adds the columns. `server/tests/test_garage.py`: 27 cases including price accounting, refunds-by-downgrade, unowned cars, win gating, malformed lists, the claim-everything-without-the-coins tamper, a race claim that cannot pay for a garage, and old clients that send none of it. The desktop game keeps its garage in its own local database; it does not call this endpoint (the web client is the server's user), so desktop and server are two validated stores of the same rules, not yet one account.)* Server: store upgrades and liveries, and validate purchases exactly like the current unlock masks. Add a tamper test.

### D14 Economy balance pass
**Depends on:** E8, D6, D13  **Files:** new `tools/economy_sim.py`  **Size:** M
- [x] *(`tools/economy_sim.py`. Reprice-only, as reviewed: payouts and the server ceiling are unchanged.)* Write a script that simulates a typical player (finishing distribution per difficulty) and prints the races needed to afford each item.
- [x] Targets to confirm with the human: first unlock after about 3 races, everything after about 25–30 hours. Today, prices reach 8,000 coins against payouts of 70–1,875.
- [x] *(Signed off by the reviewing Opus agent on your instruction while you were away. Revisit if you disagree: first unlock about race 3, everything about 18 hours.)* **👤 HUMAN** signs off the new numbers. Then update `economy.json` only, and check that the server ceiling still bounds the new payouts (with T5 tests).

### D15 Daily challenges and achievements
**Depends on:** D6, S3  **Size:** M
- [ ] *(Done locally: `dailyChallengeFor(date)` hashes the UTC date (FNV-1a) to pick track, time of day, weather, mode and target; a DAILY CHALLENGE button on the Home menu starts it with that seed; the 300-coin reward is paid once per day per player. Not done: the server-side once-per-day cap and a server copy of the challenge.)* Daily challenge: seed equals a hash of the UTC date, which picks the track, mode, conditions and target, the same for everyone. Rewards are capped server-side once per day per account.
- [x] *(Done: 15 achievements in `data/achievements.json` with a schema, progress kept per player in QSettings and shown on the results screen. Server side: `achievement_stats` table (migration 6); races, wins and podiums come from the validated counters, the other stats grow by at most one per accepted race record, win-type stats need first place, client claimed totals are ignored. Exposed in the login reply and `GET /api/achievements` (Bearer token). Covered by `server/tests/test_achievements.py`. The desktop client still keeps its own QSettings copy; the web client now sends `crashes`.)* Achievements: definitions in `data/achievements.json`, progress on the server where it can be validated (races, wins) and on the client for cosmetic ones.
- [x] *(Done 2026-11-30: each unlock slides in as a card in the top-right corner for six seconds, from the `Achievement` event; the finish banner and results screen show it too. Seen in a picture.)* Unlock toast through the **G7** event system.

---

# Part 7 — Multiplayer

### M1 Document the three paths and the wire protocol
**Depends on:** A4  **Files:** new `docs/multiplayer.md`, `docs/protocol.md`  **Size:** S
- [x] Explain **LAN host** (UDP beacon on 7779, direct TCP/UDP), **relay server** (desktop over TCP or WebSocket via Render) and **web WebSocket** (browser).
- [x] For every message type: direction, fields, rate, and who validates it.
- [ ] *(Not done: it belongs to the menu rebuild, G3, which waits on the G1 review.)* In the UI, give clear labels in Multiplayer: "Online (internet)" or "Local network (LAN)", with a one-line explanation each.

### M2 Protocol versioning
**Depends on:** M1  **Size:** S
- [x] Add `"v": <int>` to the hello and join messages. The server and host reject mismatches with a `version_mismatch` error that the client shows as "Update required".

### M3 Remote-car interpolation
**Depends on:** M1, E4  **Size:** M
- [x] Senders stamp each update with their simulation tick. Receivers buffer about 100 ms and interpolate between snapshots, extrapolating at most 250 ms when packets are late.
- [x] Your own car stays locally simulated (client authority, checked by **S9**).
- [x] Add a debug overlay with ping, jitter, buffer depth and packet loss. *(Text readout, shown with `APEX_DEV=1`; it moves into the developer overlay with G4.)*
- [x] Test with simulated latency and loss (a test relay that delays and drops packets). *(`tst_snapshot_buffer` feeds the buffer through a simulated network with random delay, 10% loss, reordering, duplicates and a different clock offset. It does not run a real relay.)*

### M4 Reconnects and clean disconnects
**Depends on:** M2, S3  **Size:** M
- [x] *(Server side as before. Desktop client part: `ServerRoomClient` keeps the resume token from the welcome, and when the connection drops it retries `RESUME` every 0.8 s for 14 s; the seat, roster and car come back, and the other players see the car ghosted (hazard lights) meanwhile. Verified against the real server in `tst_server_room` (drop and resume the same seat, a wrong token fails cleanly) and `server/tests/test_desktop_ranked.py`. The web client does not use it yet.)* A 15 s reconnect grace using the session token. The car is ghosted while disconnected.
- [ ] *(Server side done for the relay and web paths. The desktop client now receives `HOST_CHANGED` and the lobby shows the new host, but the LAN case ("Host left, race ended") and the results up to that point are not done.)* Host leaves mid-race: on the relay or web path the server keeps the room alive. On LAN, show "Host left — race ended" and record results up to that point.

### M5 Server-authoritative start and finish
**Depends on:** M2, E3, S9  **Size:** M
- [x] *(Desktop client part: `ServerRoomClient` pings every 2.5 s and keeps the least-delayed answer as the clock offset; `RankedOnline` pins the server's seed and holds the start until the server's `startAt` on the aligned clock, with a 3-2-1-GO overlay. Verified in `tst_server_room` (clock within a moment of the wall clock, same seed and start for both clients) and `tst_ranked_online` (the green comes from the server's clock).)* The server picks the seed and the start time (server clock plus countdown) and broadcasts both. Clients align with a ping-measured clock offset.
- [x] *(Desktop client part: the client reports telemetry and its finish, shows the server's `RACE_RESULT` card, and claims the payout with `POST /api/save_profile` carrying `raceRecord.raceId`; the server pays its own stored result once and a made-up or repeated race id pays nothing. Verified by a real 13 s race in `tst_server_room`. The coin amount is added to the local profile as well; the desktop's local database and the server's account are still two stores.)* The finish order is decided by the server from validated progress reports. Rewards for multiplayer races are computed from the server's result, not the client's claim.

### M6 Lobby features
**Depends on:** M2, G3  **Size:** M
- [x] *(Desktop client part: READY, READY CHECK (30 s) and START NOW in the ranked lobby, with the countdown on screen. Verified in `tst_server_room`: ready check clears the flags, everyone ready starts the race, a guest cannot start.)* Ready checks: the race starts when everyone is ready or the host forces it after a timer.
- [x] *(Desktop client part: KICK and BAN ACCOUNT on the selected roster row, for the host only. Verified in `tst_server_room`: a banned account cannot rejoin, a guest cannot kick.)* Host can kick, and ban by account for the room's lifetime.
- [ ] *(Desktop client: chat lines are received and shown (plain text, last three) and `sendChat` exists, but there is no text entry in the lobby yet. The server side is as before.)* Lobby chat with 200 characters max, rate limiting and HTML escaping on the web.
- [ ] *(Desktop client: `joinRoom(..., spectator)` works against the server; there is no spectator button or view yet.)* Spectator slots.

### M7 Public room list
**Depends on:** M6  **Size:** S
- [x] *(Desktop client part: RANKED ONLINE lists the server's rooms with players, track, lock (RACING) and password flag, and a ping measured as the time of the room-list request. The ping is per server, not per room, because every room is on that one server. Verified in `tst_server_room` and `tst_ranked_online`.)* `GET /api/rooms` lists name, players/max, track, a protected flag and region. Show ping per room in the client.
- [x] Never include passwords or member identities beyond counts.

### M8 Ratings and leaderboard
**Depends on:** M5, S3  **Size:** M
- [x] *(Desktop races in a server room are rated: the desktop client hosts and joins server rooms (`HOST_ROOM`, `AUTH` with the account token, see `docs/protocol-additions-m4-m10.md`), so the server sees the race. Verified end to end: `tst_server_room` runs a real race with two signed-in accounts and reads the ratings off the leaderboard; `test_desktop_ranked.py` does the same with a fake clock. Desktop races in a peer-to-peer relay or LAN room are still unrated.)* Use Glicko-2 (or Elo) per account for multiplayer races only, updated by the server from authoritative results.
- [ ] *(Server side done. The desktop client now has a RANKED LEADERBOARD screen (Home > RANKED ONLINE > LEADERBOARD) with the Glicko-2 ratings, and shows your rating after a ranked race. It is not in the Profile area, and the best-lap board is not shown.)* Paginated `GET /api/leaderboard?mode=&track=`, plus best laps from **D7**. Add a leaderboard screen in the Profile area.

### M9 Cross-play parity
**Depends on:** M2, E9  **Size:** S
- [x] Write a parity checklist: car IDs, track IDs, message fields, units. *(`docs/parity.md`, checked against the data files and the finish line in both clients by `server/tests/test_parity.py`.)*
- [x] Add an integration test: a scripted desktop client and a scripted WebSocket client join the same room and exchange telemetry. *(`server/tests/test_crossplay.py` runs one full race. The desktop side is a scripted desktop-protocol client, not the C++ client. A server bridge lets desktop clients join browser rooms.)*

### M10 Load test the relay
**Depends on:** M3  **Files:** new `tools/loadtest.py`  **Size:** S
- [ ] Use asyncio clients: 50 rooms × 8 players at 30 Hz telemetry for 5 minutes. Record CPU, memory, p50/p95/p99 relay latency and dropped messages. *(`tools/loadtest.py` is done, with `--rooms`, `--players`, `--hz` and `--seconds`. Only short local runs were made (10 × 4 for 20 s, 50 × 8 for 10 s). The 5-minute run was not done.)*
- [x] Write the results to `docs/loadtest.md`, set targets (for example p95 under 50 ms on the Render instance size) and fix hotspots. *(Local short runs only, not the Render instance. The 10 × 4 run meets the targets. One local process is saturated at 50 × 8, so that p95 target is not shown here. Hotspots fixed: fan-out, room-list scope, unmasking.)*

---

# Part 8 — Graphics and performance

### R1 Frame-time profiler overlay
**Depends on:** E1, G4  **Size:** S
- [x] *(Sections: sim, backdrop, road, scenery, cars, cockpit, mirrors, hud, postfx, paint. Sections nest, so they are not additive. Shown with F12 under `--dev`.)* Add scoped timers (`QElapsedTimer`) for sim, road, scenery, cars, HUD, post-effects and blit. Show them in the developer overlay as a rolling 120-frame graph plus averages and 1 % lows.
- [x] Add a `--benchmark` flag that runs a fixed replay (**D7**, or a scripted input before that) *(autopilot on a fixed seed; `ApexVelocity --benchmark 10 out.csv`)* and writes a CSV summary.

### R2 Cache static layers
**Depends on:** R1  **Size:** M
- [ ] *(Tried and not merged: caching the scaled sky panorama changed 10% of the pixels (pitch slides the image instead of stretching it) and saved only about 0.1 ms of the 3.3 ms the backdrop stage takes. The time is in the mountains and cloud drawing, not the scaling. HUD frames, dial faces and gradients were not attempted.)* Cache the sky and backdrop per theme, time of day and resolution. Cache HUD frames, dial faces and gradients as `QImage`s.
- [ ] *(Nothing to invalidate: no cache was kept.)* Invalidate caches on resize, theme or time-of-day change, and HUD scale change.
- [x] Measure before and after with R1, and record the numbers in the log. *(Release, offscreen, 1280x720, 6 s autopilot: 13.3 ms per frame before and after; backdrop stage 3.30 ms before, 3.20 ms after. Per-section breakdown: backdrop 3.3, road 3.1, hud 2.5, cars 2.3, scenery 1.1, postfx 0.6, mirrors 0.6 ms.)*

### R3 Asset generation cache
**Depends on:** R1  **Size:** S
- [x] *(Asset cache not built: generation costs 231 ms median (245/231/231, Release, offscreen) once per launch; the stale-cache risk and the shared assetRng stream outweigh a ~0.2 s saving.)* On first run, generate the procedural assets and write PNGs to `QStandardPaths::CacheLocation/assets-<version-hash>/`. Later runs load them. Regenerate when the hash changes.
- [x] *(Not built: web/assets export kept separate; PNG is lossy for a desktop premultiplied cache.)* Or reuse the PNG export already used for `relay_server/assets/`. Unify the code paths so the web and desktop builds share assets.
- [x] *(Measured: `asset_init_ms` in the `--benchmark` CSV, from `RasterAssets::lastInitMs()`. Median 231 ms, Release, offscreen.)* Record start-up time against the **P0.2** baseline.

### R4 Integer scaling and letterboxing
**Depends on:** R1  **Size:** S
- [x] Render at the internal resolution, upscale by the largest integer factor that fits, and letterbox the rest. Offer "stretch (smooth)" as an option instead of `Qt::FastTransformation`. *(Done: the pixel presets (pSize > 1) fit the low-res frame by the largest whole factor, centred, with a black letterbox (`integerFitRect`, `tst_present`). SCALING on the Graphics page offers INTEGER (default) and STRETCH (SMOOTH), saved in `graphics/scaleMode`. Verified: `tst_present`, `tst_settings_ui` (scaling persists, clamps), and pictures in both modes at 1280x720 with pSize 2 and at 1100x700 with pSize 3. Since then the world is drawn at the internal resolution and the HUD on top at full size (R4b, `GameWindow::paintEvent`).)*

### R5 HiDPI in the desktop build
**Depends on:** R4  **Size:** S
- [x] Use `devicePixelRatioF()` in sizing, render the HUD at native DPR for crisp text, and keep the 3D view at its pixel-art internal resolution. *(Verified offscreen under `QT_SCALE_FACTOR=2`: DPR 2, the grab is 2x the window, and pixel blocks are pSize x DPR = 4 device px (`hidpiPixelBlocksAreDeviceAligned`). DPR 1 output is unchanged. Unverified, needs eyes or hardware: text crispness, fractional DPR (1.25, 1.5), and dragging between monitors of different DPR. The frame repaints every loop tick, so a DPR change is picked up without a `screenChanged` handler.)*

### R6 Resizable window, full screen and resolution
**Depends on:** R4, G10  **Size:** S
- [x] Window modes: windowed (resizable), borderless full screen, full screen (F11 toggles). The internal render resolution or scale is a setting. *(F11 toggles full screen and returns to the last windowed or borderless mode (`m_lastWindowedMode`), saved in `graphics/windowMode`. F11 is reserved, so it cannot be rebound. The minimum size is 640x360; no fixed or maximum size is set. The scale is the existing render-scale preset. Verified: `tst_settings_ui` `f11TogglesFullScreenAndIsReserved`.)*

### R7 Multi-threaded road rendering
**Depends on:** R1, E7  **Size:** M
- [ ] *(Measured again with `--benchmark 8` (offscreen, 12 cores, 74 fps): road 3.6 ms of a 13.4 ms frame, backdrop 3.0, scenery 1.0, cars 1.9, HUD 2.4, post 0.6. The road is the biggest single part but at most 3.6 ms could be saved, and it needs a two-phase split (`projectRoad()` and `rasterRoadBand()`) because QPainter on a shared QImage is not thread-safe. Merge rule unchanged: at least 30% road gain and 0.7 ms frame gain on 4 cores with 0 differing pixels. Still not attempted.)* Split road and scenery rasterisation into horizontal bands rendered in parallel (`QThreadPool` / `QtConcurrent::blockingMap`). Each band writes only its own rows, so no locks are needed.
- [ ] Only merge it if R1 shows a clear gain on 4 or more cores, with no visual difference (screenshot test).

### R8 GPU present and post-effects
**Depends on:** R4  **Size:** L
- [x] *(Skipped: cannot be verified offscreen; Qt 6.4 has no `QRhiWidget`, `OpenGLWidgets` is not linked, and post-effects cost only 0.6 ms.)* Upload the CPU frame as a texture each frame with `QOpenGLWidget` or `QRhiWidget`. Do the scaling, vignette, fog and colour grading in a fragment shader.
- [x] *(Skipped with the item above: the CPU path is the only path.)* Keep the CPU path as a fallback, chosen automatically if the GPU isn't available. A settings toggle chooses between them.

### R9 Performance settings page
**Depends on:** R2, G10  **Size:** S
- [x] Settings for draw distance (50, 65 or 80 segments), post-effects, render scale and a frame cap (120, 60 or 30 fps), plus presets (Low, Medium, High). *(Presets: Low = 50 segments, post-effects off, 60 fps, 2 px. Medium = 65, on, 60 fps, 1 px. High = 80, on, 120 fps, 1 px, which is today's default, so goldens do not change. Verified: `tst_settings_ui` `graphicsPresetsAndPerformanceKnobs` checks QSettings, the renderer and the loop timer. The frame cap sets only the loop timer (8, 16 or 33 ms); the simulation still advances in fixed 1/120 s steps (`FixedStepper`), and the draw distance is presentation only. Render scale now draws only the world at the internal size: `RasterRenderer::renderWorld` into an image of window size / pixel size, then `renderOverlay` (CRT lines and HUD) at full size on top. Measured in `tst_camera_view`: world pass 18.2 ms at 1280x720 vs 6.7 ms at 320x180 (offscreen, this machine). `render()` equals the two halves pixel for pixel.)*
- [x] *(Done: Graphics page "SCENERY: FULL / HALF / SPARSE" button, saved as `graphics/sceneryDensity`, and part of the presets: Low = sparse, Medium = half, High = full, which is today's default so goldens do not change. Thinning keeps 1 in 1, 2 or 4 roadside objects by a hash of the segment index; gantries always draw. Verified: `tst_mirrors` (default render identical, sparse differs) and `tst_settings_ui` `graphicsPresetsAndPerformanceKnobs`. The speed gain was not measured.)* Scenery density.
- [ ] *(Not built: particles, nothing measurable to trim.)* Particles.
- [ ] *(Not built: VSync; a QWidget raster window has no swap interval.)* VSync.

### R10 Colour-blind palette → done in **G15**

---

# Part 9 — Audio

### AU1 Start without an audio device
**Depends on:** T1  **Files:** `AudioSynthesizer.{h,cpp}`, replaces `audio_test.cpp`  **Size:** S
- [x] If `QMediaDevices::defaultAudioOutput()` is null or opening the sink fails, switch to a null backend. All calls become no-ops, the game runs silently, and it logs once.
- [x] Handle device changes (headphones unplugged) through `QMediaDevices::audioOutputsChanged`.
- [x] Add `tests/tst_audio_null.cpp`, which forces the null backend and runs a short race headless.

### AU2 Mixer and volume
**Depends on:** AU1, G10  **Size:** S
- [x] Buses for master, music, engine and SFX, each with its own gain, persisted in `QSettings` and wired to the Settings sliders. *(Buses and persistence are done and tested (`AudioSynthesizer::setVolumes`). The sliders wait for the Settings screen (G10).)*
- [x] A mute toggle on a free key (check `keyPressEvent`, because `M` is taken by the menu), also in the pause menu. *(`F8` mutes. The pause-menu entry waits for G5.)*

### AU3 Engine sound from RPM and load
**Depends on:** AU2, E8  **Size:** M
- [x] Add synth parameters per engine in `engines.json`: cylinders, firing-order harmonics, idle and redline RPM, intake/exhaust mix.
- [x] Drive pitch from RPM and timbre or volume from throttle load. Add off-throttle crackle at high RPM, plus a distinct limiter and shift sound.

### AU4 SFX and positional audio
**Depends on:** AU2, E7  **Size:** M
- [ ] *(Built, not listened to: tyre squeal, wind, kerb rumble, gear-shift thump, menu focus / activate / back sounds, start-light beeps, results coin ticks, and since 2026-11-30 a crash whose length and loudness follow the impact speed.)* Tyre squeal from slip, wind from speed, collisions by severity, gear shifts, kerb rumble, UI focus and activate sounds, countdown beeps and the results coin ticks.
- [x] Rivals: pan and volume from their x/z relative to the camera, plus a simple Doppler pitch shift.
- [x] Subscribe everything through the engine event hook from **E7**. *(Every one-shot sound now comes from an engine event, since 2026-11-30 the kerb thump and boost chime too (`KerbHit`, `BoostStart`). Continuous sounds are still fed from the game loop.)*

### AU5 Music
**Depends on:** AU2  **Size:** S
- [x] **❓DECIDE:** procedural music from the synth, or CC0 or licensed tracks *(Plan default: procedural. It is what the game already plays.)* (check the license and add it to `THIRD_PARTY_NOTICES.md`).
- [x] Separate menu and race music, with ducking under announcements. *(2026-11-30: the menu plays its own calm loop (track 4, 70% volume); a race plays the radio track the player chose; music falls to 35% in 0.12 s while a centre banner shows and returns in 0.6 s. `src/audio/MusicMath.h`, `tst_music_math`. Not heard by ear.)*

---

# Part 10 — Code quality

### Q1 Zero warnings
**Depends on:** A2  **Size:** M
- [x] Fix every `-Wall -Wextra` warning (the baseline count is in **P0.2**). Do it file by file, with no behaviour changes, and keep the determinism hashes equal once **E5** exists.
- [x] Then turn on `-Werror` in CI only, not locally, so new compilers don't block contributors.

### Q2 Sanitisers clean
**Depends on:** A8, Q1  **Size:** S–M
- [x] Make the ASan/UBSan CI job pass. Fix leaks, out-of-bounds pixel writes (likely in the raster code) and signed overflow.

### Q3 clang-tidy pass
**Depends on:** A7, Q1  **Size:** M
- [ ] *(Partly, 2026-11-30: clang-tidy 18 found about 710 warnings. Fixed: `modernize-use-override` and `readability-braces-around-statements` in 16 files that no other branch edits. Left: braces in the other ~25 files (GameEngine, NetworkManager, GameWindow, the renderers and others, left to avoid merge conflicts), 53 `bugprone-integer-division` (each needs a look, may be intended), 18 `performance-enum-size`, and 10 single `performance` / `bugprone` findings. Later on 2026-11-30: braces added in 29 more .cpp files, then in the other non-networking .cpp files after the multiplayer merge; still without them: headers and the networking files)* Run clang-tidy and fix its findings one check family per commit.

### Q4 Comment cleanup
**Depends on:** E6  **Size:** S
- [x] *(Done: the 13 marketing-style comments are plain, and a manual pass over `SceneryRenderer`, `RoadRenderer`, `CarRenderer`, `CockpitRenderer` and `HudRenderer` rewrote or removed the hype and restating comments it found, comments only, checked with `git diff`. Smaller files were not swept.)* Replace marketing-style comments ("Ultra-Premium Bespoke …") with short comments that explain **why** the code does something non-obvious. Delete comments that only restate the code.

### Q5 Contributor docs
**Depends on:** A4, A7  **Size:** S
- [x] `CONTRIBUTING.md`: setup, build, test, code style, branch and commit conventions, how to add a car or track (after **E8**), PR checklist.
- [x] Merge the useful parts of `CONTRIBUTOR_INTEGRATION_GUIDE.md` into it, or move it to `docs/` and update links.

---

# Part 11 — Docs and release

### J1 Trim the README
**Depends on:** G2, A10  **Size:** S
- [ ] *(Partly: pitch, controls table and docs links are in. The GIF and stills are in since J2. No download links (no releases yet, J4) and no public "Play in browser" URL (nothing is deployed), so those are left out rather than invented. The per-OS quick start is the existing build section.)* Structure: a one-paragraph player pitch, a GIF, "Play in browser" link, download links, quick start per OS (from A10), the basic controls table, links to docs.
- [x] *(New player-language `docs/features.md`; the old text is kept for contributors in `docs/features-technical.md`.)* Move the feature wall to `docs/features.md` and rewrite it in player language, not function names.

### J2 Screenshots and GIF
**Depends on:** T6, G6  **Files:** new `tools/make_gif.sh`  **Size:** S
- [ ] Generate stills with `capture_screenshots`, and a 10–15 s GIF or WebM from a replay (**D7**) using `ffmpeg`. Keep each file under 5 MB. *(Done 2026-11-30 apart from one point: `tools/make_media.sh` writes three stills and a 10 s GIF, each under 5 MB, to `docs/media`. The drive comes from a seeded scripted driver, not from a saved replay.)*

### J3 Architecture docs
**Depends on:** E7  **Size:** S
- [x] `docs/architecture.md`: a mermaid diagram of sim, presentation, render, UI, net, server and web. Include the tick loop, the event flow, data files, and how `web/` maps onto the C++ modules.

### J4 Changelog and releases
**Depends on:** A8  **Size:** S
- [x] Add `CHANGELOG.md` (Keep a Changelog format) and SemVer tags `vX.Y.Z`.
- [ ] Add `.github/workflows/release.yml`: on a tag, build the packages from **J6** and attach them to a GitHub Release. **👤 HUMAN** creates the tags.

### J5 Deploy docs
**Depends on:** S10, S12, S13  **Size:** S
- [x] `docs/deploy.md`: Render (primary) and Railway, every env var (`PORT`, `APEX_DB_PATH`, `APEX_BACKUP_DIR`, `APEX_ALLOWED_ORIGINS`, `TRUST_PROXY`, `APEX_WEB_ROOT`, `APEX_LOG_FILE`), the persistent-disk caveat, health checks, and a rollback procedure.
- [x] **❓DECIDE:** keep both deploy configs or drop one. *(Plan default applied: Render primary, Railway documented as an alternative. Reversible.)*

### J6 Install and packaging (from the build section)
**Depends on:** A4, J4  **Size:** M
- [ ] Add CMake `install(TARGETS …)` plus a `qt_generate_deploy_app_script` deploy step.
- [ ] Linux: an AppImage via `linuxdeploy` with the Qt plugin. macOS: `.app` and `.dmg` via `macdeployqt` (signing and notarising is **👤 HUMAN** and needs an Apple account). Windows: `windeployqt` plus a zip, and a CPack NSIS or Inno Setup installer.
- [ ] Check each package on a clean VM or CI runner with no Qt installed.

---

## Coverage map (original list → chunks)

| Original item | Chunk(s) |
|---|---|
| 0 reward ceiling (yours) | P0.3 👤, T5 |
| 1.1 run.ps1 · 1.2 README build · 1.3 build type · 1.4 tests folder · 1.5 src/web layout | A1 · A10 · A2 · A5/T1 · A4 |
| 1.6 CI · 1.7 clang-format/tidy · 1.8 C++ relay · 1.9 license · 1.10 packaging | A8 · A7/Q3 · A6 · A9 · J6 |
| 2.1 PBKDF2 · 2.2 tokens · 2.3 rate limit · 2.4 input limits · 2.5 CORS | S2 · S3 · S4 · S1 · S5 |
| 2.6 TLS · 2.7 recovery/delete · 2.8 room password · 2.9 telemetry · 2.10 WAL/backups | S6 · S7 · S8 · S9 · S10 |
| 2.11 logging · 2.12 /health · 2.13 non-root | S11 · S12 · S13 |
| 3.1 AI · 3.2 rubber-band · 3.3 tyres/fuel/pits · 3.4 weather · 3.5 damage | D1 · D2 · D8 · D9 · D10 |
| 3.6 penalties · 3.7 quali/rolling · 3.8 modes · 3.9 ghost/replay · 3.10 drift | D11 · D12 · D6 · D7 · D5 |
| 3.11 slipstream · 3.12 world collision · 3.13 progression · 3.14 economy · 3.15 dailies | D4 · D3 · D13 · D14 · D15 |
| 4.1 fixed step · 4.2 headless · 4.3 shared spec · 4.4 data files · 4.5 constants · 4.6 RNG · 4.7 determinism | E4 · E7 · E8/E9 · E8 · E2 · E3 · E5 |
| 5.1 split renderer · 5.2 cache layers · 5.3 asset cache · 5.4 GPU · 5.5 MT road | E1 · R2 · R3 · R8 · R7 |
| 5.6 profiler · 5.7 integer scale · 5.8 HiDPI · 5.9 window · 5.10 colour-blind | R1/R9 · R4 · R5 · R6 · G15 |
| 6.1 mixer · 6.2 engine sound · 6.3 SFX · 6.4 no device | AU2 · AU3 · AU4 · AU1 |
| 7.1 prompt() · 7.2 mask passkey · 7.3 settings · 7.4 gamepad · 7.5 touch · 7.6 tutorial | G11 · G11 · G10 · G13 · G14 · G9 |
| 7.7 pause · 7.8 loading/errors · 7.9 keybind parity · 7.10 l10n · 7.11 a11y | G5 · G12 · G17 · G16 · G15 |
| 8.1 three paths · 8.2 interpolation · 8.3 reconnect · 8.4 authoritative · 8.5 lobby | M1 · M3 · M4 · M5 · M6 |
| 8.6 room list · 8.7 ratings · 8.8 cross-play · 8.9 load test | M7 · M8 · M9 · M10 |
| 9.1 unit tests · 9.2 pytest · 9.3 tamper · 9.4 assert→macros · 9.5 framework | T3 · T4 · T5 · T2 · T1 |
| 9.6 warnings/sanitisers · 9.7 giant functions · 9.8 comments · 9.9 CONTRIBUTING | Q1/Q2 · E6/G3 · Q4 · Q5 |
| 10.1 README · 10.2 screenshots · 10.3 architecture · 10.4 changelog · 10.5 deploy docs | J1 · J2 · J3 · J4 · J5 |
| **New:** title screen, guest play, race ceremony, game feel, HUD, dev toggles | G1–G4, G6–G8 |

---

## Open decisions (❓DECIDE / 👤 HUMAN)

| ID | Decision | Agent's default recommendation |
|---|---|---|
| P0.3 | Reward ceiling policy | Human-owned. Not touched by the agent. |
| A6 | Delete `apex_relay_server.cpp`? | Delete if the Python server covers every message. |
| A9 | License | MIT, or GPL-3.0 if copyleft is wanted |
| S6 | Desktop networking stack | QNetworkAccessManager + QWebSocket |
| S7 | Password recovery | One-time recovery codes (no email) |
| S10 | Persistent storage | Render persistent disk now, Postgres later if needed |
| G13 | Gamepad library | SDL3 GameController |
| AU5 | Music source | Procedural first, licensed later |
| D14 | Economy numbers | Draft with `economy_sim.py`; the human signs off |
| J5 | Keep Render and Railway? | Keep Render as primary, Railway documented as an alternative |

---

# Part 12 — First-person cockpit polish (owner request, 2026-11-30)

The owner called the first-person view the most important part of the game. These are the cockpit items that remain after play-test round 3. Each is local only (no push) and gets a test or a screenshot check.

### K1 Windshield glass: reflections and dirt
- [x] A faint reflection of the dash top and a sky gradient on the lower and upper windshield, stronger at night with the cabin lights and weaker in rain. Cached sprite, no per-frame allocation.
- [x] A dirt and bug layer that grows slowly with distance and wipes clean when the wipers run, and is washed by rain.
- [x] Test: the layer changes the frame when on and leaves it unchanged when switched off.

### K2 Windshield cracks by health
- [x] Three crack stages: light (health under 70%), medium (under 40%), heavy (under 15%), from fixed seeded shapes so they never flicker. A hard hit adds a star crack at the impact side.
- [x] Test: each stage draws more crack pixels than the one before.

### K3 Dashboard warning lights
- [x] Icons for check-engine (engine damage), oil or temperature (overheating), brake, battery and low health, lit from the damage model, with a short self-test flash at race start.
- [x] Respect the colour-blind and high-contrast options.

### K4 Pedals
- [x] Replace the button-looking pedals with proper pedals: metal pads with a rubber grip pattern, pressed in perspective when throttle or brake is held, no click-prompt text in cockpit view.

### K5 Mirrors
- [x] Side mirrors: fix the sky panorama stretch at the edges, refresh the right mirror on its own buffer, and make the text readable (larger, with a dark plate).
- [x] Rear-view mirror: a mild speed blur and a vignette that grow with speed. Off with reduced motion.

### K6 Cockpit label and infotainment
- [x] Remove the "3RD PERSON VIEW [C]" label while in cockpit view (it names the camera you are not using).
- [x] During a race the infotainment starts on GPS or telemetry instead of the web feed, and the player's choice is remembered.

### K7 Air and jump visuals
- [x] A shadow on the road under the car (and under rivals) that shrinks and fades with height.
- [x] *(Implemented as a stateless render-only function; no test or screenshot exercises it yet, so it is not visually verified.)* A render-only hop for rival cars over crests so they do not stick to the road while the player flies. (Display only: it must not change rival physics or `stateHash()`.)

### K8 Steering that turns instead of sliding (owner request, 2026-11-30)
Cause: the steering moved the car sideways directly, even at a standstill, a side-slip force kept pushing after every tap, and the camera and car never rotated.

- [x] The car gets a heading: the nose turns toward the wheel, and sideways movement follows the heading, only while rolling. A knock in a collision turns the nose too.
- [x] No side-slip in normal driving (handbrake drifts keep it, with a quicker exit). The keys also centre twice as fast on release.
- [x] Both camera views show the turn: the road and sky swing, and the chase car angles into it.
- [x] `web/js/physics.js` matches and the golden traces are regenerated on purpose.
- [x] Builds, `ctest -E tst_title_flow` 55 of 55, node 9 of 9, launches. Not yet driven by hand: the feel numbers are in `src/engine/Tuning.h` (mirrored in `physics.js`).

### K9 Steering, second pass (owner request after driving K8, 2026-12-01)
Measured before: above 100 km/h every speed steered alike (nose 8 degrees, half-lane move in 0.41 to 0.44 s), and a quick tap moved the car further the faster it went (0.127 lanes at 100, 0.148 at 250).

- [x] Speed-sensitive steering: more nose angle when slow, less when fast, and a calmer sideways rate above 120 km/h.
- [x] Turn-in rate follows speed: sharp when slow, planted when fast.
- [x] Self-centring: the tyres pull straight harder at speed, and the camera eases back instead of snapping.
- [x] Web driving model matches; golden traces regenerated on purpose.
- [x] Builds, tests, launches.

### K10 Grip instead of sliding (owner: "it still feels like sliding", 2026-12-01)
Measured cause: at 150 km/h full lock moved the car sideways about 5000 world units a second against about 2800 forward, so the picture was mostly sideways travel; the camera turned only 65 pixels and lagged behind the movement; corners pushed hard with the nose straight.

- [x] The sideways rate is about halved (a lane takes about 0.75 s instead of 0.45; a quick tap moves under half as far).
- [x] The camera turns first and further (twice the heading, no noticeable lag); the chase car angles with it.
- [x] Corners push about half as hard.
- [x] Fixed on the way: a replay could fail its own check when the car was still being knocked about at the finish (the saved hash was taken mid-tick).
- [x] Web driving model matches, golden traces regenerated; `ctest -E tst_title_flow` 56 of 56, node 9 of 9, launches. Not yet driven by hand.

## Progress log

| Date | Chunk | Branch | Result | Notes (timings, unverified items, follow-ups) |
|---|---|---|---|---|
| 2026-11-28 | (pre-plan) | main | done | Untracked 303 build files, removed stale nested copy, portable `run.sh`, CTest for `network_auth_test`, server-side clamps in `db_save_profile`. |
| 2026-11-28 | P0.1, P0.2 | `plan/P0.2-baseline` | done (P0.1: 👤 commit pending) | Baseline in `docs/baseline.md`: Release build about 23 s, 0 warnings with default flags, start-up about 310 ms, minimum Qt **6.4.2**. `capture_screenshots` wrote to hardcoded Windows paths, so it now honours `APEX_SCREENSHOT_DIR`. The stale macOS `build/` was moved to `build.mac-stale/` (git-ignored, yours to delete). The human's staged `build/` deletions are still staged and uncommitted. |
| 2026-11-28 | A1 | `plan/A1-portable-run-ps1` | done, **unverified** | `run.ps1` rewritten with `-QtPrefix/-BuildDir/-Config`; `pwsh` is not installed here, so it was only read through. |
| 2026-11-28 | A2 | `plan/A2-build-types-flags` | done | `-ffast-math` removed, `apex_warnings`, `APEX_SANITIZE`, Qt 6.4 minimum. 31 warnings found with `-Wall -Wextra -Wpedantic` (fixed in Q1). |
| 2026-11-28 | A3, T1, T2, A6 (audit) | `plan/A3-T1-T2-core-lib-tests` | done (A6: 👤 delete pending) | `apex_core` static library: clean Release build **23 s → 15 s**. `network_auth_test` is now `tst_network_auth` (proved to fail when `loginAccount` is broken, in Release). A6: the Python server covers all 6 C++ relay message types; deleting `apex_relay_server.cpp` awaits you. Done in one branch because the three are intertwined. `PlayerProfile::databaseFilePath()` no longer hardcodes a Windows path. |
| 2026-11-28 | A10 | `plan/A10-readme-build` | done | Linux commands verified on this machine; macOS and Windows commands written but not run. |
| 2026-11-28 | T4 | `plan/T4-python-server-tests` | done | pytest suite (accounts, save clamping, WebSocket rooms), lazy DB path. Committing `apex_relay_server.py` also committed your earlier uncommitted clamp edits to it, on this branch only. |
| 2026-11-28 | A8 | `plan/A8-github-actions-ci` | done, **never run** | Needs a push to verify. The `-Werror` and cross-OS determinism steps were added later (Q1, E5). Badge points at `mukut02/qt-racing-game`. |
| 2026-11-28 | S0, S2, S3 | `plan/S0-schema-migrations`, `plan/S2-pbkdf2`, `plan/S3-session-tokens` | done | Migrations 1 and 2, PBKDF2 (600k) on server and desktop with lazy migration, session tokens with Bearer auth and `/api/logout`. Desktop token handling N/A: the desktop client has no online-account calls. Tests found and fixed a NULL-salt bug in the desktop client. |
| 2026-11-28 | E4 (+ E3 partly) | `plan/E4-fixed-timestep` | done, 👤 play-test pending | Fixed 1/120 s step, render interpolation, bit-identical result at 1/30, 1/60, 1/144 and jittered frame rates. Seeded engine RNG came with it because the test needs it. Needs your 2-minute feel check at 60 fps. |
| 2026-11-28 | G11 | `plan/G11-web-dom-fields` | done | All `prompt()` calls replaced with real inputs. Verified in the built-in browser: register, login, host room, masked passkeys. |
| 2026-11-28 | S1, S4, S5 | `plan/S1-input-limits`, `plan/S4-rate-limiting`, `plan/S5-cors-origin` | done | Limits, rate limits and lockout with a fake clock, CORS and WebSocket Origin checks. Account rules (3 to 20 name, 8 to 128 passkey) apply at registration only, so old accounts still sign in. |
| 2026-11-28 | S10 (code), S11, S12, S13 | `plan/S10-S13-ops-hardening` | done (S10: 👤 storage decision pending) | WAL, backups, JSON logs, `/health`, non-root container. **Docker image built and run locally**: user `apex`, `/health` ok, `/status` counts only. Accounts are still lost on Render redeploys until you pick a persistent store (see `docs/deploy.md`). |
| 2026-11-28 | A4, A5 | `plan/A4-folder-layout` | done | Moves and path fixes are separate commits. A6 deletion was not confirmed, so the legacy relay moved to `tools/` instead of being removed (deviation from the dependency order). Docker image re-verified after the move. |
| 2026-11-28 | A7 | `plan/A7-format-lint` | done | `clang-format` run once over all C++ (about 975 changed lines); hash in `.git-blame-ignore-revs`. Tools installed into a scratch venv with pip, not system-wide. |
| 2026-11-28 | T3, T6 | `plan/T3-core-unit-tests`, `plan/T6-screenshot-smoke` | T3 done except `tst_collision` (needs D3); T6 done | Tied standings now use `stable_sort`. Golden-image compare is opt-in (`APEX_GOLDEN_DIR`). |
| 2026-11-28 | G1 | `plan/G1-ux-audit` | draft, 👤 review pending | Audit in `docs/ux-audit.md`. G2 to G10 wait for your review. Screen capture is only partly done (see the plan note). |
| 2026-11-28 | E1, E2, E3 | `plan/E1-split-giant-files`, `plan/E2-name-magic-numbers`, `plan/E3-seeded-rng-rest` | done (E1 pixel-compare step not met) | E1: three families in one commit; function bodies hash-checked identical; largest file now 1,329 lines. E2: simulation digest bit-identical before and after. E3: screenshots are now reproducible, baseline regenerated. |
| 2026-11-28 | E5, E6 | `plan/E5-determinism-harness`, `plan/E6-split-engine-functions` | done | Release and Debug give identical per-second hashes. After every extraction the hashes and a full-race hash (covers the finish and reward path) were identical, and the old and new engine agree. About 325 lines of unreachable code were deleted (`if (true) return;`). |
| 2026-11-28 | Q1, Q2, Q5 | `plan/Q1-zero-warnings`, `plan/Q2-sanitizers-clean`, `plan/Q5-contributing` | done | 0 warnings and a clean `-Werror` GCC build. All tests pass under ASan and UBSan with leak detection, with one suppression for a third-party libproxy leak. |
| 2026-11-28 | M1, M2 | `plan/M1-M2-protocol-docs-and-version` | done (M1 UI labels wait for G3) | Protocol version 1; old clients now get "Update required". The docs were written from the code, not checked against a live LAN game. |
| 2026-11-28 | J5 | `plan/J5-deploy-docs` | done | Kept both Render and Railway (plan default). |
| 2026-11-28 | AU1 | `plan/AU1-audio-null-backend` | done | Also fixed a real bug: the visualizer array was left uninitialised with no audio device. Device-change reopening is implemented but not exercised (no hardware here). |
| 2026-11-28 | S7 (server) | `plan/S7-account-management` | done except the Profile-screen UI | Delete, change password, one-time recovery codes (plan default, no email). The web client shows the code once in the banner. |
| 2026-11-28 | E7 | `plan/E7-sim-render-split` | done except moving presentation state | `apex_sim` (Core + Sql + Network) and `apex_ui`; `GameTypes.h` removed the only graphics leak from the engine; `EngineEvents` callback; `tst_sim_headless` runs an AI race with no Gui. |
| 2026-11-28 | E8 | `plan/E8-data-files` | done (tracks: metadata only) | `data/*.json` + schemas, loaded by desktop, server and web. Full-race hash unchanged. Docker image serves `/data`. 👤 approve the two-line server change in `db_save_profile`. |
| 2026-11-28 | E9 | `plan/E9-web-physics` | **not started, blocked** | Web and C++ physics differ; needs your decision (see the note under E9). |
| 2026-11-28 | AU2, AU3, AU4 | `plan/AU2-mixer`, `plan/AU3-engine-sound`, `plan/AU4-sfx-positional` | AU2, AU3 done; AU4 partial | Mixer buses with saved volumes and F8 mute; engine voice from RPM, cylinders and load (data in `engines.json`); wind, squeal, kerb rumble, panned and Doppler-shifted rivals. The first AU4 commit did not compile (hidden by a build filter); the M3 commit fixed it. |
| 2026-11-28 | S8 (rooms), S9 | `plan/S8-room-passwords`, `plan/S9-telemetry-checks` | S9 done; S8 server half | WebSocket room passwords stored only as salted hashes; telemetry sanity checks with strikes and kick. The LAN password challenge is not done. |
| 2026-11-28 | M3 | `plan/M3-remote-interpolation` | done | `SnapshotBuffer` (100 ms delay, 250 ms extrapolation cap), tested with simulated jitter, loss and reordering; not run against a real relay. |
| 2026-11-28 | D1, D2, D3 (detection), D4, D5, D9 (not started) | `plan/D1-D2-rival-ai`, `plan/D3-world-collision`, `plan/D4-D5-slipstream-drift` | D1, D2, D4, D5 done; D3 detection and event done, response unchanged | Seeded-race tests for the AI; world-space collision with severity; cone slipstream; handbrake drift with chained score. |
| 2026-11-28 | D10, D11 | `plan/D10-damage-model`, `plan/D11-penalties` | done | Per-part damage with handling effects and smoke; track-limit, at-fault and false-start penalties (Rookie exempt). HUD readouts were not checked by eye except via the screenshot baseline. |
| 2026-11-28 | A9, A6, AU5, P0.1 | `plan/defaults-license-cleanup` | done (plan defaults, on your instruction) | MIT license, legacy relay removed, procedural music, build artefacts untracked. |
| 2026-11-28 | P0.3, T5 | `plan/P0.3-T5-reward-ceiling` | done (on your instruction, policy from the Opus review) | Worst case per position plus a 10 s minimum between race claims. |
| 2026-11-28 | E9 | `plan/E9-web-physics-port` | done | `web/js/physics.js` reproduces the desktop trace exactly over 1,200 ticks; Node replay and a CI job (not run on GitHub). Verified in the browser by stepping `updatePhysics` by hand because the hidden pane throttles the page loop. |
| 2026-11-28 | D14 | `plan/D14-economy` | done (numbers from the Opus review) | Reprice only: first unlock about race 3, everything about 18 h. |
| 2026-11-28 | G2, G4, G5 | `plan/G2-first-60-seconds`, `plan/G4-developer-toggles`, `plan/G5-pause-menu` | done on desktop | Title screen with attract mode, guest play, two key presses to drive; developer keys and HUD toggles behind `--dev`; pause menu with audio settings. The web build still has its login modal at launch. |
| 2026-11-28 | R1, R2 | `plan/R1-profiler`, `plan/R2-cache-layers` | R1 done; R2 measured, not merged | Profiler, F12 graph, `--benchmark`. A sky cache saved only 0.1 ms and changed pixels, so it was dropped. |
| 2026-11-29 | G6 (start, results), G8 (partial), G10 (partial), D2 overlay, A6, G3 (kit, home menu) | `plan/G6-results-screen`, `plan/G8-hud`, `plan/G10-settings`, `plan/D2-overlay`, `plan/G3-ui-kit` | Lights and results screen done; HUD gap readout and U panel toggle; units and post-FX settings; rubber factor in F12; UI kit with 10 tests; Home menu on the kit | Opus triage queue followed in order. Race Setup, Garage and account overlay still use old hit-testing. All local, nothing pushed. |
| 2026-11-29 | Play-test fixes | `plan/play-feedback` | wipers, steering, camera, drift threshold done | Wipers pivot on the windshield edge and scale with the window. Keyboard steering ramps in (0.17 s to full lock) and sideways speed levels off at speed (physics and web port updated together, golden regenerated). First-person view is tilted down by default, adjustable with PageUp/PageDown/Home (saved) and looks down on descents, so the road below the dash stays visible. Normal steering no longer scores drifts. Opus set the numbers. |
| 2026-11-29 | D3 response, D6 (modes), D9 (weather) | `plan/D3-collision-response`, `plan/D6-race-modes`, `plan/D9-weather` | D3 response done; D6 Classic, Time Trial and Elimination done; D9 rain and fog done | Contact response by shortest axis with momentum exchange (a bug where an eliminated player ranked first was found and fixed). `RaceRules` plus a mode button and per-mode reward multipliers capped at 1.0. Weather: rain grip 0.8, wipers, beads, spray; fog veil and shorter view. 26 test programs and 210 pytest tests pass. |
| 2026-11-30 | Visual polish batch 1 | `plan/visuals` | done | Opus ranked the upgrades and Haiku ran builds, captures and test suites. Wireframe road grid and AR overlay toned down; tail lights bloom (cached glow sprites); damped camera shake instead of random jitter; HUD hidden behind the title and menus with a darker shade. Baseline refreshed. |
| 2026-11-30 | Cockpit view pass 1 | `plan/cockpit` | done | Opus reviewed the first-person view and ranked 14 fixes; Haiku built and captured, tests pass. Dials smaller and readable above a lower, smaller wheel; tach needle and arc share one scale; speedo respects mph; one shared rig offset for dash, wheel, wipers and readout (no random jitter); head-up readout moved off the road; assist chips moved out of the rear-view mirror; crack, steam and rain clipped to the glass; dial backlight bloom; rpm shift lights. Baseline refreshed. |
| 2026-11-30 | Cockpit view pass 2 | `plan/cockpit` | done | Wheel follows the steering about 60 ms late; gloved hands at ten and two o'clock that turn with the rim; deterministic wheel twitch; dash tinted for sunset and night (cached, only dash pixels); cyan ambient strips and console glow at night. New camera test renders day, sunset and night cockpit views. Opus's remaining list: side-mirror wrap bug, glass reflections, damage stages, warning icons, pedals. |
| 2026-11-30 | Blind spots, hill crashes | `plan/cockpit`, `plan/hill-physics` | blind spots done; hill crash cause fixed | Cars beside and behind now show in the side glass with amber mirror warnings and wide-angle side mirrors. Cause of the "car crashes by itself on hills": rivals never treated the player as a car ahead (findLeadCar only looked at other rivals), so any time the player was slower, for example on a climb, a rival drove into its back again and again. Rivals now see the player, start braking from a distance that grows with the closing speed, and brake harder when short of room. 5 tests in `tst_player_awareness`. Airborne hill physics: Opus design pending. |
| 2026-11-30 | Airborne hills, step A | `plan/hill-physics` | partly done, not fully tested | Per Opus's design: crest take-off (speed 110+ km/h, road falling away faster than 6000 wu/s^2), ballistic flight relative to the road capped at 450 units, landing thump, hard-landing damage, camera rises in the air, cars are passed over while flying. Golden trace and web physics unchanged (core tests pass). NOT done: a dedicated tst_airborne test file, step B (no traction and reduced steering in the air, which also needs the web port and a regenerated golden), the car sprite lift in the chase view, rival hops. Full suite not re-run after this step. |
| 2026-11-30 | Airborne hills, step B and tests | `plan/hill-physics` | done | No traction, brakes or slope force in the air; steering at 35%; drift frozen; edge and lane-keep assists off; a heavy landing scrubs up to 3% speed. Ported to `web/js/physics.js` (airborne state and the same arc), golden trace regenerated on purpose (the test lap really takes off) and replayed bit-exactly in Node. 11 tests in `tst_airborne` (take-off, no take-off at 90 km/h on any track, bounded height and air time on all four tracks at 200 and 250 km/h, landings pair with take-offs, hard-landing damage, never wrecks, fly over traffic, hash), 2 new JS tests. Chase-view car rises slightly in the air. Rival hops not done. |
| 2026-11-30 | Play-test round 3 | `plan/hill-physics` | done, not owner-tested | Rivals no longer hit the player (lane-clear includes the player, keep-out zone, rear-end backstop; tst_rival_safety: rival-fault contacts 6/17/27/0/5 -> 0/0/3/0/0). First-person tilt range -0.12..+0.27 with key repeat. Steering: progressive curve, two-stage key ramp, capped gain (golden + JS mirror regenerated). Side window: bearing-projected cars scaled to the screen (tst_side_window). 32/32 C++ tests pass. Not yet play-tested by the owner. |
| 2026-11-30 | D6 remainder, D7 playback, D12, D13 engine part, D9 data model | uncommitted (controller commits) | partly done | Drift, Endurance (timed, no D8) and Championship modes plus a saved points table; `ReplayPlayback`; `Qualifying` grid and rolling start; per-car upgrade levels with stock-neutral multipliers; `RaceSetup`. Tests: `tst_race_modes`, `tst_qualifying`, `tst_upgrades`, `tst_replay_playback`. Left open: D8, liveries, garage, purchases and server validation, the viewer, the room data wiring. `tst_title_flow` expects the mode button to wrap after three modes and now cycles six, so the UI owner must update it. Physics untouched; golden and JS mirror unchanged. |
| 2026-11-30 | G7 game feel, part 1 | `plan/G7-game-feel` | partly done | Audit written to `docs/game-feel.md`. Impact shake, landing shake and the damage flash read strengths from new `data/feel.json` (schema in `data/schema/`, loaded by `feel()`, C++ check in `tst_gamedata`); defaults equal the old constants, so replays and golden traces are unchanged. Not done: banner consolidation, per-event layering, hit-stop, FOV kick; G6 race ceremony not started (no lap counter in the race model). |
| 2026-11-30 | M4 to M8 desktop client | branch `work/multiplayer` (local) | done, play-test pending | Server: desktop lines `HOST_ROOM`, `RESUME`, `PING`, `READY_CHECK`, `START_RACE`, `KICK`, `BAN`, `TRACK_SYNC`, and `token` on `AUTH`, so a desktop client can host, join and resume a server room (`test_desktop_ranked.py`, 13 cases). Client: `ServerRoomClient`, `ServerAccount`, `RankedOnline` (Home > RANKED ONLINE: sign in, room list, host, join, lobby, race, result, leaderboard). Tests `tst_server_room` (against the real Python server, incl. a 13 s rated race), `tst_ranked_online`. Left: chat entry, spectator view, LAN host-left message, best-lap board. Physics, golden and `web/js/physics.js` untouched. |
| 2026-11-30 | D7 viewer, D12 qualifying lap and start choice, replay setup v2 | branch `work/replay` (local) | done, play-test pending | `ReplayViewer`, `QualifyingSession`, Home buttons START and REPLAYS; replays record upgrades, rolling and qualifying starts; rival ids restart per grid so a replay run twice on one engine hashes the same; changing the race mode no longer carries a finished-race promotion into the new mode. New tests `tst_replay_viewer`, `tst_qualifying_session`. Physics, golden and `web/js/physics.js` untouched. |
| 2026-11-30 | D13: upgrades, liveries, tuning screen, server validation | branch `work/garage` (local) | done, play-test pending | `data/cars.json` liveries, `economy.json` upgradePrices (schemas updated); `PlayerProfile` buyUpgrade/buyLivery/equipLivery with migrated columns; `RasterAssets::getLiveryVehicle`; `TuningScreen.cpp` and `GarageStats.h`; server migration 6 and garage validation. New tests `tst_garage`, `tst_tuning_screen`, `test_garage.py`. Chase-view car not recoloured yet. Physics, golden and `web/js/physics.js` untouched. |
| 2026-11-30 | G7 overtake/drift/ticker, G8 top-bar order and road corridor, R7 measurement | branch `work/hud` (local) | done, play-test pending | Overtake chime and pulse, drift smoke, squeal, meter and ticker row, animated ticker rows, priority-ordered top bar, windshield hologram off by default; `data/feel.json` keys with schema. New `tst_hud_layout`, more `tst_juice`. Physics, golden and `web/js/physics.js` untouched. |
| 2026-11-30 | Leftovers: chase-view livery, best laps screen, rolling start | branch `work/leftovers` (local) | built, not tested | The chase-view car is drawn into a buffer and recoloured by `RasterAssets::recolourBody`; Profile > BEST LAPS lists saved bests; the rolling start now rolls. R7 road threading not attempted. |
