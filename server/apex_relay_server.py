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
  - GET /api/achievements -> Server-held achievement progress for the signed-in driver (Bearer token)
  - POST /api/save_profile -> Saves updated Coins, Unlocked Cars/Engines, car upgrades and liveries (all priced and validated here), and Race History to SQLite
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
import urllib.parse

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
PROTOCOL_VERSION = 2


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
    global IP_LIMITER, USER_LIMITER, LOCKOUT, CHAT_LIMITER, BEST_LAP_LIMITER
    IP_LIMITER, USER_LIMITER, LOCKOUT = TokenBuckets(), TokenBuckets(), LoginLockout()
    CHAT_LIMITER, BEST_LAP_LIMITER = TokenBuckets(per_minute=CHAT_PER_MINUTE), TokenBuckets(per_minute=30)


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
PHYSICS_SPEED_CAP_KMH = 250.0   # the simulation clamps every car to 180..250 km/h (GameEngine::integrateMotion)
SPEED_TOLERANCE = 1.10          # allowed over the fastest car + engine
DISTANCE_TOLERANCE = 1.5        # allowed over top speed * elapsed time (network jitter and bursts)
ROAD_LIMIT_X = 1.35             # |x| beyond this is off the road (the clients clamp at 1.25)
MAX_STRIKES = 5
STRIKE_FORGIVE_SECONDS = 30.0   # a clean stretch this long clears the strikes


def max_car_speed_kmh() -> float:
    cars = max(c["maxSpeed"] for c in load_data("cars")["cars"])
    engines = max(e["topSpeedBonus"] for e in load_data("engines")["engines"])
    nitro = 1.0 + load_data("feel")["nitro"]["topSpeedBonus"]   # the Alt boost raises the top speed by this fraction
    return min(PHYSICS_SPEED_CAP_KMH, cars + engines) * nitro   # the physics clamps the base speed, nitro scales it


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


def query_int(query: dict, key: str, default, lo: int, hi: int):
    """An integer from a parsed query string, clamped to [lo, hi]. Missing gives `default`; malformed gives None."""
    raw = (query.get(key) or [""])[0].strip()
    if raw == "":
        return default
    if not re.fullmatch(r"-?\d{1,9}", raw):
        return None
    return min(hi, max(lo, int(raw)))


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


def _migration_5_multiplayer(conn):
    """Server-decided multiplayer placings (claimed once by save_profile), Glicko-2 ratings and best laps."""
    conn.execute("""
        CREATE TABLE mp_results (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            race_id TEXT NOT NULL,
            username TEXT NOT NULL COLLATE NOCASE,
            position INTEGER NOT NULL,
            payout INTEGER NOT NULL,
            mode TEXT NOT NULL,
            track INTEGER NOT NULL,
            car_id INTEGER NOT NULL,
            claimed INTEGER NOT NULL DEFAULT 0,
            created_at TEXT NOT NULL,
            UNIQUE (race_id, username)
        );
    """)
    conn.execute("""
        CREATE TABLE mp_ratings (
            username TEXT NOT NULL COLLATE NOCASE,
            mode TEXT NOT NULL,
            rating REAL NOT NULL,
            rd REAL NOT NULL,
            volatility REAL NOT NULL,
            races INTEGER NOT NULL DEFAULT 0,
            updated_at TEXT NOT NULL,
            PRIMARY KEY (username, mode)
        );
    """)
    conn.execute("""
        CREATE TABLE best_laps (
            username TEXT NOT NULL COLLATE NOCASE,
            mode TEXT NOT NULL,
            track INTEGER NOT NULL,
            car_id INTEGER NOT NULL,
            lap_ms INTEGER NOT NULL,
            set_at TEXT NOT NULL,
            PRIMARY KEY (username, mode, track, car_id)
        );
    """)
    conn.execute("CREATE INDEX idx_best_laps_track ON best_laps (mode, track, lap_ms)")


def _migration_6_achievement_stats(conn):
    """Per-account achievement counters, advanced only by race records the server accepted (plan D10/D15)."""
    conn.execute("""
        CREATE TABLE achievement_stats (
            username TEXT NOT NULL COLLATE NOCASE,
            stat TEXT NOT NULL,
            value INTEGER NOT NULL DEFAULT 0,
            PRIMARY KEY (username, stat)
        );
    """)


def _migration_7_garage(conn):
    """Car upgrades and liveries (plan D13). car_upgrades is a comma list of levels, four parts per car in car order
    (tyres, brakes, aero, engine); owned_liveries is a bit mask with bit car * 4 + livery; car_liveries is the equipped
    livery of each car, comma separated. Empty text means "all stock", so old rows need no backfill."""
    conn.execute("ALTER TABLE users ADD COLUMN car_upgrades TEXT NOT NULL DEFAULT ''")
    conn.execute("ALTER TABLE users ADD COLUMN owned_liveries INTEGER NOT NULL DEFAULT 0")
    conn.execute("ALTER TABLE users ADD COLUMN car_liveries TEXT NOT NULL DEFAULT ''")


# Ordered list: MIGRATIONS[i] upgrades the schema from version i to i + 1. Append only, never edit.
MIGRATIONS = [_migration_1_base_schema, _migration_2_sessions, _migration_3_recovery_codes,
              _migration_4_race_history_index, _migration_5_multiplayer,
              _migration_6_achievement_stats, _migration_7_garage]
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
    """Deletes the account, its sessions, race history, multiplayer results, ratings and best laps. Needs a valid
    token AND the current password."""
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        if row is None or not isinstance(password, str) or not verify_password(row, password):
            return {"ok": False, "error": "Unauthorized"}
        conn.execute("DELETE FROM race_history WHERE username = ? COLLATE NOCASE", (row["username"],))
        conn.execute("DELETE FROM mp_results WHERE username = ? COLLATE NOCASE", (row["username"],))
        conn.execute("DELETE FROM mp_ratings WHERE username = ? COLLATE NOCASE", (row["username"],))
        conn.execute("DELETE FROM best_laps WHERE username = ? COLLATE NOCASE", (row["username"],))
        conn.execute("DELETE FROM achievement_stats WHERE username = ? COLLATE NOCASE", (row["username"],))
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
            "podiums": row["podiums"],
            "achievements": achievement_progress(conn, row),
            **garage_fields(row)
        }
    finally:
        conn.close()


# ----------------------------------------------------------------------------
#  Multiplayer results, ratings and best laps (plans M5, M8). All of this is written by the server only.
# ----------------------------------------------------------------------------
def db_username_for_token(token: str):
    """The account behind a session token (sliding expiry applies, as for every other request), or None."""
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        conn.commit()
        return row["username"] if row else None
    finally:
        conn.close()


def claim_multiplayer_result(conn, race_id: str, username: str):
    """Returns the server's placing for this account in that race, once. None if there is none or it was claimed."""
    row = conn.execute("SELECT * FROM mp_results WHERE race_id = ? AND username = ? COLLATE NOCASE AND claimed = 0",
                       (race_id, username)).fetchone()
    if row is None:
        return None
    conn.execute("UPDATE mp_results SET claimed = 1 WHERE id = ?", (row["id"],))
    return row


def track_ids() -> set:
    return {t["id"] for t in load_data("tracks")["tracks"]}


def car_ids() -> set:
    return {c["id"] for c in load_data("cars")["cars"]}


def db_submit_best_lap(token: str, mode, track, car_id, lap_ms) -> dict:
    """Best lap per account, track, mode and car. Checked like the other submissions: a session, an owned car, a known
    mode and track, and a lap no faster than the physics allows (min_finish_ms) and no slower than 30 minutes."""
    if mode not in ROOM_MODES:
        return {"ok": False, "error": "Unknown mode"}
    track = as_int(track, 0, 31, -1)
    car = as_int(car_id, 0, 31, -1)
    lap = as_int(lap_ms, min_finish_ms(), 1_800_000, -1)
    if track not in track_ids() or car not in car_ids() or lap < 0:
        return {"ok": False, "error": "Lap rejected: track, car or time is out of range"}
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        if row is None:
            return {"ok": False, "error": "Unauthorized"}
        if not (row["owned_cars"] >> car) & 1:
            return {"ok": False, "error": "Car not owned"}
        allowed, retry = BEST_LAP_LIMITER.allow("lap:" + row["username"].lower())
        if not allowed:
            return {"ok": False, "error": f"Too many laps. Try again in {retry} s.", "retryAfter": retry}
        conn.execute("""
            INSERT INTO best_laps (username, mode, track, car_id, lap_ms, set_at) VALUES (?, ?, ?, ?, ?, ?)
            ON CONFLICT(username, mode, track, car_id) DO UPDATE SET
                set_at = CASE WHEN excluded.lap_ms < best_laps.lap_ms THEN excluded.set_at ELSE best_laps.set_at END,
                lap_ms = MIN(excluded.lap_ms, best_laps.lap_ms)
        """, (row["username"], mode, track, car, lap, _now().isoformat()))
        best = conn.execute("SELECT lap_ms FROM best_laps WHERE username = ? COLLATE NOCASE AND mode = ? AND track = ? "
                            "AND car_id = ?", (row["username"], mode, track, car)).fetchone()["lap_ms"]
        conn.commit()
        return {"ok": True, "bestMs": best, "submittedMs": lap}
    finally:
        conn.close()


