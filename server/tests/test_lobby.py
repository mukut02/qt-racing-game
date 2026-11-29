"""Plan M6: ready checks, host kick and account ban, lobby chat limits, spectator slots."""
import apex_relay_server as srv
import pytest
from conftest import WsClient
from mp_helpers import expect_no, host_room, join_room, mp_accounts
from test_rate_limit import FakeClock

T0 = 2_000_000.0


@pytest.fixture
def clock(monkeypatch):
    c = FakeClock(T0)
    monkeypatch.setattr(srv, "CLOCK", c)
    monkeypatch.setattr(srv, "WALL", c)
    return c


# ---- ready checks -------------------------------------------------------------------------------
async def test_ready_check_starts_the_race_when_everyone_is_ready(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await h.send({"type": "WS_READY_CHECK", "timeout": 30})
    check = await g.recv_type("WS_READY_CHECK")
    assert check["timeout"] == 30 and check["deadline"] == int((T0 + 30) * 1000)
    await h.send({"type": "WS_START_RACE", "duration": 3.5})
    refused = await h.recv_type("WS_RACE_REFUSED")
    assert refused["reason"] == "not_everyone_ready"
    await g.send({"type": "WS_READY", "ready": True})
    cd = await h.recv_type("WS_COUNTDOWN")                     # the last ready press starts the race
    assert cd["duration"] == 3.5
    await h.close()
    await g.close()


async def test_host_can_force_the_start_after_the_timer(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await h.send({"type": "WS_READY_CHECK", "timeout": 5})
    await g.recv_type("WS_READY_CHECK")
    await h.send({"type": "WS_START_RACE", "duration": 3.5})
    assert (await h.recv_type("WS_RACE_REFUSED"))["reason"] == "not_everyone_ready"
    clock.t = T0 + 6                                          # past the 5 s timer
    await h.send({"type": "WS_START_RACE", "duration": 3.5})
    await h.recv_type("WS_COUNTDOWN")
    await h.close()
    await g.close()


async def test_readying_up_is_reset_when_a_new_check_starts(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await g.send({"type": "WS_READY", "ready": True})
    await h.recv_type("WS_READY")
    await h.send({"type": "WS_READY_CHECK", "timeout": 30})
    reset = None
    for _ in range(4):
        msg = await h.recv_type("WS_READY")
        if msg["id"] == 1:
            reset = msg
            break
    assert reset is not None and reset["ready"] is False
    await h.close()
    await g.close()


# ---- kick and ban --------------------------------------------------------------------------------
async def test_host_kicks_a_guest_who_can_come_back(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await h.send({"type": "WS_KICK", "id": 1})
    kicked = await g.recv_type("WS_KICKED")
    assert kicked["reason"] == "kicked"
    left = await h.recv_type("WS_PEER_LEFT")
    assert left["id"] == 1 and left["reason"] == "kicked"
    again, welcome = await join_room(server, name="Guest")     # a kick is not a ban
    assert welcome["assignedId"] == 1
    await h.close()
    await g.close()
    await again.close()


async def test_only_the_host_can_kick(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    other, _ = await join_room(server, name="Other")
    await g.send({"type": "WS_KICK", "id": 2})
    assert await expect_no(other, "WS_KICKED")
    assert 2 in srv.WS_ROOMS["ROOM-1"]["members"]
    for c in (h, g, other):
        await c.close()


async def test_ban_by_account_blocks_the_rejoin_for_the_room_lifetime(server, clock):
    tokens = mp_accounts("alice", "bob")
    h, _ = await host_room(server, token=tokens["alice"])
    g, _ = await join_room(server, token=tokens["bob"], name="bob")
    await h.send({"type": "WS_BAN", "id": 1})
    banned = await g.recv_type("WS_KICKED")
    assert banned["reason"] == "banned"
    retry = await WsClient.connect(server)
    await retry.send({"type": "WS_JOIN_ROOM", "roomId": "ROOM-1", "name": "bob-alt", "token": tokens["bob"]})
    refused = await retry.recv_type("WS_AUTH_FAILED")
    assert "banned" in refused["reason"]
    await h.close()
    await g.close()
    await retry.close()


async def test_a_guest_cannot_be_banned_only_kicked(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await h.send({"type": "WS_BAN", "id": 1})
    notice = await h.recv_type("WS_NOTICE")
    assert notice["reason"] == "guest_cannot_be_banned"
    assert (await g.recv_type("WS_KICKED"))["reason"] == "kicked"
    await h.close()
    await g.close()


# ---- chat ---------------------------------------------------------------------------------------
async def test_chat_is_cut_to_200_characters(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await g.send({"type": "WS_CHAT", "text": "x" * 300})
    msg = await h.recv_type("WS_CHAT")
    assert len(msg["text"]) == 200 and msg["id"] == 1 and msg["name"] == "Guest"
    await h.close()
    await g.close()


async def test_control_characters_are_removed_from_chat(server, clock):
    assert srv.clean_chat_text("hi\x00there\n\x07 ") == "hi there"
    assert srv.clean_chat_text("   ") == ""
    assert srv.clean_chat_text(42) == ""
    h, _ = await host_room(server)
    await h.send({"type": "WS_CHAT", "text": "gg\x1b[2J"})
    msg = await h.recv_type("WS_CHAT")
    assert "\x1b" not in msg["text"]
    await h.close()


async def test_chat_is_rate_limited(server, clock):
    h, _ = await host_room(server)
    for _ in range(srv.CHAT_PER_MINUTE + 2):
        await h.send({"type": "WS_CHAT", "text": "spam"})
    delivered = 0
    while True:
        msg = await h.recv(timeout=5)
        if msg["type"] == "WS_CHAT":
            delivered += 1
        elif msg["type"] == "WS_CHAT_REJECTED":
            assert msg["reason"] == "rate_limited" and msg["retryAfter"] >= 1
            break
    assert delivered == srv.CHAT_PER_MINUTE
    await h.close()


# ---- spectators ---------------------------------------------------------------------------------
async def test_spectators_get_their_own_ids_and_no_racing_rights(server, clock):
    h, _ = await host_room(server)
    s, welcome = await join_room(server, name="Watcher", spectator=True)
    assert welcome["role"] == "spectator" and welcome["assignedId"] == 100
    await s.send({"type": "WS_START_RACE", "duration": 3.5})
    assert await expect_no(h, "WS_COUNTDOWN")
    await s.send({"type": "WS_TELEM", "id": 100, "z": 100, "x": 0.0, "s": 100})
    assert await expect_no(h, "WS_TELEM")
    await h.close()
    await s.close()


async def test_four_spectator_slots_then_refusal(server, clock):
    h, _ = await host_room(server)
    seats = []
    for i in range(4):
        c, w = await join_room(server, name=f"S{i}", spectator=True)
        seats.append(c)
        assert w["assignedId"] == 100 + i
    late = await WsClient.connect(server)
    await late.send({"type": "WS_JOIN_ROOM", "roomId": "ROOM-1", "name": "Late", "spectator": True})
    assert "No spectator slots" in (await late.recv_type("WS_AUTH_FAILED"))["reason"]
    for c in seats + [h, late]:
        await c.close()


async def test_spectators_do_not_use_racing_slots(server, clock):
    h, _ = await host_room(server)
    players = [h]
    for i in range(7):
        c, _ = await join_room(server, name=f"P{i}")
        players.append(c)
    ninth = await WsClient.connect(server)
    await ninth.send({"type": "WS_JOIN_ROOM", "roomId": "ROOM-1", "name": "Ninth"})
    assert "Room is full" in (await ninth.recv_type("WS_AUTH_FAILED"))["reason"]
    watcher, welcome = await join_room(server, name="Watcher", spectator=True)   # still allowed
    assert welcome["role"] == "spectator"
    for c in players + [ninth, watcher]:
        await c.close()
