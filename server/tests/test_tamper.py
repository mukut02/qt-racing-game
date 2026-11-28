import datetime
import math

import apex_relay_server as srv
import pytest


class Clock:
    def __init__(self):
        self.t = datetime.datetime(2026, 1, 1, tzinfo=datetime.timezone.utc)

    def __call__(self):
        return self.t

    def advance(self, seconds):
        self.t += datetime.timedelta(seconds=seconds)


@pytest.fixture
def clock(monkeypatch):
    c = Clock()
    monkeypatch.setattr(srv, "_now", c)
    return c


def user():
    return srv.db_register_user("Racer1", "secret123")["token"]


def coins():
    return srv.db_login_user("Racer1", "secret123")["coins"]


def set_coins(n):
    conn = srv.get_db()
    conn.execute("UPDATE users SET coins = ?", (n,))
    conn.commit()
    conn.close()


def ceiling(position):
    row = {"username": "Racer1"}
    return srv.race_reward_ceiling(position, row)


# ---------------------------------------------------------------- the policy itself
@pytest.mark.parametrize("position,expected", [(1, 1875), (2, 1407), (3, 1094), (4, 813), (5, 657), (6, 532), (16, 532)])
def test_ceiling_is_the_worst_case_for_the_position(clock, position, expected):
    user()
    assert ceiling(position) == expected


def test_ceiling_follows_the_economy_data(clock, monkeypatch):
    user()
    eco = dict(srv.economy())
    eco["multiplayerMultiplier"] = 2.0
    monkeypatch.setattr(srv, "economy", lambda: eco)
    assert ceiling(1) == math.ceil((500 + 100) * 2.5 * 2.0)


def test_ceiling_is_never_below_what_an_honest_web_client_claims(clock):
    user()
    for pos, base in enumerate([500, 350, 250, 160, 110], start=1):
        for mult in (1.0, 1.5, 2.5):
            for mp in (1.0, 1.25):
                for bonus in (0, 100):
                    assert ceiling(pos) >= round((base + bonus) * mult * mp)


# ---------------------------------------------------------------- T5 tamper cases
def test_coins_without_a_race_are_unchanged(clock):
    tok = user()
    srv.db_save_profile({"coins": 999999}, tok)
    assert coins() == 500


def test_race_save_is_clamped_to_old_plus_ceiling(clock):
    tok = user()
    srv.db_save_profile({"coins": 999999, "races": 1, "wins": 1, "raceRecord": {"position": 1, "coinsEarned": 999999}}, tok)
    assert coins() == 500 + 1875


def test_a_normal_honest_race_is_paid_in_full(clock):
    tok = user()
    srv.db_save_profile({"coins": 500 + 750, "races": 1, "wins": 1, "raceRecord": {"position": 1, "coinsEarned": 750}}, tok)
    assert coins() == 1250


def test_unlocking_everything_with_too_few_coins_keeps_the_old_unlocks(clock):
    tok = user()
    res = srv.db_save_profile({"ownedCars": 0b1111, "ownedEngines": 0b11111, "coins": 0}, tok)
    assert res["ok"]
    state = srv.db_login_user("Racer1", "secret123")
    assert (state["ownedCars"], state["ownedEngines"]) == (1, 1)


def test_races_plus_five_advances_by_at_most_one(clock):
    tok = user()
    srv.db_save_profile({"races": 5, "raceRecord": {"position": 4, "coinsEarned": 0}}, tok)
    assert srv.db_login_user("Racer1", "secret123")["races"] == 1


def test_a_win_without_position_one_is_rejected(clock):
    tok = user()
    srv.db_save_profile({"races": 1, "wins": 1, "podiums": 1, "raceRecord": {"position": 4, "coinsEarned": 0}}, tok)
    state = srv.db_login_user("Racer1", "secret123")
    assert (state["wins"], state["podiums"]) == (0, 0)


@pytest.mark.parametrize("record", [
    {"position": 1, "coinsEarned": -500},
    {"position": 1, "coinsEarned": "lots"},
    {"position": "first", "coinsEarned": 10**12},
    {"position": 1.5, "coinsEarned": None},
])
def test_negative_or_non_integer_race_fields_do_not_crash_or_overpay(clock, record):
    tok = user()
    res = srv.db_save_profile({"coins": 10**9, "races": 1, "raceRecord": record}, tok)
    assert res["ok"] is True
    assert coins() <= 500 + 1875


def test_back_to_back_race_claims_are_rejected(clock):
    tok = user()
    srv.db_save_profile({"coins": 10**6, "races": 1, "wins": 1, "raceRecord": {"position": 1, "coinsEarned": 1875}}, tok)
    after_first = coins()
    assert after_first == 500 + 1875
    clock.advance(srv.MIN_RACE_SECONDS - 1)                      # too soon
    srv.db_save_profile({"coins": 10**6, "races": 2, "wins": 2, "raceRecord": {"position": 1, "coinsEarned": 1875}}, tok)
    state = srv.db_login_user("Racer1", "secret123")
    assert state["coins"] == after_first                          # no coins
    assert (state["races"], state["wins"]) == (1, 1)              # and the counters did not move either
    clock.advance(2)                                              # now a plausible gap
    srv.db_save_profile({"coins": 10**6, "races": 2, "wins": 2, "raceRecord": {"position": 1, "coinsEarned": 1875}}, tok)
    state = srv.db_login_user("Racer1", "secret123")
    assert state["coins"] == after_first + 1875 and state["races"] == 2


def test_a_rejected_claim_is_not_recorded_in_the_history(clock):
    tok = user()
    srv.db_save_profile({"races": 1, "raceRecord": {"position": 1, "coinsEarned": 100}}, tok)
    srv.db_save_profile({"races": 2, "raceRecord": {"position": 1, "coinsEarned": 100}}, tok)
    conn = srv.get_db()
    n = conn.execute("SELECT COUNT(*) FROM race_history").fetchone()[0]
    conn.close()
    assert n == 1


def test_purchases_still_work_without_a_race(clock):
    tok = user()
    set_coins(2000)
    srv.db_save_profile({"ownedCars": 0b101, "coins": 2000}, tok)
    state = srv.db_login_user("Racer1", "secret123")
    assert state["ownedCars"] == 0b101 and state["coins"] == 2000 - 1200