def db_leaderboard(mode: str, track, page: int, page_size: int) -> dict:
    """Without a track: the Glicko-2 rating ladder for the mode. With a track: each account's best lap there."""
    offset = (page - 1) * page_size
    conn = get_db()
    try:
        if track is None:
            total = conn.execute("SELECT COUNT(*) AS n FROM mp_ratings WHERE mode = ?", (mode,)).fetchone()["n"]
            rows = conn.execute("SELECT username, rating, rd, races FROM mp_ratings WHERE mode = ? "
                                "ORDER BY rating DESC, username COLLATE NOCASE ASC LIMIT ? OFFSET ?",
                                (mode, page_size, offset)).fetchall()
            entries = [{"rank": offset + i + 1, "username": r["username"], "rating": round(r["rating"]),
                        "rd": round(r["rd"]), "races": r["races"]} for i, r in enumerate(rows)]
            kind = "rating"
        else:
            total = conn.execute("SELECT COUNT(*) AS n FROM (SELECT username FROM best_laps WHERE mode = ? AND track = ? "
                                 "GROUP BY username)", (mode, track)).fetchone()["n"]
            rows = conn.execute("SELECT username, MIN(lap_ms) AS lap_ms FROM best_laps WHERE mode = ? AND track = ? "
                                "GROUP BY username ORDER BY lap_ms ASC, username COLLATE NOCASE ASC LIMIT ? OFFSET ?",
                                (mode, track, page_size, offset)).fetchall()
            entries = [{"rank": offset + i + 1, "username": r["username"], "lapMs": r["lap_ms"]}
                       for i, r in enumerate(rows)]
            kind = "best_laps"
    finally:
        conn.close()
    return {"ok": True, "kind": kind, "mode": mode, "track": track, "page": page, "pageSize": page_size,
            "total": total, "entries": entries}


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


def car_unlock_wins() -> tuple:
    """Career wins each car needs before it can be bought (data/cars.json "unlockWins", 0 when absent)."""
    return tuple(c.get("unlockWins", 0) for c in sorted(load_data("cars")["cars"], key=lambda c: c["id"]))


def limit_car_unlocks(old_mask: int, req_mask: int, wins: int) -> int:
    """req_mask without the NEW car bits whose win requirement the account has not met (cars already owned stay owned)."""
    mask = req_mask
    for i, need in enumerate(car_unlock_wins()):
        if (mask >> i) & 1 and not (old_mask >> i) & 1 and wins < need:
            mask &= ~(1 << i)
    return mask


def purchase_cost(old_mask: int, new_mask: int, prices) -> int:
    """Total price of the unlock bits that are set in new_mask but not in old_mask."""
    return sum(price for i, price in enumerate(prices)
               if (new_mask >> i) & 1 and not (old_mask >> i) & 1)


# ----------------------------------------------------------------------------
#  Garage: upgrades and liveries (plan D13). The same rule as the unlock masks: the client sends the state it wants, the
#  server prices the difference from data/cars.json and data/economy.json, and refuses what is not allowed.
# ----------------------------------------------------------------------------
UPGRADE_PARTS = ("tyres", "brakes", "aero", "engine")
UPGRADE_MAX_LEVEL = 3
LIVERIES_PER_CAR = 4


def car_defs() -> list:
    return sorted(load_data("cars")["cars"], key=lambda c: c["id"])


def garage_car_count() -> int:
    return len(car_defs())


def parse_int_list(text, count: int, hi: int):
    """A comma separated list of `count` ints in [0, hi]. Empty or malformed text gives all zeros."""
    if isinstance(text, str) and text:
        try:
            vals = [int(x) for x in text.split(",")]
        except ValueError:
            vals = []
        if len(vals) == count and all(0 <= v <= hi for v in vals):
            return vals
    return [0] * count


def clean_int_list(value, count: int, hi: int):
    """A client's list of `count` real ints in [0, hi], or None when it is not one."""
    if not isinstance(value, list) or len(value) != count:
        return None
    if any(isinstance(v, bool) or not isinstance(v, int) or v < 0 or v > hi for v in value):
        return None
    return list(value)


def upgrade_cost(old, new) -> int:
    """Coins to take the four-parts-per-car level list `old` to `new` (levels only count upward)."""
    prices = economy()["upgradePrices"]
    total = 0
    for i, (a, b) in enumerate(zip(old, new)):
        part = UPGRADE_PARTS[i % len(UPGRADE_PARTS)]
        for level in range(a + 1, b + 1):
            total += prices[part][level - 1]
    return total


def factory_livery_mask() -> int:
    return sum(1 << (car * LIVERIES_PER_CAR) for car in range(garage_car_count()))


def livery_mask_limit() -> int:
    return (1 << (garage_car_count() * LIVERIES_PER_CAR)) - 1


def livery_cost(old_mask: int, new_mask: int) -> int:
    cars = car_defs()
    total = 0
    for car in cars:
        for idx in range(LIVERIES_PER_CAR):
            bit = car["id"] * LIVERIES_PER_CAR + idx
            if (new_mask >> bit) & 1 and not (old_mask >> bit) & 1:
                total += car["liveries"][idx]["price"]
    return total


def sanitize_garage(row, data: dict, owned_cars: int, wins: int):
    """What the client may have, as (levels, liveries mask, equipped liveries), all upward-only and legal.

    Upgrades: levels never go down, stay within 0..3, and only exist on owned cars. Liveries: a bit that is new needs
    an owned car and, for the unlock-by-wins ones, enough career wins; unknown bits are dropped; factory paint is
    always owned. The equipped livery of each car must be owned. Prices are not checked here: save_profile adds them up
    and refuses the whole garage change when the coins do not cover it.
    """
    cars = garage_car_count()
    old_levels = parse_int_list(row["car_upgrades"], cars * len(UPGRADE_PARTS), UPGRADE_MAX_LEVEL)
    req = clean_int_list(data.get("carUpgrades"), cars * len(UPGRADE_PARTS), UPGRADE_MAX_LEVEL)
    levels = list(old_levels)
    if req is not None:
        for i, lv in enumerate(req):
            car = i // len(UPGRADE_PARTS)
            if lv > old_levels[i] and (owned_cars >> car) & 1:
                levels[i] = lv

    old_mask = (row["owned_liveries"] | factory_livery_mask()) & livery_mask_limit()
    req_mask = as_int(data.get("ownedLiveries"), 0, 0xFFFFFFFFFFFFFFFF, old_mask)
    mask = old_mask
    for car in car_defs():
        for idx in range(LIVERIES_PER_CAR):
            bit = car["id"] * LIVERIES_PER_CAR + idx
            if (req_mask >> bit) & 1 and not (old_mask >> bit) & 1:
                livery = car["liveries"][idx]
                if (owned_cars >> car["id"]) & 1 and wins >= livery["unlockWins"]:
                    mask |= 1 << bit

    old_equipped = parse_int_list(row["car_liveries"], cars, LIVERIES_PER_CAR - 1)
    req_equipped = clean_int_list(data.get("carLiveries"), cars, LIVERIES_PER_CAR - 1)
    equipped = list(old_equipped)
    if req_equipped is not None:
        for car, idx in enumerate(req_equipped):
            if (mask >> (car * LIVERIES_PER_CAR + idx)) & 1:
                equipped[car] = idx
    return old_levels, levels, old_mask, mask, old_equipped, equipped


def garage_fields(row) -> dict:
    """The garage part of a login or save response."""
    cars = garage_car_count()
    return {
        "carUpgrades": parse_int_list(row["car_upgrades"], cars * len(UPGRADE_PARTS), UPGRADE_MAX_LEVEL),
        "ownedLiveries": (row["owned_liveries"] | factory_livery_mask()) & livery_mask_limit(),
        "carLiveries": parse_int_list(row["car_liveries"], cars, LIVERIES_PER_CAR - 1),
    }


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


# ----------------------------------------------------------------------------
#  Achievement progress (plans D10, D15). Definitions come from data/achievements.json. races, wins and podiums are the
#  account's validated counters; every stat grows by at most one per accepted race record, and only when the
#  race's own facts allow it (a win-type stat needs first place). A client's claimed totals are never read.
# ----------------------------------------------------------------------------
_CORE_STATS = {"races": "races_completed", "wins": "wins", "podiums": "podiums"}


