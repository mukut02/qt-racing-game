# Tests

Generated from `tests/tst_*.cpp` (first header comment, else the first case name). Run all with `ctest --test-dir build --output-on-failure`; `tst_title_flow` takes about two minutes.

| Test | What it covers | Cases |
|---|---|---|
| `tst_achievements` | D15: achievements unlock once and only once, the daily challenge is the same for everyone on a date, and the daily | 10 |
| `tst_airborne` | Crest jumps: the car leaves the road over a sharp crest at speed, flies a bounded arc, lands, and is hurt only by a hard | 9 |
| `tst_audio_null` | AU1: the game must run with no audio device. APEX_AUDIO=null (set below, as on a headless CI machine) | 10 |
| `tst_camera_view` | Camera view probe (play-test feedback): renders the first-person view on the steepest crest and dip of the hilliest | 6 |
| `tst_cockpit_dash` | Cockpit dashboard probes: warning lights (K3), pedals (K4), the camera hint (K6a) and the infotainment default (K6b). | 4 |
| `tst_collision` | D3: contact is decided from world positions only, so it cannot depend on camera mode or pixel preset. | 11 |
| `tst_damage` | 8 cases, e.g. aHeadOnHitDamagesTheFrontAndEngine | 8 |
| `tst_determinism` | E5: the same seed and the same input stream must give the same simulation, tick for tick. | 6 |
| `tst_fixed_timestep` | E4: the simulation must advance in fixed steps, whatever the frame rate. | 9 |
| `tst_gamedata` | data/*.json is embedded and loaded at first use; these checks pin the values the game depends on. | 5 |
| `tst_glass` | Windshield glass (K1, K2): the reflection and dirt layer can be switched off, and the damage cracks come in three stages | 3 |
| `tst_laps` | Lap races (1 to 5): the finish distance, positions counting up across the line, lap times, events, replay and rivals | 4 |
| `tst_mirrors` | Mirrors and contact shadows (offscreen renders): the side mirrors show a car placed behind, the rear mirror reacts to speed, | 4 |
| `tst_network_auth` | Account database tests (PlayerProfile) and LAN room authentication tests (NetworkManager). | 11 |
| `tst_penalties` | 9 cases, e.g. aShortExcursionIsFine | 9 |
| `tst_physics` | 6 cases, e.g. standingStartDoesNotMoveWithoutThrottle | 6 |
| `tst_physics_golden` | E9: writes (APEX_WRITE_GOLDEN=1) or checks the per-tick trace that web/js/physics.js is replayed against. | 1 |
| `tst_player_awareness` | Rivals must treat the player as a car on the road. Before this fix they only looked at other rivals, so a rival behind a | 3 |
| `tst_profile` | PlayerProfile: accounts, purchases, persistence and password-hash migration. | 11 |
| `tst_profiler` | 4 cases, e.g. rollingHistoryAndStatistics | 4 |
| `tst_qualifying` | D12: simulated qualifying times, the grid they set, the rolling start and the race setup data model. | 8 |
| `tst_race_modes` | D6: Drift, Endurance and Championship go through the RaceRules interface. Every mode pays at most Classic, and the | 8 |
| `tst_race_rules` | D6: the race-mode rules. Classic is unchanged, Time Trial has no rivals, Elimination removes last place on a timer, | 8 |
| `tst_replay` | D7: a recorded race reproduces exactly, survives saving, and a tampered or damaged file is rejected. | 11 |
| `tst_replay_playback` | D7: a recorded race plays back through the engine at 0.25x to 4x, pauses, and ends on the recorded hash. | 2 |
| `tst_rival_ai` | 8 cases, e.g. straightRoadAllowsTopSpeed | 8 |
| `tst_rival_safety` | Rival contact safety: how often does a rival car hit the player in scripted, seeded races? | 1 |
| `tst_screenshots` | Headless smoke test (plan T6): runs tools/capture_screenshots offscreen and checks that every expected | 1 |
| `tst_settings_ui` | G10 / G12: the Settings pages (controls, audio, graphics), key rebinding with conflicts and swap, persisted values, | 14 |
| `tst_side_window` | Side windows: a car one lane over must slide across the side glass as it passes. The glass and the cars are drawn with | 1 |
| `tst_sim_headless` | E7: the simulation links only Qt Core/Sql/Network (no Gui) and a whole race can run with an AI at the wheel. | 2 |
| `tst_slipstream_drift` | 9 cases, e.g. noDraftOutsideTheCone | 9 |
| `tst_snapshot_buffer` | M3: remote cars are drawn from a short history, so latency jitter, packet loss and reordering must not make | 7 |
| `tst_standings` | 7 cases, e.g. positionsAreUniqueAndSortedByProgress | 7 |
| `tst_start_sequence` | 9 cases, e.g. lightsComeOnOneByOneThenGo | 9 |
| `tst_steering` | Play-test feedback: keyboard steering ramps in instead of snapping, and the sideways speed is calm at high speed. | 9 |
| `tst_title_flow` | G2: a fresh install shows a title screen, needs no account, and reaches driving in two key presses. | 25 |
| `tst_track` | 12 cases, e.g. everyThemeGenerates_data | 12 |
| `tst_ui_widgets` | G3: the UI kit's focus, activation, sliders, text entry and screen stack, driven with synthetic keys and points. | 11 |
| `tst_upgrades` | D13: per-car upgrade levels. Level 0 is stock and changes nothing, level 1..3 multiply one stat each. | 5 |
| `tst_weather` | D9: rain lowers grip and brings the wipers, fog changes the picture, and clear weather changes nothing. | 6 |

Server tests: `pytest server/tests -q`. Web physics: `node --test tests/js/physics.test.mjs`.
