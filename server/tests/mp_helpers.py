"""Shared helpers for the multiplayer tests (rooms, races, desktop relay lines)."""
import asyncio
import json

import apex_relay_server as srv
from conftest import WsClient


async def host_room(port, room="ROOM-1", token=None, **extra):
    c = await WsClient.connect(port)
    msg = {"type": "WS_HOST_ROOM", "roomId": room, **extra}
    if token:
        msg["token"] = token
    await c.send(msg)
    ok = await c.recv_type("WS_HOST_OK")
    return c, ok


async def join_room(port, room="ROOM-1", token=None, **extra):
    c = await WsClient.connect(port)
    msg = {"type": "WS_JOIN_ROOM", "roomId": room, **extra}
    if token:
        msg["token"] = token
    await c.send(msg)
    welcome = await c.recv_type("WS_WELCOME")
    return c, welcome


async def expect_no(client, mtype, timeout=0.3):
    """True if no frame of that type arrives within the timeout."""
    try:
        await client.recv_type(mtype, timeout=timeout)
    except (asyncio.TimeoutError, TimeoutError):
        return True
    return False


class Line:
    """A desktop-protocol client: one JSON object per line over TCP (the relay speaks this to desktop clients)."""

    def __init__(self, reader, writer):
        self.reader, self.writer = reader, writer

    @classmethod
    async def connect(cls, port):
        reader, writer = await asyncio.open_connection("127.0.0.1", port)
        return cls(reader, writer)

    async def send(self, obj):
        self.writer.write((json.dumps(obj) + "\n").encode("utf-8"))
        await self.writer.drain()

    async def recv(self, timeout=5):
        return json.loads(await asyncio.wait_for(self.reader.readline(), timeout))

    async def recv_type(self, mtype, timeout=5):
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


def mp_accounts(*names):
    """Registers accounts and returns {name: session token}."""
    out = {}
    for name in names:
        res = srv.db_register_user(name, "secret123")
        assert res["ok"], res
        out[name] = res["token"]
    return out


def db_rows(sql, *args):
    conn = srv.get_db()
    try:
        return [dict(r) for r in conn.execute(sql, args).fetchall()]
    finally:
        conn.close()
