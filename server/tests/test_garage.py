"""Car upgrades and liveries (plan D13): the server prices them from data/ and refuses what is not allowed."""
import apex_relay_server as srv
import pytest

CARS = 14
PARTS = 4
TYRES, BRAKES, AERO, ENGINE = range(4)


def make_user(coins=50_000, cars=0b1111, wins=0):  # the four original cars; the new ones are gated by wins
    assert srv.db_register_user("Racer1", "secret123")["ok"]
    conn = srv.get_db()
    conn.execute("UPDATE users SET coins = ?, owned_cars = ?, wins = ?", (coins, cars, wins))
    conn.commit()
    conn.close()


def state():
    return srv.db_login_user("Racer1", "secret123")


def save(**fields):
    token = srv.db_login_user("Racer1", "secret123")["token"]
    return srv.db_save_profile(dict(fields), token)


def equipped(*first):
    """A carLiveries list for all cars: the given choices for the first cars, factory paint (0) for the rest."""
    return list(first) + [0] * (CARS - len(first))


def levels(**by_index):
    out = [0] * (CARS * PARTS)
    for k, v in by_index.items():
        out[int(k[1:])] = v
    return out


def prices():
    return srv.economy()["upgradePrices"]


def test_new_account_is_stock_with_factory_paint():
    make_user()
    s = state()
    assert s["carUpgrades"] == [0] * (CARS * PARTS)
    assert s["carLiveries"] == [0] * CARS
    assert s["ownedLiveries"] == sum(1 << (c * 4) for c in range(CARS))   # factory paint on every car


def test_buying_an_upgrade_costs_its_price():
    make_user(coins=10_000)
    save(carUpgrades=levels(i0=1), coins=10_000)
    s = state()
    assert s["carUpgrades"][0] == 1
    assert s["coins"] == 10_000 - prices()["tyres"][0]


def test_skipping_levels_charges_every_level_passed():
    make_user(coins=20_000)
    save(carUpgrades=levels(i3=3), coins=20_000)
    s = state()
    assert s["carUpgrades"][3] == 3
    assert s["coins"] == 20_000 - sum(prices()["engine"])


def test_unaffordable_upgrade_is_refused_whole():
    make_user(coins=100)
    save(carUpgrades=levels(i0=1), coins=100)
    s = state()
    assert s["carUpgrades"][0] == 0
    assert s["coins"] == 100


def test_levels_cannot_go_down_for_a_refund():
    make_user(coins=20_000)
    save(carUpgrades=levels(i0=2), coins=20_000)
    paid = 20_000 - state()["coins"]
    save(carUpgrades=levels(i0=0), coins=999_999)      # try to sell it back and inflate the coins
    s = state()
    assert s["carUpgrades"][0] == 2
    assert s["coins"] == 20_000 - paid                  # nothing refunded, coins never rise without a race


def test_upgrade_on_an_unowned_car_is_dropped():
    make_user(coins=20_000, cars=0b1)                   # only the starter car
    save(carUpgrades=levels(i4=1), coins=20_000)        # car 1, tyres
    s = state()
    assert s["carUpgrades"][4] == 0
    assert s["coins"] == 20_000


def test_unlock_and_upgrade_in_one_save_is_priced_together():
    make_user(coins=10_000, cars=0b1)
    save(ownedCars=0b101, carUpgrades=levels(i8=1), coins=10_000)   # buy car 2 (4,000), then its tyres
    s = state()
    assert s["ownedCars"] == 0b101
    assert s["carUpgrades"][8] == 1
    assert s["coins"] == 10_000 - 4000 - prices()["tyres"][0]


@pytest.mark.parametrize("bad", ["3", [0] * 55, [0] * 57, [4] * 56, [-1] * 56, [True] * 56, [1.5] * 56, None, {"a": 1}])
def test_malformed_upgrade_lists_change_nothing(bad):
    make_user(coins=20_000)
    save(carUpgrades=bad, coins=20_000)
    s = state()
    assert s["carUpgrades"] == [0] * (CARS * PARTS)
    assert s["coins"] == 20_000


def test_paid_livery_costs_its_price_and_can_be_equipped():
    make_user(coins=10_000)
    price = srv.car_defs()[0]["liveries"][1]["price"]
    mask = state()["ownedLiveries"] | (1 << 1)           # car 0, livery 1
    save(ownedLiveries=mask, carLiveries=equipped(1), coins=10_000)
    s = state()
    assert s["ownedLiveries"] & (1 << 1)
    assert s["carLiveries"][0] == 1
    assert s["coins"] == 10_000 - price


def test_cannot_equip_a_livery_that_is_not_owned():
    make_user()
    save(carLiveries=equipped(2, 3, 1, 1), coins=50_000)
    assert state()["carLiveries"] == equipped()


