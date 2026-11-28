import asyncio
import base64
import json
import os
import struct
import sys

import pytest
import pytest_asyncio

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import apex_relay_server as srv  # noqa: E402  (imported after sys.path tweak)


@pytest.fixture(autouse=True)
def temp_db(tmp_path, monkeypatch):
    """Every test gets its own database file; the real one is never touched."""
    monkeypatch.setenv("APEX_DB_PATH", str(tmp_path / "test_accounts.db"))
    monkeypatch.setenv("APEX_PBKDF2_ITERATIONS", "1000")   # fast; production default is 600,000
    yield tmp_path / "test_accounts.db"


@pytest.fixture(autouse=True)
def clean_server_state():
    srv.reset_rate_limits()
    for d in (srv.WS_ROOMS, srv.WS_CLIENT_ROOM, srv.ROOMS, srv.WRITER_TO_ROOM, srv.PENDING_TUNNELS):
        d.clear()
    srv.WS_CLIENTS.clear()
    srv.SUBSCRIBERS.clear()
    yield


@pytest_asyncio.fixture
async def server(temp_db):
    """Starts the real server on an ephemeral port and yields that port."""
    s = await asyncio.start_server(srv.handle_client, "127.0.0.1", 0)
    port = s.sockets[0].getsockname()[1]
    try:
        yield port
    finally:
        s.close()
        try:   # a failing test can leave a client connected; never let that hang the whole run
            await asyncio.wait_for(s.wait_closed(), 2)
        except asyncio.TimeoutError:
            pass


async def http_request(port, method, path, payload=None):
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    body = json.dumps(payload).encode() if payload is not None else b""
    req = (f"{method} {path} HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\n"
           f"Content-Length: {len(body)}\r\n\r\n").encode() + body
    writer.write(req)
    await writer.drain()
    raw = await asyncio.wait_for(reader.read(), timeout=5)
    writer.close()
    head, _, rest = raw.partition(b"\r\n\r\n")
    status = int(head.split()[1])
    return status, rest


async def http_json(port, method, path, payload=None):
    status, body = await http_request(port, method, path, payload)
    return status, json.loads(body)


class WsClient:
    """Minimal RFC 6455 client (masked text frames) for talking to /ws."""

    def __init__(self, reader, writer):
        self.reader, self.writer = reader, writer

    @classmethod
    async def connect(cls, port):
        reader, writer = await asyncio.open_connection("127.0.0.1", port)
        key = base64.b64encode(os.urandom(16)).decode()
        writer.write((f"GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                      f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        await writer.drain()
        while (await asyncio.wait_for(reader.readline(), 5)) not in (b"\r\n", b""):
            pass
        return cls(reader, writer)

    async def send(self, obj, add_version=True):
        if add_version and obj.get("type") in ("WS_HOST_ROOM", "WS_JOIN_ROOM"):
            obj = {"v": srv.PROTOCOL_VERSION, **obj}          # tests override "v" explicitly to test mismatches
        payload = json.dumps(obj).encode()
        mask = os.urandom(4)
        n = len(payload)
        hdr = bytearray([0x81])
        if n < 126:
            hdr.append(0x80 | n)
        elif n < 65536:
            hdr.append(0x80 | 126)
            hdr.extend(struct.pack("!H", n))
        else:
            hdr.append(0x80 | 127)
            hdr.extend(struct.pack("!Q", n))
        masked = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
        self.writer.write(bytes(hdr) + mask + masked)
        await self.writer.drain()

    async def recv(self, timeout=5):
        hdr = await asyncio.wait_for(self.reader.readexactly(2), timeout)
        length = hdr[1] & 0x7F
        if length == 126:
            length = struct.unpack("!H", await self.reader.readexactly(2))[0]
        data = await self.reader.readexactly(length)
        return json.loads(data)

    async def recv_type(self, mtype, timeout=5):
        """Reads frames until one of the wanted type arrives (room-list broadcasts are interleaved)."""
        while True:
            msg = await self.recv(timeout)
            if msg.get("type") == mtype:
                return msg

    async def close(self):
        self.writer.close()
        try:
            await self.writer.wait_closed()
        except Exception:
            pass
