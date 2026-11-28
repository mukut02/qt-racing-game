#!/usr/bin/env python3
"""
APEX VELOCITY - Full Cloud Game Server, SQLite Account API & Multiplayer Relay
==============================================================================
When deployed on Render.com (or any cloud host):
  - GET /              -> Serves the full playable 60 FPS APEX VELOCITY game in the browser!
  - GET /status        -> JSON server health & active rooms check
  - GET /api/users     -> Lists registered driver usernames from SQLite (apex_accounts.db)
  - POST /api/register -> Creates a new driver account (Salted SHA-256 + 500 Starting Coins) in SQLite
  - POST /api/login    -> Authenticates driver username & passkey and loads Coins, Cars, Engines & Stats
  - POST /api/save_profile -> Saves updated Coins, Unlocked Cars/Engines, and Race History to SQLite
  - WS /ws             -> RFC-6455 Browser WebSocket Multiplayer Lobby & 60Hz Telemetry Server
  - WS /relay & TCP    -> Desktop Qt C++ Client Reverse-Tunnel Relay Server
"""

import asyncio
import base64
import contextvars
import datetime
import hashlib
import hmac
import json
import logging
import logging.handlers
import math
import os
import random
import re
import secrets
import sqlite3
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))


def web_root() -> str:
    """Folder holding index.html and assets/. APEX_WEB_ROOT overrides it; the default is ../web next to this script's folder."""
    return os.environ.get("APEX_WEB_ROOT", os.path.join(os.path.dirname(HERE), "web"))


DEFAULT_DB_PATH = os.path.join(HERE, "apex_accounts.db")


def db_path() -> str:
    """Read APEX_DB_PATH lazily so importing this module has no side effects (tests set it per test)."""
    return os.environ.get("APEX_DB_PATH", DEFAULT_DB_PATH)

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

# ----------------------------------------------------------------------------
#  Structured logging (plan S11): one JSON object per line on stdout (Render captures it).
#  Never pass passwords, tokens or request bodies to log_event(); only identifiers and outcomes.
# ----------------------------------------------------------------------------
logger = logging.getLogger("apex")


class JsonFormatter(logging.Formatter):
    def format(self, record: logging.LogRecord) -> str:
        entry = {
            "ts": datetime.datetime.fromtimestamp(record.created, datetime.timezone.utc).isoformat(),
            "level": record.levelname.lower(),
            "event": getattr(record, "event", record.getMessage()),
        }
        entry.update(getattr(record, "fields", {}))
        return json.dumps(entry, separators=(",", ":"), default=str)


def log_event(event: str, level: int = logging.INFO, **fields):
    logger.log(level, event, extra={"event": event, "fields": fields})


def setup_logging():
    logger.setLevel(logging.INFO)
    logger.propagate = False
    if logger.handlers:
        return
    handlers = [logging.StreamHandler(sys.stdout)]
    log_file = os.environ.get("APEX_LOG_FILE")
    if log_file:
        handlers.append(logging.handlers.RotatingFileHandler(log_file, maxBytes=5_000_000, backupCount=3))
    for h in handlers:
        h.setFormatter(JsonFormatter())
        logger.addHandler(h)


# ----------------------------------------------------------------------------
#  Input and size limits (plan S1). The clients mirror the account rules for friendly errors.
# ----------------------------------------------------------------------------
USERNAME_RE = re.compile(r"^[A-Za-z0-9_-]{3,20}$")
PASSWORD_MIN, PASSWORD_MAX = 8, 128
MAX_HEADER_BYTES = 8 * 1024        # request line + all headers
MAX_BODY_BYTES = 16 * 1024
HEADER_TIMEOUT = 10.0              # seconds to receive the headers
BODY_TIMEOUT = 10.0                # seconds to receive the body
MAX_WS_FRAME = 64 * 1024

# Wire protocol version (plan M2). Clients send it as "v" in WS_HOST_ROOM / WS_JOIN_ROOM and in the desktop AUTH message.
# A different (or missing) version is refused with code "version_mismatch". Keep in step with kProtocolVersion in
# src/net/NetworkManager.h and PROTOCOL_VERSION in web/index.html.
PROTOCOL_VERSION = 1


def version_mismatch_reply(prefix: str, sent) -> dict:
    return {"type": f"{prefix}AUTH_FAILED", "code": "version_mismatch",
            "reason": f"Update required: this server speaks protocol v{PROTOCOL_VERSION}, your game speaks v{sent}"}


# ----------------------------------------------------------------------------
#  Rate limiting and lockout (plan S4)
# ----------------------------------------------------------------------------
CLOCK = time.monotonic                 # tests replace this with a fake clock
RATE_LIMIT_PER_MINUTE = 10             # token bucket size and refill per minute
IDLE_EVICT_SECONDS = 3600              # forget idle keys after an hour (bounds memory)
LOCKOUT_AFTER_FAILURES = 5
LOCKOUT_MAX_SECONDS = 15 * 60


class TokenBuckets:
    """One token bucket per key. allow() returns (allowed, retry_after_seconds)."""

    def __init__(self, per_minute: int = RATE_LIMIT_PER_MINUTE):
        self.capacity = float(per_minute)
        self.refill_per_sec = per_minute / 60.0
        self.buckets = {}              # key -> [tokens, last_seen]
        self._last_purge = CLOCK()

    def allow(self, key: str):
        now = CLOCK()
        self._purge(now)
        tokens, last = self.buckets.get(key, (self.capacity, now))
        tokens = min(self.capacity, tokens + (now - last) * self.refill_per_sec)
        if tokens >= 1.0:
            self.buckets[key] = [tokens - 1.0, now]
            return True, 0
        self.buckets[key] = [tokens, now]
        return False, int(((1.0 - tokens) / self.refill_per_sec) + 0.999)

    def _purge(self, now: float):
        if now - self._last_purge < 60:
            return
        self._last_purge = now
        for key in [k for k, (_, seen) in self.buckets.items() if now - seen > IDLE_EVICT_SECONDS]:
            del self.buckets[key]


class LoginLockout:
    """After 5 consecutive failures a username is locked for 2^n seconds (n grows with each failure), capped at 15 min."""

    def __init__(self):
        self.state = {}                # username -> [consecutive_failures, locked_until, last_seen]

    def retry_after(self, user: str) -> int:
        now = CLOCK()
        entry = self.state.get(user)
        if entry and entry[1] > now:
            return int(entry[1] - now + 0.999)
        return 0

    def record_failure(self, user: str):
        now = CLOCK()
        self._purge(now)
        entry = self.state.setdefault(user, [0, 0.0, now])
        entry[0] += 1
        entry[2] = now
        if entry[0] >= LOCKOUT_AFTER_FAILURES:
            entry[1] = now + min(2 ** (entry[0] - LOCKOUT_AFTER_FAILURES + 1), LOCKOUT_MAX_SECONDS)

    def record_success(self, user: str):
        self.state.pop(user, None)

    def _purge(self, now: float):
        for key in [k for k, e in self.state.items() if now - e[2] > IDLE_EVICT_SECONDS and e[1] <= now]:
            del self.state[key]


IP_LIMITER = TokenBuckets()
USER_LIMITER = TokenBuckets()
LOCKOUT = LoginLockout()


def reset_rate_limits():
    global IP_LIMITER, USER_LIMITER, LOCKOUT
    IP_LIMITER, USER_LIMITER, LOCKOUT = TokenBuckets(), TokenBuckets(), LoginLockout()


def client_ip(writer, headers: dict) -> str:
    """The TCP peer address. X-Forwarded-For is only believed behind a trusted proxy (TRUST_PROXY=1, as on Render),
    and then only its first entry, because anything after that can be appended by the client."""
    if os.environ.get("TRUST_PROXY") == "1":
        first = headers.get("x-forwarded-for", "").split(",")[0].strip()
        if first:
            return first[:64]
    peer = writer.get_extra_info("peername")
    return str(peer[0]) if peer else "unknown"


def check_auth_rate_limit(ip: str, username: str):
    """Returns 0 if the request may proceed, else the Retry-After seconds."""
    ok, retry = IP_LIMITER.allow("ip:" + ip)
    if not ok:
        return retry
    if username:
        ok, retry = USER_LIMITER.allow("user:" + username.lower())
        if not ok:
            return retry
    return 0


# ----------------------------------------------------------------------------
#  CORS and Origin checks (plan S5)
# ----------------------------------------------------------------------------
REQUEST_CORS = contextvars.ContextVar("request_cors", default=None)


def allowed_origins() -> set:
    """APEX_ALLOWED_ORIGINS is a comma-separated allowlist. The server's own origin is always allowed (see origin_allowed)."""
    raw = os.environ.get("APEX_ALLOWED_ORIGINS", "")
    return {o.strip().rstrip("/") for o in raw.split(",") if o.strip()}


