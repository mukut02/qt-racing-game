# Car stats: how the real hypercars become game numbers

Cars 4 to 13 are modelled on real cars. Their specs live in `data/cars.json` (the `real` block), and `tools/gen_hypercars.py`
turns them into the game's own parameters (`maxSpeed`, `accel`, `grip`, `armor`). The four original cars are untouched, so the
golden trace and every old save behave as before.

## The mapping

| Game number | Rule |
|---|---|
| 0-100 km/h | game seconds = 0.40 x the real time. The game's acceleration law is about 2.5x quicker than life for every car (the original GT-R does 0-100 in 1.5 s), so one fixed factor keeps the real cars in their real order. `accel` is solved so the game's own law (`GameEngine::computeAcceleration`) gives that time. |
| Top speed | `204 + 0.2 x (real km/h - 300)`. The physics clamps every car to 180..250, so 330-490 km/h real becomes 210-242 in game, all above the fastest original car (206). |
| Grip | AWD 1.06, RWD 1.00, plus up to 0.06 for power to weight above 330 kW per tonne. |
| Armor | `0.78 + 0.00045 x (mass kg - 1250)`: a light carbon car is fragile, a heavy one tougher. |
| Price and `unlockWins` | A ladder in order of overall pace. A car needs both the coins and the career wins (checked by the game and by the server). |

## The cars

Figures are rounded manufacturer or press numbers, kept so the mapping can be re-run; they have not been re-checked against the makers' sites.

| ID | Car | Power | Mass | Drive | Real 0-100 | Real top km/h | Target 0-100 | Target top | accel | grip | armor | Price | Wins |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 4 | MCLAREN 720S | 711 hp / 530 kW | 1419 kg | RWD | 2.9 s | 341 | 1.16 s | 212.2 | 119.5 | 1.03 | 0.86 | 42,000 | 3 |
| 5 | PORSCHE 911 TURBO S | 641 hp / 478 kW | 1640 kg | AWD | 2.7 s | 330 | 1.08 s | 210.0 | 128.6 | 1.06 | 0.96 | 56,000 | 6 |
| 6 | LAMBORGHINI AVENTADOR SVJ | 759 hp / 566 kW | 1525 kg | AWD | 2.8 s | 350 | 1.12 s | 214.0 | 123.3 | 1.09 | 0.9 | 75,000 | 10 |
| 7 | PORSCHE 918 SPYDER | 874 hp / 652 kW | 1634 kg | AWD | 2.6 s | 345 | 1.04 s | 213.0 | 132.9 | 1.11 | 0.95 | 98,000 | 15 |
| 8 | FERRARI SF90 STRADALE | 986 hp / 735 kW | 1570 kg | AWD | 2.5 s | 340 | 1.0 s | 212.0 | 137.4 | 1.12 | 0.92 | 128,000 | 21 |
| 9 | FERRARI LAFERRARI | 949 hp / 708 kW | 1255 kg | RWD | 2.4 s | 350 | 0.96 s | 214.0 | 142.6 | 1.06 | 0.78 | 165,000 | 28 |
| 10 | KOENIGSEGG AGERA RS | 1160 hp / 865 kW | 1395 kg | RWD | 2.8 s | 447 | 1.12 s | 233.4 | 120.2 | 1.06 | 0.85 | 215,000 | 36 |
| 11 | BUGATTI VEYRON SS | 1184 hp / 883 kW | 1838 kg | AWD | 2.5 s | 431 | 1.0 s | 230.2 | 133.9 | 1.12 | 1.04 | 280,000 | 45 |
| 12 | BUGATTI CHIRON SS 300+ | 1578 hp / 1177 kW | 1996 kg | AWD | 2.4 s | 490 | 0.96 s | 242.0 | 137.6 | 1.12 | 1.12 | 365,000 | 55 |
| 13 | RIMAC NEVERA | 1888 hp / 1408 kW | 2150 kg | AWD | 1.74 s | 412 | 0.7 s | 226.4 | 189.4 | 1.12 | 1.19 | 470,000 | 70 |

## How it is checked

`tst_car_physics` runs the real `GameEngine`, stock engine, flat out on a straight (the car is held on the centre line), and
compares the 0-100 time (within 12 percent) and top speed (within 2 percent) to `target`. It also checks that every added car is
faster than the originals on both counts. `APEX_CAR_REPORT=1 ./build/tests/tst_car_physics` prints the table.

## Notes

- Engine swaps and upgrades still add to these numbers, but the physics cap of 250 km/h applies to every car.
- The garage shows four cars at a time and slides with the selection. All cars share the four existing body sprites; liveries
  recolour them (the web build shows the sprite of the original car it shares a body with, without the recolour).
- The names are real brands. That is fine for a personal project, but car makers' names and designs are trademarks: before the game
  is published, rename the cars or get licences.
