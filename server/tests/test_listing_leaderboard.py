"""Plan M7 (public room list) and M8 (leaderboard, best laps)."""
import json

import apex_relay_server as srv
from conftest import http_json
from mp_helpers import db_rows, host_room, join_room, mp_accounts


# ---- M7: GET /api/rooms -------------------------------------------------------------------------
async def test_room_list_shows_counts_track_lock_and_region(server, monkeypatch):
    monkeypatch.setenv("APEX_REGION", "eu-west")
    h, _ = await host_room(server, password="hunter22", roomName="Night Run", theme=2, name="SecretDriver")
    g, _ = await join_room(server, password="hunter22", name="OtherDriver")
    status, body = await http_json(server, "GET", "/api/rooms")
    assert status == 200 and body["ok"] is True
    (room,) = body["rooms"]
    assert room == {"roomId": "ROOM-1", "name": "Night Run", "players": 2, "max": 8, "spectators": 0, "track": 2,
                    "locked": True, "protected": True, "region": "eu-west"}
    await h.close()
    await g.close()


async def test_room_list_never_leaks_passwords_or_member_names(server):
    h, _ = await host_room(server, password="topsecret-pass", name="SecretDriver")
    g, _ = await join_room(server, password="topsecret-pass", name="QuietGuest")
    _, raw = await http_json(server, "GET", "/api/rooms")
    text = json.dumps(raw)
    assert "topsecret-pass" not in text
    assert "SecretDriver" not in text and "QuietGuest" not in text
    assert srv.WS_ROOMS["ROOM-1"]["password"] not in text        # not even the stored hash
    await h.close()
    await g.close()


async def test_spectators_are_counted_separately(server):
    h, _ = await host_room(server)
    s, _ = await join_room(server, spectator=True, name="Watcher")
    _, body = await http_json(server, "GET", "/api/rooms")
    assert body["rooms"][0]["players"] == 1 and body["rooms"][0]["spectators"] == 1
    await h.close()
    await s.close()


async def test_a_room_whose_host_dropped_is_not_listed(server, monkeypatch):
    monkeypatch.setattr(srv, "RECONNECT_GRACE_SECONDS", 5.0)
    h, _ = await host_room(server)
    g, _ = await join_room(server, name="Guest")
    await h.close()
    await g.recv_type("WS_PEER_STATE")
    _, body = await http_json(server, "GET", "/api/rooms")
    assert body["rooms"] == []
    await g.close()


# ---- M8: ratings, best laps and the leaderboard -----------------------------------------------------
def seed_ratings(rows):
    conn = srv.get_db()
    try:
        for name, rating in rows:
            conn.execute("INSERT INTO mp_ratings (username, mode, rating, rd, volatility, races, updated_at) "
                         "VALUES (?, 'classic', ?, 90, 0.06, 3, '2026-01-01T00:00:00+00:00')", (name, rating))
        conn.commit()
    finally:
        conn.close()


async def test_rating_leaderboard_is_paginated_and_ordered(server):
    seed_ratings([("ann", 1700), ("ben", 1600), ("cy", 1500), ("dee", 1400), ("eve", 1300)])
    _, first = await http_json(server, "GET", "/api/leaderboard?mode=classic&page=1&pageSize=2")
    assert first["ok"] and first["kind"] == "rating" and first["total"] == 5
    assert [e["username"] for e in first["entries"]] == ["ann", "ben"]
    assert [e["rank"] for e in first["entries"]] == [1, 2]
    assert first["entries"][0]["rating"] == 1700 and first["entries"][0]["rd"] == 90
    _, last = await http_json(server, "GET", "/api/leaderboard?mode=classic&page=3&pageSize=2")
    assert [e["username"] for e in last["entries"]] == ["eve"] and last["entries"][0]["rank"] == 5


async def test_leaderboard_rejects_bad_queries(server):
    for query in ("mode=bogus", "mode=classic&track=99", "mode=classic&track=abc", "mode=classic&page=x"):
        _, body = await http_json(server, "GET", "/api/leaderboard?" + query)
        assert body["ok"] is False, query


