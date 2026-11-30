"""Plans M4 to M8 for desktop clients: a desktop client hosts, joins and resumes a server room over the desktop line
protocol, so its races get a server seed, a server result, a payout claim by race id and a rating."""
import asyncio

import apex_relay_server as srv
import pytest
from mp_helpers import Line, db_rows, host_room, join_room, mp_accounts
from test_race_authority import T0, drive_race, wait_for_rows
from test_rate_limit import FakeClock


@pytest.fixture
def clock(monkeypatch):
    c = FakeClock(T0)
    monkeypatch.setattr(srv, "CLOCK", c)
    monkeypatch.setattr(srv, "WALL", c)
    return c


async def desk_host(port, room="DESK-1", token=None, **extra):
    d = await Line.connect(port)
    msg = {"type": "HOST_ROOM", "v": srv.PROTOCOL_VERSION, "roomId": room, "name": "DeskHost", "carModel": 1,
           "trackTheme": 2, "timeOfDay": 0, **extra}
    if token:
        msg["token"] = token
    await d.send(msg)
    return d, await d.recv_type("HOST_OK")


async def desk_join(port, room="DESK-1", token=None, **extra):
    d = await Line.connect(port)
    msg = {"type": "AUTH", "v": srv.PROTOCOL_VERSION, "roomId": room, "name": "DeskGuest", "carModel": 0, **extra}
    if token:
        msg["token"] = token
    await d.send(msg)
    return d, await d.recv_type("WELCOME")


async def test_a_desktop_client_hosts_a_server_room_and_gets_a_resume_token(server):
    d, ok = await desk_host(server)
    assert ok["roomId"] == "DESK-1" and ok["resumeToken"]
    assert "DESK-1" in srv.WS_ROOMS
    room = srv.WS_ROOMS["DESK-1"]
    assert room["theme"] == 2 and room["tod"] == 0 and room["host"] == 0
    await d.close()


async def test_hosting_needs_the_right_version_and_a_free_name(server):
    d = await Line.connect(server)
    await d.send({"type": "HOST_ROOM", "v": 999, "roomId": "DESK-1"})
    refused = await d.recv_type("AUTH_FAILED")
    assert refused["code"] == "version_mismatch"
    first, _ = await desk_host(server)
    second = await Line.connect(server)
    await second.send({"type": "HOST_ROOM", "v": srv.PROTOCOL_VERSION, "roomId": "DESK-1"})
    assert "already hosted" in (await second.recv_type("AUTH_FAILED"))["reason"]
    await first.close()


async def test_desktop_and_browser_players_share_the_room_and_a_welcome_carries_the_resume_token(server):
    host, _ = await desk_host(server)
    guest, welcome = await desk_join(server)
    assert welcome["peerId"] == 1 and welcome["resumeToken"] and welcome["role"] == "player"
    web, web_welcome = await join_room(server, room="DESK-1", name="Web")
    assert web_welcome["assignedId"] == 2
    joined = await host.recv_type("PEER_JOINED")
    assert joined["id"] == 1
    await host.close()
    await guest.close()
    await web.close()


async def test_a_dropped_desktop_player_resumes_the_seat_within_the_grace_period(server):
    host, _ = await desk_host(server)
    guest, welcome = await desk_join(server)
    token = welcome["resumeToken"]
    await guest.close()
    state = await host.recv_type("PEER_STATE")
    assert state["id"] == 1 and state["connected"] is False and state["graceSeconds"] == srv.RECONNECT_GRACE_SECONDS
    back = await Line.connect(server)
    await back.send({"type": "RESUME", "v": srv.PROTOCOL_VERSION, "roomId": "DESK-1", "resumeToken": token})
    resumed = await back.recv_type("RESUMED")
    assert resumed["peerId"] == 1 and resumed["trackTheme"] == 2
    again = await host.recv_type("PEER_STATE")
    assert again["connected"] is True
    await host.close()
    await back.close()


async def test_a_wrong_resume_token_is_refused(server):
    host, _ = await desk_host(server)
    guest, _ = await desk_join(server)
    await guest.close()
    await host.recv_type("PEER_STATE")
    thief = await Line.connect(server)
    await thief.send({"type": "RESUME", "v": srv.PROTOCOL_VERSION, "roomId": "DESK-1", "resumeToken": "guess"})
    assert (await thief.recv_type("RESUME_FAILED"))["reason"]
    await host.close()


async def test_a_desktop_host_runs_the_ready_check_and_everyone_ready_starts_the_race(server, clock):
    host, _ = await desk_host(server)
    guest, _ = await desk_join(server)
    await host.send({"type": "READY_CHECK", "timeout": 20})
    check = await guest.recv_type("READY_CHECK")
    assert check["timeout"] == 20 and check["deadline"] > 0
    await guest.send({"type": "READY", "ready": True})
    cd = await guest.recv_type("COUNTDOWN_START")             # the host is ready from the start; the guest completes it
    assert cd["raceId"] and cd["seed"] and cd["startAt"] - cd["serverTime"] == 3500
    await host.close()
    await guest.close()