def race_stat_increments(position: int, rr: dict) -> dict:
    """The achievement stats one accepted race adds, from its placing and the record's context fields."""
    if not 1 <= position < 99:        # 99 is as_int's fallback for a missing or bad placing
        return {}
    weather = rr.get("weather") if isinstance(rr.get("weather"), str) else ""
    mode = rr.get("mode") if isinstance(rr.get("mode"), str) else ""
    win = position == 1
    inc = {
        "races": 1, "wins": 1 if win else 0, "podiums": 1 if position <= 3 else 0,
        "cleanRaces": 1 if as_int(rr.get("crashes"), 0, 1_000_000, 1) == 0 else 0,   # a missing count is not "clean"
        "rainFinishes": 1 if weather == "rain" else 0,
        "fogFinishes": 1 if weather == "fog" else 0,
        "timeTrialFinishes": 1 if mode == "timeTrial" else 0,
        "eliminationWins": 1 if win and mode == "elimination" else 0,
        "proWins": 1 if win and rr.get("tier") == "pro" else 0,
        "dailyCompleted": 1 if rr.get("daily") is True else 0,
    }
    return {k: v for k, v in inc.items() if v}


def _bump_achievement_stats(conn, username: str, inc: dict):
    for stat, n in inc.items():
        conn.execute("INSERT INTO achievement_stats (username, stat, value) VALUES (?, ?, ?) "
                     "ON CONFLICT (username, stat) DO UPDATE SET value = value + excluded.value", (username, stat, n))


def achievement_progress(conn, row) -> list:
    """Every definition with the account's server-held progress, target and unlocked flag."""
    extra = {r["stat"]: r["value"] for r in conn.execute(
        "SELECT stat, value FROM achievement_stats WHERE username = ? COLLATE NOCASE", (row["username"],))}
    out = []
    for d in load_data("achievements")["achievements"]:
        stat = d["stat"]
        value = extra.get(stat, 0)
        if stat in _CORE_STATS:        # accounts from before this table keep the counters they already earned
            value = max(value, row[_CORE_STATS[stat]])
        out.append({"id": d["id"], "stat": stat, "progress": min(value, d["target"]), "target": d["target"],
                    "unlocked": value >= d["target"]})
    return out


