import apex_relay_server as srv


def make(name="Racer1"):
    assert srv.db_register_user(name, "secret123")["ok"]
    return srv.db_login_user(name, "secret123")["token"]


def progress(token):
    res = srv.db_achievements(token)
    assert res["ok"]
    return {a["id"]: a for a in res["achievements"]}


def race(token, clock=None, **rr):
    if clock:
        clock.advance(600)
    return srv.db_save_profile({"raceRecord": dict({"position": 1, "coinsEarned": 0}, **rr)}, token)


class Clock:
    def __init__(self):
        import datetime
        self.t = datetime.datetime(2026, 1, 1, tzinfo=datetime.timezone.utc)
        self.dt = datetime

    def __call__(self):
        return self.t

    def advance(self, s):
        self.t += self.dt.timedelta(seconds=s)


def setup_clock(monkeypatch):
    c = Clock()
    monkeypatch.setattr(srv, "_now", c)
    return c


def test_requires_a_valid_token():
    make()
    assert srv.db_achievements(None)["ok"] is False
    assert srv.db_achievements("nope")["ok"] is False


def test_fresh_account_has_every_definition_at_zero():
    t = make()
    p = progress(t)
    assert set(p) == {d["id"] for d in srv.load_data("achievements")["achievements"]}
    assert all(a["progress"] == 0 and not a["unlocked"] for a in p.values())


def test_accepted_win_unlocks_race_and_win_achievements(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    c.advance(600)
    assert race(t)["ok"]
    p = progress(t)
    assert p["first_race"]["unlocked"] and p["first_win"]["unlocked"] and not p["ten_races"]["unlocked"]
    assert p["ten_races"]["progress"] == 1


def test_context_stats_follow_the_race_record(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    race(t, c, position=1, crashes=0, weather="rain", mode="elimination", tier="pro", daily=True)
    p = progress(t)
    for i in ("clean_finish", "rain_finisher", "survivor", "pro_win", "daily_done"):
        assert p[i]["unlocked"], i
    assert not p["fog_finisher"]["unlocked"] and not p["time_trialist"]["unlocked"]


def test_win_stats_need_first_place(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    race(t, c, position=4, mode="elimination", tier="pro")
    p = progress(t)
    assert not p["survivor"]["unlocked"] and not p["pro_win"]["unlocked"] and not p["first_win"]["unlocked"]
    assert p["first_race"]["unlocked"]


def test_missing_crash_count_is_not_a_clean_race(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    race(t, c, position=2)
    assert not progress(t)["clean_finish"]["unlocked"]


def test_tamper_claimed_progress_is_ignored(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    c.advance(600)
    srv.db_save_profile({"races": 999, "wins": 999, "podiums": 999, "achievements": {"fifty_races": 50},
                         "achievementStats": {"races": 999, "cleanRaces": 99}}, t)
    assert all(a["progress"] == 0 for a in progress(t).values())


def test_tamper_one_record_advances_each_stat_by_at_most_one(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    c.advance(600)
    srv.db_save_profile({"races": 50, "wins": 50, "cleanRaces": 50,
                         "raceRecord": {"position": 1, "coinsEarned": 0, "crashes": 0, "dailyCompleted": 50, "daily": 7}}, t)
    p = progress(t)
    assert p["first_race"]["unlocked"] and not p["ten_races"]["unlocked"]
    assert p["ten_races"]["progress"] == 1
    assert not p["daily_done"]["unlocked"]          # daily must be exactly True
    assert p["clean_five"]["progress"] == 1


def test_race_rejected_by_rate_limit_gives_no_progress(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    c.advance(600)
    race(t)
    race(t)                                          # immediately again: too soon, nothing accepted
    assert progress(t)["ten_races"]["progress"] == 1


def test_login_returns_progress_and_delete_clears_it(monkeypatch):
    c = setup_clock(monkeypatch)
    t = make()
    race(t, c, crashes=0)
    login = srv.db_login_user("Racer1", "secret123")
    assert any(a["id"] == "clean_finish" and a["unlocked"] for a in login["achievements"])
    assert srv.db_delete_account(login["token"], "secret123")["ok"]
    conn = srv.get_db()
    assert conn.execute("SELECT COUNT(*) FROM achievement_stats").fetchone()[0] == 0
    conn.close()