def origin_allowed(origin: str, headers: dict) -> bool:
    if not origin:
        return False
    origin = origin.rstrip("/")
    if origin in allowed_origins():
        return True
    host = headers.get("host", "")
    return bool(host) and origin in (f"http://{host}", f"https://{host}")


def cors_headers_for(headers: dict) -> dict:
    """Access-Control-Allow-Origin is only ever sent for an allowlisted origin, never as a wildcard."""
    origin = headers.get("origin", "")
    if origin and origin_allowed(origin, headers):
        return {"Access-Control-Allow-Origin": origin, "Vary": "Origin"}
    return {"Vary": "Origin"}


# ----------------------------------------------------------------------------
#  Telemetry sanity checks (plan S9). The game trusts each client for its own car, so the server only drops
#  what is physically impossible: too fast for any car, a jump further than top speed allows, or off the road.
# ----------------------------------------------------------------------------
SPEED_TOLERANCE = 1.10          # allowed over the fastest car + engine
DISTANCE_TOLERANCE = 1.5        # allowed over top speed * elapsed time (network jitter and bursts)
ROAD_LIMIT_X = 1.35             # |x| beyond this is off the road (the clients clamp at 1.25)
MAX_STRIKES = 5
STRIKE_FORGIVE_SECONDS = 30.0   # a clean stretch this long clears the strikes


def max_car_speed_kmh() -> float:
    cars = max(c["maxSpeed"] for c in load_data("cars")["cars"])
    engines = max(e["topSpeedBonus"] for e in load_data("engines")["engines"])
    return cars + engines


def max_world_units_per_second(speed_kmh: float) -> float:
    return (speed_kmh / 3.6) * 62.0 + 240.0        # the same road-speed formula as the simulation (Tuning.h)


def check_telemetry(member: dict, obj: dict):
    """Returns None if the packet is plausible, else a short reason string. Updates the member's last-seen state."""
    z, x, spd = obj.get("z"), obj.get("x"), obj.get("s")
    if isinstance(z, bool) or not isinstance(z, (int, float)) or isinstance(x, bool) or not isinstance(x, (int, float)) \
            or isinstance(spd, bool) or not isinstance(spd, (int, float)):
        return "bad_types"
    if z != z or x != x or spd != spd or abs(z) > 1e9:        # NaN or absurd
        return "bad_values"
    limit = max_car_speed_kmh() * SPEED_TOLERANCE
    if spd < 0 or spd > limit:
        return "speed"
    if abs(x) > ROAD_LIMIT_X:
        return "off_road"
    now = CLOCK()
    last = member.get("telem")
    if last is not None:
        dt = max(0.0, now - last["t"])
        # Only forward jumps are checked: a restart legitimately sends the car back to the grid.
        if z - last["z"] > max_world_units_per_second(limit) * dt * DISTANCE_TOLERANCE + 400.0:
            return "teleport"
    member["telem"] = {"z": z, "t": now}
    return None


def as_int(value, lo: int, hi: int, default):
    """Accepts only a real int (not bool, float or str) within [lo, hi]; anything else gives `default`."""
    if isinstance(value, bool) or not isinstance(value, int) or value < lo or value > hi:
        return default
    return value


def as_str(value, max_len: int, default: str = "") -> str:
    """Accepts only a str; strips it and cuts it to `max_len` characters."""
    if not isinstance(value, str):
        return default
    return value.strip()[:max_len]


# ============================================================================
#  1. SQLITE DATABASE (apex_accounts.db) FOR USER ACCOUNTS & COINS
# ============================================================================
def _migration_1_base_schema(conn):
    """Original schema. A no-op for databases created before schema versioning existed."""
    conn.execute("""
        CREATE TABLE IF NOT EXISTS users (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            username TEXT UNIQUE NOT NULL COLLATE NOCASE,
            password_salt TEXT NOT NULL,
            password_hash TEXT NOT NULL,
            coins INTEGER NOT NULL DEFAULT 500,
            owned_cars INTEGER NOT NULL DEFAULT 1,
            owned_engines INTEGER NOT NULL DEFAULT 1,
            selected_car INTEGER NOT NULL DEFAULT 0,
            selected_engine INTEGER NOT NULL DEFAULT 0,
            races_completed INTEGER NOT NULL DEFAULT 0,
            wins INTEGER NOT NULL DEFAULT 0,
            podiums INTEGER NOT NULL DEFAULT 0,
            total_earned INTEGER NOT NULL DEFAULT 500,
            relay_server TEXT DEFAULT '',
            created_at TEXT NOT NULL,
            last_login_at TEXT NOT NULL
        );
    """)
    conn.execute("""
        CREATE TABLE IF NOT EXISTS race_history (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            username TEXT NOT NULL COLLATE NOCASE,
            position INTEGER NOT NULL,
            coins_earned INTEGER NOT NULL,
            car_id INTEGER NOT NULL,
            engine_id INTEGER NOT NULL,
            played_at TEXT NOT NULL
        );
    """)


def _migration_2_sessions(conn):
    """Session tokens: only the SHA-256 of a token is stored, so a leaked database cannot be replayed."""
    conn.execute("""
        CREATE TABLE sessions (
            token_hash TEXT PRIMARY KEY,
            username TEXT NOT NULL COLLATE NOCASE,
            created_at TEXT NOT NULL,
            expires_at TEXT NOT NULL,
            last_seen_at TEXT NOT NULL
        );
    """)
    conn.execute("CREATE INDEX idx_sessions_username ON sessions (username)")


def _migration_3_recovery_codes(conn):
    """Recovery codes: only a PBKDF2 hash of the one-time code is stored ('' = the account has none yet)."""
    conn.execute("ALTER TABLE users ADD COLUMN recovery_hash TEXT NOT NULL DEFAULT ''")


def _migration_4_race_history_index(conn):
    """The reward rate limit looks up each player's newest race."""
    conn.execute("CREATE INDEX IF NOT EXISTS idx_race_history_user ON race_history (username, played_at)")


# Ordered list: MIGRATIONS[i] upgrades the schema from version i to i + 1. Append only, never edit.
MIGRATIONS = [_migration_1_base_schema, _migration_2_sessions, _migration_3_recovery_codes, _migration_4_race_history_index]
_MIGRATED_PATHS = set()


def schema_version(conn) -> int:
    row = conn.execute("SELECT MAX(version) AS v FROM schema_version").fetchone()
    return int(row["v"] or 0)


def migrate(conn):
    """Bring the database to the latest schema. Each step runs in its own transaction."""
    conn.execute("CREATE TABLE IF NOT EXISTS schema_version ("
                 "version INTEGER NOT NULL, applied_at TEXT NOT NULL)")
    conn.commit()
    current = schema_version(conn)
    previous_isolation = conn.isolation_level
    conn.isolation_level = None          # we issue BEGIN/COMMIT ourselves
    try:
        for target, step in enumerate(MIGRATIONS, start=1):
            if target <= current:
                continue
            conn.execute("BEGIN IMMEDIATE")
            try:
                step(conn)
                conn.execute("INSERT INTO schema_version (version, applied_at) VALUES (?, ?)",
                             (target, datetime.datetime.now(datetime.timezone.utc).isoformat()))
                conn.execute("COMMIT")
            except Exception:
                conn.execute("ROLLBACK")
                raise
    finally:
        conn.isolation_level = previous_isolation


def get_db():
    path = db_path()
    conn = sqlite3.connect(path)
    conn.row_factory = sqlite3.Row
    # WAL lets readers and the writer overlap, NORMAL is safe with WAL, and FK enforcement is on for future tables.
    conn.execute("PRAGMA journal_mode=WAL")
    conn.execute("PRAGMA synchronous=NORMAL")
    conn.execute("PRAGMA foreign_keys=ON")
    if path not in _MIGRATED_PATHS:
        migrate(conn)
        _MIGRATED_PATHS.add(path)
    return conn


# ----------------------------------------------------------------------------
#  Password hashing: PBKDF2-HMAC-SHA256, stored as one self-describing string
#      pbkdf2_sha256$<iterations>$<salt_b64>$<hash_b64>
#  so the iteration count can be raised later without a migration. Rows created before
#  this change hold a legacy salted SHA-256 hex digest and are upgraded on the next
#  successful login (see verify_password / upgrade_password_hash).
# ----------------------------------------------------------------------------
PBKDF2_PREFIX = "pbkdf2_sha256"
PBKDF2_ITERATIONS = 600_000


