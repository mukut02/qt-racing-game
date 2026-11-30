"""Plan M5: the server picks the seed and start time, decides the finish order from validated progress, and pays
multiplayer rewards only from its own result (plus Glicko-2 ratings, plan M8)."""
import asyncio

import apex_relay_server as srv
import pytest
from mp_helpers import db_rows, expect_no, host_room, join_room, mp_accounts
from test_rate_limit import FakeClock

T0 = 1_000_000.0


@pytest.fixture
def clock(monkeypatch):
    c = FakeClock(T0)
    monkeypatch.setattr(srv, "CLOCK", c)
    monkeypatch.setattr(srv, "WALL", c)
    return c


async def start_race(host, guest, clock):
    await host.send({"type": "WS_START_RACE", "duration": 3.5})
    cd = await host.recv_type("WS_COUNTDOWN")
    await guest.recv_type("WS_COUNTDOWN")
    return cd


async def drive_race(host, guest, clock, start_at, guest_z_per_s, host_z_per_s, seconds=13):
    """Feeds one telemetry packet per second of fake time from both cars (the guest first)."""
    for k in range(1, seconds + 1):
        clock.t = start_at + k
        await guest.send({"type": "WS_TELEM", "id": 1, "z": guest_z_per_s * k, "x": 0.0, "s": 150})
        await asyncio.sleep(0.02)
        await host.send({"type": "WS_TELEM", "id": 0, "z": host_z_per_s * k, "x": 0.0, "s": 150})
        await asyncio.sleep(0.02)


