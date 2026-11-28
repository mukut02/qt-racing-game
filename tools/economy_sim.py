#!/usr/bin/env python3
"""Economy simulator (plan D14): how many races a typical player needs to afford each item.

Reads data/economy.json, cars.json and engines.json. Assumptions are printed and can be changed on the command line.
Usage: python3 tools/economy_sim.py [--races-per-hour 12]
"""
import argparse
import json
import math
import os

DATA = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "data")


def load(name):
    with open(os.path.join(DATA, name + ".json"), encoding="utf-8") as f:
        return json.load(f)


def expected_race(eco, tier, finish_weights, clean_rate):
    pays = eco["basePayouts"]
    total = 0.0
    for pos, w in finish_weights.items():
        base = pays[pos - 1] if pos <= len(pays) else eco["defaultPayout"]
        total += w * (base + clean_rate * eco["cleanRaceBonus"])
    return total * eco["difficultyMultipliers"][tier]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--races-per-hour", type=float, default=12)
    ap.add_argument("--rookie-races", type=int, default=25)
    ap.add_argument("--mid-races", type=int, default=100)
    args = ap.parse_args()

    eco, cars, engines = load("economy"), load("cars")["cars"], load("engines")["engines"]
    weights = {1: 0.20, 2: 0.20, 3: 0.20, 4: 0.15, 5: 0.10, 6: 0.15}      # finishing distribution of a typical player
    clean = 0.40
    per_tier = [expected_race(eco, t, weights, clean) for t in range(3)]
    print("Assumptions: %.0f races/hour; finishes P1-P5 20/20/20/15/10%%, lower 15%%; %.0f%% clean races;" % (args.races_per_hour, clean * 100))
    print("  races 1-%d Rookie, then Circuit until race %d, then Pro." % (args.rookie_races, args.rookie_races + args.mid_races))
    print("Expected coins per race by tier: " + " / ".join("%.0f" % v for v in per_tier))

    def coins_after(n):
        total = eco["startingCoins"]
        for i in range(n):
            tier = 0 if i < args.rookie_races else (1 if i < args.rookie_races + args.mid_races else 2)
            total += per_tier[tier]
        return total

    def races_to_reach(target):
        n = 0
        while coins_after(n) < target and n < 100000:
            n += 1
        return n

    items = [("car", c["name"], c["price"]) for c in cars if c["price"] > 0] + [("engine", e["name"], e["price"]) for e in engines if e["price"] > 0]
    print("\n%-8s %-18s %8s %8s %8s" % ("kind", "item", "price", "races", "hours"))
    for kind, name, price in sorted(items, key=lambda i: i[2]):
        n = races_to_reach(price)
        print("%-8s %-18s %8d %8d %8.1f" % (kind, name, price, n, n / args.races_per_hour))
    total = sum(p for _, _, p in items)
    n = races_to_reach(total + eco["startingCoins"])
    print("\nEverything (%d coins): %d races, about %.1f hours" % (total, n, n / args.races_per_hour))

    ceiling = math.ceil((eco["basePayouts"][0] + eco["cleanRaceBonus"]) * max(eco["difficultyMultipliers"]) * eco["multiplayerMultiplier"])
    print("Server ceiling for a P1 finish: %d coins (the best expected race above is %.0f)" % (ceiling, max(per_tier)))
    assert max(per_tier) <= ceiling


if __name__ == "__main__":
    main()