def pbkdf2_iterations() -> int:
    """APEX_PBKDF2_ITERATIONS exists only so the test suite is fast; production uses the default."""
    return int(os.environ.get("APEX_PBKDF2_ITERATIONS", PBKDF2_ITERATIONS))


def db_healthcheck():
    """Raises if the database cannot be opened and queried. Runs in a worker thread (sqlite connections are per-thread)."""
    conn = get_db()
    try:
        conn.execute("SELECT 1").fetchone()
    finally:
        conn.close()


def backup_database(dest_dir: str, keep: int = 7) -> str:
    """Online backup with sqlite3's backup API (safe while the server is writing). Keeps the newest `keep` files."""
    os.makedirs(dest_dir, exist_ok=True)
    stamp = _now().strftime("%Y%m%d-%H%M%S")
    target = os.path.join(dest_dir, f"apex_accounts-{stamp}.db")
    src = get_db()
    try:
        dst = sqlite3.connect(target)
        try:
            src.backup(dst)
        finally:
            dst.close()
    finally:
        src.close()
    backups = sorted(f for f in os.listdir(dest_dir) if f.startswith("apex_accounts-") and f.endswith(".db"))
    for old in backups[:-keep] if keep > 0 else backups:
        os.remove(os.path.join(dest_dir, old))
    return target


async def backup_loop(dest_dir: str, interval_seconds: float):
    while True:
        await asyncio.sleep(interval_seconds)
        try:
            path = await asyncio.to_thread(backup_database, dest_dir)
            log_event("backup_ok", file=os.path.basename(path))
        except Exception as exc:   # a failed backup must never take the game server down
            log_event("backup_failed", level=logging.ERROR, error=type(exc).__name__)


def hash_password_legacy(salt: str, password: str) -> str:
    payload = f"{salt}:APEX_AUTH_v1:{password}".encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def hash_password(password: str, salt: bytes = None, iterations: int = None) -> str:
    salt = secrets.token_bytes(16) if salt is None else salt
    iterations = pbkdf2_iterations() if iterations is None else iterations
    digest = hashlib.pbkdf2_hmac("sha256", password.encode("utf-8"), salt, iterations)
    return "$".join((PBKDF2_PREFIX, str(iterations),
                     base64.b64encode(salt).decode("ascii"), base64.b64encode(digest).decode("ascii")))


def parse_password_hash(stored: str):
    """Returns (iterations, salt, digest) for a PBKDF2 string, or None for anything else."""
    parts = (stored or "").split("$")
    if len(parts) != 4 or parts[0] != PBKDF2_PREFIX:
        return None
    try:
        return int(parts[1]), base64.b64decode(parts[2], validate=True), base64.b64decode(parts[3], validate=True)
    except (ValueError, base64.binascii.Error):
        return None


ROOM_PBKDF2_ITERATIONS = 50_000


def room_iterations() -> int:
    return min(ROOM_PBKDF2_ITERATIONS, pbkdf2_iterations())     # tests lower the account cost; rooms follow it


def hash_room_password(room_id: str, password: str) -> str:
    """Room passwords are salted with the room ID and stored only as a hash, never echoed or broadcast (plan S8)."""
    if not password:
        return ""
    return hash_password(password, salt=room_id.encode("utf-8"), iterations=room_iterations())


def room_password_ok(stored: str, room_id: str, candidate: str) -> bool:
    if not stored:
        return True
    parsed = parse_password_hash(stored)
    if parsed is None:
        return False
    iterations, salt, digest = parsed
    cand = hashlib.pbkdf2_hmac("sha256", candidate.encode("utf-8"), salt, iterations)
    return hmac.compare_digest(cand, digest)


def verify_password(row, password: str) -> bool:
    stored = row["password_hash"]
    parsed = parse_password_hash(stored)
    if parsed is not None:
        iterations, salt, digest = parsed
        candidate = hashlib.pbkdf2_hmac("sha256", (password or "").encode("utf-8"), salt, iterations)
        return hmac.compare_digest(candidate, digest)
    legacy = hash_password_legacy(row["password_salt"], password or "")
    return hmac.compare_digest(legacy.encode("ascii"), (stored or "").encode("ascii", errors="ignore"))


def needs_password_upgrade(stored: str) -> bool:
    parsed = parse_password_hash(stored)
    return parsed is None or parsed[0] < pbkdf2_iterations()


def upgrade_password_hash(conn, row, password: str):
    """Lazy migration: rehash a verified password with the current scheme. No forced resets."""
    if needs_password_upgrade(row["password_hash"]):
        conn.execute("UPDATE users SET password_hash = ?, password_salt = '' WHERE id = ?",
                     (hash_password(password), row["id"]))


# ----------------------------------------------------------------------------
#  Session tokens (replace re-sending the password with every save)
# ----------------------------------------------------------------------------
SESSION_TTL = datetime.timedelta(days=30)


def _now() -> datetime.datetime:
    """Indirection so tests can move the clock."""
    return datetime.datetime.now(datetime.timezone.utc)


def hash_token(token: str) -> str:
    return hashlib.sha256((token or "").encode("utf-8")).hexdigest()


def create_session(conn, username: str):
    """Issues a new token for `username`. Returns (token, expires_at_iso). The caller commits."""
    token = secrets.token_urlsafe(32)
    now = _now()
    expires = now + SESSION_TTL
    conn.execute(
        "INSERT INTO sessions (token_hash, username, created_at, expires_at, last_seen_at) VALUES (?, ?, ?, ?, ?)",
        (hash_token(token), username, now.isoformat(), expires.isoformat(), now.isoformat()))
    return token, expires.isoformat()


def authenticate_token(conn, token: str):
    """Returns the user row for a valid, unexpired token (and refreshes it), else None."""
    if not token or not isinstance(token, str):
        return None
    sess = conn.execute("SELECT * FROM sessions WHERE token_hash = ?", (hash_token(token),)).fetchone()
    if not sess:
        return None
    now = _now()
    if datetime.datetime.fromisoformat(sess["expires_at"]) <= now:
        conn.execute("DELETE FROM sessions WHERE token_hash = ?", (sess["token_hash"],))
        conn.commit()
        return None
    conn.execute("UPDATE sessions SET last_seen_at = ?, expires_at = ? WHERE token_hash = ?",
                 (now.isoformat(), (now + SESSION_TTL).isoformat(), sess["token_hash"]))
    return conn.execute("SELECT * FROM users WHERE username = ? COLLATE NOCASE", (sess["username"],)).fetchone()


def db_logout(token: str) -> dict:
    conn = get_db()
    try:
        conn.execute("DELETE FROM sessions WHERE token_hash = ?", (hash_token(token),))
        conn.commit()
        return {"ok": True}
    finally:
        conn.close()


def bearer_token(headers: dict, payload: dict):
    """Token from `Authorization: Bearer <token>`, falling back to a `token` field in the JSON body."""
    auth = headers.get("authorization", "")
    if auth.lower().startswith("bearer "):
        return auth[7:].strip()
    tok = payload.get("token") if isinstance(payload, dict) else None
    return tok if isinstance(tok, str) else None


def legacy_password_saves_enabled() -> bool:
    """One-release compatibility flag: LEGACY_PASSWORD_SAVE=1 lets old clients save with a password."""
    return os.environ.get("LEGACY_PASSWORD_SAVE") == "1"


# ----------------------------------------------------------------------------
#  Account management (plan S7). No email exists in the data model, so recovery uses a one-time code shown
#  once at registration (and again whenever the player regenerates it with their password).
# ----------------------------------------------------------------------------
RECOVERY_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"      # no 0/O/1/I to avoid misreading


def new_recovery_code() -> str:
    raw = "".join(secrets.choice(RECOVERY_ALPHABET) for _ in range(16))
    return "-".join(raw[i:i + 4] for i in range(0, 16, 4))


def normalise_recovery_code(code) -> str:
    return re.sub(r"[^A-Z0-9]", "", code.upper()) if isinstance(code, str) else ""


def set_recovery_code(conn, user_id: int) -> str:
    code = new_recovery_code()
    conn.execute("UPDATE users SET recovery_hash = ? WHERE id = ?", (hash_password(normalise_recovery_code(code)), user_id))
    return code


def _valid_new_password(pw) -> bool:
    return isinstance(pw, str) and PASSWORD_MIN <= len(pw) <= PASSWORD_MAX


def db_delete_account(token: str, password: str) -> dict:
    """Deletes the account, its sessions and its race history. Needs a valid token AND the current password."""
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        if row is None or not isinstance(password, str) or not verify_password(row, password):
            return {"ok": False, "error": "Unauthorized"}
        conn.execute("DELETE FROM race_history WHERE username = ? COLLATE NOCASE", (row["username"],))
        conn.execute("DELETE FROM sessions WHERE username = ? COLLATE NOCASE", (row["username"],))
        conn.execute("DELETE FROM users WHERE id = ?", (row["id"],))
        conn.commit()
        return {"ok": True}
    finally:
        conn.close()


