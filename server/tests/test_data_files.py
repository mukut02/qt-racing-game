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
    assert srv.car_prices() == (0, 32000, 4000, 14000)
    assert srv.engine_prices() == (0, 1400, 7500, 22000, 45000)
    assert srv.economy()["basePayouts"][0] == 500


async def test_data_files_are_served_over_http(server):
    from conftest import http_json, http_request
    status, data = await http_json(server, "GET", "/data/cars.json")
    assert status == 200 and len(data["cars"]) == 4
    assert (await http_request(server, "GET", "/data/../apex_relay_server.py"))[0] == 404
    assert (await http_request(server, "GET", "/data/secret.json"))[0] == 404


def test_every_engine_has_a_sound_profile_with_sane_rpm_range():
    for e in load(os.path.join(DATA, "engines.json"))["engines"]:
        snd = e["sound"]
        assert snd["idleRpm"] < snd["redlineRpm"]
