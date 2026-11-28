# Security notes

## Accounts: who is the source of truth?

- **Online accounts** live in the relay server's SQLite database. The server is the source of truth: it hashes passwords, checks purchases and clamps what a client claims it earned (`db_save_profile`).
- **The desktop client's local database** (`apex_accounts.db`, path overridable with `APEX_DB_PATH`) is for **offline play only**. Nothing stops a player from editing their own local file, so it must never be trusted by the server.

## Password storage

Both sides use PBKDF2-HMAC-SHA256 and the same self-describing format, so the iteration count can be raised later without a migration:

```
pbkdf2_sha256$<iterations>$<salt_b64>$<hash_b64>
```

- 600,000 iterations, 16-byte random salt per password.
- Server: `hashlib.pbkdf2_hmac`, salt from `secrets.token_bytes`, compared with `hmac.compare_digest`.
- Client: `QPasswordDigestor::deriveKeyPbkdf2`, salt from `QRandomGenerator::system()` (never `global()`), compared in constant time.
- **Lazy migration:** rows created before this change hold a salted single-round SHA-256 digest. They keep working. On the next successful login, the row is rehashed with PBKDF2, in place. A row whose iteration count is below the current policy is upgraded the same way.
- `APEX_PBKDF2_ITERATIONS` lowers the cost for the test suites only. Never set it in production.

## What is still open

See the security chunks in `plan.md` (S1 limits, S3 session tokens, S4 rate limits, S5 CORS, S6 TLS, and so on).
