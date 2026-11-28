import asyncio
import json
import struct

import apex_relay_server as srv
import pytest
from conftest import WsClient


# ---------------------------------------------------------------- account rules
@pytest.mark.parametrize("name,ok", [
    ("abc", True), ("Racer_1-x", True), ("a" * 20, True),
    ("ab", False), ("a" * 21, False), ("has space", False), ("émile", False), ("semi;colon", False), ("", False),
])
def test_username_rules(name, ok):
    assert srv.db_register_user(name, "longenough1")["ok"] is ok


@pytest.mark.parametrize("pw,ok", [("1234567", False), ("12345678", True), ("x" * 128, True), ("x" * 129, False), ("", False)])
def test_password_length_rules(pw, ok):
    assert srv.db_register_user("Racer1", pw)["ok"] is ok


def test_non_string_credentials_are_rejected_not_crashed():
    assert srv.db_register_user(123, "longenough1")["ok"] is False
    assert srv.db_register_user("Racer1", ["list"])["ok"] is False
    assert srv.db_login_user(None, None)["ok"] is False


def test_login_still_works_for_legacy_short_usernames():
    conn = srv.get_db()
    conn.execute("INSERT INTO users (username, password_salt, password_hash, created_at, last_login_at)"
                 " VALUES ('ab', 's', ?, 'x', 'x')", (srv.hash_password_legacy("s", "oldpass"),))
    conn.commit()
    conn.close()
    assert srv.db_login_user("ab", "oldpass")["ok"] is True


# ---------------------------------------------------------------- field type clamping
def test_as_int_accepts_only_real_ints_in_range():
    assert srv.as_int(5, 0, 10, -1) == 5
    for bad in (True, 5.0, "5", None, -1, 11, [5]):
        assert srv.as_int(bad, 0, 10, -1) == -1


def test_as_str_accepts_only_strings_and_truncates():
    assert srv.as_str("  hi  ", 10) == "hi"
    assert srv.as_str("x" * 50, 5) == "xxxxx"
    assert srv.as_str(5, 5, "dflt") == "dflt"


def test_save_with_wrong_types_changes_nothing_and_does_not_raise():
    token = srv.db_register_user("Racer1", "secret123")["token"]
    res = srv.db_save_profile({
        "coins": "999999", "ownedCars": 3.5, "ownedEngines": [1], "selectedCar": "x", "selectedEngine": None,
        "races": {"a": 1}, "wins": True, "podiums": -5, "raceRecord": "not-a-dict",
    }, token)
    assert res["ok"] is True
    state = srv.db_login_user("Racer1", "secret123")
    assert (state["coins"], state["ownedCars"], state["ownedEngines"]) == (500, 1, 1)
    assert (state["races"], state["wins"], state["podiums"]) == (0, 0, 0)


def test_save_with_malformed_race_record_fields():
    token = srv.db_register_user("Racer1", "secret123")["token"]
    res = srv.db_save_profile({"raceRecord": {"position": "first", "coinsEarned": -50, "carId": 99999}}, token)
    assert res["ok"] is True


# ---------------------------------------------------------------- HTTP limits
async def raw_http(port, data: bytes, read_timeout=5, close_write=False):
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    writer.write(data)
    await writer.drain()
    if close_write:
        writer.write_eof()
    try:
        raw = await asyncio.wait_for(reader.read(), read_timeout)
    finally:
        writer.close()
    status = int(raw.split()[1]) if raw else 0
    return status, raw


async def test_oversized_headers_get_431(server):
    big = b"X-Pad: " + b"a" * 9000 + b"\r\n"
    status, _ = await raw_http(server, b"GET /status HTTP/1.1\r\nHost: x\r\n" + big + b"\r\n")
    assert status == 431


async def test_oversized_request_line_gets_431(server):
    status, _ = await raw_http(server, b"GET /" + b"a" * 9000 + b" HTTP/1.1\r\n\r\n")
    assert status == 431


async def test_oversized_body_gets_413(server):
    status, _ = await raw_http(server, b"POST /api/login HTTP/1.1\r\nContent-Length: 20000\r\n\r\n")
    assert status == 413


async def test_post_without_content_length_gets_411(server):
    status, _ = await raw_http(server, b"POST /api/login HTTP/1.1\r\nHost: x\r\n\r\n")
    assert status == 411


