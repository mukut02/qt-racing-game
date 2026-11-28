import asyncio
import json
import re
import sqlite3

import apex_relay_server as srv


def register(name="Racer1", pw="secret123"):
    res = srv.db_register_user(name, pw)
    assert res["ok"]
    return res


def sessions(temp_db, username="Racer1"):
    conn = sqlite3.connect(temp_db)
    try:
        return conn.execute("SELECT COUNT(*) FROM sessions WHERE username = ? COLLATE NOCASE", (username,)).fetchone()[0]
    finally:
        conn.close()


# ---------------------------------------------------------------- recovery code format and storage
def test_registration_returns_a_readable_recovery_code_once():
    res = register()
    assert re.fullmatch(r"[A-HJ-NP-Z2-9]{4}(-[A-HJ-NP-Z2-9]{4}){3}", res["recoveryCode"])
    assert "recoveryCode" not in srv.db_login_user("Racer1", "secret123")       # never shown again


def test_only_a_hash_of_the_recovery_code_is_stored(temp_db):
    res = register()
    conn = sqlite3.connect(temp_db)
    stored = conn.execute("SELECT recovery_hash FROM users").fetchone()[0]
    conn.close()
    assert stored.startswith("pbkdf2_sha256$")
    assert res["recoveryCode"] not in stored
    assert res["recoveryCode"].replace("-", "") not in stored


# ---------------------------------------------------------------- delete
def test_delete_needs_token_and_password(temp_db):
    reg = register()
    assert srv.db_delete_account(reg["token"], "wrong-pass")["ok"] is False
    assert srv.db_delete_account("bad-token", "secret123")["ok"] is False
    assert srv.db_delete_account(None, "secret123")["ok"] is False
    assert srv.db_login_user("Racer1", "secret123")["ok"]                          # still exists


def test_delete_removes_user_sessions_and_race_history(temp_db):
    reg = register()
    srv.db_save_profile({"races": 1, "raceRecord": {"position": 2, "coinsEarned": 0}}, reg["token"])
    assert srv.db_delete_account(reg["token"], "secret123")["ok"] is True
    conn = sqlite3.connect(temp_db)
    assert conn.execute("SELECT COUNT(*) FROM users").fetchone()[0] == 0
    assert conn.execute("SELECT COUNT(*) FROM race_history").fetchone()[0] == 0
    assert conn.execute("SELECT COUNT(*) FROM sessions").fetchone()[0] == 0
    conn.close()
    assert srv.db_login_user("Racer1", "secret123")["ok"] is False
    assert srv.db_save_profile({}, reg["token"])["ok"] is False                    # the old token is dead


def test_deleting_one_account_leaves_others_alone():
    a, b = register("Alice1"), register("Bobby1")
    assert srv.db_delete_account(a["token"], "secret123")["ok"]
    assert srv.db_login_user("Bobby1", "secret123")["ok"]
    assert srv.db_save_profile({}, b["token"])["ok"]


# ---------------------------------------------------------------- change password
def test_change_password_works_and_revokes_other_sessions(temp_db):
    first = register()
    second = srv.db_login_user("Racer1", "secret123")                              # a second device
    assert sessions(temp_db) == 2
    res = srv.db_change_password(second["token"], "secret123", "brand-new-pass")
    assert res["ok"] is True
    assert srv.db_save_profile({}, first["token"])["ok"] is False                  # other session revoked
    assert srv.db_save_profile({}, second["token"])["ok"] is True                  # current one survives
    assert srv.db_login_user("Racer1", "secret123")["ok"] is False
    assert srv.db_login_user("Racer1", "brand-new-pass")["ok"] is True


def test_change_password_rejects_wrong_old_password_and_weak_new_one():
    reg = register()
    assert srv.db_change_password(reg["token"], "nope-nope", "brand-new-pass")["ok"] is False
    assert srv.db_change_password(reg["token"], "secret123", "short")["ok"] is False
    assert srv.db_change_password(None, "secret123", "brand-new-pass")["ok"] is False
    assert srv.db_login_user("Racer1", "secret123")["ok"] is True


# ---------------------------------------------------------------- recovery
def test_recovery_code_sets_a_new_password_and_is_single_use():
    reg = register()
    res = srv.db_recover_account("Racer1", reg["recoveryCode"], "recovered-pass")
    assert res["ok"] is True
    assert res["recoveryCode"] != reg["recoveryCode"]                              # a fresh code was issued
    assert srv.db_login_user("Racer1", "recovered-pass")["ok"] is True
    assert srv.db_login_user("Racer1", "secret123")["ok"] is False
    again = srv.db_recover_account("Racer1", reg["recoveryCode"], "another-pass-1")
    assert again["ok"] is False                                                    # the used code is dead
    assert srv.db_recover_account("Racer1", res["recoveryCode"], "another-pass-1")["ok"] is True