def db_change_password(token: str, old_password: str, new_password: str) -> dict:
    """Changes the password (token plus old password) and revokes every other session."""
    if not _valid_new_password(new_password):
        return {"ok": False, "error": f"Security Passkey must be {PASSWORD_MIN}-{PASSWORD_MAX} characters."}
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        if row is None or not isinstance(old_password, str) or not verify_password(row, old_password):
            return {"ok": False, "error": "Unauthorized"}
        conn.execute("UPDATE users SET password_hash = ?, password_salt = '' WHERE id = ?", (hash_password(new_password), row["id"]))
        conn.execute("DELETE FROM sessions WHERE username = ? COLLATE NOCASE AND token_hash != ?",
                     (row["username"], hash_token(token)))
        conn.commit()
        return {"ok": True}
    finally:
        conn.close()


def db_regenerate_recovery_code(token: str, password: str) -> dict:
    """Issues a fresh recovery code (the old one stops working). Needs the token and the current password."""
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        if row is None or not isinstance(password, str) or not verify_password(row, password):
            return {"ok": False, "error": "Unauthorized"}
        code = set_recovery_code(conn, row["id"])
        conn.commit()
        return {"ok": True, "recoveryCode": code}
    finally:
        conn.close()


def db_recover_account(username: str, recovery_code: str, new_password: str) -> dict:
    """Sets a new password with a recovery code. The code is single use: a new one is issued and all sessions are revoked."""
    generic = {"ok": False, "error": "Invalid username or recovery code."}      # never reveal which part was wrong
    if not _valid_new_password(new_password):
        return {"ok": False, "error": f"Security Passkey must be {PASSWORD_MIN}-{PASSWORD_MAX} characters."}
    conn = get_db()
    try:
        u = as_str(username, 64)
        row = conn.execute("SELECT * FROM users WHERE username = ? COLLATE NOCASE", (u,)).fetchone() if u else None
        code = normalise_recovery_code(recovery_code)
        stored = row["recovery_hash"] if row else ""
        parsed = parse_password_hash(stored)
        if row is None or parsed is None or not code:
            # Spend comparable time so a missing account or code is not obvious from the response time.
            hashlib.pbkdf2_hmac("sha256", b"x", b"y" * 16, pbkdf2_iterations())
            return generic
        iterations, salt, digest = parsed
        if not hmac.compare_digest(hashlib.pbkdf2_hmac("sha256", code.encode("utf-8"), salt, iterations), digest):
            return generic
        conn.execute("UPDATE users SET password_hash = ?, password_salt = '' WHERE id = ?", (hash_password(new_password), row["id"]))
        conn.execute("DELETE FROM sessions WHERE username = ? COLLATE NOCASE", (row["username"],))
        new_code = set_recovery_code(conn, row["id"])
        conn.commit()
        return {"ok": True, "recoveryCode": new_code}
    finally:
        conn.close()


def db_list_users():
    conn = get_db()
    try:
        rows = conn.execute("SELECT username FROM users ORDER BY last_login_at DESC LIMIT 8").fetchall()
        return [r["username"] for r in rows]
    finally:
        conn.close()


def db_register_user(username: str, password: str):
    u = username.strip() if isinstance(username, str) else ""
    if not USERNAME_RE.match(u):
        return {"ok": False, "error": "Driver Callsign must be 3-20 characters: letters, numbers, _ or -."}
    if not isinstance(password, str) or not (PASSWORD_MIN <= len(password) <= PASSWORD_MAX):
        return {"ok": False, "error": f"Security Passkey must be {PASSWORD_MIN}-{PASSWORD_MAX} characters."}

    conn = get_db()
    try:
        existing = conn.execute("SELECT id FROM users WHERE username = ? COLLATE NOCASE", (u,)).fetchone()
        if existing:
            return {"ok": False, "error": f"Driver '{u}' is already registered. Click Sign In!"}

        phash = hash_password(password)
        now = datetime.datetime.now(datetime.timezone.utc).isoformat()
        conn.execute("""
            INSERT INTO users (
                username, password_salt, password_hash, coins, owned_cars, owned_engines,
                selected_car, selected_engine, races_completed, wins, podiums, total_earned,
                relay_server, created_at, last_login_at
            ) VALUES (?, '', ?, 500, 1, 1, 0, 0, 0, 0, 0, 500, '', ?, ?)
        """, (u, phash, now, now))
        token, expires_at = create_session(conn, u)
        user_id = conn.execute("SELECT id FROM users WHERE username = ? COLLATE NOCASE", (u,)).fetchone()["id"]
        recovery_code = set_recovery_code(conn, user_id)
        conn.commit()
        return {
            "ok": True,
            "token": token,
            "expiresAt": expires_at,
            "recoveryCode": recovery_code,       # shown once; only its hash is stored
            "username": u,
            "coins": 500,
            "ownedCars": 1,
            "ownedEngines": 1,
            "selectedCar": 0,
            "selectedEngine": 0,
            "races": 0,
            "wins": 0,
            "podiums": 0
        }
    finally:
        conn.close()


def db_login_user(username: str, password: str):
    u = as_str(username, 64)
    password = password if isinstance(password, str) and len(password) <= PASSWORD_MAX else ""
    conn = get_db()
    try:
        row = conn.execute("SELECT * FROM users WHERE username = ? COLLATE NOCASE", (u,)).fetchone()
        if not row:
            return {"ok": False, "error": f"Driver '{u}' not found. Click REGISTER (+500 COINS) to create it!"}
        if not verify_password(row, password or ""):
            return {"ok": False, "error": f"Invalid passkey for driver '{row['username']}'."}

        upgrade_password_hash(conn, row, password)
        now = datetime.datetime.now(datetime.timezone.utc).isoformat()
        conn.execute("UPDATE users SET last_login_at = ? WHERE id = ?", (now, row["id"]))
        token, expires_at = create_session(conn, row["username"])
        conn.commit()
        return {
            "ok": True,
            "token": token,
            "expiresAt": expires_at,
            "username": row["username"],
            "coins": row["coins"],
            "ownedCars": row["owned_cars"] | 1,
            "ownedEngines": row["owned_engines"] | 1,
            "selectedCar": row["selected_car"],
            "selectedEngine": row["selected_engine"],
            "races": row["races_completed"],
            "wins": row["wins"],
            "podiums": row["podiums"]
        }
    finally:
        conn.close()


# Prices and payouts come from data/*.json, the same files the desktop game embeds and the web client fetches.
def data_dir() -> str:
    """APEX_DATA_DIR overrides it; the default is ../data next to the server folder."""
    return os.environ.get("APEX_DATA_DIR", os.path.join(os.path.dirname(HERE), "data"))


_DATA_CACHE = {}


def load_data(name: str) -> dict:
    path = os.path.join(data_dir(), f"{name}.json")
    if path not in _DATA_CACHE:
        with open(path, encoding="utf-8") as f:
            _DATA_CACHE[path] = json.load(f)
    return _DATA_CACHE[path]


def car_prices() -> tuple:
    return tuple(c["price"] for c in sorted(load_data("cars")["cars"], key=lambda c: c["id"]))


def engine_prices() -> tuple:
    return tuple(e["price"] for e in sorted(load_data("engines")["engines"], key=lambda e: e["id"]))


def economy() -> dict:
    """Payout table and multipliers (data/economy.json), for the reward ceiling and anything else that needs them."""
    return load_data("economy")


def purchase_cost(old_mask: int, new_mask: int, prices) -> int:
    """Total price of the unlock bits that are set in new_mask but not in old_mask."""
    return sum(price for i, price in enumerate(prices)
               if (new_mask >> i) & 1 and not (old_mask >> i) & 1)


# A finished race cannot be claimed again sooner than this. The fastest legitimate race is the web build's shortest
# track at top speed (about 10 s); desktop races take at least 40 s. Raise it if the web tracks are lengthened (plan E9).
MIN_RACE_SECONDS = 10


