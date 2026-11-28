# Deploying the relay server

> **Important: accounts are lost on every redeploy on Render's free plan.**
> The container's disk is wiped on each deploy, and the SQLite database lives on that disk. Until a persistent
> disk (or a managed database) is chosen, treat every online account as temporary. See [Data durability](#data-durability).

## What runs

`server/apex_relay_server.py` is one asyncio process that serves the web game, the account API, WebSocket rooms
and the desktop relay on a single port. The `Dockerfile` runs it as an unprivileged user (`apex`, uid 10001) and keeps
all writable data under `/data`.

## Environment variables

| Variable | Default | Meaning |
|---|---|---|
| `PORT` | `7779` | TCP port to listen on (Render and Railway set it). |
| `APEX_DB_PATH` | `<server folder>/apex_accounts.db` (`/data/apex_accounts.db` in the image) | SQLite file for accounts and race history. |
| `APEX_BACKUP_DIR` | unset (`/data/backups` in the image) | If set, a consistent backup is written here, keeping the newest 7. |
| `APEX_BACKUP_INTERVAL_SECONDS` | `21600` (6 h) | Time between backups. |
| `APEX_ALLOWED_ORIGINS` | unset | Comma-separated extra origins allowed for CORS and WebSocket upgrades. The server's own origin is always allowed. |
| `TRUST_PROXY` | unset | Set to `1` behind Render or another proxy so the client address is read from the first `X-Forwarded-For` entry. Leave it unset otherwise: clients could fake the header. |
| `APEX_WEB_ROOT` | `../web` next to the server folder (`/app/web` in the image) | Folder with `index.html` and `assets/`. |
| `APEX_LOG_FILE` | unset | Also write JSON logs to this rotating file. |
| `APEX_ADMIN_TOKEN` | unset | If set, `/status` needs `Authorization: Bearer <token>`. |
| `LEGACY_PASSWORD_SAVE` | unset | Set to `1` to let old clients save with a password instead of a session token. Temporary; remove after one release. |
| `APEX_PBKDF2_ITERATIONS` | `600000` | **Tests only.** Never set it in production. |

## Render (primary) and Railway (alternative)

- **Render:** `render.yaml` builds the `Dockerfile`, sets `TRUST_PROXY=1` and checks `/health`. Render terminates TLS, so the server itself stays plain HTTP behind the proxy and the public URL is `https://` / `wss://`.
- **Railway:** `railway.json` builds the same `Dockerfile` and checks `/health`. Set `TRUST_PROXY=1` there too if the platform proxies requests.
- Both configs are kept. Render is the one the project is deployed on; Railway is documented as a ready-made alternative (plan decision J5, default: keep both).

## Rollback

1. In the Render dashboard, open the service, go to **Deploys**, pick the last good deploy and choose **Rollback**. Railway has the same action under **Deployments**.
2. Or revert the offending commit on the branch Render builds from and push; the next deploy replaces the bad one.
3. The schema only moves forward (`schema_version` table, append-only migrations). A rollback to code older than the newest migration still runs, because migrations only add tables, but check the changelog entry for the release first. If in doubt, restore the latest file from `APEX_BACKUP_DIR` (only possible once `/data` is persistent, see below).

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