async def test_the_host_can_force_the_start_and_only_the_host(server, clock):
    host, _ = await desk_host(server)
    guest, _ = await desk_join(server)
    await guest.send({"type": "START_RACE", "duration": 3.5})     # not the host: nothing happens
    await asyncio.sleep(0.1)
    assert srv.WS_ROOMS["DESK-1"]["race"] is None
    await host.send({"type": "START_RACE", "duration": 3.5})
    assert (await guest.recv_type("COUNTDOWN_START"))["raceId"]
    await host.close()
    await guest.close()


async def test_kick_and_ban_by_a_desktop_host(server):
    tokens = mp_accounts("alice", "bob")
    host, _ = await desk_host(server, token=tokens["alice"])
    guest, welcome = await desk_join(server, token=tokens["bob"], name="bob")
    await host.send({"type": "BAN", "id": welcome["peerId"]})
    kicked = await guest.recv_type("KICKED")
    assert kicked["reason"] == "banned"
    again = await Line.connect(server)
    await again.send({"type": "AUTH", "v": srv.PROTOCOL_VERSION, "roomId": "DESK-1", "name": "bob", "token": tokens["bob"]})
    assert "banned" in (await again.recv_type("AUTH_FAILED"))["reason"]
    await host.close()


async def test_a_guest_cannot_kick(server):
    host, _ = await desk_host(server)
    a, wa = await desk_join(server, name="A")
    b, wb = await desk_join(server, name="B")
    await a.send({"type": "KICK", "id": wb["peerId"]})
    await asyncio.sleep(0.1)
    assert wb["peerId"] in srv.WS_ROOMS["DESK-1"]["members"]
    for c in (host, a, b):
        await c.close()


async def test_ping_returns_the_server_clock_for_alignment(server, clock):
    d, _ = await desk_host(server)
    await d.send({"type": "PING", "t": 12345})
    pong = await d.recv_type("PONG")
    assert pong["t"] == 12345 and pong["serverTime"] == int(T0 * 1000)
    await d.close()


async def test_a_desktop_race_is_rated_and_paid_from_the_server_result(server, clock):
    tokens = mp_accounts("alice", "bob")
    host, _ = await desk_host(server, token=tokens["alice"])
    guest, welcome = await desk_join(server, token=tokens["bob"], name="bob")
    await host.send({"type": "START_RACE", "duration": 3.5})
    cd = await guest.recv_type("COUNTDOWN_START")
    await host.recv_type("COUNTDOWN_START")
    start = cd["startAt"] / 1000
    for k in range(1, 14):
        clock.t = start + k
        await guest.send({"type": "TELEM", "id": 1, "z": 4000 * k, "x": 0.0, "s": 150, "c": 0})
        await asyncio.sleep(0.02)
        await host.send({"type": "TELEM", "id": 0, "z": 3800 * k, "x": 0.0, "s": 150, "c": 1})
        await asyncio.sleep(0.02)
    result = await host.recv_type("RACE_RESULT", timeout=5)
    assert result["raceId"] == cd["raceId"]
    assert [r["id"] for r in result["results"]] == [1, 0]
    rows = await wait_for_rows("SELECT username, rating FROM mp_ratings WHERE mode = 'classic'", 2)
    by = {r["username"]: r["rating"] for r in rows}
    assert by["bob"] > 1500 > by["alice"]
    # Bob claims his payout by race id, once.
    paid = srv.db_save_profile({"raceRecord": {"raceId": cd["raceId"], "position": 1}, "coins": 99999, "races": 1, "wins": 1}, tokens["bob"])
    assert paid["ok"]
    coins = srv.db_login_user("bob", "secret123")["coins"]
    assert 500 < coins < 5000                                 # the server's payout, not the 99,999 claimed
    again = srv.db_save_profile({"raceRecord": {"raceId": cd["raceId"], "position": 1}, "coins": 99999}, tokens["bob"])
    assert srv.db_login_user("bob", "secret123")["coins"] <= coins
    await host.close()
    await guest.close()


async def test_chat_from_a_desktop_player_is_cut_and_reaches_the_room(server):
    host, _ = await desk_host(server)
    guest, _ = await desk_join(server)
    await guest.send({"type": "CHAT", "text": "x" * 500})
    chat = await host.recv_type("CHAT")
    assert len(chat["text"]) == 200 and chat["sender"] == "DeskGuest"
    await host.close()
    await guest.close()


async def test_the_room_shows_in_the_public_list_with_its_lock(server):
    from conftest import http_json
    host, _ = await desk_host(server, password="secret")
    status, data = await http_json(server, "GET", "/api/rooms")
    assert status == 200
    room = next(r for r in data["rooms"] if r["roomId"] == "DESK-1")
    assert room["protected"] is True
    assert "password" not in room
    await host.close()
