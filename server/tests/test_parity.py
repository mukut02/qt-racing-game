"""Plan M9: docs/parity.md agrees with the data files, the finish line in both clients and the protocol version."""
import json
import os
import re

import apex_relay_server as srv

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


def table_under(heading: str) -> dict:
    """{id: name} from the first markdown table under `## heading`."""
    doc = read("docs/parity.md")
    section = doc.split(f"## {heading}", 1)[1].split("\n## ", 1)[0]
    return {int(m.group(1)): m.group(2).strip() for m in re.finditer(r"^\| (\d+) \| ([^|]+?) \|", section, re.M)}


def test_car_ids_match_the_data_file():
    cars = {c["id"]: c["name"] for c in json.load(open(os.path.join(ROOT, "data", "cars.json")))["cars"]}
    assert table_under("Car IDs") == cars


def test_track_ids_match_the_data_file():
    tracks = {t["id"]: t["name"] for t in json.load(open(os.path.join(ROOT, "data", "tracks.json")))["tracks"]}
    assert table_under("Track IDs") == tracks


def test_the_finish_line_is_the_same_on_all_three_sides():
    game_engine = read("src/engine/GameEngine.h")
    web = read("web/index.html")
    assert re.search(r"finishLineZ\s*=\s*48000(\.0)?\b", game_engine)
    assert re.search(r"totalTrackZ\s*=\s*48000\b", web)
    assert srv.FINISH_Z == 48000


def test_the_protocol_version_is_documented():
    doc = read("docs/protocol.md")
    assert re.search(r"Protocol version: \*\*%d\*\*" % srv.PROTOCOL_VERSION, doc)


def test_the_parity_doc_names_every_message_the_bridge_translates():
    doc = read("docs/parity.md")
    for line_type in set(srv.DESKTOP_LINE_TYPES.values()):
        assert line_type in doc, line_type
