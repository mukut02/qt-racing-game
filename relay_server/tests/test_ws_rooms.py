import asyncio

import apex_relay_server as srv
from conftest import WsClient


async def host(port, room="ROOM-1", password="", name="Host"):
    c = await WsClient.connect(port)
    await c.send({"type": "WS_HOST_ROOM", "roomId": room, "password": password, "name": name})
    msg = await c.recv_type("WS_HOST_OK")
    assert msg["roomId"] == room
    return c


async def test_host_creates_room(server):
    h = await host(server)
    assert "ROOM-1" in srv.WS_ROOMS
    await h.close()


async def test_host_then_join_receives_welcome_and_peer_joined(server):
    h = await host(server)
    j = await WsClient.connect(server)
    await j.send({"type": "WS_JOIN_ROOM", "roomId": "room-1", "name": "Guest"})
    welcome = await j.recv_type("WS_WELCOME")
    assert welcome["assignedId"] == 1
    assert {r["name"] for r in welcome["roster"]} == {"Host", "Guest"}
    joined = await h.recv_type("WS_PEER_JOINED")
    assert joined["name"] == "Guest"
    await h.close()
    await j.close()


async def test_wrong_password_is_rejected(server):
    h = await host(server, password="letmein")
    j = await WsClient.connect(server)
    await j.send({"type": "WS_JOIN_ROOM", "roomId": "ROOM-1", "password": "wrong", "name": "Guest"})
    msg = await j.recv_type("WS_AUTH_FAILED")
    assert "Passkey" in msg["reason"]
    assert len(srv.WS_ROOMS["ROOM-1"]["members"]) == 1
    await h.close()
    await j.close()


async def test_correct_password_is_accepted(server):
    h = await host(server, password="letmein")
    j = await WsClient.connect(server)
    await j.send({"type": "WS_JOIN_ROOM", "roomId": "ROOM-1", "password": "letmein", "name": "Guest"})
    await j.recv_type("WS_WELCOME")
    await h.close()
    await j.close()


async def test_unknown_room_is_rejected(server):
    j = await WsClient.connect(server)
    await j.send({"type": "WS_JOIN_ROOM", "roomId": "NOPE", "name": "Guest"})
    msg = await j.recv_type("WS_AUTH_FAILED")
    assert "does not exist" in msg["reason"]
    await j.close()


async def test_room_list_broadcast_after_host(server):
    watcher = await WsClient.connect(server)
    await watcher.send({"type": "WS_SUBSCRIBE_LOBBY"})
    h = await host(server)
    for _ in range(10):
        lst = await watcher.recv_type("WS_ROOM_LIST")
        if any(r["roomId"] == "ROOM-1" for r in lst["rooms"]):
            break
    else:
        raise AssertionError("room never appeared in the lobby list")
    await h.close()
    await watcher.close()


async def test_leave_removes_member_and_notifies_host(server):
    h = await host(server)
    j = await WsClient.connect(server)
    await j.send({"type": "WS_JOIN_ROOM", "roomId": "ROOM-1", "name": "Guest"})
    await j.recv_type("WS_WELCOME")
    await j.send({"type": "WS_LEAVE_ROOM"})
    left = await h.recv_type("WS_PEER_LEFT")
    assert left["name"] == "Guest"
    assert list(srv.WS_ROOMS["ROOM-1"]["members"]) == [0]
    await h.close()
    await j.close()


async def test_room_is_cleaned_up_when_host_disconnects(server):
    h = await host(server)
    assert "ROOM-1" in srv.WS_ROOMS
    await h.close()
    for _ in range(50):
        if "ROOM-1" not in srv.WS_ROOMS:
            break
        await asyncio.sleep(0.05)
    assert "ROOM-1" not in srv.WS_ROOMS
    assert not srv.WS_CLIENT_ROOM
