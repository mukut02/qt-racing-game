# Player-journey audit (plan G1)

Written on 2026-11-28 from the code (`src/ui/GameWindow.cpp`, `web/index.html`), the baseline screenshots in `docs/baseline/`, and a live run of the web build in a browser. **Status: draft, waiting for the owner's review** (see the last section). G2–G10 depend on this review and may be reordered by it.

## 1. How many inputs from launch to driving?

**Today: login comes first, and there is no guest path.**

Desktop (`GameWindow.cpp:34`, `m_showAccountModal = !isLoggedIn`; Esc only closes the modal for signed-in users, line 346):

| Step | Player action | Notes |
|---|---|---|
| 1 | Launch | The first frame is a "DRIVER VIP LOUNGE" account form, not a title screen or a race. |
| 2 | Type a callsign | Must be 3 to 20 letters, digits, `_` or `-` (since S1). |
| 3 | `Tab` | Moves to the passkey field. |
| 4 | Type a passkey | 8 to 128 characters (since S1). |
| 5 | `Enter` | Registers or signs in. |
| 6 | `Enter` on the main menu | Starts the race transition. |
| 7 | Hold `W` | Drive. |

That is **at least 4 discrete key presses plus about 12 typed characters** before the car moves, and the player must invent an account first. **Target: 2 or fewer** (`Enter` on the title screen, `Enter` on Quick Race). Fixing this is **G2**.

Web: the same login modal (now real input fields since G11), then the same menu, then `Enter`.

## 2. Screen by screen

