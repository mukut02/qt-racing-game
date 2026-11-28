import apex_relay_server as srv
import pytest
from conftest import http_json


def test_register_ok_starts_with_500_coins():
    res = srv.db_register_user("Racer1", "secret123")
    assert res["ok"] is True
    assert res["coins"] == 500
    assert res["ownedCars"] == 1


def test_register_duplicate_is_case_insensitive():
    assert srv.db_register_user("Racer1", "secret123")["ok"]
    res = srv.db_register_user("RACER1", "another1")
    assert res["ok"] is False
    assert "already registered" in res["error"]


def test_login_ok_returns_saved_state():
    srv.db_register_user("Racer1", "secret123")
    res = srv.db_login_user("racer1", "secret123")
    assert res["ok"] is True
    assert res["username"] == "Racer1"
    assert res["coins"] == 500


def test_login_wrong_password():
    srv.db_register_user("Racer1", "secret123")
    res = srv.db_login_user("Racer1", "nope")
    assert res["ok"] is False
    assert "Invalid passkey" in res["error"]


def test_login_unknown_user():
    res = srv.db_login_user("ghost", "whatever")
    assert res["ok"] is False
    assert "not found" in res["error"]


@pytest.mark.parametrize("user,pw", [("", "secret123"), ("a", "secret123"), ("Racer", "abc")])
def test_register_rejects_short_credentials(user, pw):
    assert srv.db_register_user(user, pw)["ok"] is False


def test_password_is_not_stored_in_plaintext(temp_db):
    srv.db_register_user("Racer1", "secret123")
    conn = srv.get_db()
    row = conn.execute("SELECT password_salt, password_hash FROM users").fetchone()
    conn.close()
    assert "secret123" not in row["password_hash"] and "secret123" not in row["password_salt"]


async def test_register_and_login_over_http(server):
    status, res = await http_json(server, "POST", "/api/register", {"username": "WebRacer", "password": "secret123"})
    assert status == 200 and res["ok"]
    status, res = await http_json(server, "POST", "/api/login", {"username": "WebRacer", "password": "secret123"})
    assert status == 200 and res["ok"] and res["coins"] == 500
    status, res = await http_json(server, "POST", "/api/login", {"username": "WebRacer", "password": "bad"})
    assert res["ok"] is False


async def test_malformed_json_body_does_not_crash_server(server):
    from conftest import http_request
    status, _ = await http_request(server, "POST", "/api/login", None)
    assert status == 200
    status, res = await http_json(server, "GET", "/api/users")
    assert status == 200 and res["ok"]
