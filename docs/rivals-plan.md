# Rivals: keep up with nitro, no unseen crashes

Owner (2026-11-30): "after nitro the race is becoming easy, i am going far ahead, increase the speed and
acceleration of the rival cars, also try to work on the rival cars, they are crashing without me being able to see".

Branch `work/rival-pace`, merged locally into `plan/hill-physics`. Never pushed from this work.

## What the code showed

- Rivals were capped at 200 km/h with 33 to 53 km/h per second of drive. The player's cars reach 200 to 272 km/h
  (more with nitro) with 92 to 211 km/h per second.
- A rival more than 250 units behind aimed for 98% of the player's speed, so it could never close the gap.
- Only Pro rivals used nitro.
- A rival can only wreck by touching the player: there is no rival-against-rival or solo wreck in the engine.
  So an unseen wreck is a contact with a car level with or behind the player, which the front view does not draw.

## Steps

- [x] R1 Measure the starting point: finishing gap and unseen contacts with a scripted driver using nitro
- [x] R2 Pace follows the player's car: top speed and acceleration per difficulty in `data/drivers.json`
- [x] R3 Trailing rivals push at full pace; catch-up and ease-off per difficulty
- [x] R4 Rival nitro on all three difficulties, also answering the player's burn
- [x] R5 No rival-caused crash from where the player cannot see it
- [x] R5b Nitro bug found while measuring: after a burst with the throttle held the speed kept climbing (C++ and web)
- [x] R6 Tests updated and a pace/visibility test added
- [x] R7 Build, quick launch, PROGRESS.md "Checks done"
- [x] R8 Merge into `plan/hill-physics` after the steering commit, check conflicts, build again

## Result (scripted driver using nitro, 4 seeds per cell)

Lead over the best rival at the flag, in road units (about 3,500 per second at 200 km/h); negative means beaten.

| Car | Difficulty | Before | After | Average finish after |
|---|---|---|---|---|
| APEX GT-R | Easy / Normal / Pro | 27,700 / 28,100 / 33,100 | 10,400 / 2,900 / -7,800 | 1.0 / 3.0 / 5.8 |
| 918 Spyder | Easy / Normal / Pro | 65,600 / 79,000 / 82,300 | 17,700 / 4,900 / -7,700 | 1.0 / 1.0 / 6.8 |
| Chiron SS | Easy / Normal / Pro | 65,700 / 71,400 / 90,200 | 17,000 / 4,400 / -6,400 | 1.0 / 1.0 / 5.8 |

Still possible: a contact the player causes by steering into a car alongside or just behind. The side windows and
mirror warnings show those cars.

To tune: `data/drivers.json` "pace" (per difficulty, Easy / Normal / Pro) and `data/feel.json` "nitro".
