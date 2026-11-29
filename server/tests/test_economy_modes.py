"""D6: no race mode may pay more than Classic, which is what the server's reward ceiling is built on."""
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load():
    return json.loads((ROOT / "data" / "economy.json").read_text())


def payout(eco, position, mult):
    base = eco["basePayouts"][position - 1] if position <= len(eco["basePayouts"]) else eco["defaultPayout"]
    return math.ceil((base + eco["cleanRaceBonus"]) * max(eco["difficultyMultipliers"]) * eco["multiplayerMultiplier"] * mult)


def test_every_mode_multiplier_is_at_most_one():
    modes = load()["modeMultipliers"]
    assert set(modes) == {"classic", "timeTrial", "elimination", "drift", "endurance", "championship"}
    assert modes["classic"] == 1.0
    assert all(0.0 <= v <= 1.0 for v in modes.values())


def test_no_mode_beats_the_classic_ceiling_at_any_position():
    eco = load()
    for position in range(1, 17):
        classic_worst = payout(eco, position, eco["modeMultipliers"]["classic"])
        for name, mult in eco["modeMultipliers"].items():
            assert payout(eco, position, mult) <= classic_worst, (name, position)  # same formula as the server ceiling (apex_relay_server.py)