async def test_page_size_is_capped(server):
    seed_ratings([(f"p{i:03d}", 1500 - i) for i in range(3)])
    _, body = await http_json(server, "GET", "/api/leaderboard?mode=classic&pageSize=5000")
    assert body["pageSize"] == 100 and len(body["entries"]) == 3


def submit(token, **fields):
    payload = {"mode": "classic", "track": 0, "carId": 0, "lapMs": 60_000, **fields}
    return srv.db_submit_best_lap(token, payload["mode"], payload["track"], payload["carId"], payload["lapMs"])


def test_a_lap_faster_than_the_physics_allows_is_refused():
    token = mp_accounts("racer")["racer"]
    assert submit(token, lapMs=srv.min_finish_ms() - 1)["ok"] is False
    assert submit(token, lapMs=srv.min_finish_ms())["ok"] is True


def test_best_lap_keeps_the_fastest_time_per_account_track_mode_and_car():
    token = mp_accounts("racer")["racer"]
    assert submit(token, lapMs=60_000)["bestMs"] == 60_000
    assert submit(token, lapMs=70_000)["bestMs"] == 60_000          # slower: kept as is
    assert submit(token, lapMs=55_000)["bestMs"] == 55_000          # faster: replaces it
    rows = db_rows("SELECT lap_ms FROM best_laps WHERE username = 'racer'")
    assert [r["lap_ms"] for r in rows] == [55_000]


def test_a_lap_needs_an_owned_car_a_known_track_and_mode_and_a_session():
    token = mp_accounts("racer")["racer"]
    assert submit(token, carId=1)["ok"] is False                   # car 1 is not owned by a new account
    assert submit(token, track=9)["ok"] is False
    assert submit(token, mode="bogus")["ok"] is False
    assert srv.db_submit_best_lap("not-a-token", "classic", 0, 0, 60_000)["ok"] is False
    assert srv.db_submit_best_lap(None, "classic", 0, 0, 60_000)["ok"] is False


def test_a_lap_is_rate_limited_per_account():
    token = mp_accounts("racer")["racer"]
    results = [submit(token, lapMs=60_000 + i) for i in range(40)]
    assert any(r.get("retryAfter") for r in results)
    assert results[0]["ok"] is True


async def test_best_laps_are_listed_per_track(server):
    tokens = mp_accounts("alice", "bob")
    assert submit(tokens["alice"], lapMs=55_000)["ok"]
    assert submit(tokens["bob"], lapMs=61_000)["ok"]
    _, body = await http_json(server, "GET", "/api/leaderboard?mode=classic&track=0")
    assert body["kind"] == "best_laps" and body["total"] == 2
    assert [(e["username"], e["lapMs"]) for e in body["entries"]] == [("alice", 55_000), ("bob", 61_000)]
    _, other_track = await http_json(server, "GET", "/api/leaderboard?mode=classic&track=1")
    assert other_track["total"] == 0


async def test_deleting_an_account_removes_its_ratings_and_laps(server):
    tokens = mp_accounts("gone")
    submit(tokens["gone"], lapMs=60_000)
    seed_ratings([("gone", 1600)])
    assert srv.db_delete_account(tokens["gone"], "secret123")["ok"] is True
    assert db_rows("SELECT * FROM best_laps WHERE username = 'gone'") == []
    assert db_rows("SELECT * FROM mp_ratings WHERE username = 'gone'") == []


def test_the_migration_adds_the_multiplayer_tables(temp_db):
    conn = srv.get_db()
    try:
        names = {r["name"] for r in conn.execute("SELECT name FROM sqlite_master WHERE type = 'table'")}
        assert {"mp_results", "mp_ratings", "best_laps"} <= names
        assert srv.schema_version(conn) == len(srv.MIGRATIONS)
    finally:
        conn.close()