def test_win_gated_livery_needs_the_wins_and_costs_nothing():
    make_user(wins=0)
    gated = srv.car_defs()[0]["liveries"][3]
    assert gated["unlockWins"] > 0 and gated["price"] == 0
    mask = state()["ownedLiveries"] | (1 << 3)
    save(ownedLiveries=mask, carLiveries=equipped(3), coins=50_000)
    assert not state()["ownedLiveries"] & (1 << 3)        # not enough wins: refused
    conn = srv.get_db()
    conn.execute("UPDATE users SET wins = ?", (gated["unlockWins"],))
    conn.commit()
    conn.close()
    save(ownedLiveries=mask, carLiveries=equipped(3), coins=50_000)
    s = state()
    assert s["ownedLiveries"] & (1 << 3)
    assert s["carLiveries"][0] == 3
    assert s["coins"] == 50_000


def test_livery_of_an_unowned_car_is_refused():
    make_user(cars=0b1)
    mask = state()["ownedLiveries"] | (1 << (1 * 4 + 1))   # car 1, livery 1
    save(ownedLiveries=mask, coins=50_000)
    assert not state()["ownedLiveries"] & (1 << 5)


def test_unknown_livery_bits_are_dropped_and_factory_paint_cannot_be_removed():
    make_user()
    save(ownedLiveries=0xFFFFFFFFFFFFFFFF & ~1, coins=50_000)      # everything but car 0's factory bit
    s = state()
    assert s["ownedLiveries"] & 1                          # factory paint stays
    assert s["ownedLiveries"] < (1 << (CARS * 4))          # no bits beyond the real cars
    assert s["coins"] >= 0


def full_price():
    upgrades = CARS * sum(sum(v) for v in prices().values())
    liveries = sum(livery["price"] for c in srv.car_defs() for livery in c["liveries"])
    return upgrades, liveries


def test_everything_is_charged_in_full_when_affordable():
    upgrades, liveries = full_price()
    make_user(coins=upgrades + liveries + 1000, wins=100, cars=(1 << CARS) - 1)
    save(carUpgrades=[3] * (CARS * PARTS), ownedLiveries=(1 << (CARS * 4)) - 1, coins=upgrades + liveries + 1000)
    s = state()
    assert s["carUpgrades"] == [3] * (CARS * PARTS)
    assert s["ownedLiveries"] == (1 << (CARS * 4)) - 1
    assert s["coins"] == 1000


def test_claiming_everything_without_the_coins_gets_nothing():
    upgrades, liveries = full_price()
    make_user(coins=upgrades + liveries - 1, wins=100, cars=(1 << CARS) - 1)
    save(carUpgrades=[3] * (CARS * PARTS), ownedLiveries=(1 << (CARS * 4)) - 1, coins=upgrades + liveries - 1)
    s = state()
    assert s["carUpgrades"] == [0] * (CARS * PARTS)
    assert s["ownedLiveries"] == sum(1 << (c * 4) for c in range(CARS))
    assert s["coins"] == upgrades + liveries - 1


def test_a_race_claim_does_not_pay_for_a_garage_it_cannot_cover():
    make_user(coins=0)
    ceiling = srv.race_reward_ceiling(1, {"username": "Racer1"})
    save(carUpgrades=levels(i0=3), coins=50_000,
         raceRecord={"position": 1, "coinsEarned": 50_000, "carId": 0, "engineId": 0}, races=1, wins=1, podiums=1)
    s = state()
    assert s["carUpgrades"][0] == 0                   # 8,500 of tyres against a ceiling of 1,875
    assert s["coins"] <= ceiling


def test_old_clients_that_send_none_of_this_keep_their_garage():
    make_user(coins=20_000)
    save(carUpgrades=levels(i1=2), coins=20_000)
    before = state()
    save(coins=before["coins"])                              # an old client: no garage fields at all
    after = state()
    assert after["carUpgrades"] == before["carUpgrades"]
    assert after["ownedLiveries"] == before["ownedLiveries"]


def test_migration_adds_the_columns_to_an_old_database():
    conn = srv.get_db()
    cols = {r["name"] for r in conn.execute("PRAGMA table_info(users)")}
    conn.close()
    assert {"car_upgrades", "owned_liveries", "car_liveries"} <= cols
    assert srv.schema_version(srv.get_db()) >= 6


def test_data_files_agree_with_the_server_constants():
    cars = srv.car_defs()
    assert all(len(c["liveries"]) == srv.LIVERIES_PER_CAR for c in cars)
    assert all(c["liveries"][0]["price"] == 0 and c["liveries"][0]["body"] is None for c in cars)
    assert set(srv.economy()["upgradePrices"]) == set(srv.UPGRADE_PARTS)
    assert srv.garage_car_count() * srv.LIVERIES_PER_CAR <= 63   # the livery mask must fit SQLite's signed 64-bit integer
