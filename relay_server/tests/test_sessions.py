import datetime
import hashlib
import sqlite3

import apex_relay_server as srv
from conftest import http_json, http_request


def register(name="Racer1", pw="secret123"):
    res = srv.db_register_user(name, pw)
    assert res["ok"]
    return res


def test_register_and_login_return_a_token_and_expiry():
    reg = register()
    assert len(reg["token"]) >= 40 and reg["expiresAt"]
    login = srv.db_login_user("Racer1", "secret123")
    assert login["token"] != reg["token"]
    assert login["expiresAt"]


def test_only_the_hash_of_the_token_is_stored(temp_db):
    token = register()["token"]
    conn = sqlite3.connect(temp_db)
    stored = [r[0] for r in conn.execute("SELECT token_hash FROM sessions")]
    conn.close()
    assert token not in stored
    assert hashlib.sha256(token.encode()).hexdigest() in stored


def test_valid_token_saves():
    token = register()["token"]
    res = srv.db_save_profile({"selectedCar": 0}, token)
    assert res["ok"] is True


def test_save_without_token_fails():
    register()
    assert srv.db_save_profile({"username": "Racer1", "selectedCar": 0})["ok"] is False


def test_save_with_garbage_token_fails():
    register()
    assert srv.db_save_profile({"username": "Racer1"}, "not-a-real-token")["ok"] is False


def test_token_decides_the_account_not_the_username_field():
    a = register("Alice1", "secret123")["token"]
    register("Bobby1", "secret123")
    srv.db_save_profile({"username": "Bobby1", "selectedCar": 0, "raceRecord": {"position": 1, "coinsEarned": 0},
                         "races": 1, "wins": 1}, a)
    assert srv.db_login_user("Bobby1", "secret123")["races"] == 0       # Bob untouched
    assert srv.db_login_user("Alice1", "secret123")["races"] == 1       # Alice (token owner) updated


def test_expired_token_fails(monkeypatch):
    token = register()["token"]
    later = srv._now() + datetime.timedelta(days=31)
    monkeypatch.setattr(srv, "_now", lambda: later)
    assert srv.db_save_profile({}, token)["ok"] is False


def test_token_is_refreshed_on_use(monkeypatch):
    token = register()["token"]
    t0 = srv._now()
    monkeypatch.setattr(srv, "_now", lambda: t0 + datetime.timedelta(days=20))
    assert srv.db_save_profile({}, token)["ok"] is True           # refreshes to day 20 + 30
    monkeypatch.setattr(srv, "_now", lambda: t0 + datetime.timedelta(days=45))
    assert srv.db_save_profile({}, token)["ok"] is True           # would have expired at day 30 without refresh


def test_save_after_logout_fails():
    token = register()["token"]
    assert srv.db_logout(token)["ok"] is True
    assert srv.db_save_profile({}, token)["ok"] is False


def test_password_saves_rejected_by_default_and_allowed_behind_flag(monkeypatch):
    register()
    body = {"username": "Racer1", "password": "secret123", "selectedCar": 0}
    assert srv.db_save_profile(dict(body))["ok"] is False
    monkeypatch.setenv("LEGACY_PASSWORD_SAVE", "1")
    assert srv.db_save_profile(dict(body))["ok"] is True
    assert srv.db_save_profile({**body, "password": "wrong"})["ok"] is False


def test_bearer_header_and_body_field_both_work():
    assert srv.bearer_token({"authorization": "Bearer abc"}, {}) == "abc"
    assert srv.bearer_token({}, {"token": "xyz"}) == "xyz"
    assert srv.bearer_token({}, {"token": 5}) is None


async def test_http_flow_with_bearer_token_and_logout(server):
    status, reg = await http_json(server, "POST", "/api/register", {"username": "WebRacer", "password": "secret123"})
    token = reg["token"]

    # Raw request so we can set the Authorization header.
    import asyncio
    import json

    async def post(path, payload, headers=""):
        reader, writer = await asyncio.open_connection("127.0.0.1", server)
        body = json.dumps(payload).encode()
        writer.write((f"POST {path} HTTP/1.1\r\nHost: x\r\n{headers}Content-Length: {len(body)}\r\n\r\n").encode() + body)
        await writer.drain()
        raw = await reader.read()
        writer.close()
        return json.loads(raw.partition(b"\r\n\r\n")[2])

    assert (await post("/api/save_profile", {"selectedCar": 0}, f"Authorization: Bearer {token}\r\n"))["ok"] is True
    assert (await post("/api/save_profile", {"selectedCar": 0}))["ok"] is False
    assert (await post("/api/logout", {}, f"Authorization: Bearer {token}\r\n"))["ok"] is True
    assert (await post("/api/save_profile", {"selectedCar": 0}, f"Authorization: Bearer {token}\r\n"))["ok"] is False
    status, _ = await http_request(server, "POST", "/api/logout", {})
    assert status == 200
