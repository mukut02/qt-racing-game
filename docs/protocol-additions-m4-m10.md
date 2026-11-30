# Protocol additions for plans M4 to M10

This extends [protocol.md](protocol.md). It is a separate file because the existing protocol document is owned
outside this change. Once it is merged, protocol.md should link here.

Version: still **1**. Every change below only adds fields or messages. An old client ignores what it does not know,
and the version check is unchanged. Bump the version only for an incompatible change.

## Rooms and seats

Racers have ids `0` (the host, until the host leaves and the host role moves) to `7`. Spectators have ids `100` to
`103`. When a socket drops, its seat is held for 15 s (`graceSeconds`), and its car is ghosted until it comes back.
A graceful `WS_LEAVE_ROOM` frees the seat at once.

## Browser messages (WebSocket `/ws`)

| Type | Direction | Fields | Validated by |
|---|---|---|---|
| `WS_SUBSCRIBE_LOBBY` | client → server | none | Server sends `WS_ROOM_LIST` to this connection |
| `WS_ROOM_LIST` | server → lobby | `rooms[]`: `roomId`, `name`, `players`, `max`, `spectators`, `track`, `locked`, `protected`, `region` | Sent to connections outside a room, and as a snapshot to a new player or subscriber |
| `WS_PING` | client → server | `t` | Server replies `WS_PONG` with `t` and `serverTime` (epoch ms), for the clock offset (M5) |
| `WS_HOST_ROOM` | client → server | `v`, `roomId` (24), `password` (28), `name` (22), `car`, `theme`, `tod`, optional `roomName` (24), `mode` (`classic`, `timeTrial`, `elimination`), `difficulty` (0 to 2), `token` (account session, for ratings and bans) | Version, field types and lengths. A room that already has members is refused. |
| `WS_HOST_OK` | server → client | `roomId`, `resumeToken` | n/a |
| `WS_JOIN_ROOM` | client → server | `v`, `roomId`, `password`, `name`, `car`, optional `spectator` (bool), `token` | Version, room exists, password, bans, racer or spectator slot |
| `WS_WELCOME` | server → client | `roomId`, `assignedId`, `role`, `theme`, `tod`, `mode`, `host`, `resumeToken`, `roster[]` (`id`, `name`, `car`, `ready`, `role`, `connected`) | n/a |
| `WS_RESUME_ROOM` | client → server | `v`, `roomId`, `resumeToken` | The token must match a held seat (compared by hash). Otherwise `WS_RESUME_FAILED`. |
| `WS_RESUMED` | server → client | as `WS_WELCOME`, without `resumeToken` | n/a |
| `WS_RESUME_FAILED` | server → client | `reason` | n/a |
| `WS_PEER_STATE` | server → room | `id`, `connected`, `graceSeconds` (when false) | n/a |
| `WS_PEER_JOINED` / `WS_PEER_LEFT` | server → room | `id`, `name`, `car`, `role` / `id`, `name`, `reason` (`left`, `timeout`, `kicked`, `banned`) | n/a |
| `WS_HOST_CHANGED` | server → room | `id` (the new host) | n/a |
| `WS_READY` | client → server → room | client: `ready`. Server: `id`, `ready` | The server sets it for the sender only |
| `WS_READY_CHECK` | host → server → room | `timeout` (5 to 120 s). Server adds `deadline` (epoch ms) and clears the ready flags | Host only |
| `WS_CAR_SYNC` | client → server → room | client: `car`. Server: `id`, `car` | The sender's own seat |
| `WS_TRACK_SYNC` | host → server → room | `theme`, `tod` | Host only |
| `WS_START_RACE` | host → server | `duration` (0 to 10 s, default 3.5) | Host only. Refused with `WS_RACE_REFUSED` (`race_in_progress`, or `not_everyone_ready` with `deadline`) |
| `WS_COUNTDOWN` | server → room | `duration`, `raceId`, `seed`, `serverTime` (epoch ms), `startAt` (epoch ms), `theme`, `tod`, `mode` | The server picks `seed` and `startAt`. Client values are ignored. |
| `WS_TELEM` | client → server → others | `z`, `x`, `s`, `c`, `ft`, `fin`, optional `t` (sender clock). The server sets `id`. | Sanity checks (S9) and strikes. Race progress counts only from `startAt`. |
| `WS_FINISH` | server → room | `id`, `timeMs` (server clock, from `startAt`) | `z` must reach 48000, and the time must be at least the physical minimum for one lap |
| `WS_RACE_RESULT` | server → room | `raceId`, `mode`, `track`, `results[]` (`id`, `name`, `position`, `timeMs`, null for DNF) | The server decides the order: finishers by time, then the rest by distance |
| `WS_KICK` / `WS_BAN` | host → server | `id` | Host only. The target gets `WS_KICKED` (`reason`: `kicked` or `banned`). Bans are by account, for the room's lifetime. A guest cannot be banned: the host gets `WS_NOTICE`. |
| `WS_CHAT` | client → server → room | client: `text`. Server: `id`, `name`, `text` | 200 characters (cut), control characters become spaces, 20 messages per minute. Otherwise `WS_CHAT_REJECTED` (`rate_limited`, `retryAfter`). Clients must escape the text. |
| `WS_LEAVE_ROOM` | client → server | none | No grace: the seat is freed at once |

