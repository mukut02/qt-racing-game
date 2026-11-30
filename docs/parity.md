# Cross-play parity checklist

The desktop game (Qt, TCP line protocol) and the browser game (WebSocket) must agree on the things below, or a race
between them means different things on each side. `server/tests/test_parity.py` checks the IDs, the finish line and
the protocol version against the source files, so a change on one side fails the tests until the other side is
updated too.

Use this list when a change touches a car, a track, a message field or a unit.

## Car IDs

Source: `data/cars.json`, served by the server under `/data/cars.json`.

| ID | Name |
|---|---|
| 0 | APEX GT-R |
| 1 | VORTEX V12 |
| 2 | DRIFT SPEC-R |
| 3 | TITAN ENFORCER |
| 4 | MCLAREN 720S |
| 5 | PORSCHE 911 TURBO S |
| 6 | LAMBORGHINI AVENTADOR SVJ |
| 7 | PORSCHE 918 SPYDER |
| 8 | FERRARI SF90 STRADALE |
| 9 | FERRARI LAFERRARI |
| 10 | KOENIGSEGG AGERA RS |
| 11 | BUGATTI VEYRON SS |
| 12 | BUGATTI CHIRON SS 300+ |
| 13 | RIMAC NEVERA |

Engines (`data/engines.json`) are saved by ID only and are not sent in race messages.

## Track IDs

Source: `data/tracks.json`, served under `/data/tracks.json`. The `track` and `theme` fields carry the ID.

| ID | Name |
|---|---|
| 0 | Pacific Coast Highway |
| 1 | Alpine Summit Ridge |
| 2 | Neo City Expressway |
| 3 | Red Rock Canyon |

Time of day (`tod`) is an integer. The server accepts 0 to 31.

## Message fields

| Concept | Desktop (TCP line, `RELAY_*` / `AUTH` / `TELEM`) | Browser (WebSocket, `WS_*`) | Server |
|---|---|---|---|
| Protocol version | `v` on `AUTH` and `HELLO` | `v` on `WS_HOST_ROOM`, `WS_JOIN_ROOM`, `WS_RESUME_ROOM` | Must equal `PROTOCOL_VERSION` (1), else `version_mismatch` |
| Car | `carModel` (AUTH), `c` (TELEM) | `car` (join and host), `c` (`WS_TELEM`) | Integer 0 to 31 |
| Track | `track` (beacon), `trackTheme` (WELCOME) | `theme` (host), `track` (room list), `theme` (WELCOME) | Integer; the bridge renames for desktop |
| Time of day | `timeOfDay` | `tod` | Integer 0 to 31 |
| Player id | `id` (TELEM), `assignedId` / `peerId` (WELCOME) | `id`, `assignedId` | Set by the server for browser messages |
| Position | `z` (along the track), `x` (lateral), `s` (speed) | same names | Numbers; see units |
| Finish | `ft` (client's own time) | `ft`, `fin` (client claim) | The server decides the finish from `z` and its own clock |
| Race start | `COUNTDOWN_START` (`duration`, `theme`, `tod`) | `WS_COUNTDOWN` (`duration`, `raceId`, `seed`, `serverTime`, `startAt`, `theme`, `tod`) | Server picks `seed` and `startAt` |
| Race end | `RACE_RESULT` (`raceId`, `results`) | `WS_RACE_RESULT` (`raceId`, `results`) | `results[]`: `id`, `name`, `position`, `timeMs` (null for DNF) |
| Chat | `CHAT` (`sender`, `text`) | `WS_CHAT` (`id`, `name`, `text`) | 200 characters, control characters removed |
| Room list | not sent | `WS_ROOM_LIST` (`roomId`, `name`, `players`, `max`, `spectators`, `track`, `locked`, `region`) | Public counts only |

Desktop lines the bridge writes: WELCOME, PEER_JOINED, PEER_LEFT, READY, CAR_SYNC, TRACK_SYNC, COUNTDOWN_START, TELEM, CHAT, AUTH_FAILED, RACE_RESULT, FINISH, and, for desktop hosts and reconnects (plans M4 to M8), HOST_OK, RESUMED, RESUME_FAILED, PEER_STATE, HOST_CHANGED, READY_CHECK, RACE_REFUSED, KICKED, PONG, NOTICE, CHAT_REJECTED.

Desktop clients that join a browser room are served by the bridge (`serve_desktop_in_ws_room`). They speak the
desktop lines, and the room sends them the translated messages. A desktop client cannot host a browser room.

## Units

| Quantity | Unit | Where |
|---|---|---|
| Distance along the track (`z`) | world units | Both sides. The finish line is `z` = 48000 |
| Lateral position (`x`) | road half-widths (the road limit is ±1.35; the clients clamp at 1.25) | Both sides |
| Speed (`s`) | km/h | Both sides |
| Countdown and finish times, `ft` | seconds | Client messages |
| `serverTime`, `startAt`, `deadline` | epoch milliseconds (server clock) | Server messages |
| `timeMs` in results, `lapMs` for laps | milliseconds | Server messages |
| Ratings | Glicko-2 rating (1500 default) and rating deviation (350 default) | Server only |

## Finish line

| Side | Value | Source |
|---|---|---|
| Desktop | `finishLineZ = 48000.0` | `src/engine/GameEngine.h` |
| Browser | `totalTrackZ = 48000` | `web/index.html` |
| Server | `FINISH_Z = 48000` | `server/apex_relay_server.py` |

## Checklist for a change

- [ ] A car or track was added: `data/cars.json` or `data/tracks.json` updated, this file updated, `test_parity.py` passes.
- [ ] A message field was added: both sides send and read it, or the new field is optional and the old client ignores it.
- [ ] A unit changed: the table above, the server check in `check_telemetry`, and both clients were updated together.
- [ ] The protocol version was bumped only for an incompatible change (see `docs/protocol.md`).
