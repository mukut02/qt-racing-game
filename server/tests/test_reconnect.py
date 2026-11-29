"""Plan M4: reconnect grace (15 s, resume token, ghosted car) and host leaving mid-race."""
import asyncio

import apex_relay_server as srv
import pytest
from conftest import WsClient
from mp_helpers import Line, host_room, join_room


@pytest.fixture
def short_grace(monkeypatch):
    monkeypatch.setattr(srv, "RECONNECT_GRACE_SECONDS", 0.6)
    return 0.6


def test_grace_is_fifteen_seconds_by_default():
    assert srv.RECONNECT_GRACE_SECONDS == 15.0


async def test_dropped_guest_is_ghosted_not_removed(server, short_grace):
    h, _ = await host_room(server)
    g, welcome = await join_room(server, name="Guest")
    token = welcome["resumeToken"]
    await g.close()
    state = await h.recv_type("WS_PEER_STATE")
    assert state == {"type": "WS_PEER_STATE", "id": 1, "connected": False,
                     "graceSeconds": short_grace}
    assert srv.WS_ROOMS["ROOM-1"]["members"][1]["connected"] is False
    assert token                                   # the token is what a reconnect needs
    await h.close()


async def test_resume_restores_the_same_seat(server, short_grace):
    h, _ = await host_room(server)
    g, welcome = await join_room(server, name="Guest")
    token = welcome["resumeToken"]
    await g.close()
    await h.recv_type("WS_PEER_STATE")
    g2 = await WsClient.connect(server)
    await g2.send({"type": "WS_RESUME_ROOM", "v": srv.PROTOCOL_VERSION, "roomId": "ROOM-1", "resumeToken": token})
    resumed = await g2.recv_type("WS_RESUMED")
    assert resumed["assignedId"] == 1
    assert {r["id"] for r in resumed["roster"]} == {0, 1}
    back = await h.recv_type("WS_PEER_STATE")
    assert back["connected"] is True and back["id"] == 1
    await asyncio.sleep(short_grace * 2)           # the expiry must not remove a resumed member
    assert 1 in srv.WS_ROOMS["ROOM-1"]["members"]
    await h.close()
    await g2.close()


async def test_a_wrong_token_cannot_take_a_seat(server, short_grace):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await g.close()
    await h.recv_type("WS_PEER_STATE")
    thief = await WsClient.connect(server)
    await thief.send({"type": "WS_RESUME_ROOM", "v": srv.PROTOCOL_VERSION, "roomId": "ROOM-1", "resumeToken": "not-the-token"})
    msg = await thief.recv_type("WS_RESUME_FAILED")
    assert "expired" in msg["reason"].lower()
    assert srv.WS_ROOMS["ROOM-1"]["members"][1]["connected"] is False
    await h.close()
    await thief.close()


async def test_seat_is_released_after_the_grace_period(server, short_grace):
    h, _ = await host_room(server)
    g, welcome = await join_room(server, name="Guest")
    token = welcome["resumeToken"]
    await g.close()
    left = await h.recv_type("WS_PEER_LEFT", timeout=3)
    assert left["id"] == 1 and left["reason"] == "timeout"
    assert 1 not in srv.WS_ROOMS["ROOM-1"]["members"]
    late = await WsClient.connect(server)
    await late.send({"type": "WS_RESUME_ROOM", "v": srv.PROTOCOL_VERSION, "roomId": "ROOM-1", "resumeToken": token})
    await late.recv_type("WS_RESUME_FAILED")
    await h.close()
    await late.close()


async def test_a_graceful_leave_has_no_grace(server, short_grace):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await g.send({"type": "WS_LEAVE_ROOM"})
    left = await h.recv_type("WS_PEER_LEFT")
    assert left["reason"] == "left"
    assert 1 not in srv.WS_ROOMS["ROOM-1"]["members"]
    await h.close()
    await g.close()


async def test_host_dropping_keeps_the_room_alive_and_migrates_the_host(server, short_grace):
    h, _ = await host_room(server)
    g, welcome = await join_room(server, name="Guest")
    assert welcome["host"] == 0
    await h.close()
    await g.recv_type("WS_PEER_STATE")
    assert "ROOM-1" in srv.WS_ROOMS                   # the room survives the host's drop
    migrated = await g.recv_type("WS_HOST_CHANGED", timeout=3)
    assert migrated["id"] == 1
    assert srv.WS_ROOMS["ROOM-1"]["host"] == 1
    await g.close()


