import asyncio
import json

import apex_relay_server as srv
from conftest import WsClient


async def test_join_without_version_is_refused(server):
    host = await WsClient.connect(server)
    await host.send({"type": "WS_HOST_ROOM", "roomId": "VER-ROOM"})
    await host.recv_type("WS_HOST_OK")
    old = await WsClient.connect(server)
    await old.send({"type": "WS_JOIN_ROOM", "roomId": "VER-ROOM", "v": 0})   # explicit v=0 is what an old client effectively sends
    msg = await old.recv_type("WS_AUTH_FAILED")
    assert msg["code"] == "version_mismatch" and "Update required" in msg["reason"]
    assert len(srv.WS_ROOMS["VER-ROOM"]["members"]) == 1          # nobody joined
    await host.close()
    await old.close()


async def test_message_with_no_version_field_at_all_is_refused(server):
    c = await WsClient.connect(server)
    await c.send({"type": "WS_HOST_ROOM", "roomId": "NO-V"}, add_version=False)
    assert (await c.recv_type("WS_AUTH_FAILED"))["code"] == "version_mismatch"
    assert "NO-V" not in srv.WS_ROOMS
    await c.close()


async def test_wrong_version_cannot_host(server):
    c = await WsClient.connect(server)
    await c.send({"type": "WS_HOST_ROOM", "roomId": "BAD-VER", "v": srv.PROTOCOL_VERSION + 1})
    msg = await c.recv_type("WS_AUTH_FAILED")
    assert msg["code"] == "version_mismatch"
    assert "BAD-VER" not in srv.WS_ROOMS
    await c.close()


async def test_current_version_is_accepted(server):
    c = await WsClient.connect(server)
    await c.send({"type": "WS_HOST_ROOM", "roomId": "OK-VER"})     # the test client adds the current version
    assert (await c.recv_type("WS_HOST_OK"))["roomId"] == "OK-VER"
    await c.close()


async def test_non_integer_version_is_a_mismatch(server):
    c = await WsClient.connect(server)
    await c.send({"type": "WS_HOST_ROOM", "roomId": "STR-VER", "v": "1"})
    assert (await c.recv_type("WS_AUTH_FAILED"))["code"] == "version_mismatch"
    await c.close()


async def test_desktop_relay_auth_without_version_is_refused(server):
    reader, writer = await asyncio.open_connection("127.0.0.1", server)
    writer.write(b'{"type":"AUTH","roomId":"ANY","password":"","name":"Old"}\n')
    await writer.drain()
    reply = json.loads(await asyncio.wait_for(reader.readline(), 5))
    writer.close()
    assert reply["type"] == "AUTH_FAILED" and reply["code"] == "version_mismatch"
