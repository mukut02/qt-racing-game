# Contributing to Apex Velocity

Thanks for helping. This page is the short version of how the project is built, tested and reviewed.

## Set up

Install Qt 6.4 or newer, CMake, Ninja and a C++17 compiler: see the per-OS table in the [README](README.md#️-requirements--building). For the Python server:

```bash
python3 -m venv .venv && . .venv/bin/activate
pip install -r server/requirements-dev.txt
```

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure      # C++ (Qt Test)
python -m pytest -q server/tests                # relay server
ruff check server                               # Python lint
```

Before you open a pull request, also run the Debug build with the sanitizers. CI does the same:

```bash
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAPEX_SANITIZE=ON
cmake --build build-asan && ctest --test-dir build-asan --output-on-failure
```

## Where things live

| Folder | What |
|---|---|
| `src/engine` | The simulation: engine, track, tuning constants, input frame. No drawing code. |
| `src/render` | Software rendering and procedural assets (`QPainter` / `QImage`). |
| `src/ui` | The window, menus and input handling. |
| `src/net`, `src/audio`, `src/profile` | Multiplayer client, synthesised audio, local accounts. |
| `server/` | Python relay server, account API and its pytest suite. |
| `web/` | Browser build (`index.html`, `assets/`). |
| `tests/`, `tools/`, `docs/` | Qt Test suites, helper programs, notes. |

## Rules that keep the code trustworthy

- **Keep moves and behaviour changes in separate commits.** A commit that renames or moves files must not change logic.
- **Simulation must stay deterministic.** Use `m_rng` inside `GameEngine`, `fxRng()` for cosmetic randomness, and `QRandomGenerator::system()` for anything security-related. Never `QRandomGenerator::global()`. See `src/engine/FxRandom.h`.
- **After touching the simulation,** run `tst_determinism`. For a refactor, its hashes must not change (`SIM_STATE_HASH_FINAL` and `FULL_RACE_FINISH` in the test output).
- **Fixed timestep.** `GameEngine::update()` takes only `GameEngine::kSimDt`. Renderers read `getRenderPlayer()` / `getRenderTraffic()`.
- **Parity until the shared data files land:** a change to a gameplay or economy constant must be made in `src/engine/GameData.h` / `Tuning.h`, `server/apex_relay_server.py` and `web/index.html`. Search for the value in all three.
- **No `assert()` in tests.** It disappears in Release builds. Use `QVERIFY` / `QCOMPARE` or pytest `assert`.
- **Server changes come with pytest coverage** in the same commit. Never log passwords, tokens or request bodies.
- **Never commit** `build*/`, `*.db`, `.DS_Store`, `.qtcreator/` or any secret.
- Do not edit the `TODO(human)` block in `server/apex_relay_server.py` (`race_reward_ceiling`). The owner writes it.

## Code style

C++ is formatted with `clang-format` (`.clang-format` is in the repo: 4 spaces, attached braces). Run it on the files you touch:

```bash
clang-format -i path/to/File.cpp
```

`.clang-tidy` lists the checks the project cares about. Python follows `pyproject.toml` (ruff). New comments should explain **why**, not restate the code.

## Branches and commits

- Branch name: `plan/<chunk-id>-<short-slug>` for planned work (see `plan.md`), otherwise `feature/<slug>` or `fix/<slug>`.
- Commit message: `<chunk-id>: <imperative summary>`, for example `S4: add per-IP rate limits`. Without a chunk, a plain imperative summary is fine.
- Keep a commit under about 400 changed lines of logic. Split larger work.

## Adding a car, engine or track

Until the data files land (plan chunk E8) this is manual:

1. Add the entry to the arrays in `src/engine/GameData.h` (cars and engines) or a builder in `src/engine/Track.cpp` (tracks).
2. For a car or engine price, update `CAR_PRICES` / `ENGINE_PRICES` in `server/apex_relay_server.py`, and the matching tables in `web/index.html`.
3. Regenerate the web sprites if a car looks different: `APEX_ASSET_DIR=web/assets QT_QPA_PLATFORM=offscreen ./build/capture_screenshots --export-assets`.
4. Add or extend a test (`tst_track`, `tst_profile`, `server/tests/test_save_clamp.py`).

## Pull request checklist

- [ ] Builds in Release and Debug with no new warnings (CI treats warnings as errors on Linux).
- [ ] `ctest` and `pytest` pass; the sanitizer build passes.
- [ ] New logic has a test. Server changes have pytest coverage.
- [ ] Simulation changes: determinism hashes checked (and any intentional change explained in the PR).
- [ ] Parity constants updated in all places.
- [ ] No secrets, databases or build output committed.
- [ ] Docs updated if behaviour or controls changed.

## More documentation

- [Feature and controls guide](docs/feature-guide.md) (the original integration guide)
- [UX audit](docs/ux-audit.md), [security notes](docs/security.md), [deployment](docs/deploy.md), [servers](docs/servers.md), [baseline](docs/baseline.md)
