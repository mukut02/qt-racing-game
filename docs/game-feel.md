# Game feel: audit of existing effects (plan G7)

This lists every feedback effect that exists today, what triggers it, and how strong it is. Presentation strengths for the
shake and flash effects live in `data/feel.json` (loaded by `feel()` in `src/engine/GameData.cpp`, schema in
`data/schema/feel.schema.json`). Those values are not read by the simulation, so tuning them never changes a replay.

| Effect | Trigger (source) | Strength | Channel | Tunable |
|---|---|---|---|---|
| Head-on impact shake | Oncoming collision, `GameEngine.cpp` contact block | `impactShake.headOn` = 1.0, decays 2.4/s | camera + wheel | yes |
| Rear-end impact shake | Closing speed over 110 km/h | `impactShake.rearEnd` = 0.8 | camera + wheel | yes |
| Sideswipe shake | Glancing scrape | `impactShake.sideswipe` = 0.45 | camera + wheel | yes |
| Hard-landing shake | Landing vertical speed over `kHardLandingVy` | `impactShake.hardLanding` = 0.35 | camera | yes |
| Shake render gain | Any shake > 0 (not in reduced motion) | `shakeGain` = 12 px per unit, capped at `shakeMagnitudeMax` = 10 px | `RasterRenderer`, `CockpitRenderer` wheel kick | yes |
| Landing thump | Any landing, severity 0..1 | Fixed: 4 px / 7 px offset, decays 4/s | cockpit camera | no |
| Damage vignette | Any collision | `damageFlashSeconds` = 1.2 s, red vignette fading out | screen overlay | yes |
| White impact flash | First 0.2 s of the damage flash, not in reduced motion | Up to 220 alpha, capped at 180 | screen overlay | window follows `damageFlashSeconds` |
| Crash sparks | Head-on 48 particles (scale 1.2); rear-end 36 (1.0); sideswipe 24 (0.7) | Fixed | particles | no |
| Idle scrape sparks | Body damage above 0.5 at speed over 80 km/h | 3 particles, about 10 per second | particles | no |
| Near-miss pop | Close pass with an opponent (`NearMiss`) | Points and combo; combo timer runs down | HUD text | no |
| At-fault warning and penalty | Rear-end at closing speed with penalties on (`Warning`, `Penalty`) | Warning first, penalty on the second | HUD banner, audio | no |
| Overtake | Position gained (`Overtake`) | Positions gained and new position | HUD | no |
| Landing and takeoff audio | `Landing`, `Takeoff` events | Severity 0..100 | audio | no |
| Announcements | `lastAnnouncement` with `announcementTimer` | Text banners, several can overlap | HUD centre | no |
| Race-start lights | `StartLight`, `GreenFlag` | Five lamps, beep per lamp | HUD panel and audio | no |
| Finish standings | `Finish` | Full-screen results | HUD and results screen | no |
| Pre-race fly-by (G6) | Start of an offline race from the menu or Next race (not Retry); skipped by any key or click | `flybySeconds` 2.6 s, crane from 1800 behind, 900 up, 0.35 road widths to the side; reduced motion: static card for 1.2 s | camera and track card | yes (`ceremony`) |
| Finish slow motion (G6) | Race finished, offline, ceremony on | Simulation at `finishSlowScale` 0.3 for 1.0 s, then eases to 1.0 over 0.5 s | time scale only (the sim still steps in `kSimDt`) | yes (`ceremony`) |
| Finish orbit camera (G6) | 1.5 s after the finish, until the menu returns; not in reduced motion | Sways 0.3 road widths, rises 700, pulls back 1500, eased in over 3 s | camera | yes (`ceremony`) |
| Sector split pop-ups (G6) | Crossing 1/3, 2/3 and the finish line (presentation splits, offline) | Green if faster than the stored best, red if slower, white on the first run; 2.5 s | top-centre pop-up | yes (`ceremony`) |
| FINAL SECTOR banner (G6) | Crossing the 2/3 split | 2.0 s centre banner | centre banner | yes (`ceremony`) |

## Known gaps (still open under G7)

- Done since the audit (2026-11-30): one centre banner with priority (`juice::BannerQueue`, `src/ui/JuiceMath.h`), with
  three ticker rows for the rest; hit-stop on heavy collisions (offline, never in reduced motion, time scale from
  `juice.hitStopScale`); the speed FOV kick and the near-miss FOV pulse (`juice.fov*`); kerb shake and streaks; boost
  streaks and chime. All strengths are in `data/feel.json` under `juice`.
- Overtake pop and rising chime, the drift meter, tyre smoke and squeal, and high-speed wind noise are not built.
- Rumble and kerb rumble wait for G13 (`GameWindow::rumble` is a no-op).
- The 300 km/h end of the FOV curve cannot be reached in play: the simulation caps the player at 250 km/h. At 250 km/h
  the kick widens the road by about 4 %, which the existing speed zoom (`speedFovBoost`) mostly cancels.