def db_achievements(token: str) -> dict:
    conn = get_db()
    try:
        row = authenticate_token(conn, token)
        if row is None:
            return {"ok": False, "error": "Unauthorized"}
        return {"ok": True, "achievements": achievement_progress(conn, row)}
    finally:
        conn.close()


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
        mp = None
        if has_race and isinstance(rr.get("raceId"), str) and rr.get("raceId"):
            # A multiplayer race: the placing and payout are the server's own, stored when the race ended (plan M5).
            # The client's position and coins are ignored. An unknown, foreign or already claimed race is not accepted.
            mp = claim_multiplayer_result(conn, rr["raceId"][:32], row["username"])
            if mp is None:
                has_race = False
        if has_race and mp is None:
            position = as_int(rr.get("position"), 1, 99, 99)
            ceiling = race_reward_ceiling(position, row)
            if ceiling == 0:
                has_race = False     # claimed too soon after the previous race: nothing about it is accepted (no coins, stats or history)
        elif mp is not None:
            position, ceiling = mp["position"], mp["payout"]
        else:
            position, ceiling = 0, 0

        req_oc = as_int(data.get("ownedCars"), 0, 0xFFFFFFFF, row["owned_cars"]) | 1
        req_oc = limit_car_unlocks(row["owned_cars"], req_oc, row["wins"])
        req_oe = as_int(data.get("ownedEngines"), 0, 0xFFFFFFFF, row["owned_engines"]) | 1
        cost = (purchase_cost(row["owned_cars"], req_oc, car_prices())
                + purchase_cost(row["owned_engines"], req_oe, engine_prices()))

        # Garage (plan D13): upgrades and liveries are priced from the data files like the unlocks. They are judged
        # against the cars that will be owned if the unlocks go through.
        wins_now = row["wins"]
        old_lv, req_lv, old_ol, req_ol, old_eq, req_eq = sanitize_garage(row, data, req_oc, wins_now)
        cost += upgrade_cost(old_lv, req_lv) + livery_cost(old_ol, req_ol)

        # Server-side accounting: coins can only rise by a bounded race reward and
        # fall by the price of what was newly unlocked. Never trust the client total.
        budget = row["coins"] + ceiling
        if cost > budget:
            # Can't afford the claimed unlocks, upgrades and liveries: keep all the old ones.
            oc, oe, cost = row["owned_cars"], row["owned_engines"], 0
            lv, ol, eq = old_lv, old_ol, old_eq
        else:
            oc, oe = req_oc, req_oe
            lv, ol, eq = req_lv, req_ol, req_eq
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
                wins = ?, podiums = ?, races_completed = ?,
                car_upgrades = ?, owned_liveries = ?, car_liveries = ?
            WHERE id = ?
        """, (coins, oc, oe, sc, se, wins, podiums, races,
              ",".join(str(v) for v in lv), ol, ",".join(str(v) for v in eq), row["id"]))

        if has_race:
            now = _now().isoformat()      # the same clock the rate limit reads
            conn.execute("""
                INSERT INTO race_history (username, position, coins_earned, car_id, engine_id, played_at)
                VALUES (?, ?, ?, ?, ?, ?)
            """, (row["username"], position,
                  ceiling if mp is not None else max(0, min(as_int(rr.get("coinsEarned"), 0, 2_000_000_000, 0), ceiling)),
                  mp["car_id"] if mp is not None else as_int(rr.get("carId"), 0, 31, sc),
                  as_int(rr.get("engineId"), 0, 31, se), now))
            _bump_achievement_stats(conn, row["username"], race_stat_increments(position, rr))
        conn.commit()
        return {"ok": True}
    finally:
        conn.close()


# ----------------------------------------------------------------------------
#  Glicko-2 ratings (plan M8). Multiplayer only; the rating update uses the server's finishing order.
#  Reference: Glickman (2013), http://www.glicko.net/glicko/glicko2.pdf
# ----------------------------------------------------------------------------
GLICKO_DEFAULT_RATING = 1500.0
GLICKO_DEFAULT_RD = 350.0
GLICKO_DEFAULT_VOL = 0.06
GLICKO_TAU = 0.5                 # system constant: how fast volatility may change (0.3 to 1.2 is the usual range)
GLICKO_SCALE = 173.7178          # Glicko-2 scale factor
_GLICKO_EPS = 1e-6


def _glicko_g(phi: float) -> float:
    return 1.0 / math.sqrt(1.0 + 3.0 * phi * phi / (math.pi * math.pi))


def _glicko_e(mu: float, mu_j: float, phi_j: float) -> float:
    return 1.0 / (1.0 + math.exp(-_glicko_g(phi_j) * (mu - mu_j)))


def glicko_update(rating: float, rd: float, volatility: float, results) -> tuple:
    """One rating period. `results` is a list of (opponent_rating, opponent_rd, score) with score 1, 0.5 or 0.
    Returns the new (rating, rd, volatility). An empty list only grows the RD (time passed without games)."""
    mu = (rating - GLICKO_DEFAULT_RATING) / GLICKO_SCALE
    phi = rd / GLICKO_SCALE
    if not results:
        phi_star = math.sqrt(phi * phi + volatility * volatility)
        return GLICKO_DEFAULT_RATING + GLICKO_SCALE * mu, GLICKO_SCALE * phi_star, volatility

    v_inv = 0.0
    delta_sum = 0.0
    for opp_rating, opp_rd, score in results:
        mu_j = (opp_rating - GLICKO_DEFAULT_RATING) / GLICKO_SCALE
        phi_j = opp_rd / GLICKO_SCALE
        g = _glicko_g(phi_j)
        e = _glicko_e(mu, mu_j, phi_j)
        v_inv += g * g * e * (1.0 - e)
        delta_sum += g * (score - e)
    v = 1.0 / v_inv
    delta = v * delta_sum

    # Step 5: find the new volatility with the Illinois method (Glickman's algorithm).
    a = math.log(volatility * volatility)

    def f(x: float) -> float:
        ex = math.exp(x)
        num = ex * (delta * delta - phi * phi - v - ex)
        den = 2.0 * (phi * phi + v + ex) ** 2
        return num / den - (x - a) / (GLICKO_TAU * GLICKO_TAU)

    big_a = a
    if delta * delta > phi * phi + v:
        big_b = math.log(delta * delta - phi * phi - v)
    else:
        k = 1
        while f(a - k * GLICKO_TAU) < 0:
            k += 1
        big_b = a - k * GLICKO_TAU
    f_a, f_b = f(big_a), f(big_b)
    while abs(big_b - big_a) > _GLICKO_EPS:
        big_c = big_a + (big_a - big_b) * f_a / (f_b - f_a)
        f_c = f(big_c)
        if f_c * f_b <= 0:
            big_a, f_a = big_b, f_b
        else:
            f_a = f_a / 2.0
        big_b, f_b = big_c, f_c
    new_volatility = math.exp(big_a / 2.0)

    phi_star = math.sqrt(phi * phi + new_volatility * new_volatility)
    new_phi = 1.0 / math.sqrt(1.0 / (phi_star * phi_star) + 1.0 / v)
    new_mu = mu + new_phi * new_phi * delta_sum
    return GLICKO_DEFAULT_RATING + GLICKO_SCALE * new_mu, GLICKO_SCALE * new_phi, new_volatility


def rate_race(entries: list) -> dict:
    """Pairwise scoring for one finished race. `entries` is a list of dicts with keys
    'key' (any hashable), 'position' (1 = winner), 'rating', 'rd', 'volatility'. Every pair of entries is one game:
    the better finisher scores 1, the worse 0. Returns {key: (rating, rd, volatility)} for every entry.
    All opponents use their ratings from before the race, so the order of entries does not matter."""
    out = {}
    for me in entries:
        results = []
        for other in entries:
            if other is me:
                continue
            if me["position"] < other["position"]:
                score = 1.0
            elif me["position"] > other["position"]:
                score = 0.0
            else:
                score = 0.5
            results.append((other["rating"], other["rd"], score))
        out[me["key"]] = glicko_update(me["rating"], me["rd"], me["volatility"], results)
    return out


# ============================================================================
#  2. RFC-6455 BROWSER WEBSOCKET FRAME HELPERS & MULTIPLAYER ROOM MANAGER
# ============================================================================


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
    data = await reader.readexactly(length)
    if masked and mask_key and length:
        # XOR the whole payload at once. A per-byte Python loop here was the hottest code in the relay (plan M10).
        keystream = (mask_key * (length // 4 + 1))[:length]
        data = (int.from_bytes(data, "big") ^ int.from_bytes(keystream, "big")).to_bytes(length, "big")
    else:
        data = bytes(data)
    if opcode == 0x8:  # Close
        return None
    if opcode == 0x9:  # Ping
        return ("PING", bytes(data))
    if opcode == 0x1:  # Text
        return ("TEXT", data.decode("utf-8", errors="ignore"))
    return ("OTHER", bytes(data))


# ----------------------------------------------------------------------------
#  Multiplayer rooms (plans M4 to M8)
#  Racer ids are 0 (the host, until it migrates) to 7. Spectators use ids 100 to 103.
#  Reconnects: a member whose socket drops keeps its seat for RECONNECT_GRACE_SECONDS. Its car is ghosted
#  (WS_PEER_STATE connected=false) and it can come back with the resume token it was given (WS_RESUME_ROOM).
#  Race authority: the server picks the seed and the start time, measures each finish with its own clock, and
#  sends the results. Rewards and ratings come only from those results.
# ----------------------------------------------------------------------------
RECONNECT_GRACE_SECONDS = 15.0
RACERS_MAX = 8
SPECTATOR_IDS = (100, 101, 102, 103)
ROOM_MODES = ("classic", "timeTrial", "elimination")
FINISH_Z = 48000                 # finishLineZ in src/engine/GameEngine.h and totalTrackZ in web/index.html
COUNTDOWN_SECONDS = 3.5
RACE_MAX_SECONDS = 1800          # a race nobody finishes is ended after this long (checked by race_sweep_loop)
READY_CHECK_RANGE = (5.0, 120.0)
CHAT_MAX_CHARS = 200
CHAT_PER_MINUTE = 20
WALL = time.time                 # epoch seconds; tests replace this with a fake clock
CHAT_LIMITER = TokenBuckets(per_minute=CHAT_PER_MINUTE)
BEST_LAP_LIMITER = TokenBuckets(per_minute=30)

WS_ROOMS = {}        # roomId -> room dict (see new_ws_room)
WS_CLIENTS = set()   # all connected browser WS writers
WS_CLIENT_ROOM = {}  # writer -> (roomId, peerId)


def region_name() -> str:
    return os.environ.get("APEX_REGION", "global")[:16] or "global"


def as_float(value, lo: float, hi: float, default: float) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)) or value != value or value < lo or value > hi:
        return default
    return float(value)


def epoch_ms(seconds: float) -> int:
    return int(round(seconds * 1000))


def min_finish_ms() -> int:
    """Quickest legal lap: the fastest car at the telemetry tolerance covering FINISH_Z (same formula as S9)."""
    return int(math.ceil(FINISH_Z / max_world_units_per_second(max_car_speed_kmh() * SPEED_TOLERANCE) * 1000))


def new_member(writer, name: str, car: int, role: str, username=None, ready: bool = False) -> dict:
    return {"writer": writer, "name": name, "car": car, "ready": ready, "role": role, "username": username,
            "connected": True, "resume_hash": "", "grace_gen": 0, "strikes": 0, "last_strike": -1e9, "telem": None}


def new_ws_room(password_hash: str, name: str, theme: int, tod: int, mode: str, difficulty: int) -> dict:
    return {"password": password_hash, "name": name, "theme": theme, "tod": tod, "mode": mode,
            "difficulty": difficulty, "host": 0, "members": {}, "bans": set(), "race": None, "ready_check": None}


def issue_resume_token(member: dict) -> str:
    token = secrets.token_urlsafe(24)
    member["resume_hash"] = hash_token(token)      # only the hash is kept, like account session tokens
    return token


def room_racers(room: dict) -> list:
    return [pid for pid, m in room["members"].items() if m["role"] == "player"]


def roster_of(room: dict) -> list:
    return [{"id": pid, "name": m["name"], "car": m["car"], "ready": m["ready"], "role": m["role"],
             "connected": m["connected"]} for pid, m in room["members"].items()]


WS_MAX_BACKLOG = 1 << 20      # bytes a browser may fall behind before it is dropped (a slow reader must not stall the room)


async def ws_fanout(writers: list, obj: dict):
    """Sends one message to many sockets. The JSON and the frame are built once, and no send waits on a slow reader:
    a socket more than WS_MAX_BACKLOG behind is dropped, the way a dead socket is."""
    if not writers:
        return
    frame = ws_encode_text(json.dumps(obj, separators=(",", ":")))
    for w in writers:
        try:
            w.write(frame)
            transport = getattr(w, "transport", None)
            if transport is not None and transport.get_write_buffer_size() > WS_MAX_BACKLOG:
                log_event("slow_client_dropped", level=logging.WARNING)
                transport.abort()
        except Exception:
            pass


async def room_send(room: dict, obj: dict, exclude=None):
    # A ghost (writer None) has no socket to write to.
    await ws_fanout([m["writer"] for pid, m in list(room["members"].items())
                     if pid != exclude and m["writer"] is not None], obj)


def all_connected_racers_ready(room: dict) -> bool:
    racers = [m for m in room["members"].values() if m["role"] == "player" and m["connected"]]
    return bool(racers) and all(m["ready"] for m in racers)


async def username_for(token):
    """Account behind a session token, or None for guests and for tokens that are not valid."""
    if not isinstance(token, str) or not token:
        return None
    return await asyncio.to_thread(db_username_for_token, token)


def ws_room_entry(rid: str, room: dict) -> dict:
    """What the public lobby may show: counts, the track and the lock. No identities and never the password hash."""
    racers = len(room_racers(room))
    return {"roomId": rid, "name": room.get("name") or rid, "players": racers, "max": RACERS_MAX,
            "spectators": len(room["members"]) - racers, "track": room["theme"], "locked": bool(room["password"]),
            "protected": bool(room["password"]), "region": region_name()}


def public_room_list() -> list:
    rooms = []
    for rid, room in WS_ROOMS.items():
        host = room["members"].get(room["host"])
        if host is not None and host["connected"]:
            rooms.append(ws_room_entry(rid, room))
    for rid, r in ROOMS.items():                      # desktop rooms (relay); the beacon holds only public fields
        if rid in WS_ROOMS or r.get("writer") is None:
            continue
        beacon = r.get("beacon") or {}
        locked = bool(beacon.get("protected"))
        rooms.append({"roomId": rid, "name": rid, "players": as_int(beacon.get("players"), 0, RACERS_MAX, 1),
                      "max": RACERS_MAX, "spectators": 0, "track": as_int(beacon.get("track"), 0, 31, 0),
                      "locked": locked, "protected": locked, "region": region_name()})
    return rooms


async def send_room_snapshot(writer):
    """One copy of the room list to a single connection (a lobby subscriber, or a player who has just joined)."""
    await ws_fanout([writer], {"type": "WS_ROOM_LIST", "rooms": public_room_list()})


async def broadcast_ws_room_list():
    """The lobby list goes to connections that are not in a room. Players in a room do not need it, and sending it to
    them makes the cost grow with rooms times connections."""
    lobby = [w for w in WS_CLIENTS if w not in WS_CLIENT_ROOM]
    await ws_fanout(lobby, {"type": "WS_ROOM_LIST", "rooms": public_room_list()})


async def remove_ws_member(rid: str, room: dict, pid: int, reason: str = "left"):
    member = room["members"].pop(pid, None)
    if member is None:
        return
    if member["writer"] is not None and WS_CLIENT_ROOM.get(member["writer"]) == (rid, pid):
        WS_CLIENT_ROOM.pop(member["writer"], None)
    if not room["members"]:
        if WS_ROOMS.get(rid) is room:
            WS_ROOMS.pop(rid, None)
        log_event("room_closed", room=rid)
        await broadcast_ws_room_list()
        return
    await room_send(room, {"type": "WS_PEER_LEFT", "id": pid, "name": member["name"], "reason": reason})
    if pid == room["host"]:
        connected = [p for p, m in room["members"].items() if m["connected"]]
        room["host"] = min(connected or list(room["members"]))
        log_event("host_migrated", room=rid, host=room["host"])
        await room_send(room, {"type": "WS_HOST_CHANGED", "id": room["host"]})
    await finish_race_if_done(rid, room)
    await broadcast_ws_room_list()


async def hold_ws_member(rid: str, room: dict, pid: int):
    member = room["members"][pid]
    member["writer"] = None
    member["connected"] = False
    member["grace_gen"] += 1
    await room_send(room, {"type": "WS_PEER_STATE", "id": pid, "connected": False,
                           "graceSeconds": RECONNECT_GRACE_SECONDS})
    log_event("member_ghosted", room=rid, peer=pid, grace_s=RECONNECT_GRACE_SECONDS)
    asyncio.get_running_loop().create_task(_grace_expiry(rid, room, pid, member["grace_gen"]))
    await broadcast_ws_room_list()


async def _grace_expiry(rid: str, room: dict, pid: int, gen: int):
    await asyncio.sleep(RECONNECT_GRACE_SECONDS)
    member = room["members"].get(pid)
    if member is None or member["connected"] or member["grace_gen"] != gen or WS_ROOMS.get(rid) is not room:
        return                                       # came back, or the room has gone
    log_event("reconnect_expired", room=rid, peer=pid)
    try:
        await remove_ws_member(rid, room, pid, reason="timeout")
    except Exception as exc:                         # a failed send must not leave the task dangling
        log_event("grace_expiry_failed", level=logging.ERROR, error=type(exc).__name__)


async def cleanup_ws_client(writer, hold: bool = False):
    """Forget a browser socket. With hold=True (the socket dropped) the seat is kept for the grace period."""
    WS_CLIENTS.discard(writer)
    info = WS_CLIENT_ROOM.pop(writer, None)
    if info:
        rid, pid = info
        room = WS_ROOMS.get(rid)
        member = room["members"].get(pid) if room else None
        if member is not None and member["writer"] is writer:
            if hold and any(p != pid for p in room["members"]):
                await hold_ws_member(rid, room, pid)
                return
            await remove_ws_member(rid, room, pid, reason="left")
    await broadcast_ws_room_list()


# ---- race authority (M5) ---------------------------------------------------
async def start_ws_race(rid: str, room: dict, duration: float):
    now = WALL()
    racers = room_racers(room)
    race = {
        "id": secrets.token_hex(8),
        "seed": secrets.randbelow(2 ** 31 - 1) + 1,          # the server picks the seed
        "start_at": now + duration,
        "started": now,
        "racers": set(racers),
        "names": {p: room["members"][p]["name"] for p in racers},
        "usernames": {p: room["members"][p]["username"] for p in racers},
        "cars": {p: room["members"][p]["car"] for p in racers},
        "progress": {},
        "finish": {},
        "done": False,
    }
    room["race"] = race
    room["ready_check"] = None
    log_event("race_start", room=rid, race=race["id"], racers=len(racers))
    await room_send(room, {"type": "WS_COUNTDOWN", "duration": duration, "raceId": race["id"],
                           "seed": race["seed"], "serverTime": epoch_ms(now),
                           "startAt": epoch_ms(race["start_at"]), "theme": room["theme"], "tod": room["tod"],
                           "mode": room["mode"]})


async def record_progress(rid: str, room: dict, pid: int, obj: dict):
    race = room.get("race")
    if race is None or race["done"] or pid not in race["racers"]:
        return
    now = WALL()
    if now < race["start_at"] - 0.25:                     # a claim before the green light is not progress
        return
    z = float(obj["z"])
    race["progress"][pid] = max(race["progress"].get(pid, 0.0), z)
    if z >= FINISH_Z and pid not in race["finish"]:
        elapsed_ms = (now - race["start_at"]) * 1000.0
        if elapsed_ms < min_finish_ms():
            log_event("cheat_flag", level=logging.WARNING, room=rid, peer=pid, reason="finish_too_fast")
            return
        race["finish"][pid] = elapsed_ms                  # the server's own clock decides the finish order
        await room_send(room, {"type": "WS_FINISH", "id": pid, "timeMs": round(elapsed_ms)})
    await finish_race_if_done(rid, room)


async def finish_race_if_done(rid: str, room: dict):
    race = room.get("race")
    if race is None or race["done"]:
        return
    pending = [p for p in race["racers"] if p in room["members"] and p not in race["finish"]]
    if pending and WALL() - race["started"] < RACE_MAX_SECONDS:
        return
    await end_race(rid, room)


def mp_payout(position: int, mode: str, difficulty: int, eco: dict) -> int:
    """Server-side payout for a multiplayer placing: the same table and multipliers as the economy file."""
    pays = eco["basePayouts"]
    base = pays[position - 1] if 1 <= position <= len(pays) else eco["defaultPayout"]
    mults = eco["difficultyMultipliers"]
    diff = mults[difficulty] if 0 <= difficulty < len(mults) else mults[0]
    mode_mult = eco.get("modeMultipliers", {}).get(mode, 1.0)
    return max(1, math.ceil((base + eco["cleanRaceBonus"]) * diff * eco["multiplayerMultiplier"] * mode_mult))


def record_multiplayer_race(race_id: str, mode: str, track: int, difficulty: int, entries: list):
    """Stores each account's placing and payout (claimed later by db_save_profile) and updates Glicko-2 ratings.
    Each entry: key, username (or None for a guest), position, car, rating inputs come from the database."""
    eco = economy()
    conn = get_db()
    try:
        now = _now().isoformat()
        accounts = [e for e in entries if e["username"]]
        for e in accounts:
            e["payout"] = mp_payout(e["position"], mode, difficulty, eco)
            conn.execute("INSERT OR IGNORE INTO mp_results (race_id, username, position, payout, mode, track, car_id, "
                         "claimed, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, 0, ?)",
                         (race_id, e["username"], e["position"], e["payout"], mode, track, e["car"], now))
        if len(entries) >= 2 and accounts:
            inputs = []
            for e in entries:
                row = None
                if e["username"]:
                    row = conn.execute("SELECT rating, rd, volatility FROM mp_ratings WHERE username = ? COLLATE NOCASE "
                                       "AND mode = ?", (e["username"], mode)).fetchone()
                rating, rd, vol = ((row["rating"], row["rd"], row["volatility"]) if row
                                   else (GLICKO_DEFAULT_RATING, GLICKO_DEFAULT_RD, GLICKO_DEFAULT_VOL))
                inputs.append({"key": e["key"], "position": e["position"], "rating": rating, "rd": rd,
                               "volatility": vol})
            updated = rate_race(inputs)                    # every opponent is read before the race, not after
            for e in accounts:
                r, rd, vol = updated[e["key"]]
                conn.execute("INSERT INTO mp_ratings (username, mode, rating, rd, volatility, races, updated_at) "
                             "VALUES (?, ?, ?, ?, ?, 1, ?) ON CONFLICT(username, mode) DO UPDATE SET "
                             "rating = excluded.rating, rd = excluded.rd, volatility = excluded.volatility, "
                             "races = mp_ratings.races + 1, updated_at = excluded.updated_at",
                             (e["username"], mode, r, rd, vol, now))
        conn.commit()
    finally:
        conn.close()


async def end_race(rid: str, room: dict):
    race = room["race"]
    race["done"] = True
    room["race"] = None
    finished = sorted(race["finish"], key=lambda p: (race["finish"][p], p))
    dnf = sorted((p for p in race["racers"] if p not in race["finish"]),
                 key=lambda p: (-race["progress"].get(p, 0.0), p))
    results, entries = [], []
    for place, pid in enumerate(finished + dnf, start=1):
        results.append({"id": pid, "name": race["names"][pid], "position": place,
                        "timeMs": round(race["finish"][pid]) if pid in race["finish"] else None})
        entries.append({"key": pid, "username": race["usernames"][pid], "position": place, "car": race["cars"][pid]})
    log_event("race_end", room=rid, race=race["id"], finishers=len(finished), racers=len(race["racers"]))
    await room_send(room, {"type": "WS_RACE_RESULT", "raceId": race["id"], "mode": room["mode"],
                           "track": room["theme"], "results": results})
    try:
        await asyncio.to_thread(record_multiplayer_race, race["id"], room["mode"], room["theme"],
                                room["difficulty"], entries)
    except Exception as exc:
        log_event("race_record_failed", level=logging.ERROR, race=race["id"], error=type(exc).__name__)


async def race_sweep_loop(interval: float = 5.0):
    """Ends races that are stuck (for example, a racer who stays connected but never finishes)."""
    while True:
        await asyncio.sleep(interval)
        for rid, room in list(WS_ROOMS.items()):
            try:
                await finish_race_if_done(rid, room)
            except Exception as exc:
                log_event("race_sweep_failed", level=logging.ERROR, error=type(exc).__name__)


# ---- lobby (M6) --------------------------------------------------------------
def clean_chat_text(text) -> str:
    """Plain text only: control characters become spaces and the text is cut to CHAT_MAX_CHARS. The web client must
    still escape it before inserting it into the DOM (plan M6)."""
    if not isinstance(text, str):
        return ""
    return re.sub(r"[\x00-\x1f\x7f]", " ", text).strip()[:CHAT_MAX_CHARS]


async def handle_ws_message(writer, obj: dict):
    """Applies one browser message. Raises WsProtocolError to close the socket."""
    mtype = obj.get("type", "")
    if mtype == "WS_SUBSCRIBE_LOBBY":
        await send_room_snapshot(writer)
        return

    if mtype == "WS_PING":                                       # clock alignment (plan M5)
        t = obj.get("t") if isinstance(obj.get("t"), (int, float)) and not isinstance(obj.get("t"), bool) else None
        await ws_send_json(writer, {"type": "WS_PONG", "t": t, "serverTime": epoch_ms(WALL())})
        return

    if mtype == "WS_HOST_ROOM":
        if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
            await ws_send_json(writer, version_mismatch_reply("WS_", as_int(obj.get("v"), 0, 1000, 0)))
            return
        rid = as_str(obj.get("roomId"), 24, "APEX-101").upper() or "APEX-101"
        pwd = as_str(obj.get("password"), 28)
        name = as_str(obj.get("name"), 22, "HostDriver") or "HostDriver"
        car = as_int(obj.get("car"), 0, 31, 0)
        theme = as_int(obj.get("theme"), 0, 31, 0)
        tod = as_int(obj.get("tod"), 0, 31, 1)
        mode = obj.get("mode") if obj.get("mode") in ROOM_MODES else "classic"
        difficulty = as_int(obj.get("difficulty"), 0, 2, 0)
        display = as_str(obj.get("roomName"), 24) or rid
        username = await username_for(obj.get("token"))         # awaits happen before the checks below
        pw_hash = await asyncio.to_thread(hash_room_password, rid, pwd)
        existing = WS_ROOMS.get(rid)
        if existing is not None and existing["members"]:          # hosted, or held for its host during the grace period
            await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": f"Room '{rid}' is already hosted"})
            return
        await cleanup_ws_client(writer)
        host = new_member(writer, name, car, "player", username, ready=True)
        room = new_ws_room(pw_hash, display, theme, tod, mode, difficulty)
        room["members"][0] = host
        WS_ROOMS[rid] = room
        WS_CLIENT_ROOM[writer] = (rid, 0)
        WS_CLIENTS.add(writer)
        log_event("room_create", room=rid, protected=bool(pwd))
        await ws_send_json(writer, {"type": "WS_HOST_OK", "roomId": rid, "resumeToken": issue_resume_token(host)})
        await send_room_snapshot(writer)
        await broadcast_ws_room_list()
        return

    if mtype == "WS_JOIN_ROOM":
        if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
            await ws_send_json(writer, version_mismatch_reply("WS_", as_int(obj.get("v"), 0, 1000, 0)))
            return
        rid = as_str(obj.get("roomId"), 24, "APEX-101").upper() or "APEX-101"
        pwd = as_str(obj.get("password"), 28)
        name = as_str(obj.get("name"), 22, "Driver") or "Driver"
        car = as_int(obj.get("car"), 0, 31, 0)
        spectator = obj.get("spectator") is True
        username = await username_for(obj.get("token"))
        room = WS_ROOMS.get(rid)
        if not room:
            await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": f"Room '{rid}' does not exist"})
            return
        if not await asyncio.to_thread(room_password_ok, room["password"], rid, pwd):
            await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": "Incorrect Room Passkey"})
            return
        if username and username.lower() in room["bans"]:
            await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": "You are banned from this room"})
            return
        if spectator:
            free = [i for i in SPECTATOR_IDS if i not in room["members"]]
            if not free:
                await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": "No spectator slots left (4/4)"})
                return
            pid, role = free[0], "spectator"
        else:
            if len(room_racers(room)) >= RACERS_MAX:
                await ws_send_json(writer, {"type": "WS_AUTH_FAILED", "reason": "Room is full (8/8 drivers)"})
                return
            pid, role = next(i for i in range(0, RACERS_MAX) if i not in room["members"]), "player"
        await cleanup_ws_client(writer)
        member = new_member(writer, name, car, role, username)
        resume = issue_resume_token(member)
        room["members"][pid] = member
        WS_CLIENT_ROOM[writer] = (rid, pid)
        WS_CLIENTS.add(writer)
        log_event("room_join", room=rid, peer=pid, role=role)
        await ws_send_json(writer, {
            "type": "WS_WELCOME", "roomId": rid, "assignedId": pid, "role": role, "theme": room["theme"],
            "tod": room["tod"], "mode": room["mode"], "host": room["host"], "resumeToken": resume,
            "roster": roster_of(room)})
        await room_send(room, {"type": "WS_PEER_JOINED", "id": pid, "name": name, "car": car, "role": role},
                        exclude=pid)
        await send_room_snapshot(writer)
        await broadcast_ws_room_list()
        return

    if mtype == "WS_RESUME_ROOM":
        if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
            await ws_send_json(writer, version_mismatch_reply("WS_", as_int(obj.get("v"), 0, 1000, 0)))
            return
        rid = as_str(obj.get("roomId"), 24).upper()
        token = obj.get("resumeToken")
        room = WS_ROOMS.get(rid)
        match = None
        if room and isinstance(token, str) and token:
            want = hash_token(token)
            for pid, m in room["members"].items():
                if not m["connected"] and m["resume_hash"] and hmac.compare_digest(m["resume_hash"], want):
                    match = pid
                    break
        if match is None:
            await ws_send_json(writer, {"type": "WS_RESUME_FAILED", "reason": "Session expired: the seat was released"})
            return
        await cleanup_ws_client(writer)
        member = room["members"][match]
        member["writer"] = writer
        member["connected"] = True
        member["grace_gen"] += 1                          # cancels the pending expiry
        WS_CLIENT_ROOM[writer] = (rid, match)
        WS_CLIENTS.add(writer)
        log_event("member_resumed", room=rid, peer=match)
        await ws_send_json(writer, {"type": "WS_RESUMED", "roomId": rid, "assignedId": match,
                                    "role": member["role"], "theme": room["theme"], "tod": room["tod"],
                                    "mode": room["mode"], "host": room["host"], "roster": roster_of(room)})
        await room_send(room, {"type": "WS_PEER_STATE", "id": match, "connected": True}, exclude=match)
        await broadcast_ws_room_list()
        return

    if mtype == "WS_LEAVE_ROOM":
        await cleanup_ws_client(writer)
        WS_CLIENTS.add(writer)
        return

    info = WS_CLIENT_ROOM.get(writer)
    if not info:
        return
    rid, pid = info
    room = WS_ROOMS.get(rid)
    member = room["members"].get(pid) if room else None
    if member is None or member["writer"] is not writer:
        return
    is_host = pid == room["host"]

    if mtype == "WS_READY" and member["role"] == "player":
        member["ready"] = bool(obj.get("ready", False))
        await room_send(room, {"type": "WS_READY", "id": pid, "ready": member["ready"]})
        if room["ready_check"] and room["race"] is None and all_connected_racers_ready(room):
            await start_ws_race(rid, room, COUNTDOWN_SECONDS)
        return

    if mtype == "WS_CAR_SYNC" and member["role"] == "player":
        member["car"] = as_int(obj.get("car"), 0, 31, 0)
        await room_send(room, {"type": "WS_CAR_SYNC", "id": pid, "car": member["car"]})
        return

    if mtype == "WS_TRACK_SYNC" and is_host:
        room["theme"] = as_int(obj.get("theme"), 0, 31, room["theme"])
        room["tod"] = as_int(obj.get("tod"), 0, 31, room["tod"])
        await room_send(room, {"type": "WS_TRACK_SYNC", "theme": room["theme"], "tod": room["tod"]})
        return

    if mtype == "WS_READY_CHECK" and is_host:
        seconds = as_float(obj.get("timeout"), READY_CHECK_RANGE[0], READY_CHECK_RANGE[1], 30.0)
        deadline = WALL() + seconds
        room["ready_check"] = {"deadline": deadline}
        for p, m in room["members"].items():
            m["ready"] = p == pid
        await room_send(room, {"type": "WS_READY_CHECK", "timeout": seconds, "deadline": epoch_ms(deadline)})
        for p, m in room["members"].items():
            await room_send(room, {"type": "WS_READY", "id": p, "ready": m["ready"]})
        return

    if mtype == "WS_START_RACE" and is_host:
        if room["race"] is not None:
            await ws_send_json(writer, {"type": "WS_RACE_REFUSED", "reason": "race_in_progress"})
            return
        rc = room["ready_check"]
        if rc and not all_connected_racers_ready(room) and WALL() < rc["deadline"]:
            await ws_send_json(writer, {"type": "WS_RACE_REFUSED", "reason": "not_everyone_ready",
                                        "deadline": epoch_ms(rc["deadline"])})
            return
        await start_ws_race(rid, room, as_float(obj.get("duration"), 0.0, 10.0, COUNTDOWN_SECONDS))
        return

    if mtype in ("WS_KICK", "WS_BAN") and is_host:
        target = as_int(obj.get("id"), 1, 999, -1)
        victim = room["members"].get(target)
        if victim is None or target == pid:
            return
        reason = "kicked"
        if mtype == "WS_BAN":
            if victim["username"]:
                room["bans"].add(victim["username"].lower())
                reason = "banned"
            else:
                await ws_send_json(writer, {"type": "WS_NOTICE", "reason": "guest_cannot_be_banned"})
        log_event("member_removed", room=rid, peer=target, reason=reason)
        if victim["writer"] is not None:
            await ws_send_json(victim["writer"], {"type": "WS_KICKED", "reason": reason})
            victim_writer = victim["writer"]
            victim["writer"] = None
            WS_CLIENT_ROOM.pop(victim_writer, None)
            victim_writer.close()
        await remove_ws_member(rid, room, target, reason=reason)
        return

    if mtype == "WS_CHAT":
        text = clean_chat_text(obj.get("text"))
        if not text:
            return
        ok, retry = CHAT_LIMITER.allow(f"chat:{rid}:{pid}:{id(writer)}")
        if not ok:
            await ws_send_json(writer, {"type": "WS_CHAT_REJECTED", "reason": "rate_limited", "retryAfter": retry})
            return
        await room_send(room, {"type": "WS_CHAT", "id": pid, "name": member["name"], "text": text})
        return

    if mtype == "WS_TELEM" and member["role"] == "player":
        obj = {**obj, "id": pid}                         # the server, not the client, says whose car this is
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
            return                                        # drop the packet
        await record_progress(rid, room, pid, obj)
        await room_send(room, obj, exclude=pid)
        return

    if mtype in ("WS_READY", "WS_CAR_SYNC", "WS_TRACK_SYNC", "WS_START_RACE", "WS_READY_CHECK", "WS_KICK", "WS_BAN"):
        return                                            # a spectator, or not the host: nothing to do


async def handle_browser_websocket(reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
    WS_CLIENTS.add(writer)
    await broadcast_ws_room_list()
    hold = True                                           # a dropped socket keeps its seat for the grace period
    try:
        while True:
            frame = await ws_read_frame(reader)
            if frame is None:
                break
            ftype, payload = frame
            if ftype == "PING":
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
            if isinstance(obj, dict):
                await handle_ws_message(writer, obj)
    except WsProtocolError as exc:
        hold = False                                      # a cheater's seat is not held
        try:
            writer.write(ws_close_frame(exc.code, exc.reason))
            await writer.drain()
        except Exception:
            pass
    except Exception:
        pass
    finally:
        await cleanup_ws_client(writer, hold=hold)


# ---- desktop clients in a browser room (plan M9 cross-play) ------------------------------------------
# A desktop client that sends AUTH for a room hosted by a browser is served as a room member. The room code writes
# WS frames to a bridge object, which turns each one into a desktop JSON line, and the desktop's lines become WS
# messages. Only joining is bridged: the desktop cannot host a browser room.
DESKTOP_LINE_TYPES = {
    "WS_WELCOME": "WELCOME", "WS_PEER_JOINED": "PEER_JOINED", "WS_PEER_LEFT": "PEER_LEFT", "WS_READY": "READY",
    "WS_CAR_SYNC": "CAR_SYNC", "WS_TRACK_SYNC": "TRACK_SYNC", "WS_COUNTDOWN": "COUNTDOWN_START", "WS_TELEM": "TELEM",
    "WS_CHAT": "CHAT", "WS_AUTH_FAILED": "AUTH_FAILED", "WS_RACE_RESULT": "RACE_RESULT", "WS_FINISH": "FINISH",
    # Plan M4 to M8 for desktop clients: reconnect, hosting, ready checks, kicks, the clock, results.
    "WS_HOST_OK": "HOST_OK", "WS_RESUMED": "RESUMED", "WS_RESUME_FAILED": "RESUME_FAILED", "WS_PEER_STATE": "PEER_STATE",
    "WS_HOST_CHANGED": "HOST_CHANGED", "WS_READY_CHECK": "READY_CHECK", "WS_RACE_REFUSED": "RACE_REFUSED",
    "WS_KICKED": "KICKED", "WS_PONG": "PONG", "WS_NOTICE": "NOTICE", "WS_CHAT_REJECTED": "CHAT_REJECTED",
}


def ws_frame_payload(frame: bytes) -> bytes:
    """The JSON payload of one server-to-client frame built by ws_encode_text."""
    n, start = frame[1] & 0x7F, 2
    if n == 126:
        n, start = struct.unpack("!H", frame[2:4])[0], 4
    elif n == 127:
        n, start = struct.unpack("!Q", frame[2:10])[0], 10
    return frame[start:start + n]


def ws_to_desktop(obj: dict):
    """The desktop line for one browser message, or None when the desktop does not use it."""
    mtype = obj.get("type", "")
    if mtype == "WS_ROOM_LIST":
        return None
    line = {k: v for k, v in obj.items() if k != "type"}
    line["type"] = DESKTOP_LINE_TYPES.get(mtype, mtype[3:] if mtype.startswith("WS_") else mtype)
    if mtype in ("WS_WELCOME", "WS_RESUMED"):
        line["peerId"], line["trackTheme"], line["timeOfDay"] = obj["assignedId"], obj["theme"], obj["tod"]
    if mtype == "WS_CHAT":
        line = {"type": "CHAT", "id": obj.get("id"), "sender": obj.get("name", ""), "text": obj.get("text", "")}
    return line


def desktop_to_ws(msg: dict):
    """The browser message for one desktop line, or None when it is not part of the room protocol."""
    t = msg.get("type", "")
    if t == "TELEM":
        return {"type": "WS_TELEM", "z": msg.get("z"), "x": msg.get("x"), "s": msg.get("s"),
                "c": msg.get("c", 0), "ft": msg.get("ft", 0), "fin": bool(msg.get("fin", False))}
    if t == "READY":
        return {"type": "WS_READY", "ready": bool(msg.get("ready", False))}
    if t == "CAR_SYNC":
        return {"type": "WS_CAR_SYNC", "car": msg.get("car", 0)}
    if t == "CHAT":
        return {"type": "WS_CHAT", "text": msg.get("text", "")}
    if t in ("LEAVE", "BYE"):
        return {"type": "WS_LEAVE_ROOM"}
    if t == "PING":
        return {"type": "WS_PING", "t": msg.get("t")}
    if t == "READY_CHECK":
        return {"type": "WS_READY_CHECK", "timeout": msg.get("timeout", 30)}
    if t == "START_RACE":
        return {"type": "WS_START_RACE", "duration": msg.get("duration", COUNTDOWN_SECONDS)}
    if t in ("KICK", "BAN"):
        return {"type": "WS_" + t, "id": msg.get("id")}
    if t == "TRACK_SYNC":
        return {"type": "WS_TRACK_SYNC", "theme": msg.get("trackTheme", msg.get("theme")), "tod": msg.get("timeOfDay", msg.get("tod"))}
    return None


def desktop_first_ws_message(obj: dict, room_id: str):
    """The browser message that a desktop client's opening line stands for: join, host or resume a server room."""
    t = obj.get("type", "")
    car = as_int(obj.get("carModel", obj.get("car")), 0, 31, 0)
    if t == "HOST_ROOM":
        return {"type": "WS_HOST_ROOM", "v": obj.get("v"), "roomId": room_id, "password": as_str(obj.get("password"), 28),
                "name": as_str(obj.get("name"), 22, "HostDriver") or "HostDriver", "car": car,
                "theme": obj.get("trackTheme", obj.get("theme", 0)), "tod": obj.get("timeOfDay", obj.get("tod", 1)),
                "roomName": obj.get("roomName"), "mode": obj.get("mode"), "difficulty": obj.get("difficulty", 0),
                "token": obj.get("token")}
    if t == "RESUME":
        return {"type": "WS_RESUME_ROOM", "v": obj.get("v"), "roomId": room_id, "resumeToken": obj.get("resumeToken")}
    return {"type": "WS_JOIN_ROOM", "v": PROTOCOL_VERSION, "roomId": room_id,
            "password": as_str(obj.get("password"), 28), "name": as_str(obj.get("name"), 22, "Driver") or "Driver",
            "car": car, "spectator": obj.get("spectator") is True, "token": obj.get("token")}