async def test_host_who_comes_back_keeps_hosting(server, short_grace):
    h, ok = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await h.close()
    await g.recv_type("WS_PEER_STATE")
    h2 = await WsClient.connect(server)
    await h2.send({"type": "WS_RESUME_ROOM", "v": srv.PROTOCOL_VERSION, "roomId": "ROOM-1", "resumeToken": ok["resumeToken"]})
    await h2.recv_type("WS_RESUMED")
    assert srv.WS_ROOMS["ROOM-1"]["host"] == 0
    await h2.close()
    await g.close()


async def test_a_host_with_no_one_else_still_frees_the_room(server, short_grace):
    h, _ = await host_room(server)
    await h.close()
    for _ in range(50):
        if "ROOM-1" not in srv.WS_ROOMS:
            break
        await asyncio.sleep(0.02)
    assert "ROOM-1" not in srv.WS_ROOMS


# ---- desktop relay: the host's room is held for the grace period --------------------------------
async def register_relay_host(port, room="RELAY-1"):
    host = await Line.connect(port)
    await host.send({"type": "RELAY_REGISTER_HOST", "roomId": room, "name": "DeskHost", "players": 1,
                     "max": 8, "track": 0, "tod": 1, "car": 0, "protected": False, "v": srv.PROTOCOL_VERSION})
    reg = await host.recv_type("RELAY_REGISTERED")
    return host, reg["hostToken"]


async def test_relay_room_is_held_when_the_host_drops(server, short_grace):
    host, token = await register_relay_host(server)
    await host.close()
    for _ in range(50):
        if srv.ROOMS.get("RELAY-1", {}).get("writer") is None:
            break
        await asyncio.sleep(0.02)
    assert "RELAY-1" in srv.ROOMS                  # kept for the grace period
    assert "RELAY-1" not in [r["roomId"] for r in srv.public_room_list()]    # but not listed while held
    joiner = await Line.connect(server)
    await joiner.send({"type": "AUTH", "v": srv.PROTOCOL_VERSION, "roomId": "RELAY-1", "password": "", "name": "J"})
    failed = await joiner.recv_type("AUTH_FAILED")
    assert failed["code"] == "WRONG_ROOM"
    await joiner.close()


async def test_relay_host_can_reclaim_its_room_with_the_token(server, short_grace):
    host, token = await register_relay_host(server)
    await host.close()
    for _ in range(50):
        if srv.ROOMS.get("RELAY-1", {}).get("writer") is None:
            break
        await asyncio.sleep(0.02)
    again = await Line.connect(server)
    await again.send({"type": "RELAY_REGISTER_HOST", "roomId": "RELAY-1", "name": "DeskHost", "players": 1,
                      "hostToken": token, "v": srv.PROTOCOL_VERSION})
    await asyncio.sleep(0.05)
    assert srv.ROOMS["RELAY-1"]["writer"] is not None
    await asyncio.sleep(short_grace * 2)           # reclaimed: the expiry does nothing
    assert "RELAY-1" in srv.ROOMS
    await again.close()


async def test_relay_held_room_expires_without_its_host(server, short_grace):
    host, _ = await register_relay_host(server)
    await host.close()
    for _ in range(100):
        if "RELAY-1" not in srv.ROOMS:
            break
        await asyncio.sleep(0.02)
    assert "RELAY-1" not in srv.ROOMS


async def test_a_stranger_cannot_take_a_held_relay_room(server, short_grace):
    host, _ = await register_relay_host(server)
    await host.close()
    for _ in range(50):
        if srv.ROOMS.get("RELAY-1", {}).get("writer") is None:
            break
        await asyncio.sleep(0.02)
    stranger = await Line.connect(server)
    await stranger.send({"type": "RELAY_REGISTER_HOST", "roomId": "RELAY-1", "hostToken": "guess",
                         "v": srv.PROTOCOL_VERSION})
    refused = await stranger.recv_type("RELAY_REGISTER_REFUSED")
    assert "held" in refused["reason"]
    await stranger.close()


async def test_host_token_never_reaches_the_lobby(server):
    lobby = await Line.connect(server)
    await lobby.send({"type": "RELAY_SUBSCRIBE_LOBBY"})
    host, token = await register_relay_host(server)
    beacon = await lobby.recv_type("APEX_BEACON")
    assert "hostToken" not in beacon and token not in str(beacon)
    await lobby.close()
    await host.close()


async def test_a_new_host_cannot_take_a_room_held_for_its_host(server, short_grace):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await h.close()
    await g.recv_type("WS_PEER_STATE")
    usurper = await WsClient.connect(server)
    await usurper.send({"type": "WS_HOST_ROOM", "roomId": "ROOM-1", "name": "Usurper"})
    refused = await usurper.recv_type("WS_AUTH_FAILED")
    assert "already hosted" in refused["reason"]
    assert 1 in srv.WS_ROOMS["ROOM-1"]["members"]              # the held guest keeps its seat
    await usurper.close()
    await g.close()