def race_reward_ceiling(position: int, row) -> int:
    """Most coins a single finished race may legitimately award (plan P0.3, policy (c) chosen by the owner).

    The server never sees the race, and the save does not say which difficulty or whether it was multiplayer, so the
    ceiling assumes the worst case for the finishing position:

        ceil((basePayout[position] + cleanRaceBonus) * max(difficultyMultipliers) * multiplayerMultiplier)

    with every value read from data/economy.json (today: P1 1875, P2 1407, P3 1094, P4 813, P5 657, lower 532).
    `ceil` keeps the bound at or above the web client's `Math.round`.

    Rate limit: a claim that follows the player's previous finished race by less than MIN_RACE_SECONDS gets 0, so races
    cannot be claimed faster than a real one could be driven. db_save_profile treats 0 as "no race happened".
    """
    eco = economy()
    pays = eco["basePayouts"]
    base = pays[position - 1] if 1 <= position <= len(pays) else eco["defaultPayout"]
    ceiling = math.ceil((base + eco["cleanRaceBonus"]) * max(eco["difficultyMultipliers"]) * eco["multiplayerMultiplier"])

    conn = get_db()
    try:
        last = conn.execute("SELECT played_at FROM race_history WHERE username = ? COLLATE NOCASE ORDER BY id DESC LIMIT 1",
                            (row["username"],)).fetchone()
    finally:
        conn.close()
    if last is not None:
        try:
            elapsed = (_now() - datetime.datetime.fromisoformat(last["played_at"])).total_seconds()
        except ValueError:
            elapsed = MIN_RACE_SECONDS
        if elapsed < MIN_RACE_SECONDS:
            return 0
    return ceiling


def db_save_profile(data: dict, token: str = None):
    """Authenticated by a session token. Password-based saves only work behind LEGACY_PASSWORD_SAVE=1."""
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        if row is None and legacy_password_saves_enabled() and data.get("password"):
            u = (data.get("username") or "").strip()
            cand = conn.execute("SELECT * FROM users WHERE username = ? COLLATE NOCASE", (u,)).fetchone() if u else None
            if cand and verify_password(cand, data.get("password") or ""):
                upgrade_password_hash(conn, cand, data["password"])
                row = cand
        if row is None:
            return {"ok": False, "error": "Unauthorized"}

        rr = data.get("raceRecord")
        has_race = isinstance(rr, dict)
        position = as_int(rr.get("position"), 1, 99, 99) if has_race else 0
        ceiling = race_reward_ceiling(position, row) if has_race else 0
        if has_race and ceiling == 0:
            has_race = False     # claimed too soon after the previous race: nothing about it is accepted (no coins, stats or history)

        req_oc = as_int(data.get("ownedCars"), 0, 0xFFFFFFFF, row["owned_cars"]) | 1
        req_oe = as_int(data.get("ownedEngines"), 0, 0xFFFFFFFF, row["owned_engines"]) | 1
        cost = (purchase_cost(row["owned_cars"], req_oc, car_prices())
                + purchase_cost(row["owned_engines"], req_oe, engine_prices()))

        # Server-side accounting: coins can only rise by a bounded race reward and
        # fall by the price of what was newly unlocked. Never trust the client total.
        budget = row["coins"] + ceiling
        if cost > budget:
            # Can't afford the claimed unlocks: keep the old ones.
            oc, oe, cost = row["owned_cars"], row["owned_engines"], 0
        else:
            oc, oe = req_oc, req_oe
        max_coins = budget - cost
        coins = max(0, min(as_int(data.get("coins"), 0, 2_000_000_000, row["coins"]), max_coins))

        sc = as_int(data.get("selectedCar"), 0, 31, row["selected_car"])
        se = as_int(data.get("selectedEngine"), 0, 31, row["selected_engine"])
        if not (oc >> sc) & 1:
            sc = row["selected_car"]
        if not (oe >> se) & 1:
            se = row["selected_engine"]

        # Stats only advance when a race record accompanies the save, by at most one race.
        if has_race:
            races = min(as_int(data.get("races"), 0, 1_000_000, row["races_completed"]), row["races_completed"] + 1)
            wins = min(as_int(data.get("wins"), 0, 1_000_000, row["wins"]), row["wins"] + (1 if position == 1 else 0))
            podiums = min(as_int(data.get("podiums"), 0, 1_000_000, row["podiums"]), row["podiums"] + (1 if position <= 3 else 0))
        else:
            races, wins, podiums = row["races_completed"], row["wins"], row["podiums"]

        conn.execute("""
            UPDATE users SET
                coins = ?, owned_cars = ?, owned_engines = ?,
                selected_car = ?, selected_engine = ?,
                wins = ?, podiums = ?, races_completed = ?
            WHERE id = ?
        """, (coins, oc, oe, sc, se, wins, podiums, races, row["id"]))

        if has_race:
            now = _now().isoformat()      # the same clock the rate limit reads
            conn.execute("""
                INSERT INTO race_history (username, position, coins_earned, car_id, engine_id, played_at)
                VALUES (?, ?, ?, ?, ?, ?)
            """, (row["username"], position, max(0, min(as_int(rr.get("coinsEarned"), 0, 2_000_000_000, 0), ceiling)),
                  as_int(rr.get("carId"), 0, 31, sc), as_int(rr.get("engineId"), 0, 31, se), now))
        conn.commit()
        return {"ok": True}
    finally:
        conn.close()


# ============================================================================
#  2. RFC-6455 BROWSER WEBSOCKET FRAME HELPERS & MULTIPLAYER ROOM MANAGER
# ============================================================================
WS_ROOMS = {}        # roomId -> {"password": str, "theme": int, "tod": int, "members": {peerId: {"writer": w, "name": str, "car": int, "ready": bool}}}
WS_CLIENTS = set()   # all connected browser WS writers
WS_CLIENT_ROOM = {}  # writer -> (roomId, peerId)


def ws_encode_text(text: str) -> bytes:
    payload = text.encode("utf-8")
    n = len(payload)
    header = bytearray([0x81])
    if n < 126:
        header.append(n)
    elif n < 65536:
        header.append(126)
        header.extend(struct.pack("!H", n))
    else:
        header.append(127)
        header.extend(struct.pack("!Q", n))
    return bytes(header) + payload


async def ws_send_json(writer: asyncio.StreamWriter, obj: dict):
    try:
        frame = ws_encode_text(json.dumps(obj, separators=(",", ":")))
        writer.write(frame)
        await writer.drain()
    except Exception:
        pass


class WsProtocolError(Exception):
    """Raised for frames that must close the connection; `code` is the RFC 6455 close status."""

    def __init__(self, code: int, reason: str):
        super().__init__(reason)
        self.code, self.reason = code, reason


def ws_close_frame(code: int, reason: str = "") -> bytes:
    payload = struct.pack("!H", code) + reason.encode("utf-8")[:120]
    return bytes([0x88, len(payload)]) + payload


async def ws_read_frame(reader: asyncio.StreamReader):
    hdr = await reader.readexactly(2)
    b1, b2 = hdr[0], hdr[1]
    opcode = b1 & 0x0F
    masked = (b2 & 0x80) != 0
    length = b2 & 0x7F
    if not masked:
        # RFC 6455 section 5.1: a server must close the connection on an unmasked client frame.
        raise WsProtocolError(1002, "client frames must be masked")
    if length == 126:
        length = struct.unpack("!H", await reader.readexactly(2))[0]
    elif length == 127:
        length = struct.unpack("!Q", await reader.readexactly(8))[0]
    if length > MAX_WS_FRAME:
        raise WsProtocolError(1009, "frame too large")
    mask_key = await reader.readexactly(4) if masked else None
    data = bytearray(await reader.readexactly(length))
    if masked and mask_key:
        for i in range(length):
            data[i] ^= mask_key[i & 3]
    if opcode == 0x8:  # Close
        return None
    if opcode == 0x9:  # Ping
        return ("PING", bytes(data))
    if opcode == 0x1:  # Text
        return ("TEXT", data.decode("utf-8", errors="ignore"))
    return ("OTHER", bytes(data))


async def broadcast_ws_room_list():
    room_list = []
    for rid, r in list(WS_ROOMS.items()):
        room_list.append({
            "roomId": rid,
            "players": len(r["members"]),
            "max": 8,
            "protected": bool(r["password"])
        })
    # Also include any desktop TCP rooms
    for rid, r in list(ROOMS.items()):
        if rid not in WS_ROOMS:
            room_list.append({
                "roomId": rid,
                "players": r.get("beacon", {}).get("players", 1),
                "max": 8,
                "protected": bool(r.get("beacon", {}).get("protected", False))
            })
    msg = {"type": "WS_ROOM_LIST", "rooms": room_list}
    for w in list(WS_CLIENTS):
        await ws_send_json(w, msg)


async def cleanup_ws_client(writer: asyncio.StreamWriter):
    WS_CLIENTS.discard(writer)
    info = WS_CLIENT_ROOM.pop(writer, None)
    if not info:
        return
    rid, pid = info
    room = WS_ROOMS.get(rid)
    if not room:
        return
    member = room["members"].pop(pid, None)
    if not room["members"] or pid == 0:
        WS_ROOMS.pop(rid, None)
    else:
        for m in list(room["members"].values()):
            await ws_send_json(m["writer"], {"type": "WS_PEER_LEFT", "id": pid, "name": member["name"] if member else ""})
    await broadcast_ws_room_list()


