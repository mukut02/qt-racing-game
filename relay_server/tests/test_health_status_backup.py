import os
import sqlite3

import apex_relay_server as srv
from conftest import WsClient, http_json, http_request


async def test_health_ok_when_database_opens(server):
    status, body = await http_request(server, "GET", "/health")
    assert status == 200 and body == b"ok"


async def test_health_503_when_database_cannot_open(server, monkeypatch, tmp_path):
    monkeypatch.setenv("APEX_DB_PATH", str(tmp_path / "no-such-dir" / "x.db"))
    status, _ = await http_request(server, "GET", "/health")
    assert status == 503


async def test_status_has_counts_only(server):
    host = await WsClient.connect(server)
    await host.send({"type": "WS_HOST_ROOM", "roomId": "SECRET-ROOM-NAME", "password": "hunter-room", "name": "SecretHost"})
    await host.recv_type("WS_HOST_OK")
    status, data = await http_json(server, "GET", "/status")
    await host.close()
    assert status == 200
    assert data == {"status": "ONLINE", "rooms": 1, "players": 1}
    dumped = str(data)
    for leaked in ("SECRET-ROOM-NAME", "hunter-room", "SecretHost"):
        assert leaked not in dumped


async def test_status_requires_admin_token_when_configured(server, monkeypatch):
    import asyncio
    monkeypatch.setenv("APEX_ADMIN_TOKEN", "adm1n-t0ken")
    status, _ = await http_request(server, "GET", "/status")
    assert status == 401

    reader, writer = await asyncio.open_connection("127.0.0.1", server)
    writer.write(b"GET /status HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer adm1n-t0ken\r\n\r\n")
    await writer.drain()
    raw = await reader.read()
    writer.close()
    assert raw.split()[1] == b"200"


def test_connection_uses_wal_and_normal_sync(temp_db):
    conn = srv.get_db()
    assert conn.execute("PRAGMA journal_mode").fetchone()[0] == "wal"
    assert conn.execute("PRAGMA synchronous").fetchone()[0] == 1          # NORMAL
    assert conn.execute("PRAGMA foreign_keys").fetchone()[0] == 1
    conn.close()


def test_backup_creates_a_consistent_copy(tmp_path):
    srv.db_register_user("Racer1", "secret123")
    target = srv.backup_database(str(tmp_path / "bk"))
    conn = sqlite3.connect(target)
    assert conn.execute("SELECT username FROM users").fetchall() == [("Racer1",)]
    conn.close()


def test_backup_keeps_only_the_newest_seven(tmp_path, monkeypatch):
    import datetime
    srv.db_register_user("Racer1", "secret123")
    dest = str(tmp_path / "bk")
    base = datetime.datetime(2026, 1, 1, tzinfo=datetime.timezone.utc)
    for i in range(10):
        monkeypatch.setattr(srv, "_now", lambda i=i: base + datetime.timedelta(minutes=i))
        srv.backup_database(dest, keep=7)
    files = sorted(os.listdir(dest))
    assert len(files) == 7
    assert files[0].endswith("000300.db") and files[-1].endswith("000900.db")      # minutes 3..9 survive
