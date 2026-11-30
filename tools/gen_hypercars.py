#!/usr/bin/env python3
"""Adds the ten real-world hypercars to data/cars.json from their published specs (run once; safe to re-run).

How a real car becomes game numbers (documented in docs/car-stats.md):
  * game 0-100 km/h seconds = 0.40 x the real 0-100 time. The game's flat-out acceleration is about 2.5x quicker than
    real life for every car (the original GT-R already does 0-100 in 1.5 s), so one fixed factor keeps real cars in their
    real order. `accel` is then solved so the game's own acceleration law hits that time.
  * game top speed = 204 + 0.2 x (real top speed - 300): the physics caps speed at 250, so real 330-490 km/h is
    compressed into 210-242, all above the fastest original car (206).
  * grip comes from the drivetrain (AWD > mid/rear RWD) and the power to weight ratio; armor from the mass.
The power, mass, drivetrain and real 0-100/top speed are kept in each car's "real" block so the mapping can be re-checked.
"""
import json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
PATH = os.path.join(HERE, "..", "data", "cars.json")
DT = 1 / 120


def sim_0_100(max_speed, accel):
    """The game's flat-road acceleration law (GameEngine::computeAcceleration), stepped at the fixed 1/120 s tick."""
    v, t = 0.0, 0.0
    cap = min(max(max_speed, 180.0), 250.0)
    top_ref = max(215.0, max_speed + 18.0)
    for _ in range(120 * 30):
        pf = min(1.0, max(0.38, 1.0 - v / top_ref))
        a = accel * pf - 0.00018 * v * v - 4.0
        v = min(max(v + a * DT, 0.0), cap)
        t += DT
        if v >= 100.0:
            return t
    return None


def solve_accel(max_speed, target):
    lo, hi = 50.0, 600.0
    for _ in range(60):
        mid = (lo + hi) / 2
        t = sim_0_100(max_speed, mid)
        if t is None or t > target:
            lo = mid
        else:
            hi = mid
    return round(hi, 1)


# name, tagline, feature, real(kW, kg, 0-100 s, top km/h, drivetrain), accent, body(hi, mid, lo), spoiler, sprite,
# price, unlockWins, liveries[(name, price, body) x2 paid, (name, wins, body) champion]
CARS = [
    ("MCLAREN 720S", "Carbon-tub British supercar", "LIGHT CARBON TUB - sharp and quick, the first step up from the originals",
     dict(kw=530, kg=1419, zero=2.9, top=341, drive="RWD"), "#FF8A1F", ("#ffb05c", "#e8740c", "#2c1604"), "active", 0,
     42000, 3, [("PAPAYA", 3000, "#F28A1B"), ("ONYX", 3600, "#15171C")], ("PODIUM SILVER", 8, "#C8CDD6")),
    ("PORSCHE 911 TURBO S", "Rear-engined AWD all-rounder", "AWD TRACTION - launches hard and never lets go of the road",
     dict(kw=478, kg=1640, zero=2.7, top=330, drive="AWD"), "#E5E8EE", ("#f2f4f8", "#9aa3b2", "#1c2028"), "gt", 1,
     56000, 6, [("GT SILVER", 3200, "#A9B1BE"), ("RACING YELLOW", 3900, "#F2C80F")], ("GUARDS RED", 11, "#C41E2E")),
    ("LAMBORGHINI AVENTADOR SVJ", "Naturally aspirated V12 AWD", "V12 SCREAM - big top speed, a handful on the brakes",
     dict(kw=566, kg=1525, zero=2.8, top=350, drive="AWD"), "#C6FF1A", ("#e1ff6e", "#9bd10a", "#1b2504"), "active", 0,
     75000, 10, [("ARANCIO", 3800, "#F5731C"), ("NERO NOCTIS", 4400, "#101216")], ("VERDE MANTIS", 15, "#34C04A")),
    ("PORSCHE 918 SPYDER", "Plug-in hybrid hypercar", "HYBRID BOOST - electric torque fills in every launch and corner exit",
     dict(kw=652, kg=1634, zero=2.6, top=345, drive="AWD"), "#2FD3C4", ("#7ff0e4", "#1a9d92", "#06201d"), "active", 0,
     98000, 15, [("LIQUID METAL", 4600, "#8E98A8"), ("ACID GREEN", 5200, "#7BD11E")], ("WEISSACH", 21, "#EDEFF2")),
    ("FERRARI SF90 STRADALE", "Plug-in hybrid V8, 1000 hp", "ELECTRIC AWD - 1000 hp with all-wheel launch",
     dict(kw=735, kg=1570, zero=2.5, top=340, drive="AWD"), "#FF2A2A", ("#ff6a5c", "#d3151b", "#2b0507"), "active", 0,
     128000, 21, [("GIALLO MODENA", 5600, "#F7D117"), ("BLU CORSA", 6300, "#1C3F94")], ("NERO DAYTONA", 28, "#1B1B1E")),
    ("FERRARI LAFERRARI", "Hybrid V12 halo car", "KERS PUSH - lightest of the Italians, bites hard on every exit",
     dict(kw=708, kg=1255, zero=2.4, top=350, drive="RWD"), "#E10600", ("#ff5a4d", "#b80d0d", "#260404"), "active", 0,
     165000, 28, [("ROSSO FIORANO", 6900, "#A2121A"), ("GIALLO TRISTRATO", 7600, "#E3B80B")], ("BIANCO AVUS", 36, "#F1F1EC")),
    ("KOENIGSEGG AGERA RS", "Swedish E85 record breaker", "TOP END - 1160 hp and the long legs of a record breaker",
     dict(kw=865, kg=1395, zero=2.8, top=447, drive="RWD"), "#F2F2F2", ("#ffffff", "#aeb4bd", "#21252c"), "active", 0,
     215000, 36, [("CARBON NAKED", 8200, "#2B2E34"), ("OCEAN BLUE", 9000, "#1F6FB5")], ("ALPINE WHITE", 45, "#F7F7F5")),
    ("BUGATTI VEYRON SS", "1200 PS quad-turbo W16", "QUAD TURBO - huge and heavy, but nothing holds it back on a straight",
     dict(kw=883, kg=1838, zero=2.5, top=431, drive="AWD"), "#2C6DE0", ("#7fb2ff", "#2b5fc8", "#0a1530"), "gt", 1,
     280000, 45, [("ORANGE CARBON", 9800, "#E8741B"), ("WHITE & BLUE", 10600, "#E6ECF6")], ("TWO-TONE GOLD", 55, "#C9A63B")),
    ("BUGATTI CHIRON SS 300+", "490 km/h record car", "300+ LONGTAIL - the highest top speed in the game",
     dict(kw=1177, kg=1996, zero=2.4, top=490, drive="AWD"), "#1E4FD6", ("#6f95ff", "#213fb0", "#070d26"), "gt", 1,
     365000, 55, [("WORLD RECORD", 12500, "#1F3E91"), ("CARBON BLACK", 13500, "#0D0F13")], ("BLANC", 68, "#EEF1F6")),
    ("RIMAC NEVERA", "Quad-motor electric hypercar", "INSTANT TORQUE - the fastest launch of any car, silent and savage",
     dict(kw=1408, kg=2150, zero=1.74, top=412, drive="AWD"), "#18E0FF", ("#7df3ff", "#12a9c4", "#04202a"), "active", 0,
     470000, 70, [("NORDIC ICE", 15500, "#BFD6E6"), ("MIDNIGHT", 17000, "#12162B")], ("ELECTRIC GOLD", 85, "#D6B029")),
]