Limits (plan S1): WebSocket frames up to 64 KB, always masked by the client. HTTP headers up to 8 KB, bodies up to 16 KB.

## Desktop lines in a browser room (plan M9)

A desktop client that sends `AUTH` for a room hosted in the browser joins it as a player. It receives the browser
messages as desktop lines, and it can send `TELEM`, `READY`, `CAR_SYNC`, `CHAT` and `LEAVE`. A desktop client cannot
host a browser room.

| Browser | Desktop line |
|---|---|
| `WS_WELCOME` | `WELCOME` (plus `peerId`, `trackTheme`, `timeOfDay`) |
| `WS_PEER_JOINED` / `WS_PEER_LEFT` | `PEER_JOINED` / `PEER_LEFT` |
| `WS_COUNTDOWN` | `COUNTDOWN_START` |
| `WS_TELEM` | `TELEM` |
| `WS_RACE_RESULT` / `WS_FINISH` | `RACE_RESULT` / `FINISH` |
| `WS_CHAT` | `CHAT` (`sender` in place of `name`) |
| `WS_AUTH_FAILED` | `AUTH_FAILED` |

### Desktop clients in a server room (plans M4 to M8)

A desktop client can host, join and resume a room that the server runs, with the same rules as a browser room: the
server picks the seed and start time, decides the order, pays from its own result and rates the account. Rated
desktop races are these races; a peer-to-peer relay room stays unrated.

| Desktop line | Direction | Fields | Becomes |
|---|---|---|---|
| `HOST_ROOM` | client → server | `v`, `roomId`, `password`, `name`, `carModel`, `trackTheme`, `timeOfDay`, `roomName`, `mode`, `difficulty`, `token` | `WS_HOST_ROOM`. Refused with `ROOM_TAKEN` when a peer-to-peer room has the name. Answered with `HOST_OK` (`resumeToken`). |
| `AUTH` | client → server | as before, plus `token` (account session, for ratings and bans) and `spectator` | `WS_JOIN_ROOM` |
| `RESUME` | client → server | `v`, `roomId`, `resumeToken` | `WS_RESUME_ROOM`; answered with `RESUMED` or `RESUME_FAILED` |
| `PING` | client → server | `t` | `WS_PING`; answered with `PONG` (`t`, `serverTime`) |
| `READY_CHECK` | host → server → room | `timeout`; the server adds `deadline` | `WS_READY_CHECK` |
| `START_RACE` | host → server | `duration` | `WS_START_RACE`; the room answers `COUNTDOWN_START` (`raceId`, `seed`, `serverTime`, `startAt`) |
| `KICK` / `BAN` | host → server | `id` | `WS_KICK` / `WS_BAN`; the target gets `KICKED` (`reason`) |
| `TRACK_SYNC` | host → server | `trackTheme`, `timeOfDay` | `WS_TRACK_SYNC` |

The server also writes `PEER_STATE` (`id`, `connected`, `graceSeconds`), `HOST_CHANGED`, `RACE_REFUSED`, `NOTICE` and
`CHAT_REJECTED` to desktop clients. `WELCOME` and `RESUMED` carry `peerId`, `trackTheme` and `timeOfDay` as before.

## Desktop relay additions (plan M4)

| Type | Direction | Fields | Notes |
|---|---|---|---|
| `RELAY_REGISTERED` | server → host | `roomId`, `hostToken` | Sent once when a room is registered. The host keeps the token. |
| `RELAY_REGISTER_HOST` | host → server | as before, plus `hostToken` on a re-register | A room whose host dropped is held for 15 s. The host can reclaim it with its token. |
| `RELAY_REGISTER_REFUSED` | server → host | `roomId`, `reason` | The room is hosted already, or held for its host |

`hostToken` is never placed in the beacon sent to the lobby.

## HTTP

| Path | Method | Purpose |
|---|---|---|
| `/api/rooms` | GET | Public room list: `rooms[]` with `roomId`, `name`, `players`, `max`, `spectators`, `track`, `locked`, `region`. No passwords and no member names (M7). |
| `/api/leaderboard` | GET | `mode` (default `classic`), `track` (optional), `page` (default 1), `pageSize` (default 20, max 100). Without `track`: Glicko-2 ratings (`rank`, `username`, `rating`, `rd`, `races`). With `track`: best laps (`rank`, `username`, `lapMs`). Also `total`. (M8) |
| `/api/best_lap` | POST | Bearer session token, `mode`, `track`, `carId`, `lapMs`. Refused unless the car is owned, the track and mode exist, and the lap is not faster than the physics allows. Keeps the best lap per account, track, mode and car. 30 per minute. (M8, D7) |

## Multiplayer rewards and ratings (plans M5 and M8)

When a browser race ends, the server stores each account's placing and payout, and updates each rated account's
Glicko-2 rating for that mode. Guests are not rated. The payout uses the economy table, the room's difficulty and
the mode multiplier. A save that carries `raceRecord.raceId` is paid from that stored result, once. The client's
position and coins are ignored for such a save. A save without `raceId` follows the single-player rules, unchanged.

Desktop races played peer to peer through a relay room do not reach the server, so they are not rated and do not
pay through this path. A desktop race in a server room (see above) is rated and paid exactly like a browser race.
