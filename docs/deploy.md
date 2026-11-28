# Deploying the relay server

> **Important: accounts are lost on every redeploy on Render's free plan.**
> The container's disk is wiped on each deploy, and the SQLite database lives on that disk. Until a persistent
> disk (or a managed database) is chosen, treat every online account as temporary. See [Data durability](#data-durability).

## What runs

`relay_server/apex_relay_server.py` is one asyncio process that serves the web game, the account API, WebSocket rooms
and the desktop relay on a single port. The `Dockerfile` runs it as an unprivileged user (`apex`, uid 10001) and keeps
all writable data under `/data`.

## Health checks

| Path | Purpose |
|---|---|
| `/health` | `200 ok` when the database can be opened and queried, `503` otherwise. No details. Used by Render (`healthCheckPath`), Railway and the Docker `HEALTHCHECK`. |
| `/status` | Aggregate counts only: `{"status":"ONLINE","rooms":N,"players":M}`. Set `APEX_ADMIN_TOKEN` to require `Authorization: Bearer <token>`. |

## Data durability

The server sets `PRAGMA journal_mode=WAL`, and can write a consistent backup with SQLite's online backup API every
`APEX_BACKUP_INTERVAL_SECONDS` into `APEX_BACKUP_DIR`, keeping the newest 7. Backups on the same ephemeral disk do not
survive a redeploy, so they only help once `/data` is persistent.

**Open decision (owner): where should `/data` live?**

1. **Render persistent disk (paid)** mounted at `/data`, with `APEX_DB_PATH=/data/apex_accounts.db`. Smallest change, recommended first.
2. Managed Postgres. The server would need a database abstraction layer first.
3. Accept the risk for now and say so in the README.

Nothing in the code depends on the answer.

## Logs

One JSON object per line on stdout (Render captures it), for example `{"ts":"...","level":"info","event":"login_ok","user":"bob","ip":"1.2.3.4"}`.
Passwords, tokens and request bodies are never logged. Set `APEX_LOG_FILE` to also write a rotating file.
