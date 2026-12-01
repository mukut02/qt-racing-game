# Progress, log and known issues

Last updated: 2026-11-30. Branch: `plan/hill-physics` (121 local commits on top of `main`; `main` is untouched). **Nothing has been pushed**: every change lives in this local clone only, as the owner asked.

The roadmap is [`plan.md`](plan.md) (boxes ticked only for verified work, with its own Progress log at the bottom). This file is the plain summary: what was done, how it was checked, what is still wrong, and what is left.

## Where things stand

| Check | Result (last full run, 2026-11-30) |
|---|---|
| C++ tests (`ctest --test-dir build`) | 44 of 44 pass (includes the slow `tst_title_flow`, about 3 minutes) |
| Server tests (`pytest server/tests -q`) | 287 pass |
| Web physics (`node --test tests/js/physics.test.mjs`) | 5 of 5 pass, bit-exact against the C++ golden trace |
| `plan.md` boxes | about 300 ticked, 83 open (most open ones need hardware, a push, or the owner) |
| Rival safety harness (`tst_rival_safety`) | rival-at-fault contacts over 30 seeded races per scenario: 0 / 0 / 3 / 0 / 0 (was 6 / 17 / 27 / 0 / 5) |

Not verified here, and never claimed: GitHub CI, macOS and Windows builds, real gamepads, live TLS, a real multi-machine game, the Render deployment.

How the work was done: Opus planned each chunk, Haiku workers built it in their own build folders, and the controller (Claude) reviewed the diff, looked at the screenshots, re-ran the whole test suite and committed. Boxes were ticked only when a test or a picture backed them up. A short experiment with free gateway models (OmniRoute) produced documents with invented facts, so it was dropped and their output was rewritten by hand.

## Log

### 2026-11-28: foundation (about 90 commits)
- **Repo and build:** portable `run.ps1`, Release by default, warnings on, no `-ffast-math`, static libraries (`apex_sim` headless, `apex_ui`), new folder layout, clang-format and lint config, GitHub Actions CI file (never run here), per-OS build notes.
- **Tests:** Qt Test helpers, unit tests for the core, pytest suite for the server, screenshot smoke test, sanitiser run clean (ASan and UBSan), zero compiler warnings.
- **Engine:** the giant files split into per-area files, magic numbers named in `Tuning.h`, seeded RNG, a fixed 1/120 s physics step with render interpolation, `InputFrame` and `stateHash()` determinism test, simulation split from rendering with an event callback, data files (cars, engines, tracks, rivals, economy) with schemas.
- **Web:** `web/js/physics.js` is bit-identical to the C++ physics and replayed against a golden trace.
- **Gameplay:** rival AI (corner braking, defending, mistakes, bounded rubber-banding), world-space collisions, slipstream, handbrake drifting, damage model, penalties, economy rebalance.
- **Security and ops (server):** PBKDF2 passwords, session tokens, rate limits and lockout, CORS and origin checks, size limits, room-password hashing, telemetry sanity checks, account delete and recovery codes, backups, JSON logs, `/health`, hardened container.
- **Audio:** silent backend when there is no sound device, mixer buses, engine sound from RPM and load, wind, tyre squeal and kerb rumble, procedural music.
- **UX:** title screen with attract mode and guest play, five-light start, results screen, pause menu, developer toggles hidden, profiler overlay (F12) and `--benchmark`.
- **Docs:** README, architecture, protocol, deploy, CONTRIBUTING, CHANGELOG, a first player-journey audit.

### 2026-11-29: polish and play-test fixes
- UI kit (buttons, toggles, sliders, lists, focus navigation), Home, Settings and Profile screens, first-race hints, accessibility (HUD scale, high contrast, colour-blind palette checked by a script, reduced motion).
- Race modes (Classic, Time Trial, Elimination), replays with a ghost car, daily challenge and 15 achievements, rain and fog.
- Play-test round 1 and 2: dead spot on hills, steering, adjustable first-person view, wiper position, side blind spots, rivals ignoring the player on climbs (they rear-ended you), hill jumps with a real airborne model (take-off over crests, landing damage, camera lift), mirrored in the web physics with a regenerated golden trace.
- Cockpit: readable dials, steering wheel with gloved hands, night and sunset interior lighting, wide-angle side mirrors, amber blind-spot warnings.