def entry(i, row):
    name, tagline, feature, real, accent, body, spoiler, sprite, price, wins, paid, champ = row
    game_top = round(204 + 0.2 * (real["top"] - 300), 1)
    game_0100 = round(0.40 * real["zero"], 2)
    accel = solve_accel(game_top, game_0100)
    hp = real["kw"] * 1.341
    pw = real["kw"] / real["kg"] * 1000  # W/kg x 1 (kW per tonne)
    grip = {"AWD": 1.06, "RWD": 1.00}[real["drive"]] + min(0.06, max(0.0, (pw - 330) / 1500))
    armor = 0.78 + 0.00045 * (real["kg"] - 1250)
    up = lambda a, b, c: [a, b, c]
    return {
        "id": i,
        "name": name,
        "tagline": tagline,
        "feature": feature,
        "price": price,
        "unlockWins": wins,
        "maxSpeed": game_top,
        "accel": accel,
        "grip": round(grip, 2),
        "armor": round(armor, 2),
        "accent": accent,
        "sprite": sprite,
        "web": {"bodyHi": body[0], "bodyMid": body[1], "bodyLo": body[2], "spoiler": spoiler},
        "upgrades": {
            "tyres": up(1.02, 1.04, 1.06) if real["drive"] == "AWD" else up(1.03, 1.05, 1.08),
            "brakes": up(1.03, 1.06, 1.09),
            "aero": up(1.005, 1.01, 1.02),
            "engine": up(1.02, 1.04, 1.06),
        },
        "liveries": [
            {"name": "FACTORY", "price": 0, "unlockWins": 0, "body": None},
            {"name": paid[0][0], "price": paid[0][1], "unlockWins": 0, "body": paid[0][2]},
            {"name": paid[1][0], "price": paid[1][1], "unlockWins": 0, "body": paid[1][2]},
            {"name": champ[0], "price": 0, "unlockWins": champ[1], "body": champ[2]},
        ],
        "real": {"powerKw": real["kw"], "powerHp": round(hp), "massKg": real["kg"], "zeroTo100": real["zero"],
                 "topSpeedKmh": real["top"], "drivetrain": real["drive"]},
        "target": {"zeroTo100": game_0100, "topSpeed": game_top},
    }


def main():
    with open(PATH, encoding="utf-8") as f:
        data = json.load(f)
    data["cars"] = [c for c in data["cars"] if c["id"] < 4]
    for n, row in enumerate(CARS):
        data["cars"].append(entry(4 + n, row))
    # The garage shows cheapest to most exclusive: the originals first, then the new ladder in price order.
    data["displayOrder"] = [0, 2, 3, 1] + list(range(4, 4 + len(CARS)))
    with open(PATH, "w", encoding="utf-8") as f:
        f.write(json.dumps(data, indent=2, ensure_ascii=False) + "\n")
    for c in data["cars"][4:]:
        print(f'{c["id"]:2} {c["name"]:34} top {c["maxSpeed"]:6} accel {c["accel"]:6} grip {c["grip"]} armor {c["armor"]} price {c["price"]} wins {c["unlockWins"]}')


if __name__ == "__main__":
    main()
