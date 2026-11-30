# Laps (1 to 5): plan

Branch `work/laps` (local clone `../laps-clone`), merged into `plan/hill-physics`. Never pushed.

## How a lap race works

- **1 lap is the race you have today**, unchanged: the same finish distance for each difficulty, the same replays and best runs.
- **2 to 5 laps** are full trips round the circuit. The finish is at the start line after the last lap.
- In a lap race the car's position keeps counting up instead of jumping back to zero, so standings, rivals,
  the ghost and network cars compare positions directly. The road already repeats by itself.
- Drift and Endurance end on a clock, so they ignore the lap setting. Daily challenge, qualifying and ranked online are always 1 lap.
- Coins do not grow with laps (the server's reward ceiling assumes one race's pay).
- Elimination waits 20 seconds per lap of the race between eliminations, so the field lasts the distance.

## Steps

### Engine
- [x] Lap setting in the engine and race setup; finish distance for 1 to 5 laps
- [x] Position keeps counting up across the line in a lap race (player and rivals)
- [x] Lap times, best lap, lap and final-lap events and announcements
- [x] Replays and ghosts store the lap count; best runs are kept per lap count
- [x] Drift, Endurance, daily, qualifying, ranked stay 1 lap; Elimination pace follows the laps

### Screens
- [x] Lap selector on Race Setup and Championship, remembered between sessions
- [x] HUD: lap counter, current / last / best lap, minimap per lap
- [x] Lap-time pop at each line (against your stored best lap) and a FINAL LAP banner
- [x] Results: every lap time, best lap, all-time best lap
- [x] Replay list and Best Laps show the lap count

### Multiplayer
- [x] LAN / relay host picks laps in the lobby; joiners receive them with the countdown

### Checks and merge
- [x] New `tst_laps`; determinism, physics golden and replay tests still pass
- [x] Clean build, game launches, pictures of setup, HUD and results looked at
- [x] Notes in PROGRESS.md "Checks done", merged into `plan/hill-physics`