async def handle_browser_websocket(reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
    WS_CLIENTS.add(writer)
    await broadcast_ws_room_list()
    try:
        while True:
            frame = await ws_read_frame(reader)
            if frame is None:
                break
            ftype, payload = frame
            if ftype == "PING":
                # Send Pong
                pong = bytearray([0x8A, len(payload)]) + payload
                writer.write(bytes(pong))
                await writer.drain()
                continue
            if ftype != "TEXT":
                continue

            try:
                obj = json.loads(payload)
            except Exception:
                continue

            mtype = obj.get("type", "")
            if mtype == "WS_SUBSCRIBE_LOBBY":
                await broadcast_ws_room_list()

            elif mtype == "WS_HOST_ROOM":
                if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
                    await ws_send_json(writer, version_mismatch_reply("WS_", as_int(obj.get("v"), 0, 1000, 0)))
                    continue
                await cleanup_ws_client(writer)
                WS_CLIENTS.add(writer)
                rid = as_str(obj.get("roomId"), 24, "APEX-101").upper() or "APEX-101"
                pwd = as_str(obj.get("password"), 28)
                name = as_str(obj.get("name"), 22, "HostDriver") or "HostDriver"
                car = as_int(obj.get("car"), 0, 31, 0)
                WS_ROOMS[rid] = {
                    "password": await asyncio.to_thread(hash_room_password, rid, pwd),
                    "theme": as_int(obj.get("theme"), 0, 31, 0),
                    "tod": as_int(obj.get("tod"), 0, 31, 1),
                    "members": {
                        0: {"writer": writer, "name": name, "car": car, "ready": True}
                    }
                }
                WS_CLIENT_ROOM[writer] = (rid, 0)
                log_event("room_create", room=rid, protected=bool(pwd))
                await ws_send_json(writer, {"type": "WS_HOST_OK", "roomId": rid})
                await broadcast_ws_room_list()

            elif mtype == "WS_JOIN_ROOM":
                if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
                    await ws_send_json(writer, version_mismatch_reply("WS_", as_int(obj.get("v"), 0, 1000, 0)))
                    continue
                rid = as_str(obj.get("roomId"), 24, "APEX-101").upper() or "APEX-101"
                pwd = as_str(obj.get("password"), 28)
                name = as_str(obj.get("name"), 22, "Driver") or "Driver"
                car = as_int(obj.get("car"), 0, 31, 0)
                room = WS_ROOMS.get(rid)
                if not room:
                    await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": f"Room '{rid}' does not exist"})
                    continue
                if not await asyncio.to_thread(room_password_ok, room["password"], rid, pwd):
                    await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": "Incorrect Room Passkey"})
                    continue
                if len(room["members"]) >= 8:
                    await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": "Room is full (8/8 drivers)"})
                    continue

                pid = 1
                while pid in room["members"]:
                    pid += 1
                room["members"][pid] = {"writer": writer, "name": name, "car": car, "ready": False}
                WS_CLIENT_ROOM[writer] = (rid, pid)
                log_event("room_join", room=rid, peer=pid)

                roster = [{"id": k, "name": v["name"], "car": v["car"], "ready": v["ready"]} for k, v in room["members"].items()]
                await ws_send_json(writer, {
                    "type": "WS_WELCOME",
                    "roomId": rid,
                    "assignedId": pid,
                    "theme": room["theme"],
                    "tod": room["tod"],
                    "roster": roster
                })
                for k, v in list(room["members"].items()):
                    if k != pid:
                        await ws_send_json(v["writer"], {"type": "WS_PEER_JOINED", "id": pid, "name": name, "car": car})
                await broadcast_ws_room_list()

            elif mtype == "WS_LEAVE_ROOM":
                await cleanup_ws_client(writer)
                WS_CLIENTS.add(writer)

            elif mtype in ("WS_READY", "WS_CAR_SYNC", "WS_TRACK_SYNC", "WS_START_RACE", "WS_TELEM"):
                info = WS_CLIENT_ROOM.get(writer)
                if not info:
                    continue
                rid, pid = info
                room = WS_ROOMS.get(rid)
                if not room:
                    continue
                if mtype == "WS_READY" and pid in room["members"]:
                    room["members"][pid]["ready"] = bool(obj.get("ready", False))
                elif mtype == "WS_CAR_SYNC" and pid in room["members"]:
                    room["members"][pid]["car"] = as_int(obj.get("car"), 0, 31, 0)
                elif mtype == "WS_START_RACE" and pid == 0:
                    obj = {"type": "WS_COUNTDOWN", "duration": obj.get("duration", 3.5)}

                if mtype == "WS_TELEM" and pid in room["members"]:
                    member = room["members"][pid]
                    reason = check_telemetry(member, obj)
                    if reason:
                        now = CLOCK()
                        if now - member.get("last_strike", -1e9) > STRIKE_FORGIVE_SECONDS:
                            member["strikes"] = 0
                        member["strikes"] = member.get("strikes", 0) + 1
                        member["last_strike"] = now
                        log_event("cheat_flag", level=logging.WARNING, room=rid, peer=pid, reason=reason, strikes=member["strikes"])
                        if member["strikes"] >= MAX_STRIKES:
                            raise WsProtocolError(1008, "implausible telemetry")
                        continue                                  # drop the packet

                for k, v in list(room["members"].items()):
                    if mtype == "WS_TELEM" and k == pid:
                        continue
                    await ws_send_json(v["writer"], obj)
    except WsProtocolError as exc:
        try:
            writer.write(ws_close_frame(exc.code, exc.reason))
            await writer.drain()
        except Exception:
            pass
    except Exception:
        pass
    finally:
        await cleanup_ws_client(writer)


# ============================================================================
#  3. DESKTOP QT CLIENT RELAY & HTTP WEB SERVER ROUTER
# ============================================================================
ROOMS = {}           # roomId -> {"writer": StreamWriter, "beacon": dict}
WRITER_TO_ROOM = {}  # StreamWriter -> roomId
SUBSCRIBERS = set()  # set of StreamWriter
PENDING_TUNNELS = {} # tunnelId -> dict


def send_json(writer: asyncio.StreamWriter, obj: dict):
    try:
        data = (json.dumps(obj, separators=(",", ":")) + "\n").encode("utf-8")
        writer.write(data)
    except Exception:
        pass


async def pipe_stream(reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
    try:
        while True:
            chunk = await reader.read(8192)
            if not chunk:
                break
            writer.write(chunk)
            await writer.drain()
    except Exception:
        pass
    finally:
        try:
            writer.close()
        except Exception:
            pass


async def send_http_response(writer: asyncio.StreamWriter, status: str, content_type: str, body: bytes,
                            extra_headers: dict = None):
    merged = dict(REQUEST_CORS.get() or {})
    merged.update(extra_headers or {})
    extra = "".join(f"{k}: {v}\r\n" for k, v in merged.items())
    hdr = (
        f"HTTP/1.1 {status}\r\n"
        f"Content-Type: {content_type}\r\n"
        f"Content-Length: {len(body)}\r\n"
        "Cache-Control: no-cache\r\n"
        f"{extra}"
        "Connection: close\r\n"
        "\r\n"
    ).encode("utf-8")
    writer.write(hdr + body)
    await writer.drain()
    writer.close()


async def send_rate_limited(writer: asyncio.StreamWriter, retry_after: int):
    log_event("rate_limited", level=logging.WARNING, retry_after=retry_after)
    body = json.dumps({"ok": False, "error": f"Too many attempts. Try again in {retry_after} s.",
                       "retryAfter": retry_after}).encode("utf-8")
    await send_http_response(writer, "429 Too Many Requests", "application/json; charset=utf-8", body,
                             {"Retry-After": str(retry_after)})


async def handle_http_or_ws_upgrade(first_line: bytes, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> str:
    """
    Returns:
      - "RAW_RELAY" if upgraded for Desktop Qt client (/relay)
      - "BROWSER_WS" if upgraded for Browser WebSocket (/ws)
      - "CLOSED" if normal HTTP request was answered and closed
    """
    parts = first_line.decode("utf-8", errors="ignore").split()
    method = parts[0].upper() if len(parts) > 0 else "GET"
    path = parts[1].split("?")[0] if len(parts) > 1 else "/"

    headers = {}
    header_bytes = len(first_line)
    try:
        while True:
            hline = await asyncio.wait_for(reader.readline(), HEADER_TIMEOUT)
            header_bytes += len(hline)
            if header_bytes > MAX_HEADER_BYTES:
                await send_http_response(writer, "431 Request Header Fields Too Large", "text/plain; charset=utf-8", b"Headers too large")
                return "CLOSED"
            if not hline or hline in (b"\r\n", b"\n"):
                break
            decoded = hline.decode("utf-8", errors="ignore").strip()
            if ":" in decoded:
                k, v = decoded.split(":", 1)
                headers[k.strip().lower()] = v.strip()
    except asyncio.TimeoutError:
        await send_http_response(writer, "408 Request Timeout", "text/plain; charset=utf-8", b"Timed out reading headers")
        return "CLOSED"
    except ValueError:   # a single line longer than the stream limit
        await send_http_response(writer, "431 Request Header Fields Too Large", "text/plain; charset=utf-8", b"Headers too large")
        return "CLOSED"

    origin = headers.get("origin", "")
    REQUEST_CORS.set(cors_headers_for(headers))

    # A browser always sends Origin on a WebSocket upgrade. Desktop clients are not browsers and send none.
    if headers.get("upgrade", "").lower() == "websocket":
        if origin and not origin_allowed(origin, headers):
            await send_http_response(writer, "403 Forbidden", "text/plain; charset=utf-8", b"Origin not allowed")
            return "CLOSED"

    if method == "OPTIONS":                                 # CORS preflight
        if origin and origin_allowed(origin, headers):
            await send_http_response(writer, "204 No Content", "text/plain; charset=utf-8", b"", {
                "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
                "Access-Control-Allow-Headers": "Content-Type, Authorization",
                "Access-Control-Max-Age": "600",
            })
        else:
            await send_http_response(writer, "403 Forbidden", "text/plain; charset=utf-8", b"Origin not allowed")
        return "CLOSED"

    if method == "POST" and origin and not origin_allowed(origin, headers):
        await send_http_response(writer, "403 Forbidden", "text/plain; charset=utf-8", b"Origin not allowed")
        return "CLOSED"

    raw_len = headers.get("content-length")
    if raw_len is None and method == "POST":
        await send_http_response(writer, "411 Length Required", "text/plain; charset=utf-8", b"Content-Length required")
        return "CLOSED"
    try:
        content_len = int(raw_len or "0")
    except ValueError:
        content_len = -1
    if content_len < 0:
        await send_http_response(writer, "400 Bad Request", "text/plain; charset=utf-8", b"Bad Content-Length")
        return "CLOSED"
    if content_len > MAX_BODY_BYTES:
        await send_http_response(writer, "413 Payload Too Large", "text/plain; charset=utf-8", b"Body too large")
        return "CLOSED"
    try:
        body_bytes = await asyncio.wait_for(reader.readexactly(content_len), BODY_TIMEOUT) if content_len > 0 else b""
    except asyncio.TimeoutError:
        await send_http_response(writer, "408 Request Timeout", "text/plain; charset=utf-8", b"Timed out reading body")
        return "CLOSED"

    if headers.get("upgrade", "").lower() == "websocket":
        ws_key = headers.get("sec-websocket-key", "dGhlIHNhbXBsZSBub25jZQ==")
        accept_raw = hashlib.sha1((ws_key + WS_GUID).encode("utf-8")).digest()
        accept_b64 = base64.b64encode(accept_raw).decode("utf-8")
        resp = (
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Accept: {accept_b64}\r\n"
            "\r\n"
        )
        writer.write(resp.encode("utf-8"))
        await writer.drain()
        if path.startswith("/ws"):
            return "BROWSER_WS"
        return "RAW_RELAY"

    # REST API Endpoints for User Account SQLite DB
    if path == "/api/users" and method == "GET":
        res = {"ok": True, "users": db_list_users()}
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
        return "CLOSED"

    if path == "/api/register" and method == "POST":
        try:
            payload = json.loads(body_bytes.decode("utf-8", errors="ignore"))
        except Exception:
            payload = {}
        if not isinstance(payload, dict):
            payload = {}
        uname = as_str(payload.get("username"), 64)
        retry = check_auth_rate_limit(client_ip(writer, headers), uname)
        if retry:
            await send_rate_limited(writer, retry)
            return "CLOSED"
        res = await asyncio.to_thread(db_register_user, payload.get("username", ""), payload.get("password", ""))
        log_event("register" if res.get("ok") else "register_fail", user=uname, ip=client_ip(writer, headers))
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
        return "CLOSED"

    if path == "/api/login" and method == "POST":
        try:
            payload = json.loads(body_bytes.decode("utf-8", errors="ignore"))
        except Exception:
            payload = {}
        if not isinstance(payload, dict):
            payload = {}
        uname = as_str(payload.get("username"), 64)
        retry = check_auth_rate_limit(client_ip(writer, headers), uname) or LOCKOUT.retry_after(uname.lower())
        if retry:
            await send_rate_limited(writer, retry)
            return "CLOSED"
        res = await asyncio.to_thread(db_login_user, payload.get("username", ""), payload.get("password", ""))
        if res.get("ok"):
            LOCKOUT.record_success(uname.lower())
            log_event("login_ok", user=uname, ip=client_ip(writer, headers))
        else:
            LOCKOUT.record_failure(uname.lower())
            log_event("login_fail", level=logging.WARNING, user=uname, ip=client_ip(writer, headers))
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
        return "CLOSED"

    if path == "/api/save_profile" and method == "POST":
        try:
            payload = json.loads(body_bytes.decode("utf-8", errors="ignore"))
        except Exception:
            payload = {}
        if not isinstance(payload, dict):
            payload = {}
        res = await asyncio.to_thread(db_save_profile, payload, bearer_token(headers, payload))
        log_event("save" if res.get("ok") else "save_denied", has_race=isinstance(payload.get("raceRecord"), dict),
                  ip=client_ip(writer, headers))
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
        return "CLOSED"

    if path in ("/api/account/delete", "/api/account/password", "/api/account/recovery_code", "/api/account/recover") and method == "POST":
        try:
            payload = json.loads(body_bytes.decode("utf-8", errors="ignore"))
        except Exception:
            payload = {}
        if not isinstance(payload, dict):
            payload = {}
        ip = client_ip(writer, headers)
        retry = check_auth_rate_limit(ip, as_str(payload.get("username"), 64))
        if retry:
            await send_rate_limited(writer, retry)
            return "CLOSED"
        token = bearer_token(headers, payload)
        if path == "/api/account/delete":
            res = await asyncio.to_thread(db_delete_account, token, payload.get("password"))
            log_event("account_delete" if res.get("ok") else "account_delete_denied", ip=ip)
        elif path == "/api/account/password":
            res = await asyncio.to_thread(db_change_password, token, payload.get("oldPassword"), payload.get("newPassword"))
            log_event("password_change" if res.get("ok") else "password_change_denied", ip=ip)
        elif path == "/api/account/recovery_code":
            res = await asyncio.to_thread(db_regenerate_recovery_code, token, payload.get("password"))
            log_event("recovery_code_issued" if res.get("ok") else "recovery_code_denied", ip=ip)
        else:
            uname = as_str(payload.get("username"), 64).lower()
            retry = LOCKOUT.retry_after("recover:" + uname)
            if retry:
                await send_rate_limited(writer, retry)
                return "CLOSED"
            res = await asyncio.to_thread(db_recover_account, payload.get("username"), payload.get("recoveryCode"), payload.get("newPassword"))
            if res.get("ok"):
                LOCKOUT.record_success("recover:" + uname)
            else:
                LOCKOUT.record_failure("recover:" + uname)       # the same backoff as failed logins
            log_event("account_recovered" if res.get("ok") else "account_recover_failed", level=logging.INFO if res.get("ok") else logging.WARNING, ip=ip, user=uname)
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
        return "CLOSED"

    if path == "/api/logout" and method == "POST":
        try:
            payload = json.loads(body_bytes.decode("utf-8", errors="ignore"))
        except Exception:
            payload = {}
        if not isinstance(payload, dict):
            payload = {}
        tok = bearer_token(headers, payload)
        res = await asyncio.to_thread(db_logout, tok) if tok else {"ok": False, "error": "No token"}
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
        return "CLOSED"

    if path.startswith("/data/") and method == "GET":
        name = os.path.basename(path[len("/data/"):])
        if name.endswith(".json") and name[:-5] in ("cars", "engines", "economy", "tracks", "drivers"):
            try:
                with open(os.path.join(data_dir(), name), "rb") as f:
                    await send_http_response(writer, "200 OK", "application/json; charset=utf-8", f.read())
                return "CLOSED"
            except OSError:
                pass
        await send_http_response(writer, "404 Not Found", "text/plain; charset=utf-8", b"Not Found")
        return "CLOSED"

    if path.startswith("/js/") and method == "GET":
        name = os.path.basename(path[len("/js/"):])
        fpath = os.path.join(web_root(), "js", name)
        if name.endswith(".js") and os.path.isfile(fpath):
            with open(fpath, "rb") as f:
                await send_http_response(writer, "200 OK", "text/javascript; charset=utf-8", f.read())
            return "CLOSED"
        await send_http_response(writer, "404 Not Found", "text/plain; charset=utf-8", b"Not Found")
        return "CLOSED"

    if path.startswith("/assets/"):
        fname = os.path.basename(path[len("/assets/"):])
        if fname.endswith(".png"):
            fpath = os.path.join(web_root(), "assets", fname)
            if os.path.isfile(fpath):
                with open(fpath, "rb") as f:
                    img_bytes = f.read()
                resp = (
                    f"HTTP/1.1 200 OK\r\n"
                    f"Content-Type: image/png\r\n"
                    f"Content-Length: {len(img_bytes)}\r\n"
                    f"Cache-Control: public, max-age=86400\r\n"
                    f"Connection: close\r\n\r\n"
                ).encode("utf-8") + img_bytes
                writer.write(resp)
                await writer.drain()
                writer.close()
                return "CLOSED"
        await send_http_response(writer, "404 Not Found", "text/plain; charset=utf-8", b"Asset Not Found")
        return "CLOSED"

    if path == "/health":
        try:
            await asyncio.to_thread(db_healthcheck)
            await send_http_response(writer, "200 OK", "text/plain; charset=utf-8", b"ok")
        except Exception:
            await send_http_response(writer, "503 Service Unavailable", "text/plain; charset=utf-8", b"database unavailable")
        return "CLOSED"

    if path == "/status":
        admin = os.environ.get("APEX_ADMIN_TOKEN", "")
        if admin and not hmac.compare_digest(headers.get("authorization", ""), f"Bearer {admin}"):
            await send_http_response(writer, "401 Unauthorized", "text/plain; charset=utf-8", b"Unauthorized")
            return "CLOSED"
        rooms = set(ROOMS) | set(WS_ROOMS)
        players = len(WS_CLIENT_ROOM) + len(ROOMS)
        # Aggregate counts only: no room names, members or passwords.
        body = json.dumps({"status": "ONLINE", "rooms": len(rooms), "players": players}).encode("utf-8")
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", body)
        return "CLOSED"

    # Default: GET / -> Serve the full playable 60 FPS APEX VELOCITY game in the browser!
    index_path = os.path.join(web_root(), "index.html")
    if os.path.exists(index_path):
        with open(index_path, "rb") as f:
            html_bytes = f.read()
        await send_http_response(writer, "200 OK", "text/html; charset=utf-8", html_bytes)
        return "CLOSED"

    await send_http_response(writer, "404 Not Found", "text/plain; charset=utf-8", b"Not Found")
    return "CLOSED"


async def handle_client(reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
    peer = writer.get_extra_info("peername")
    first_check_done = False
    try:
        while True:
            if first_check_done:
                raw_line = await reader.readline()
            else:
                try:   # a client that connects and then says nothing must not hold the connection open
                    raw_line = await asyncio.wait_for(reader.readline(), HEADER_TIMEOUT)
                except asyncio.TimeoutError:
                    break
            if not raw_line:
                break
            trimmed = raw_line.strip()
            if not trimmed:
                continue

            if not first_check_done:
                first_check_done = True
                if trimmed.startswith((b"GET ", b"HEAD ", b"POST ", b"OPTIONS ")):
                    if len(raw_line) > MAX_HEADER_BYTES:
                        await send_http_response(writer, "431 Request Header Fields Too Large", "text/plain; charset=utf-8", b"Request line too long")
                        return
                    mode = await handle_http_or_ws_upgrade(trimmed, reader, writer)
                    if mode == "CLOSED":
                        return
                    if mode == "BROWSER_WS":
                        await handle_browser_websocket(reader, writer)
                        return
                    continue

            try:
                obj = json.loads(trimmed.decode("utf-8", errors="ignore"))
            except Exception:
                continue

            msg_type = obj.get("type", "")

            if msg_type == "RELAY_SUBSCRIBE_LOBBY":
                SUBSCRIBERS.add(writer)
                for room in list(ROOMS.values()):
                    if room.get("beacon"):
                        send_json(writer, room["beacon"])
                await writer.drain()

            elif msg_type == "RELAY_REGISTER_HOST":
                room_id = str(obj.get("roomId", "APEX-101")).strip().upper()
                beacon = dict(obj)
                beacon["type"] = "APEX_BEACON"
                ROOMS[room_id] = {"writer": writer, "beacon": beacon}
                WRITER_TO_ROOM[writer] = room_id
                log_event("relay_host_registered", room=room_id, peer=str(peer))
                for sub in list(SUBSCRIBERS):
                    send_json(sub, beacon)
                await broadcast_ws_room_list()

            elif msg_type == "APEX_BEACON":
                room_id = str(obj.get("roomId", "")).strip().upper()
                if room_id in ROOMS and ROOMS[room_id]["writer"] is writer:
                    ROOMS[room_id]["beacon"] = obj
                    for sub in list(SUBSCRIBERS):
                        send_json(sub, obj)

            elif msg_type in ("AUTH", "HELLO"):
                if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
                    send_json(writer, version_mismatch_reply("", as_int(obj.get("v"), 0, 1000, 0)))
                    await writer.drain()
                    writer.close()
                    return
                room_id = str(obj.get("roomId", "APEX-101")).strip().upper()
                room = ROOMS.get(room_id)
                if not room or room["writer"].is_closing():
                    send_json(writer, {
                        "type": "AUTH_FAILED",
                        "code": "WRONG_ROOM",
                        "reason": f"Room '{room_id}' is not currently hosted on this server"
                    })
                    await writer.drain()
                    writer.close()
                    return

                tunnel_id = f"T-{int(time.time()*1000)}-{random.randint(1000,9999)}"
                evt = asyncio.Event()
                PENDING_TUNNELS[tunnel_id] = {
                    "roomId": room_id,
                    "client_reader": reader,
                    "client_writer": writer,
                    "initial_data": raw_line,
                    "ready_event": evt,
                }
                send_json(room["writer"], {
                    "type": "RELAY_NEW_CLIENT",
                    "roomId": room_id,
                    "tunnelId": tunnel_id,
                })
                await room["writer"].drain()
                try:
                    await asyncio.wait_for(evt.wait(), timeout=12.0)
                    while not writer.is_closing():
                        await asyncio.sleep(1.0)
                except asyncio.TimeoutError:
                    PENDING_TUNNELS.pop(tunnel_id, None)
                    writer.close()
                return

            elif msg_type == "RELAY_BIND_HOST":
                tunnel_id = str(obj.get("tunnelId", ""))
                pt = PENDING_TUNNELS.pop(tunnel_id, None)
                if not pt:
                    writer.close()
                    return
                c_reader = pt["client_reader"]
                c_writer = pt["client_writer"]
                pt["ready_event"].set()

                writer.write(pt["initial_data"])
                await writer.drain()
                log_event("relay_bridged", room=pt["roomId"])

                await asyncio.gather(
                    pipe_stream(c_reader, writer),
                    pipe_stream(reader, c_writer),
                )
                return
    except Exception:
        pass
    finally:
        SUBSCRIBERS.discard(writer)
        if writer in WRITER_TO_ROOM:
            rid = WRITER_TO_ROOM.pop(writer)
            ROOMS.pop(rid, None)
            log_event("relay_room_closed", room=rid)
            await broadcast_ws_room_list()
        try:
            writer.close()
        except Exception:
            pass


async def main():
    setup_logging()
    get_db().close()
    backup_dir = os.environ.get("APEX_BACKUP_DIR")
    if backup_dir:
        interval = float(os.environ.get("APEX_BACKUP_INTERVAL_SECONDS", "21600"))
        asyncio.get_running_loop().create_task(backup_loop(backup_dir, interval))
        log_event("backup_enabled", dir=backup_dir, interval_s=interval)
    port = int(os.environ.get("PORT", sys.argv[1] if len(sys.argv) > 1 else "7779"))
    server = await asyncio.start_server(handle_client, "0.0.0.0", port)
    print("=================================================================", flush=True)
    print("  APEX VELOCITY - PLAYABLE CLOUD GAME + MULTIPLAYER RELAY SERVER", flush=True)
    print(f"  Listening on http://0.0.0.0:{port}  (Open in Browser to Play!)", flush=True)
    print("=================================================================", flush=True)
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    asyncio.run(main())
