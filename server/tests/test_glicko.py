"""Plan M8: the Glicko-2 update, checked against Glickman's worked example (glicko.net/glicko/glicko2.pdf)."""
import apex_relay_server as srv
import pytest


def test_glickman_worked_example():
    # Player: rating 1500, RD 200, volatility 0.06. Opponents: (1400, 30) won, (1550, 100) lost, (1700, 300) lost.
    results = [(1400, 30, 1.0), (1550, 100, 0.0), (1700, 300, 0.0)]
    rating, rd, vol = srv.glicko_update(1500, 200, 0.06, results)
    assert rating == pytest.approx(1464.06, abs=0.01)
    assert rd == pytest.approx(151.52, abs=0.01)
    assert vol == pytest.approx(0.05999, abs=0.00001)


def test_a_player_with_no_games_only_gets_less_certain():
    rating, rd, vol = srv.glicko_update(1600, 100, 0.06, [])
    assert rating == pytest.approx(1600)
    assert rd > 100 and vol == 0.06


def test_winning_raises_and_losing_lowers_the_rating():
    up, _, _ = srv.glicko_update(1500, 200, 0.06, [(1500, 200, 1.0)])
    down, _, _ = srv.glicko_update(1500, 200, 0.06, [(1500, 200, 0.0)])
    assert up > 1500 > down


def test_rate_race_is_symmetric_and_ignores_entry_order():
    entries = [
        {"key": "a", "position": 1, "rating": 1500, "rd": 200, "volatility": 0.06},
        {"key": "b", "position": 2, "rating": 1500, "rd": 200, "volatility": 0.06},
    ]
    out = srv.rate_race(entries)
    assert out["a"][0] == pytest.approx(1500 + (1500 - out["b"][0]), abs=1e-6)
    flipped = srv.rate_race(list(reversed(entries)))
    assert flipped["a"][0] == pytest.approx(out["a"][0], abs=1e-9)


def test_a_bigger_upset_moves_ratings_more():
    favourite = {"key": "fav", "position": 2, "rating": 1800, "rd": 80, "volatility": 0.06}
    underdog = {"key": "dog", "position": 1, "rating": 1200, "rd": 80, "volatility": 0.06}
    upset = srv.rate_race([favourite, underdog])
    even = srv.rate_race([{**favourite, "rating": 1500}, {**underdog, "rating": 1500}])
    assert (underdog["rating"] - upset["dog"][0]) < 0 and upset["dog"][0] - 1200 > even["dog"][0] - 1500