### 2026-11-30: play-test round 3 and the remaining chunks
- **Rivals no longer ram you:** lane changes check for the player, a keep-out zone stops sideswipes, a braking backstop prevents rear-end hits (measured by the new `tst_rival_safety`).
- **Steering:** progressive response curve, two-stage key ramp, capped lateral gain.
- **First-person tilt:** PageUp/PageDown range about three times wider, held keys repeat, Home resets.
- **Side window:** cars placed by their angle from the driver, scaled to the window, move with the cockpit.
- **Cockpit polish (K1 to K7):** windshield reflections and dirt, three crack stages, dashboard warning lights, new pedals, mirror fixes and a rear-mirror speed blur, shadow under the car in the air, rival hop over crests.
- **Race modes (D6):** Drift, Endurance, Championship. Qualifying and rolling start (D12), car upgrade levels (D13, engine side), replay playback with speed control (D7, engine side).
- **Tyres, fuel and pit stops (D8):** Endurance only; proven off everywhere else (hash of a 1200-tick Classic run unchanged, golden trace and web physics untouched).
- **Race ceremony (G6):** pre-race fly-by (any key skips), slow-motion finish with a sideways orbit, three sector splits with green or red pop-ups and a FINAL SECTOR banner.
- **Game feel (G7):** one centre banner at a time with a side ticker, short hit-stop on hard collisions, speed and boost zoom, kerb shake; all off with reduced motion.
- **Settings (G10, G12, G17):** key rebinding, audio sliders, window mode, render scale, scaling mode, draw distance, frame cap, Low/Medium/High presets, F11 full screen, online/offline badge, join spinner.
- **Screens (G3):** Race Setup and Garage moved to the UI kit with keyboard focus.
- **Server (M4 to M10):** 15 s reconnect grace, server-chosen seed and start time, server-decided finish order, ready checks, kick and ban, chat limits, spectators, public room list, Glicko-2 ratings, leaderboard, best laps, parity doc, cross-play test, local load-test script.
- **Rendering (R3 to R9):** asset start-up measured at 231 ms and deliberately not cached, integer scaling with a smooth-stretch option, high-DPI aware frame, performance presets.
- **Docs:** CHANGELOG, features list, generated test list (`docs/tests.md`), game-feel audit (`docs/game-feel.md`), protocol additions, parity and load-test notes.

## Known issues and unverified items

Real problems (not fixed):
- **Endurance ends at the finish line after about 75 to 100 s**, not at its 240 s clock, so the pit lane matters little until Endurance becomes clock-based.
- **Desktop races are not rated and multiplayer rewards do not apply to them:** the web client never sends a race id, and the desktop client does not use the new server features (reconnect, ready check, kick, room list, ratings) yet.
- **First-race hints** on desktop now name the bound keys and the lessons follow rebinds (fixed 2026-11-30, not seen by eye). The web client does not read `keybindings.json`.
- **`tst_title_flow` must not run at the same time as other tests** (they share the profile database).
- The optional golden screenshot compare (`APEX_GOLDEN_DIR`) reports small differences; the baselines in `docs/baseline/` were refreshed after the last visual changes, and the default screenshot test passes.

Unverified (built and tested, but not seen or measured on real use):
- Rival hop over crests (no test or picture), menus in a window smaller than about 1024x600 (they run off the edges), text sharpness at 2x scale, fractional DPI and monitor dragging, mouse switching between Race Setup and Garage, focus loss during the fly-by, kerb-streak reduced-motion gating (code only), rival slowdown in Endurance (no dedicated test).
- The speed zoom is small (about 4 percent); raise `fovSpeedMax` in `data/feel.json` if you want it stronger.
- Mode payout multipliers for Drift (0.6), Endurance (0.9) and Championship (1.0) were the worker's picks, all at or below the Classic worst case; the owner should confirm.

## What is left

Doable here, not started or partial:
- Desktop-client side of the new multiplayer features (M4 to M8); room tod and host weather (D9).
- Multi-threaded road drawing (R7, experiment only; the road is 3.1 ms of a 13.3 ms frame, merge rule in `plan.md`).
- Account screen moves to the UI kit, together with the online tab (owner chose to keep the old overlay for now).

Needs the owner, hardware or a push:
- Gamepad and wheel (G13), touch controls (G14), TLS end to end (S6), packaging for other systems (J6), release workflow, CI runs, the G1 audit review, a full play-test (E4), the 5-minute load test and the Render deployment (M10).

## How to check everything yourself

