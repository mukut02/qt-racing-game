import hashlib
import sqlite3

import apex_relay_server as srv
import pytest


def _row(name):
    conn = srv.get_db()
    try:
        return conn.execute("SELECT * FROM users WHERE username = ? COLLATE NOCASE", (name,)).fetchone()
    finally:
        conn.close()


def _insert_legacy_user(name, password, salt="deadbeef", coins=777):
    conn = srv.get_db()
    conn.execute(
        "INSERT INTO users (username, password_salt, password_hash, coins, created_at, last_login_at)"
        " VALUES (?, ?, ?, ?, 'x', 'x')",
        (name, salt, srv.hash_password_legacy(salt, password), coins))
    conn.commit()
    conn.close()


def test_default_iteration_count_is_600k(monkeypatch):
    monkeypatch.delenv("APEX_PBKDF2_ITERATIONS", raising=False)
    assert srv.pbkdf2_iterations() == 600_000


def test_stored_format_parses():
    stored = srv.hash_password("secret123", iterations=1234)
    prefix, iters, salt_b64, hash_b64 = stored.split("$")
    assert prefix == "pbkdf2_sha256" and iters == "1234"
    iterations, salt, digest = srv.parse_password_hash(stored)
    assert iterations == 1234 and len(salt) == 16 and len(digest) == 32
    assert digest == hashlib.pbkdf2_hmac("sha256", b"secret123", salt, 1234)


def test_salts_are_unique_per_hash():
    assert srv.hash_password("same-password") != srv.hash_password("same-password")


@pytest.mark.parametrize("junk", ["", "abc", "pbkdf2_sha256$x$y$z", "pbkdf2_sha256$1$@@@$@@@", "md5$1$a$b"])
def test_parse_rejects_non_pbkdf2_strings(junk):
    assert srv.parse_password_hash(junk) is None


def test_new_registration_uses_pbkdf2():
    srv.db_register_user("Racer1", "secret123")
    assert _row("Racer1")["password_hash"].startswith("pbkdf2_sha256$")


def test_wrong_password_fails_and_right_password_works():
    srv.db_register_user("Racer1", "secret123")
    assert not srv.db_login_user("Racer1", "secret456")["ok"]
    assert srv.db_login_user("Racer1", "secret123")["ok"]


def test_legacy_login_migrates_row_and_keeps_state():
    _insert_legacy_user("OldTimer", "hunter22", coins=777)
    assert len(_row("OldTimer")["password_hash"]) == 64             # legacy hex digest
    res = srv.db_login_user("OldTimer", "hunter22")
    assert res["ok"] and res["coins"] == 777
    migrated = _row("OldTimer")
    assert migrated["password_hash"].startswith("pbkdf2_sha256$")
    assert srv.db_login_user("OldTimer", "hunter22")["ok"]           # still works after migration


def test_legacy_wrong_password_does_not_migrate():
    _insert_legacy_user("OldTimer", "hunter22")
    assert not srv.db_login_user("OldTimer", "wrong-pass")["ok"]
    assert len(_row("OldTimer")["password_hash"]) == 64


def test_low_iteration_hash_is_upgraded_when_policy_rises(monkeypatch):
    srv.db_register_user("Racer1", "secret123")                        # stored with 1000 iterations
    monkeypatch.setenv("APEX_PBKDF2_ITERATIONS", "2000")
    assert srv.db_login_user("Racer1", "secret123")["ok"]
    assert srv.parse_password_hash(_row("Racer1")["password_hash"])[0] == 2000


def test_save_profile_with_legacy_password_also_migrates(monkeypatch):
    monkeypatch.setenv("LEGACY_PASSWORD_SAVE", "1")
    _insert_legacy_user("OldTimer", "hunter22")
    res = srv.db_save_profile({"username": "OldTimer", "password": "hunter22", "coins": 10})
    assert res["ok"]
    assert _row("OldTimer")["password_hash"].startswith("pbkdf2_sha256$")


def test_legacy_hash_survives_schema_connection_roundtrip(temp_db):
    _insert_legacy_user("OldTimer", "hunter22")
    conn = sqlite3.connect(temp_db)
    assert conn.execute("SELECT COUNT(*) FROM users").fetchone()[0] == 1
    conn.close()
