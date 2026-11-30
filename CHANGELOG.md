# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow SemVer once tags exist.

## [Unreleased]

### Added
- Multiplayer: lobby chat (LAN and ranked), a ranked spectator view, a best-lap board per track, path labels (LAN or online), a spinner while hosting or reaching the online server, and a LAN or relay race that ends cleanly when the host leaves.
- Lap races: 1 to 5 laps chosen on Race Setup, Championship or the LAN lobby, with a lap counter, lap times, best lap, a final-lap call and lap times on the results screen.
- Fixed-timestep simulation with render interpolation; seeded, reproducible races; `InputFrame` and `stateHash()`.
- Data files (`data/*.json`) for cars, engines, tracks, rivals and the economy, with schemas.
- Server: PBKDF2 passwords, session tokens, rate limiting and lockout, CORS and Origin checks, input and size limits, JSON logs, `/health`, backups, account delete / password change / recovery codes, protocol version check.
- Web: real input fields instead of browser dialogs.
- Silent audio backend when no sound device exists.
- Test suites (Qt Test and pytest), GitHub Actions CI, sanitizer build, documentation under `docs/`.
- Race modes: Time Trial, Elimination, Drift, Endurance and a Championship (points over four tracks, standings saved per player); qualifying and rolling-start data model; replay recording, playback at 0.25x-4x and a ghost car; daily challenge and 15 achievements.
- Hills: cars can take off over crests at speed (airborne model with hard-landing damage, camera lift and a road shadow), mirrored in `web/js/physics.js`.
- First-person view: wider tilt range (PageUp/PageDown, held keys repeat), cars visible through the side windows, blind-spot warnings, windshield reflections, dirt and three crack stages, dashboard warning lights, new pedals, side-mirror fixes and a rear-mirror speed blur.
- Settings screens (key rebinding, audio, graphics, accessibility), an online/offline badge and a join spinner with timeout.
- Weather (rain, fog), car upgrade levels in `data/cars.json`, and `data/feel.json` for impact strengths.
- Server: 15 s reconnect grace, server-chosen seed and start time, ready checks, kick and ban, chat limits, spectator slots, `GET /api/rooms`, Glicko-2 ratings, `GET /api/leaderboard`, best laps and a local load-test script.

### Changed
- Source tree reorganised into `src/`, `server/`, `web/`, `tools/`, `tests/`, `data/`, `docs/`.
- Container runs as a non-root user.
- Account rules: usernames 3 to 20 characters, passwords 8 to 128.
- Rivals no longer ram the player: lane changes check for the player, a keep-out zone stops sideswipes and a braking backstop prevents rear-end hits.
- Steering: a progressive response curve, a two-stage key ramp and a capped lateral gain (`web/js/physics.js` and the golden trace updated to match).

### Removed
- `-ffast-math`; unreachable legacy traffic code.

### Security
- Passwords are no longer re-sent on every save; old clients are refused with "Update required".