def test_recovery_ignores_case_and_dashes():
    reg = register()
    sloppy = reg["recoveryCode"].lower().replace("-", " ")
    assert srv.db_recover_account("racer1", sloppy, "recovered-pass")["ok"] is True


def test_recovery_revokes_all_sessions():
    reg = register()
    srv.db_recover_account("Racer1", reg["recoveryCode"], "recovered-pass")
    assert srv.db_save_profile({}, reg["token"])["ok"] is False


def test_recovery_failures_are_generic():
    reg = register()
    wrong_code = srv.db_recover_account("Racer1", "AAAA-BBBB-CCCC-DDDD", "recovered-pass")
    unknown_user = srv.db_recover_account("ghost", reg["recoveryCode"], "recovered-pass")
    assert wrong_code == unknown_user == {"ok": False, "error": "Invalid username or recovery code."}
    assert srv.db_login_user("Racer1", "secret123")["ok"] is True                  # nothing changed


def test_recovery_for_account_without_a_code_fails():
    conn = srv.get_db()
    conn.execute("INSERT INTO users (username, password_salt, password_hash, created_at, last_login_at) VALUES ('legacy1', '', ?, 'x', 'x')",
                 (srv.hash_password("secret123"),))
    conn.commit()
    conn.close()
    assert srv.db_recover_account("legacy1", "", "recovered-pass")["ok"] is False
    assert srv.db_recover_account("legacy1", "AAAA-BBBB-CCCC-DDDD", "recovered-pass")["ok"] is False


def test_recovery_rejects_a_weak_new_password():
    reg = register()
    assert srv.db_recover_account("Racer1", reg["recoveryCode"], "short")["ok"] is False
    assert srv.db_recover_account("Racer1", reg["recoveryCode"], "recovered-pass")["ok"] is True     # the code was not burned


def test_regenerate_recovery_code_replaces_the_old_one():
    reg = register()
    new = srv.db_regenerate_recovery_code(reg["token"], "secret123")
    assert new["ok"] and new["recoveryCode"] != reg["recoveryCode"]
    assert srv.db_recover_account("Racer1", reg["recoveryCode"], "recovered-pass")["ok"] is False
    assert srv.db_recover_account("Racer1", new["recoveryCode"], "recovered-pass")["ok"] is True
    assert srv.db_regenerate_recovery_code(reg["token"], "secret123")["ok"] is False                 # token was revoked by recovery


def test_migration_adds_the_recovery_column_to_old_databases(temp_db):
    conn = sqlite3.connect(temp_db)
    srv._migration_1_base_schema(conn)
    conn.commit()
    conn.close()
    srv.get_db().close()
    conn = sqlite3.connect(temp_db)
    cols = [r[1] for r in conn.execute("PRAGMA table_info(users)")]
    conn.close()
    assert "recovery_hash" in cols


# ---------------------------------------------------------------- over HTTP
async def post(port, path, payload, token=None):
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    body = json.dumps(payload).encode()
    auth = f"Authorization: Bearer {token}\r\n" if token else ""
    writer.write(f"POST {path} HTTP/1.1\r\nHost: x\r\n{auth}Content-Length: {len(body)}\r\n\r\n".encode() + body)
    await writer.drain()
    raw = await reader.read()
    writer.close()
    return int(raw.split()[1]), json.loads(raw.partition(b"\r\n\r\n")[2])


async def test_full_account_lifecycle_over_http(server):
    _, reg = await post(server, "/api/register", {"username": "WebUser", "password": "secret123"})
    token = reg["token"]
    status, res = await post(server, "/api/account/password", {"oldPassword": "secret123", "newPassword": "changed-pass1"}, token)
    assert status == 200 and res["ok"]
    status, res = await post(server, "/api/account/recover", {"username": "WebUser", "recoveryCode": reg["recoveryCode"], "newPassword": "recovered-pass"})
    assert res["ok"] and res["recoveryCode"]
    _, login = await post(server, "/api/login", {"username": "WebUser", "password": "recovered-pass"})
    assert login["ok"]
    status, res = await post(server, "/api/account/delete", {"password": "recovered-pass"}, login["token"])
    assert status == 200 and res["ok"]
    _, login = await post(server, "/api/login", {"username": "WebUser", "password": "recovered-pass"})
    assert login["ok"] is False


async def test_recovery_attempts_trigger_the_lockout(server):
    register("Racer1")
    results = []
    for _ in range(6):
        _, res = await post(server, "/api/account/recover", {"username": "Racer1", "recoveryCode": "AAAA-BBBB-CCCC-DDDD", "newPassword": "recovered-pass"})
        results.append(res)
    assert all(r["ok"] is False for r in results)
    status, _ = await post(server, "/api/account/recover", {"username": "Racer1", "recoveryCode": "AAAA-BBBB-CCCC-DDDD", "newPassword": "recovered-pass"})
    assert status == 429