async def test_bad_content_length_gets_400(server):
    status, _ = await raw_http(server, b"POST /api/login HTTP/1.1\r\nContent-Length: abc\r\n\r\n")
    assert status == 400


async def test_body_at_the_limit_is_accepted(server):
    body = json.dumps({"username": "x", "password": "y", "pad": "a" * 100}).encode()
    status, _ = await raw_http(server, b"POST /api/login HTTP/1.1\r\nContent-Length: %d\r\n\r\n" % len(body) + body)
    assert status == 200


async def test_slow_headers_time_out_with_408(server, monkeypatch):
    monkeypatch.setattr(srv, "HEADER_TIMEOUT", 0.3)
    reader, writer = await asyncio.open_connection("127.0.0.1", server)
    writer.write(b"GET /status HTTP/1.1\r\nHost: x\r\n")           # never finishes the header block
    await writer.drain()
    raw = await asyncio.wait_for(reader.read(), 5)
    writer.close()
    assert raw.split()[1] == b"408"


async def test_slow_body_times_out_with_408(server, monkeypatch):
    monkeypatch.setattr(srv, "BODY_TIMEOUT", 0.3)
    reader, writer = await asyncio.open_connection("127.0.0.1", server)
    writer.write(b"POST /api/login HTTP/1.1\r\nContent-Length: 50\r\n\r\nabc")   # promises 50 bytes, sends 3
    await writer.drain()
    raw = await asyncio.wait_for(reader.read(), 5)
    writer.close()
    assert raw.split()[1] == b"408"


async def test_silent_connection_is_dropped(server, monkeypatch):
    monkeypatch.setattr(srv, "HEADER_TIMEOUT", 0.3)
    reader, writer = await asyncio.open_connection("127.0.0.1", server)
    assert await asyncio.wait_for(reader.read(), 5) == b""          # server closed it
    writer.close()


# ---------------------------------------------------------------- WebSocket limits
async def read_close_code(client):
    """Skips ordinary text frames (the lobby broadcast) until the server's close frame arrives."""
    while True:
        hdr = await asyncio.wait_for(client.reader.readexactly(2), 5)
        payload = await client.reader.readexactly(hdr[1] & 0x7F)
        if hdr[0] == 0x88:
            return struct.unpack("!H", payload[:2])[0]


async def test_unmasked_client_frame_is_rejected_with_1002(server):
    c = await WsClient.connect(server)
    payload = b'{"type":"WS_SUBSCRIBE_LOBBY"}'
    c.writer.write(bytes([0x81, len(payload)]) + payload)          # mask bit not set
    await c.writer.drain()
    assert await read_close_code(c) == 1002
    await c.close()


async def test_oversized_frame_is_rejected_with_1009(server):
    c = await WsClient.connect(server)
    c.writer.write(bytes([0x81, 0x80 | 127]) + struct.pack("!Q", 70000) + b"\x00\x00\x00\x00")
    await c.writer.drain()
    assert await read_close_code(c) == 1009
    await c.close()


async def test_frame_at_the_limit_is_accepted(server):
    c = await WsClient.connect(server)
    pad = "a" * (srv.MAX_WS_FRAME - 80)         # whole JSON message stays under the limit
    await c.send({"type": "WS_SUBSCRIBE_LOBBY", "pad": pad})
    msg = await c.recv_type("WS_ROOM_LIST")
    assert msg["rooms"] == []
    await c.close()


async def test_junk_field_types_in_room_messages_do_not_kill_the_connection(server):
    c = await WsClient.connect(server)
    await c.send({"type": "WS_HOST_ROOM", "roomId": 12345, "password": ["x"], "name": {"a": 1}, "car": "abc", "theme": None})
    ok = await c.recv_type("WS_HOST_OK")
    assert ok["roomId"] == "APEX-101"                  # junk roomId falls back to the default
    await c.send({"type": "WS_CAR_SYNC", "car": "bad"})
    await c.send({"type": "WS_SUBSCRIBE_LOBBY"})
    await c.recv_type("WS_ROOM_LIST")                  # still alive
    await c.close()


async def test_room_fields_are_truncated(server):
    c = await WsClient.connect(server)
    await c.send({"type": "WS_HOST_ROOM", "roomId": "r" * 100, "name": "n" * 100})
    ok = await c.recv_type("WS_HOST_OK")
    assert len(ok["roomId"]) == 24
    await c.close()
