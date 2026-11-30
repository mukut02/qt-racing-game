import asyncio
import logging
import struct

import apex_relay_server as srv
import pytest
from conftest import WsClient
from test_rate_limit import FakeClock


async def pair(server):
    host = await WsClient.connect(server)
    await host.send({"type": "WS_HOST_ROOM", "roomId": "TEL-ROOM"})
    await host.recv_type("WS_HOST_OK")
    guest = await WsClient.connect(server)
    await guest.send({"type": "WS_JOIN_ROOM", "roomId": "TEL-ROOM"})
    await guest.recv_type("WS_WELCOME")
    await host.recv_type("WS_PEER_JOINED")
    return host, guest


async def got_telem(client, timeout=0.4):
    try:
        return await client.recv_type("WS_TELEM", timeout=timeout)
    except (asyncio.TimeoutError, TimeoutError):
        return None


def test_limits_come_from_the_data_files():
    cars = max(c["maxSpeed"] for c in srv.load_data("cars")["cars"])
    engines = max(e["topSpeedBonus"] for e in srv.load_data("engines")["engines"])
    nitro = 1.0 + srv.load_data("feel")["nitro"]["topSpeedBonus"]
    assert abs(srv.max_car_speed_kmh() - min(250.0, cars + engines) * nitro) < 1e-9   # base speed clamped to 250, then nitro
    assert srv.max_car_speed_kmh() <= 250.0 * nitro


async def test_plausible_telemetry_is_relayed(server):
    host, guest = await pair(server)
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 1000, "x": 0.2, "s": 150})
    msg = await got_telem(host)
    assert msg and msg["z"] == 1000
    await host.close()
    await guest.close()


@pytest.mark.parametrize("bad,reason", [
    ({"z": 100, "x": 0.0, "s": 400}, "speed"),
    ({"z": 100, "x": 0.0, "s": -5}, "speed"),
    ({"z": 100, "x": 2.0, "s": 100}, "off_road"),
    ({"z": "100", "x": 0.0, "s": 100}, "bad_types"),
    ({"z": 100, "x": None, "s": 100}, "bad_types"),
    ({"z": True, "x": 0.0, "s": 100}, "bad_types"),
])
async def test_impossible_packets_are_dropped_and_logged(server, caplog, bad, reason):
    caplog.set_level(logging.WARNING, logger="apex")
    host, guest = await pair(server)
    await guest.send({"type": "WS_TELEM", "id": 1, **bad})
    assert await got_telem(host) is None
    assert any(getattr(r, "fields", {}).get("reason") == reason for r in caplog.records)
    await host.close()
    await guest.close()


async def test_a_teleport_is_dropped(server, monkeypatch):
    clock = FakeClock()
    monkeypatch.setattr(srv, "CLOCK", clock)
    host, guest = await pair(server)
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 1000, "x": 0.0, "s": 150})
    assert await got_telem(host)
    clock.advance(0.5)
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 1000 + 50000, "x": 0.0, "s": 150})      # 50 km in half a second
    assert await got_telem(host) is None
    clock.advance(0.5)
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 1000 + 15000 / 4, "x": 0.0, "s": 150})  # a normal advance
    assert await got_telem(host)
    await host.close()
    await guest.close()


async def test_a_restart_back_to_the_grid_is_allowed(server):
    host, guest = await pair(server)
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 90000, "x": 0.0, "s": 150})
    assert await got_telem(host)
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 0, "x": 0.0, "s": 0})
    assert await got_telem(host)
    await host.close()
    await guest.close()


async def test_repeat_offenders_are_kicked_with_1008(server):
    host, guest = await pair(server)
    for _ in range(srv.MAX_STRIKES):
        await guest.send({"type": "WS_TELEM", "id": 1, "z": 100, "x": 0.0, "s": 999})
    while True:
        hdr = await asyncio.wait_for(guest.reader.readexactly(2), 5)
        length = hdr[1] & 0x7F
        if length == 126:                       # the room list can be longer than 125 bytes
            length = struct.unpack("!H", await guest.reader.readexactly(2))[0]
        payload = await guest.reader.readexactly(length)
        if hdr[0] == 0x88:
            assert struct.unpack("!H", payload[:2])[0] == 1008
            break
    await host.close()
    await guest.close()


async def test_strikes_are_forgiven_after_a_clean_stretch(server, monkeypatch):
    clock = FakeClock()
    monkeypatch.setattr(srv, "CLOCK", clock)
    host, guest = await pair(server)
    for _ in range(srv.MAX_STRIKES - 1):
        await guest.send({"type": "WS_TELEM", "id": 1, "z": 100, "x": 0.0, "s": 999})
    await asyncio.sleep(0.2)                                  # let the server process the four strikes first
    clock.advance(srv.STRIKE_FORGIVE_SECONDS + 1)
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 100, "x": 0.0, "s": 999})     # first strike again, not the 5th
    await guest.send({"type": "WS_TELEM", "id": 1, "z": 200, "x": 0.0, "s": 100})
    assert await got_telem(host)                                                        # still connected
    await host.close()
    await guest.close()
