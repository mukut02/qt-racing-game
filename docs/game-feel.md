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

## Known gaps (still open under G7)

- Banners: several announcements can be on screen at the same time, which G7 asks us to consolidate into one centre
  banner with priority. Not done yet.
- Hit-stop (40 to 60 ms freeze on heavy impacts) is not built. It would need a presentation-only time scale, because
  freezing the simulation would change replays.
- Near-miss FOV pulse, drift meter and high-speed speed lines are not built.
- Event layering is partial: the existing `EngineEvent` hook feeds audio and HUD, but camera and rumble channels are not
  yet attached to every key event.
