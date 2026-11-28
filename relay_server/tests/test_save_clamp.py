import apex_relay_server as srv


def make_user(name="Racer1", pw="secret1"):
    assert srv.db_register_user(name, pw)["ok"]
    return name, pw


def state(name):
    return srv.db_login_user(name, "secret1")


def save(name, **fields):
    data = {"username": name, "password": "secret1"}
    data.update(fields)
    return srv.db_save_profile(data)


def test_wrong_password_is_unauthorized():
    name, _ = make_user()
    res = srv.db_save_profile({"username": name, "password": "bad", "coins": 999})
    assert res.get("ok") is not True
    assert state(name)["coins"] == 500


def test_purchase_deducts_its_cost():
    name, _ = make_user()
    # Engine 1 costs 800, but the player only has 500 coins, so the unlock must be refused.
    save(name, ownedEngines=0b11, coins=0)
    assert state(name)["ownedEngines"] == 1


def test_affordable_purchase_is_accepted_and_priced():
    name, _ = make_user()
    # Car 2 costs 1200: give the player the coins by direct DB update (setup only), then buy it.
    conn = srv.get_db()
    conn.execute("UPDATE users SET coins = 2000 WHERE username = ?", (name,))
    conn.commit()
    conn.close()
    save(name, ownedCars=0b101, coins=2000)
    res = state(name)
    assert res["ownedCars"] == 0b101
    assert res["coins"] == 2000 - 1200          # client claimed 2000, server charges the price


def test_selecting_unowned_car_reverts_the_choice():
    name, _ = make_user()
    save(name, selectedCar=3)
    assert state(name)["selectedCar"] == 0


def test_selecting_unowned_engine_reverts_the_choice():
    name, _ = make_user()
    save(name, selectedEngine=4)
    assert state(name)["selectedEngine"] == 0


def test_stats_do_not_advance_without_a_race_record():
    name, _ = make_user()
    save(name, races=50, wins=40, podiums=45)
    res = state(name)
    assert (res["races"], res["wins"], res["podiums"]) == (0, 0, 0)


def test_stats_rise_by_at_most_one_race_per_save():
    name, _ = make_user()
    save(name, races=10, wins=10, podiums=10, raceRecord={"position": 1, "coinsEarned": 0})
    res = state(name)
    assert res["races"] == 1
    assert res["wins"] == 1
    assert res["podiums"] == 1


def test_win_requires_first_place():
    name, _ = make_user()
    save(name, races=1, wins=1, podiums=1, raceRecord={"position": 5, "coinsEarned": 0})
    res = state(name)
    assert res["races"] == 1 and res["wins"] == 0 and res["podiums"] == 0


def test_race_is_recorded_in_history():
    name, _ = make_user()
    save(name, races=1, raceRecord={"position": 2, "coinsEarned": 0, "carId": 0, "engineId": 0})
    conn = srv.get_db()
    rows = conn.execute("SELECT position FROM race_history").fetchall()
    conn.close()
    assert [r["position"] for r in rows] == [2]
