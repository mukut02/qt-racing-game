"""Plan M9: a scripted desktop client and a scripted WebSocket client join the same room and finish a race together."""
import asyncio

import apex_relay_server as srv
import pytest
from mp_helpers import Line, host_room, join_room
from test_rate_limit import FakeClock

T0 = 3_000_000.0


@pytest.fixture
def clock(monkeypatch):
    c = FakeClock(T0)
    monkeypatch.setattr(srv, "CLOCK", c)
    monkeypatch.setattr(srv, "WALL", c)
    return c


async def desktop_join(port, room="ROOM-1", password="", name="DeskDriver", car=1):
    desk = await Line.connect(port)
    await desk.send({"type": "AUTH", "v": srv.PROTOCOL_VERSION, "roomId": room, "password": password,
                     "name": name, "carModel": car, "udpPort": 0})
    welcome = await desk.recv_type("WELCOME")
    return desk, welcome


async def test_desktop_and_browser_clients_finish_one_race_together(server, clock):
    host, _ = await host_room(server)                        # the browser host
    desk, welcome = await desktop_join(server)               # the scripted desktop client
    assert welcome["assignedId"] == 1 and welcome["peerId"] == 1
    assert welcome["trackTheme"] == 0 and welcome["timeOfDay"] == 1
    assert {r["name"] for r in welcome["roster"]} == {"HostDriver", "DeskDriver"}
    web, web_welcome = await join_room(server, name="WebDriver")   # the scripted WebSocket client
    assert web_welcome["assignedId"] == 2
    await host.recv_type("WS_PEER_JOINED")

    # Telemetry crosses both ways, with the server setting the sender's id.
    await desk.send({"type": "TELEM", "id": 1, "z": 500, "x": 0.0, "s": 120, "c": 1})
    seen = await web.recv_type("WS_TELEM")
    assert seen["id"] == 1 and seen["z"] == 500
    await web.send({"type": "WS_TELEM", "id": 2, "z": 500, "x": 0.0, "s": 100, "c": 0})
    back = await desk.recv_type("TELEM")
    assert back["id"] == 2 and back["z"] == 500

    # One race: the host starts it, and the desktop and browser clients both receive the countdown.
    await host.send({"type": "WS_START_RACE", "duration": 3.5})
    cd_desk = await desk.recv_type("COUNTDOWN_START")
    cd_web = await web.recv_type("WS_COUNTDOWN")
    assert cd_desk["raceId"] == cd_web["raceId"] and cd_desk["seed"] == cd_web["seed"]
    assert cd_desk["startAt"] - cd_desk["serverTime"] == 3500

    start = T0 + 3.5
    for k in range(1, 15):
        clock.t = start + k
        await desk.send({"type": "TELEM", "id": 1, "z": 4000 * k, "x": 0.0, "s": 150, "c": 1})
        await asyncio.sleep(0.02)
        await web.send({"type": "WS_TELEM", "id": 2, "z": 3900 * k, "x": 0.0, "s": 150, "c": 0})
        await asyncio.sleep(0.02)
        await host.send({"type": "WS_TELEM", "id": 0, "z": 3600 * k, "x": 0.0, "s": 150, "c": 0})
        await asyncio.sleep(0.02)

    res_desk = await desk.recv_type("RACE_RESULT", timeout=5)
    res_web = await web.recv_type("WS_RACE_RESULT", timeout=5)
    assert res_desk["raceId"] == res_web["raceId"] == cd_web["raceId"]
    order = [(r["id"], r["position"]) for r in res_web["results"]]
    assert order == [(1, 1), (2, 2), (0, 3)]               # the desktop car crossed first, then the browser car
    assert res_desk["results"] == res_web["results"]
    for c in (host, desk, web):
        await c.close()


async def test_a_desktop_client_with_the_wrong_password_is_refused_as_a_line(server, clock):
    host, _ = await host_room(server, password="letmein")
    desk = await Line.connect(server)
    await desk.send({"type": "AUTH", "v": srv.PROTOCOL_VERSION, "roomId": "ROOM-1", "password": "nope",
                     "name": "Desk", "carModel": 0})
    refused = await desk.recv_type("AUTH_FAILED")
    assert "Passkey" in refused["reason"]
    assert srv.WS_ROOMS["ROOM-1"]["members"].keys() == {0}
    await desk.close()
    await host.close()


async def test_a_desktop_drop_keeps_its_seat_for_the_grace_period(server, clock, monkeypatch):
    monkeypatch.setattr(srv, "RECONNECT_GRACE_SECONDS", 5.0)
    host, _ = await host_room(server)
    desk, _ = await desktop_join(server)
    await desk.close()
    state = await host.recv_type("WS_PEER_STATE")
    assert state["id"] == 1 and state["connected"] is False
    await host.close()


async def test_the_bridge_translates_both_ways():
    lines = []

    class Sink:
        def write(self, data):
            lines.append(data)

    bridge = srv.DesktopLineBridge(Sink())
    bridge.write(srv.ws_encode_text('{"type":"WS_CHAT","id":3,"name":"Ann","text":"hi"}'))
    assert lines and b'"type":"CHAT"' in lines[0] and b'"sender":"Ann"' in lines[0]
    assert srv.desktop_to_ws({"type": "TELEM", "z": 1, "x": 0, "s": 2})["type"] == "WS_TELEM"
    assert srv.desktop_to_ws({"type": "UNKNOWN"}) is None
    big = srv.ws_encode_text("x" * 300)
    assert srv.ws_frame_payload(big) == b"x" * 300