class DesktopLineBridge:
    """Stands in for a browser socket: the room writes WS frames here, and they go out as desktop lines."""

    def __init__(self, writer: asyncio.StreamWriter):
        self.writer = writer

    def write(self, data: bytes):
        try:
            obj = json.loads(ws_frame_payload(data).decode("utf-8", errors="ignore"))
        except Exception:
            return
        line = ws_to_desktop(obj) if isinstance(obj, dict) else None
        if line is not None:
            self.writer.write((json.dumps(line, separators=(",", ":")) + "\n").encode("utf-8"))

    async def drain(self):
        await self.writer.drain()

    @property
    def transport(self):
        return self.writer.transport

    def is_closing(self) -> bool:
        return self.writer.is_closing()

    def close(self):
        self.writer.close()


async def serve_desktop_in_ws_room(obj: dict, reader: asyncio.StreamReader, writer: asyncio.StreamWriter, room_id: str):
    """A desktop client in a server room: it joins (AUTH), hosts (HOST_ROOM) or resumes (RESUME) one, then its lines are
    turned into the room protocol. This is what makes a desktop race a server race: the server picks the seed and the
    start, decides the order, pays from its own result and rates the account (plans M4 to M8)."""
    bridge = DesktopLineBridge(writer)
    await handle_ws_message(bridge, desktop_first_ws_message(obj, room_id))
    if WS_CLIENT_ROOM.get(bridge) is None:                  # refused: the refusal has already been written as a line
        await writer.drain()
        writer.close()
        return
    WS_CLIENTS.discard(bridge)                              # the lobby list is for browsers, not desktop lines
    log_event("desktop_joined_browser_room", room=room_id)
    hold = True
    try:
        while True:
            line = await reader.readline()
            if not line:
                break
            try:
                msg = json.loads(line.decode("utf-8", errors="ignore"))
            except Exception:
                continue
            ws_msg = desktop_to_ws(msg) if isinstance(msg, dict) else None
            if ws_msg is not None:
                await handle_ws_message(bridge, ws_msg)
    except WsProtocolError:
        hold = False                                        # a cheater's seat is not held
    except Exception:
        pass
    finally:
        await cleanup_ws_client(bridge, hold=hold)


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
    target = parts[1] if len(parts) > 1 else "/"
    path = target.split("?")[0]
    query = urllib.parse.parse_qs(target.partition("?")[2], keep_blank_values=True)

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

    if path == "/api/achievements" and method == "GET":
        res = await asyncio.to_thread(db_achievements, bearer_token(headers, {}))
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
        if name.endswith(".json") and name[:-5] in ("cars", "engines", "economy", "tracks", "drivers", "keybindings"):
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

    if path == "/api/rooms" and method == "GET":                 # public room list (plan M7): counts only
        body = json.dumps({"ok": True, "rooms": public_room_list()}).encode("utf-8")
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", body)
        return "CLOSED"

    if path == "/api/leaderboard" and method == "GET":           # plan M8
        mode = (query.get("mode") or ["classic"])[0] or "classic"
        raw_track = (query.get("track") or [""])[0].strip()
        track = query_int(query, "track", None, 0, 31) if raw_track else None
        page = query_int(query, "page", 1, 1, 100_000)
        page_size = query_int(query, "pageSize", 20, 1, 100)
        bad_track = bool(raw_track) and (track is None or track not in track_ids())
        if mode not in ROOM_MODES or page is None or page_size is None or bad_track:
            res = {"ok": False, "error": "Bad leaderboard query: mode, track, page or pageSize"}
        else:
            res = await asyncio.to_thread(db_leaderboard, mode, track, page, page_size)
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
        return "CLOSED"

    if path == "/api/best_lap" and method == "POST":            # plan D7 / M8: validated like the other submissions
        try:
            payload = json.loads(body_bytes.decode("utf-8", errors="ignore"))
        except Exception:
            payload = {}
        if not isinstance(payload, dict):
            payload = {}
        res = await asyncio.to_thread(db_submit_best_lap, bearer_token(headers, payload), payload.get("mode"),
                                      payload.get("track"), payload.get("carId"), payload.get("lapMs"))
        log_event("best_lap" if res.get("ok") else "best_lap_denied", ip=client_ip(writer, headers))
        await send_http_response(writer, "200 OK", "application/json; charset=utf-8", json.dumps(res).encode("utf-8"))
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
                    if room.get("beacon") and room.get("writer") is not None:    # a held room is not listed
                        send_json(writer, room["beacon"])
                await writer.drain()

            elif msg_type == "RELAY_REGISTER_HOST":
                room_id = str(obj.get("roomId", "APEX-101")).strip().upper()
                held = ROOMS.get(room_id)
                host_token = obj.get("hostToken")
                if held is not None and held.get("writer") is not None and not held["writer"].is_closing():
                    send_json(writer, {"type": "RELAY_REGISTER_REFUSED", "roomId": room_id,
                                       "reason": "Room is already hosted"})
                    await writer.drain()
                    writer.close()
                    return
                beacon = {k: v for k, v in obj.items() if k != "hostToken"}   # the token never goes to the lobby
                beacon["type"] = "APEX_BEACON"
                token_ok = (held is not None and isinstance(host_token, str) and bool(host_token)
                            and hmac.compare_digest(held["token_hash"], hash_token(host_token)))
                if held is not None and not token_ok:
                    send_json(writer, {"type": "RELAY_REGISTER_REFUSED", "roomId": room_id,
                                       "reason": "Room is held for its host"})
                    await writer.drain()
                    writer.close()
                    return
                if token_ok:                                  # the host came back within the grace period
                    held.update(writer=writer, beacon=beacon)
                    held["ghost_gen"] += 1
                    log_event("relay_host_reclaimed", room=room_id)
                else:
                    new_token = secrets.token_urlsafe(24)
                    ROOMS[room_id] = {"writer": writer, "beacon": beacon, "token_hash": hash_token(new_token),
                                      "ghost_gen": 0}
                    send_json(writer, {"type": "RELAY_REGISTERED", "roomId": room_id, "hostToken": new_token})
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

            elif msg_type in ("HOST_ROOM", "RESUME"):
                if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
                    send_json(writer, version_mismatch_reply("", as_int(obj.get("v"), 0, 1000, 0)))
                    await writer.drain()
                    writer.close()
                    return
                room_id = str(obj.get("roomId", "APEX-101")).strip().upper()
                if msg_type == "HOST_ROOM" and room_id in ROOMS:      # the name belongs to a peer-to-peer room
                    send_json(writer, {"type": "AUTH_FAILED", "code": "ROOM_TAKEN", "reason": f"Room '{room_id}' is already hosted"})
                    await writer.drain()
                    writer.close()
                    return
                await serve_desktop_in_ws_room(obj, reader, writer, room_id)
                return

            elif msg_type in ("AUTH", "HELLO"):
                if as_int(obj.get("v"), 0, 1000, 0) != PROTOCOL_VERSION:
                    send_json(writer, version_mismatch_reply("", as_int(obj.get("v"), 0, 1000, 0)))
                    await writer.drain()
                    writer.close()
                    return
                room_id = str(obj.get("roomId", "APEX-101")).strip().upper()
                if room_id not in ROOMS and room_id in WS_ROOMS:      # a browser room: join it as a desktop client
                    await serve_desktop_in_ws_room(obj, reader, writer, room_id)
                    return
                room = ROOMS.get(room_id)
                if not room or room.get("writer") is None or room["writer"].is_closing():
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
            held = ROOMS.get(rid)
            if held is not None and held.get("writer") is writer:
                # The host is away (plan M4): the room is kept for the grace period, unlisted, and the host can
                # re-register with its hostToken. If it does not, the room is dropped.
                held["writer"] = None
                held["ghost_gen"] += 1
                asyncio.get_running_loop().create_task(_relay_grace_expiry(rid, held, held["ghost_gen"]))
                log_event("relay_host_away", room=rid, grace_s=RECONNECT_GRACE_SECONDS)
            await broadcast_ws_room_list()
        try:
            writer.close()
        except Exception:
            pass


async def _relay_grace_expiry(rid: str, held: dict, gen: int):
    await asyncio.sleep(RECONNECT_GRACE_SECONDS)
    if ROOMS.get(rid) is held and held.get("writer") is None and held.get("ghost_gen") == gen:
        ROOMS.pop(rid, None)
        log_event("relay_room_closed", room=rid)
        await broadcast_ws_room_list()


async def main():
    setup_logging()
    get_db().close()
    backup_dir = os.environ.get("APEX_BACKUP_DIR")
    if backup_dir:
        interval = float(os.environ.get("APEX_BACKUP_INTERVAL_SECONDS", "21600"))
        asyncio.get_running_loop().create_task(backup_loop(backup_dir, interval))
        log_event("backup_enabled", dir=backup_dir, interval_s=interval)
    asyncio.get_running_loop().create_task(race_sweep_loop())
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