"Screenshot" means a file in `docs/baseline/` from `tools/capture_screenshots`. Screens without one are described from the code and the web build, because the tool cannot yet drive menus, the login form or the results screen (that is a gap for **G6**/**T6**).

| Screen | What the player sees first | What they must do | Hotkeys they need | Confusing or developer-facing |
|---|---|---|---|---|
| **Launch / login** | Account form: tabs "Sign in to license" / "New driver", callsign, passkey, "VIEW KEY", two big buttons | Create or enter an account | `Tab`, `Enter` | No way to skip. Wording ("Driver VIP Lounge", "license", "vault") is flavour that hides what to do. |
| **Main menu, tab 01 World Tour** (`main_menu_difficulty_view.png`) | Three difficulty tiers, four tracks, time-of-day buttons, car strip, a wide START RACE button | Pick tier and track, then `Enter` or click | `Enter`, `N`, `F1`–`F4` | Everything is on one dense screen. "Tier 1 / Rookie / 6-car grid / 1.0x coin rewards" mixes four ideas. The footer lists seven shortcuts in tiny type. |
| **Main menu, tab 02 Garage** | Car cards, engine cards, prices | Buy or select | `F1`–`F4` buy/select cars | Unlock state is shown as a lock plus a price, but there is no preview of what a car or engine changes. |
| **Main menu, tab 03 Multiplayer** | Two cards: host (room ID, passkey) and join (room ID, passkey) | Type a room ID and passkey | `O` opens it | Labels say "(CLICK TO EDIT)". "Online (internet)" and "Local network (LAN)" are not explained. |
| **Race start** | Start gantry, five lights, standings tower, track map, mirrors, HUD all at once (`third_person_chase_view.png`) | Hold `W` | `W/S/A/D`, `C` | Roughly ten overlays compete for attention. The AR racing line, a "3D MESH: ON" toggle row and "ADAS" buttons are developer-flavoured. |
| **Race, first person** (`side_mirrors_and_pedals_view.png`) | Cockpit, dashboard, infotainment screen, wipers | Drive | `C`, `B`, `Q`/`E` | The infotainment pages (web, music, radar, GPS: `dashboard_*.png`) are impressive but unrelated to racing. |
| **Race, third person** | Rear view of the car, telemetry pod | Drive | `C` | Same overlays as above. |
| **Crash** (`realistic_crash_impact_view.png`) | Red damage flash, sparks, banner | Press `Y` to repair, or `R` | `Y`, `R` | `Y` (field repair) and `R` (restart) are not announced when they matter. |
| **Finish / results** | Finish banner, coin reward text | `R` to restart. Top 3 and `R` promotes to the next level | `R` | Promotion is a hidden side effect of the restart key. There is no results screen, coin count-up or "next race" button. |
| **Pause** | None as such. `Esc` opens the whole main menu over the race. The simulation stops while it is open and the start button reads "RESUME RACE [ESC]" | `Esc` again to resume | `Esc`, `M`, `T` | It behaves like a pause but shows tabs and tiers instead of Resume / Restart / Controls / Quit. Three keys do the same thing. |
| **Multiplayer lobby** | Room card, ready button, roster | `Ready`, host presses start | mouse | Errors appear as banner text that disappears after a few seconds. |

## 3. Hotkeys in `keyPressEvent`, classified

Count: **about 65 key bindings** (about 50 distinct keys; several actions have two keys).

### Driving (keep)
| Key | Action |
|---|---|
| `W` / `↑` | Throttle |
| `S` / `↓` | Brake |
| `A` / `←`, `D` / `→` | Steer |
| `Space` | Handbrake |
| `H` | Horn |
| `Y` | Field repair |
| `X` | Wipers |

### Camera (keep, trim)
| Key | Action |
|---|---|
| `C` / `V` | Toggle first/third person (two keys for one action) |
| `B` | Look back |
| `Q` / `E` | Look left / right |

### Menu
| Key | Action |
|---|---|
| `Enter` | Start race from the menu |
| `M` / `T` / `Esc` | Toggle the main menu (three keys for one action) |
| `O` | Open the multiplayer tab |
| `F1`–`F4` | Select or buy cars |
| `N` | Cycle time of day (really a race setup option) |
| `R` | Restart race |

### Assists (move to Settings → Assists, plain names)
| Key | Action |
|---|---|
| `2` / `G` | ADAS steering assist |
| `3` / `F` | AR racing line |

### Developer (move to Settings → Graphics or a `--dev` overlay, plan G4)
| Key | Action |
|---|---|
| `1` / `Z` / `L` | Z-buffer 3D mesh mode (three keys) |
| `4` / `J` | Cycle pixel size |
| `5`–`9` | Pixel size presets |
| `K` | CRT scanlines |
| `P`, `[`, `]`, `I`, `Tab` | Infotainment: play/pause, previous/next track, web page, cycle mode |
| `F5`–`F7` | Quick chat messages (multiplayer, social rather than developer) |

**Findings:** only about 15 of the 65 bindings are needed to drive and look around; about 50 are menu, assist, developer or infotainment keys. Two actions have three keys each (`M`/`T`/`Esc` and `1`/`Z`/`L`) and several have two. `Esc` opens the full menu rather than a pause menu. Number keys `1`–`9` are developer toggles, where players might expect camera or gear keys.

## 4. Developer-facing or confusing text

- "Z-BUFFER 3D MESH", "PX 1px", "ADAS", "AR GAP" in the HUD and menu footer.
- Code-style wording in the README (`renderThirdPersonPlayerCar`) and constants in the feature list.
- The footer line "CONTROLS: [W/S or UP/DOWN] THROTTLE & BRAKE ..." is about 8 px type and lists 7 of 65 keys.
- Banners are text-only; there is little layered feedback (sound, camera, rumble) for overtakes, near misses and collisions (see **G7**).

## 5. What this means for the next chunks (suggested order for the owner to confirm)

1. **G2** first-60-seconds is the biggest win: title screen, guest play, 2 inputs to drive.
2. **G4** hide developer toggles (small, and it makes the controls teachable).
3. **G3** menu rebuild and **G5** pause menu together, because both need the widget kit.
4. **G6**/**G7**/**G8** race ceremony, feel and HUD.
5. **G9** onboarding and **G10** settings last, once the screens they live on exist.

## 6. Review

- [ ] **👤 HUMAN:** review this audit and confirm or reorder G2–G10. Nothing in Part 5 beyond G11 has been started.
