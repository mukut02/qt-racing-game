import asyncio
import base64
import json
import os

import apex_relay_server as srv


async def request(port, method, path, headers=None, body=None):
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    hdrs = {"Host": f"127.0.0.1:{port}", **(headers or {})}
    payload = json.dumps(body).encode() if body is not None else b""
    if method == "POST":
        hdrs["Content-Length"] = str(len(payload))
    text = f"{method} {path} HTTP/1.1\r\n" + "".join(f"{k}: {v}\r\n" for k, v in hdrs.items()) + "\r\n"
    writer.write(text.encode() + payload)
    await writer.drain()
    raw = await asyncio.wait_for(reader.read(), 5)
    writer.close()
    head = raw.partition(b"\r\n\r\n")[0].decode().split("\r\n")
    resp = {k.lower(): v for k, v in (ln.split(": ", 1) for ln in head[1:])}
    return int(head[0].split()[1]), resp


def test_own_origin_is_allowed_without_configuration(monkeypatch):
    monkeypatch.delenv("APEX_ALLOWED_ORIGINS", raising=False)
    assert srv.origin_allowed("http://game.example", {"host": "game.example"})
    assert srv.origin_allowed("https://game.example", {"host": "game.example"})
    assert not srv.origin_allowed("https://evil.example", {"host": "game.example"})
    assert not srv.origin_allowed("", {"host": "game.example"})


def test_allowlist_comes_from_the_environment(monkeypatch):
    monkeypatch.setenv("APEX_ALLOWED_ORIGINS", "https://a.example, https://b.example/")
    assert srv.origin_allowed("https://b.example", {"host": "x"})
    assert srv.origin_allowed("https://a.example", {"host": "x"})
    assert not srv.origin_allowed("https://c.example", {"host": "x"})


async def test_preflight_from_allowed_origin(server, monkeypatch):
    monkeypatch.setenv("APEX_ALLOWED_ORIGINS", "https://app.example")
    status, h = await request(server, "OPTIONS", "/api/login", {"Origin": "https://app.example",
                                                                "Access-Control-Request-Method": "POST"})
    assert status == 204
    assert h["access-control-allow-origin"] == "https://app.example"
    assert "POST" in h["access-control-allow-methods"] and "Authorization" in h["access-control-allow-headers"]


async def test_preflight_from_disallowed_origin_is_refused(server, monkeypatch):
    monkeypatch.setenv("APEX_ALLOWED_ORIGINS", "https://app.example")
    status, h = await request(server, "OPTIONS", "/api/login", {"Origin": "https://evil.example"})
    assert status == 403
    assert "access-control-allow-origin" not in h


async def test_allow_origin_header_only_for_allowlisted_origin(server, monkeypatch):
    monkeypatch.setenv("APEX_ALLOWED_ORIGINS", "https://app.example")
    _, ok = await request(server, "GET", "/api/users", {"Origin": "https://app.example"})
    _, bad = await request(server, "GET", "/api/users", {"Origin": "https://evil.example"})
    _, none = await request(server, "GET", "/api/users")
    assert ok["access-control-allow-origin"] == "https://app.example"
    assert "access-control-allow-origin" not in bad
    assert "access-control-allow-origin" not in none
    assert all(h.get("access-control-allow-origin") != "*" for h in (ok, bad, none))


async def test_cross_origin_post_from_unknown_site_is_rejected(server):
    status, _ = await request(server, "POST", "/api/login", {"Origin": "https://evil.example"},
                              {"username": "x", "password": "y"})
    assert status == 403


async def test_same_origin_post_still_works(server):
    status, _ = await request(server, "POST", "/api/login", {"Origin": f"http://127.0.0.1:{server}"},
                              {"username": "x", "password": "y"})
    assert status == 200


def ws_headers(origin=None):
    h = {"Upgrade": "websocket", "Connection": "Upgrade", "Sec-WebSocket-Version": "13",
         "Sec-WebSocket-Key": base64.b64encode(os.urandom(16)).decode()}
    if origin:
        h["Origin"] = origin
    return h


async def upgrade_status(port, origin=None):
    """Sends a WebSocket upgrade and returns the status code of the first response line, then hangs up."""
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    try:
        hdrs = {"Host": f"127.0.0.1:{port}", **ws_headers(origin)}
        writer.write(("GET /ws HTTP/1.1\r\n" + "".join(f"{k}: {v}\r\n" for k, v in hdrs.items()) + "\r\n").encode())
        await writer.drain()
        return int((await asyncio.wait_for(reader.readline(), 5)).split()[1])
    finally:
        writer.close()


async def test_websocket_upgrade_origin_rules(server):
    assert await upgrade_status(server, f"http://127.0.0.1:{server}") == 101
    assert await upgrade_status(server, "https://evil.example") == 403


async def test_websocket_upgrade_without_origin_is_allowed(server):
    assert await upgrade_status(server) == 101