```bash
cmake -S . -B build -G Ninja && cmake --build build
ctest --test-dir build --output-on-failure          # 44 tests; tst_title_flow takes about 3 minutes
python3 -m pytest server/tests -q                    # 287 tests (needs server/requirements-dev.txt)
node --test tests/js/physics.test.mjs                # web physics replay
APEX_RIVAL_SAFETY_REPORT=1 ./build/tests/tst_rival_safety   # prints the rival contact table
```
Run the game: `./build/ApexVelocity` (keys are in [`docs/controls.md`](docs/controls.md); the test list is in [`docs/tests.md`](docs/tests.md)).

## Checks done (so later work does not repeat them)

Gate = `ctest --test-dir <build> -E tst_title_flow`, `pytest server/tests -q`, `node --test tests/js/physics.test.mjs`. "Title flow" = `tst_title_flow` (about 3 minutes). Everything ran offscreen on one Linux machine. The owner asked to stop running the full gate while working; full testing comes after the play-test.

| Branch (commit checked) | What passed |
|---|---|
| `work/endurance` (c03a94f) | ctest 43 of 43 without title flow, pytest 287, node 5 of 5. Title flow not run on this branch. |
| `work/replay` (33389f3) | ctest 45 of 45, title flow 34 passed and 1 skipped, pytest 287, node 5 of 5 |
| `work/garage` (db63db7) | ctest 45 of 45, title flow 34 and 1 skipped, pytest 314, node 5 of 5 |
| `work/hud` (f1c9fa7) | ctest 44 of 44, node 5 of 5, title flow 34 and 1 skipped on the second full run (the first run had 3 results-screen failures that passed alone and on the rerun: a timing flake). pytest was not run on this branch, which has no server change. |
| `work/multiplayer` (4df220f, not merged) | ctest 45 of 45, title flow 34 and 1 skipped, pytest 300, node 5 of 5, `tst_server_room` (real Python server) 3 runs in a row, all 13 passed. The later "one store" commit (cad8392) was only built. |
| `work/rest`, `work/d10-achievements`, `work/g15-captions`, `work/s6-lan-hmac`, `work/polish` | Checked by their own worker, not re-run here. |
| `plan/hill-physics` after merging rest, d10, g15, s6, endurance, replay, garage, hud (80f00af, plus one warning fix) | ctest 50 of 50, pytest 326, node 5 of 5, title flow 34 and 1 skipped |
| `plan/hill-physics` after merging work/ui-polish and work/cars | Merged locally, not pushed. Conflicts fixed: nitro meter moved into the new HUD slot, relay speed limit is the 250 km/h physics cap times the nitro bonus. Built and the game launches; no tests run (owner asked to save usage). |
| `work/cars` (not merged, see commit) | Ten real hypercars added (ids 4 to 13). Builds with no warnings. Fast ctest (`-E tst_title_flow`) 51 of 51, including `tst_physics_golden` and the new `tst_car_physics` (every new car's simulated 0-100 within 0.02 s of its target and top speed equal to its target). Also ran pytest 327 (the server and its tests changed) and node physics 5 of 5. Title flow not run; nothing looked at by eye (garage with 14 cars, tuning, lobby, web). |
| `plan/hill-physics` after merging `work/leftovers` and `work/polish` (7c3dfd1) | Builds with no warnings, ctest 50 of 50 (without title flow), and the game starts and keeps running for 8 seconds offscreen. pytest, node and title flow were not re-run on this commit. |

Pictures looked at (not automated judgement): replay bar, qualifying card, tuning screens, chase-view liveries, ranked lobby and room list, HUD at 1280x720 and 1920x1080 on both cameras.

After the owner's play-test: Settings > Gameplay > RACING LINE GUIDES (saved as `gameplay/racingLine`, default on) added on `plan/hill-physics`; it builds with no warnings and the fast ctest passes 50 of 50. The toggle itself has no test and was not clicked by hand.

Checked by reading the code, no build needed: "AR GAP" is the developer-HUD name (`--dev`) of the same switch as RACING LINE GUIDES (`arGuidesEnabled`, key F or 3). It is not a separate setting, so turning it off hiding the green and yellow markers is intended. No code change.

Nitro (Alt), added on `plan/hill-physics`: builds with no warnings; fast ctest 51 of 51 (new `tst_nitro`: 12 cases, and `tst_physics_golden` now also checks a nitro trace); `node --test tests/js/physics.test.mjs` 9 of 9 (the original golden trace replays unchanged, and a new nitro trace replays bit for bit against `web/js/physics.js`); the server tests touching speed limits pass (`test_race_authority`, `test_telemetry_checks`, `test_tamper`, `test_crossplay`; the full pytest run and `tst_title_flow` were not run). `physics_trace.csv` and `segments.csv` did not change when regenerated, which is the proof that a race without nitro is unchanged.

HUD restyle (nitro meter and upcoming-corner cue, `src/render/HudRenderer.cpp` only, no physics change): builds with no warnings; pictures looked at for charging, burning, WAIT and MAX, with left, right and sharp corners (`docs/screenshots/hud_nitro_turn_states.png`). No tests run; the animations were not watched in motion.

Corner cue direction (owner's report): it pointed the wrong way, because the HUD read a positive curve as left while the road renderer draws it to the right. Fixed in `HudRenderer.cpp`; checked by eye on one sharp bend each way (`docs/screenshots/turn_positive_curve.png`, `turn_negative_curve.png`). No tests run.

Crash sound by impact (AU4) and colour-blind road guides (G15): the whole build, tests included, compiles with no warnings; guides looked at with the colour-blind setting on (`docs/screenshots/guides_colour_blind.png`). No tests run, and the crash sound was not listened to.

Lit scenery at night (D9, `SceneryRenderer.cpp`): builds with no warnings; two night views looked at (`docs/screenshots/night_scenery_0.png`, `_1.png`). No tests run; frame time not measured.

README media (J2): `tools/make_media.sh` ran; the GIF is 4.5 MB and its frames and stills were looked at. No tests run, including `tst_screenshots`, which uses the changed capture tool.

Q3 braces: 29 .cpp files, checked mechanically to differ only in braces and whitespace; the whole build compiles. No tests run. Render scale (R4b) was already in place; its stale notes were corrected.

Championship season screen (D6): builds with no warnings; looked at with two sample rounds (`docs/screenshots/championship_season.png`). No tests run and no season was played through. `tools/make_media.sh` now uses its own profile database (the profile lives beside the executable, so redirecting the data folder alone was not enough).

Polish pass after the multiplayer merge (452abdb): kerb and boost cues from engine events, achievement pop-ups, a fade over the finish camera cut, dashboard car screen and chase tyre readout relaid out, cockpit captions above the dashboard, narrow-window menu tabs and season buttons, braces in the last non-networking .cpp files (checked mechanically). `ctest -E tst_title_flow` 55 of 55 and `tst_title_flow` pass (one out-of-date menu step fixed in the test). While another build loaded the machine, three results-screen cases and `tst_ranked_online` failed, and passed on rerun. pytest and node were not run. Pictures looked at: pop-ups, endurance at 1024x600, season screen at 640x360. The finish fade was not watched.

Steering (plan K8, owner's report that the car slides sideways): the car now has a heading that the road view and chase car show, no side-slip in normal driving, no sideways movement at a standstill, faster centring on release. Physics changed on purpose: golden traces and the tyres-off pinned hash regenerated, so replays saved earlier will not retrace their old line. `ctest -E tst_title_flow` 55 of 55, node physics 9 of 9, game starts; one still picture looked at (`docs/screenshots/steering_yaw.png`). pytest and title flow not run; not driven by hand.

Steering for grip (plans K9, K10): speed-sensitive heading and turn-in, half the sideways rate, camera turns twice as far and without lag, softer corner push; replay finish hash fixed. Changed old expectations on purpose: `tst_steering` movement limits, `tst_rival_ai` speed cap now includes the rival nitro bonus, golden traces and the tyres-off hash. `ctest -E tst_title_flow` 56 of 56, node 9 of 9; one picture looked at (`docs/screenshots/steering_grip.png`). pytest and title flow not run; not driven by hand. The owner's local save was given 100000 coins (backup `build/apex_accounts.db.before-100k-coins`); no game code or data changed for that.

Rivals after nitro (`docs/rivals-plan.md`, branch `work/rival-pace`): fixed a nitro bug that let the player keep gaining speed past the top speed after a burst with the throttle held (273 km/h seen in a 213 km/h car; C++ and web), rivals now keep pace with the player's car per difficulty (`data/drivers.json` "pace"), use nitro on all difficulties, overtake instead of queueing, and their own movement no longer causes contact from level with or behind the player. `ctest -E tst_title_flow` 57 of 57, `tst_title_flow` pass, node 9 of 9, game stays up 8 s offscreen. Scripted driver (new `tst_rival_pace`, nitro on): before, P1 in all 9 car and difficulty cells; after, P1 on Easy, P1 to P3 on Normal, about P6 on Pro. `tst_rival_safety`: no rival-fault contacts in any script. Nitro golden trace unchanged. pytest not run (not installed for the system python). Not driven by hand.

**Nobody has checked yet**
- Nitro by hand: the Alt key on your desktop (some window managers take Alt), the roar and chimes, the blue exhaust glow, the HUD meter, how the boost feels against the numbers in `data/feel.json` "nitro".
- Playing by hand: the overtake chime, the drift squeal, the drift smoke and score meter, the TV replay camera's cuts, the render-scale presets on a real screen, the new HUD in motion.
- The rolling start (pace lap) and the chase-view livery colours were built and committed but have no test of their own.
- The measured speed of Low against High on a real display (offscreen numbers only: world pass 18 ms at 1280x720 against 7 ms at 320x180).
- Ranked online against a real server on another machine, and with two real game windows.
- The merged tree under macOS and Windows, real gamepads, TLS.

LAN multiplayer (branch `work/multiplayer`, merged with `plan/hill-physics`): a two-player race now agrees on both screens (host's track, difficulty and weather; no AI cars; clocks start on the green light; only the host restarts; Home has LAN MULTIPLAYER), and ranked server rooms speak protocol v2 again (the merge had left them on v1, so the server refused them). Builds with no warnings; the game launches and stays up for 8 s offscreen; `tst_lan_race` (new), `tst_network_auth`, `tst_server_room`, `tst_determinism` and `tst_snapshot_buffer` pass; `tst_ranked_online` failed once and then passed alone and in 3 repeat runs; `tools/lan_check.sh` passes in `lan` and `relay` mode (separate network stacks on one Linux machine). Pictures looked at: Home, both lobbies, in-race, results. Full test gate skipped (owner's note). Not checked: two real computers on real Wi-Fi, a relay on the real internet, driving it by hand.

Final multiplayer merge into `plan/hill-physics`: no conflicts. After it, ranked online turned out to be broken by a merge git could not see (the car ran the new pace lap during the server's countdown and was flagged as a teleport, kicking the player); fixed with a held start, with a regression check in `tst_ranked_online`. Builds with no warnings, the game launches and stays up for 8 s offscreen, 12 network, determinism, replay and qualifying tests pass (`tst_ranked_online` also 3 more runs), `tools/lan_check.sh` passes in `lan` and `relay` mode. Full test gate skipped. Not checked: two real computers, a relay on the real internet, driving by hand.

Laps, 1 to 5 (`docs/laps-plan.md`, branch `work/laps`, merged with the K8 steering change): builds with no warnings and the game launches and stays up for 8 s offscreen. On the merged tree 20 related tests pass (`tst_laps` is new; determinism, physics golden, replay, race rules and modes, qualifying, steering, rivals, standings, HUD layout, tyres, nitro, LAN race, ranked online). `tst_title_flow` ran before the steering merge: 33 passed, 1 skipped, 1 failed (`slowMotionAfterTheFinishAndSectorSplits`, which then passed 3 times alone; it looks like load timing), and it was not run after the last two small fixes (daily race latch, ghost lap count) or the merge. pytest and node were not run. Pictures looked at (before the merge): Race Setup, Championship, LAN lobby, HUD in both cameras, results, at 1280x720 and 1024x600. Not checked: driving a lap race by hand, a network lap race between two game windows (the host's lap count in the countdown has no test of its own), lap sounds, lapped rivals.

Multiplayer gaps (`docs/multiplayer-plan.md`, branch `work/mp-finish`, merged with K9, K10 and the rival pace work, no conflicts): host-left ending, lobby chat, path labels, hosting and online-server spinner, best-lap board, ranked spectator view, five-minute load test. On the merged tree: a clean build with no warnings, the game launches and stays up for 8 s offscreen, `tst_lan_race`, `tst_server_room`, `tst_ranked_online`, `tst_network_auth`, `tst_snapshot_buffer`, `tst_determinism`, `tst_physics_golden`, `tst_replay`, `tst_standings`, `tst_laps`, `tst_ui_widgets` and `tst_title_flow` pass (12 of 12), and `tools/lan_check.sh` passes in `lan` and `relay` mode. pytest and node were not run. Pictures looked at: LAN lobby with chat, the host-left result, ranked lobby, best-lap board, spectator view. Not checked: two real computers, a relay on the real internet, driving by hand, the spinner's failure panel by eye, a spectator against two real game windows.