async def test_server_picks_seed_and_start_time_and_broadcasts_both(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    cd = await start_race(h, g, clock)
    assert cd["duration"] == 3.5
    assert isinstance(cd["seed"], int) and 1 <= cd["seed"] < 2 ** 31
    assert cd["serverTime"] == int(T0 * 1000)
    assert cd["startAt"] - cd["serverTime"] == 3500          # the countdown is measured on the server's clock
    assert isinstance(cd["raceId"], str) and len(cd["raceId"]) == 16
    await h.close()
    await g.close()


async def test_a_client_cannot_choose_the_seed(server, clock):
    h, _ = await host_room(server)
    await h.send({"type": "WS_START_RACE", "duration": 3.5, "seed": 7, "startAt": 1})
    cd = await h.recv_type("WS_COUNTDOWN")
    assert cd["startAt"] > cd["serverTime"]                  # the client's startAt is ignored
    await h.close()


async def test_only_the_host_can_start_a_race(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await g.send({"type": "WS_START_RACE", "duration": 3.5})
    assert await expect_no(h, "WS_COUNTDOWN")
    await h.close()
    await g.close()


async def test_a_second_start_is_refused_while_racing(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await start_race(h, g, clock)
    await h.send({"type": "WS_START_RACE", "duration": 3.5})
    refused = await h.recv_type("WS_RACE_REFUSED")
    assert refused["reason"] == "race_in_progress"
    await h.close()
    await g.close()


async def test_finish_order_comes_from_the_servers_view_of_progress(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    cd = await start_race(h, g, clock)
    await drive_race(h, g, clock, T0 + 3.5, 4000, 3800)
    res = await h.recv_type("WS_RACE_RESULT", timeout=5)
    order = [r["id"] for r in res["results"]]
    assert order == [1, 0]                                   # the guest crossed 48000 first
    assert res["results"][0]["timeMs"] == 12000               # measured by the server, not claimed by the client
    assert res["results"][1]["position"] == 2
    assert res["raceId"] == cd["raceId"]
    await h.close()
    await g.close()


async def test_a_claim_before_the_green_light_is_not_a_finish(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await start_race(h, g, clock)
    clock.t = T0                                             # still on the grid
    await g.send({"type": "WS_TELEM", "id": 1, "z": 48000, "x": 0.0, "s": 150, "fin": True, "ft": 0.1})
    assert await expect_no(h, "WS_FINISH")
    await h.close()
    await g.close()


async def test_a_finish_faster_than_the_physics_allows_is_rejected(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    cd = await start_race(h, g, clock)
    clock.t = cd["startAt"] / 1000 + 1                       # 1 s after the green light: impossible for 48 km
    await g.send({"type": "WS_TELEM", "id": 1, "z": 48000, "x": 0.0, "s": 150})
    assert await expect_no(h, "WS_FINISH")
    assert srv.min_finish_ms() > 9_000          # the quickest legal lap: 48 km at the 250 km/h physics cap plus the nitro bonus
    await h.close()
    await g.close()


async def test_a_client_claimed_finish_without_the_distance_is_ignored(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    cd = await start_race(h, g, clock)
    clock.t = cd["startAt"] / 1000 + 12
    await g.send({"type": "WS_TELEM", "id": 1, "z": 20000, "x": 0.0, "s": 150, "fin": True, "ft": 12.0})
    assert await expect_no(h, "WS_FINISH")
    await h.close()
    await g.close()


async def test_a_racer_who_leaves_mid_race_is_a_dnf(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await start_race(h, g, clock)
    await g.send({"type": "WS_LEAVE_ROOM"})
    await h.recv_type("WS_PEER_LEFT")
    assert srv.WS_ROOMS["ROOM-1"]["race"] is not None         # the host is still racing
    for k in range(1, 14):
        clock.t = T0 + 3.5 + k
        await h.send({"type": "WS_TELEM", "id": 0, "z": 3800 * k, "x": 0.0, "s": 150})
        await asyncio.sleep(0.02)
    res = await h.recv_type("WS_RACE_RESULT", timeout=5)
    assert [(r["id"], r["position"]) for r in res["results"]] == [(0, 1), (1, 2)]
    assert res["results"][1]["timeMs"] is None                # no finish: the guest is classed as a DNF
    assert srv.WS_ROOMS["ROOM-1"]["race"] is None
    await h.close()


# ---- rewards and ratings from the server's result ---------------------------------------------------
async def wait_for_rows(sql, count, *args):
    for _ in range(100):
        rows = db_rows(sql, *args)
        if len(rows) >= count:
            return rows
        await asyncio.sleep(0.02)
    raise AssertionError(f"expected {count} rows, got {db_rows(sql, *args)}")


async def race_between_accounts(server, clock, tokens):
    """alice hosts and finishes second; bob joins and finishes first. Returns the raceId."""
    h, _ = await host_room(server, token=tokens["alice"])
    g, welcome = await join_room(server, token=tokens["bob"], name="bob")
    assert welcome["assignedId"] == 1
    cd = await start_race(h, g, clock)
    await drive_race(h, g, clock, T0 + 3.5, 4000, 3800)
    res = await h.recv_type("WS_RACE_RESULT", timeout=5)
    await h.close()
    await g.close()
    assert res["results"][0]["id"] == 1
    return cd["raceId"]


async def test_multiplayer_reward_comes_from_the_server_result(server, clock):
    tokens = mp_accounts("alice", "bob")
    race_id = await race_between_accounts(server, clock, tokens)
    await wait_for_rows("SELECT * FROM mp_results WHERE race_id = ?", 2, race_id)

    # alice was second. Her save claims a first place and a huge payout; the server pays its own second-place amount.
    res = srv.db_save_profile({"raceRecord": {"raceId": race_id, "position": 1, "coinsEarned": 99_999},
                               "coins": 999_999, "races": 1, "wins": 1, "podiums": 1}, tokens["alice"])
    assert res == {"ok": True}
    alice = srv.db_login_user("alice", "secret123")
    assert alice["coins"] == 500 + 563                          # (350 + 100) * 1.25, rounded up
    assert alice["wins"] == 0 and alice["podiums"] == 1 and alice["races"] == 1

    bob = srv.db_save_profile({"raceRecord": {"raceId": race_id, "position": 2, "coinsEarned": 1}, "coins": 1250,
                               "races": 1, "wins": 1, "podiums": 1}, tokens["bob"])
    assert bob == {"ok": True}
    bob_state = srv.db_login_user("bob", "secret123")
    assert bob_state["coins"] == 500 + 750                      # first place: (500 + 100) * 1.25, not the 1250 claimed
    assert bob_state["wins"] == 1


async def test_a_multiplayer_placing_is_paid_once(server, clock):
    tokens = mp_accounts("alice", "bob")
    race_id = await race_between_accounts(server, clock, tokens)
    await wait_for_rows("SELECT * FROM mp_results WHERE race_id = ?", 2, race_id)
    claim = {"raceRecord": {"raceId": race_id, "position": 1, "coinsEarned": 0}, "coins": 0, "races": 1, "wins": 1}
    srv.db_save_profile(dict(claim), tokens["bob"])
    before = srv.db_login_user("bob", "secret123")
    srv.db_save_profile(dict(claim), tokens["bob"])            # a replay
    after = srv.db_login_user("bob", "secret123")
    assert after["coins"] == before["coins"] and after["races"] == before["races"]


async def test_a_race_the_account_did_not_run_pays_nothing(server, clock):
    tokens = mp_accounts("alice", "bob", "carol")
    race_id = await race_between_accounts(server, clock, tokens)
    await wait_for_rows("SELECT * FROM mp_results WHERE race_id = ?", 2, race_id)
    carol = srv.db_save_profile({"raceRecord": {"raceId": race_id, "position": 1}, "coins": 99_999, "races": 1,
                                 "wins": 1}, tokens["carol"])
    assert carol == {"ok": True}
    state = srv.db_login_user("carol", "secret123")
    assert state["coins"] == 500 and state["races"] == 0 and state["wins"] == 0


async def test_an_unknown_race_id_is_not_paid(server, clock):
    tokens = mp_accounts("alice")
    srv.db_save_profile({"raceRecord": {"raceId": "made-up", "position": 1}, "coins": 99_999}, tokens["alice"])
    assert srv.db_login_user("alice", "secret123")["coins"] == 500


async def test_ratings_move_from_the_authoritative_result(server, clock):
    tokens = mp_accounts("alice", "bob")
    race_id = await race_between_accounts(server, clock, tokens)
    rows = await wait_for_rows("SELECT username, rating, rd, races FROM mp_ratings WHERE mode = 'classic'", 2)
    by_name = {r["username"].lower(): r for r in rows}
    assert by_name["bob"]["rating"] > 1500 > by_name["alice"]["rating"]
    assert by_name["alice"]["races"] == by_name["bob"]["races"] == 1
    assert by_name["bob"]["rd"] < 350                            # a game shrinks the uncertainty
    assert race_id


async def test_guests_are_not_rated(server, clock):
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await start_race(h, g, clock)
    await drive_race(h, g, clock, T0 + 3.5, 4000, 3800)
    await h.recv_type("WS_RACE_RESULT", timeout=5)
    await asyncio.sleep(0.1)
    assert db_rows("SELECT * FROM mp_ratings") == []
    await h.close()
    await g.close()
