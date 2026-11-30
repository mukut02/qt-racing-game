# Controls

Generated from `data/keybindings.json` by `tools/gen_controls_doc.py`. Edit the JSON, not this file.

| Action | Desktop | Web | Gamepad (planned, G13) | Why they differ |
|---|---|---|---|---|
| Accelerate | `W`, `Up` | `W`, `Up` | Right trigger |  |
| Brake / reverse | `S`, `Down` | `S`, `Down` | Left trigger |  |
| Steer left | `A`, `Left` | `A`, `Left` | Left stick left |  |
| Steer right | `D`, `Right` | `D`, `Right` | Left stick right |  |
| Handbrake (starts a drift) | `Space` | `Space` | A |  |
| Change camera | `C`, `V` | - | Y | Web has a single chase view. |
| Tilt the first-person view (look down / up / reset) | `PageDown`, `PageUp`, `Home` | - | - | Also = and - on the main row. The setting is saved. Web has no cockpit view. |
| Look back | `B` | - | Right stick down | Web has no rear view. |
| Look left (side POV) | `Q` | - | Right stick left | Web has no side POV. |
| Look right (side POV) | `E` | - | Right stick right | Web has no side POV. |
| Horn | `H` | - | Right stick click |  |
| Nitro boost (hold) | `Alt` | `Alt` | Button B |  |
| Wipers | `X` | - | X | Rain arrives with plan D9. |
| Steering assist | `G` | - | D-pad left | Web has no assists yet. |
| Racing line | `F` | - | D-pad right | Web has no assists yet. |
| Show or hide standings tower and map | `U` | - | D-pad up |  |
| Pause menu | `Esc` | `Esc (menu)` | Start | Web has no pause screen; Esc returns to the menu. On Race Setup and the Garage, Esc goes back to Home (it used to start the race). |
| Open the main menu | `M`, `T` | `M` | Back |  |
| Confirm / start race | `Enter` | `Enter` | A |  |
| Mute all sound | `F8` | - | - |  |
| Quick chat (multiplayer) | `F5`, `F6`, `F7` | - | - |  |
| Pick car 1 to 4 (menu) | `F1`, `F2`, `F3`, `F4` | `F1`, `F2`, `F3`, `F4` | - |  |
| Field repair (menu) | `Y` | - | - |  |
| Cycle time of day | `N` | - | - |  |
| Music play, next, previous | `P`, `]`, `[` | - | - |  |
| Pixel size / preset (developer) | `J`, `5-9` | - | - | Developer only (--dev). |
| CRT scanlines (developer) | `K` | - | - | Developer only (--dev). |
| 3D depth mode (developer) | `Z`, `L` | - | - | Developer only (--dev). |
| Developer overlay | `F12` | - | - | Developer only (--dev). |

## Intended differences

- The web client is the lighter client: it has one camera, no assists and no pause screen, so those rows have no web key.
- Developer keys only work with `--dev` or `APEX_DEV=1` on desktop; the web client has none.
- Gamepad bindings are a plan (G13) and are not wired yet.
