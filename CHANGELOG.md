# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow SemVer once tags exist.

## [Unreleased]

### Added
- Fixed-timestep simulation with render interpolation; seeded, reproducible races; `InputFrame` and `stateHash()`.
- Data files (`data/*.json`) for cars, engines, tracks, rivals and the economy, with schemas.
- Server: PBKDF2 passwords, session tokens, rate limiting and lockout, CORS and Origin checks, input and size limits, JSON logs, `/health`, backups, account delete / password change / recovery codes, protocol version check.
- Web: real input fields instead of browser dialogs.
- Silent audio backend when no sound device exists.
- Test suites (Qt Test and pytest), GitHub Actions CI, sanitizer build, documentation under `docs/`.

### Changed
- Source tree reorganised into `src/`, `server/`, `web/`, `tools/`, `tests/`, `data/`, `docs/`.
- Container runs as a non-root user.
- Account rules: usernames 3 to 20 characters, passwords 8 to 128.

### Removed
- `-ffast-math`; unreachable legacy traffic code.

### Security
- Passwords are no longer re-sent on every save; old clients are refused with "Update required".
