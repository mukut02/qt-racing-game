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

- [ ] R1 Measure the starting point: finishing gap and unseen contacts with a scripted driver using nitro
- [ ] R2 Pace follows the player's car: top speed and acceleration per difficulty in `data/drivers.json`
- [ ] R3 Trailing rivals push at full pace; catch-up and ease-off per difficulty
- [ ] R4 Rival nitro on all three difficulties, also answering the player's burn
- [ ] R5 No rival-caused crash from where the player cannot see it
- [ ] R6 Tests updated and a pace/visibility test added
- [ ] R7 Build, quick launch, PROGRESS.md "Checks done"
- [ ] R8 Merge into `plan/hill-physics` after the steering commit, check conflicts, build again
