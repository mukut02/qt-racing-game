import json
import os

import jsonschema
import pytest

DATA = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "data")
NAMES = ["cars", "engines", "economy", "tracks", "drivers", "achievements", "feel", "tyres"]


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


@pytest.mark.parametrize("name", NAMES)
def test_data_file_matches_its_schema(name):
    jsonschema.validate(load(os.path.join(DATA, f"{name}.json")), load(os.path.join(DATA, "schema", f"{name}.schema.json")))


def test_ids_are_contiguous_and_display_order_covers_every_car():
    cars = load(os.path.join(DATA, "cars.json"))
    assert [c["id"] for c in cars["cars"]] == list(range(len(cars["cars"])))
    assert sorted(cars["displayOrder"]) == list(range(len(cars["cars"])))
    engines = load(os.path.join(DATA, "engines.json"))["engines"]
    assert [e["id"] for e in engines] == list(range(len(engines)))


def test_starter_car_and_engine_are_free():
    assert load(os.path.join(DATA, "cars.json"))["cars"][0]["price"] == 0
    assert load(os.path.join(DATA, "engines.json"))["engines"][0]["price"] == 0


def test_schema_rejects_a_broken_file():
    bad = load(os.path.join(DATA, "economy.json"))
    del bad["cleanRaceBonus"]
    with pytest.raises(jsonschema.ValidationError):
        jsonschema.validate(bad, load(os.path.join(DATA, "schema", "economy.schema.json")))


def test_server_prices_come_from_the_data_files():
    import apex_relay_server as srv
    assert srv.car_prices()[:4] == (0, 32000, 4000, 14000)
    assert srv.engine_prices() == (0, 1400, 7500, 22000, 45000)
    assert srv.economy()["basePayouts"][0] == 500


async def test_data_files_are_served_over_http(server):
    from conftest import http_json, http_request
    status, data = await http_json(server, "GET", "/data/cars.json")
    assert status == 200 and len(data["cars"]) == 14
    assert (await http_request(server, "GET", "/data/../apex_relay_server.py"))[0] == 404
    assert (await http_request(server, "GET", "/data/secret.json"))[0] == 404


async def test_keybindings_are_served_for_the_web_client(server):
    from conftest import http_json
    status, data = await http_json(server, "GET", "/data/keybindings.json")
    assert status == 200
    web = {a["id"]: a["web"] for a in data["actions"]}
    # The web client drives from these five actions; each needs at least one key the client can name
    # (a letter, Up, Down, Left, Right or Space: see keyId() in web/index.html).
    for action in ("throttle", "brake", "steer_left", "steer_right", "handbrake"):
        assert web[action], action
        for name in web[action]:
            assert len(name) == 1 or name in ("Up", "Down", "Left", "Right", "Space"), (action, name)


def test_web_client_loads_the_keybindings_file():
    html = open(os.path.join(os.path.dirname(DATA), "web", "index.html"), encoding="utf-8").read()
    assert "get('keybindings')" in html
    assert "e.key === 'ArrowUp') keys.up" not in html  # the hard-coded keys are gone


def test_every_engine_has_a_sound_profile_with_sane_rpm_range():
    for e in load(os.path.join(DATA, "engines.json"))["engines"]:
        snd = e["sound"]
        assert snd["idleRpm"] < snd["redlineRpm"]


def test_new_cars_are_gated_by_career_wins_on_the_server():
    import apex_relay_server as srv
    wins = srv.car_unlock_wins()
    assert len(wins) == 14 and wins[:4] == (0, 0, 0, 0)
    assert all(a <= b for a, b in zip(wins[4:], wins[5:]))     # the ladder never gets easier
    first_new = 1 << 4
    assert srv.limit_car_unlocks(1, 1 | first_new, 0) == 1                       # not enough wins: the new bit is dropped
    assert srv.limit_car_unlocks(1, 1 | first_new, wins[4]) == 1 | first_new     # enough wins: kept
    assert srv.limit_car_unlocks(1 | first_new, 1 | first_new, 0) == 1 | first_new   # already owned stays owned
    assert srv.livery_mask_limit() == (1 << (14 * srv.LIVERIES_PER_CAR)) - 1
