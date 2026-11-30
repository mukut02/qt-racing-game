# Wire protocol

Protocol version: **2** (`kProtocolVersion` in `src/net/NetworkManager.h`, `PROTOCOL_VERSION` in `server/apex_relay_server.py` and `web/index.html`). The join message carries it as `"v"`. A host or server that sees a different or missing version answers `AUTH_FAILED` / `WS_AUTH_FAILED` with `code: "version_mismatch"`, and the client shows "Update required". Bump the number for any incompatible change. Version 2 added the LAN password challenge below, so v1 desktop clients now get "Update required".

Framing: desktop messages are one JSON object per line over TCP (`\n` terminated). The browser sends the same kind of JSON object in WebSocket text frames, with a `WS_` prefix on the type. Telemetry between desktop players is also sent as a binary UDP datagram (`TelemetryPacket`, see `NetworkManager.h`).

"Validated by" says who checks the message. Today **the sender's own game is trusted for its telemetry** (client authority); the server only bounds what it can see (plan S9 adds telemetry sanity checks).

## Desktop messages (LAN host and relay)

| Type | Direction | Fields | Rate | Validated by |
|---|---|---|---|---|
| `AUTH` (also accepted as `HELLO`) | client → host | `v`, `roomId`, `name`, `carModel`, `udpPort` (no password) | once per join | Host: version, room ID. The relay also checks `v` before forwarding. Open rooms reply `WELCOME` at once. |
| `CHALLENGE` | host → client | `v`, `nonce` (16 random bytes, hex) | once per `AUTH` to a password room | n/a |
| `AUTH_PROOF` | client → host | `proof` (hex) | once | Host: constant-time compare against its own computation; the nonce is single use |
| `WELCOME` | host → client | `assignedId`, `peerId`, `roomId`, `hostName`, `udpPort`, `trackTheme`, `timeOfDay`, `roster` | once | Client trusts it |
| `AUTH_FAILED` | host → client | `code` (`WRONG_ROOM`, `WRONG_PASSWORD`, `version_mismatch`), `reason` | once, then the host disconnects | n/a |
| `ROOM_FULL` | host → client | `reason` | once | n/a |
| `PEER_JOINED` | host → all | `id`, `name`, `car` | on join | Clients trust the host |
| `PEER_LEFT` | host → all | `id`, `name` | on leave | Clients trust the host |
| `READY` | peer → host → all | `id`, `ready` | on change | Host |
| `CAR_SYNC` | peer → host → all | `id`, `car` | on change | Host |
| `TRACK_SYNC` | host → all | `theme`, `tod` | on change | Clients trust the host |
| `COUNTDOWN_START` | host → all | `duration`, `theme`, `tod` | once per race | Clients trust the host |
| `RACE_RESTART` | host → all | none | on restart | Clients trust the host |
| `CHAT` | peer → all | `sender`, `text` (typed in the lobby, or a quick preset) | on send | 200 characters, one line; 5 messages per 5 s per driver; the host drops messages from sockets that have not joined and writes `sender` itself |
| `TELEM` | peer → others | `id`, `z`, `x`, `s` (speed), `st` (steer), `c` (car), `f` (flags), `ft` (finish time), `hp` | about 33 Hz over TCP, plus a UDP datagram every frame | None today |
| `PING` / `PONG` | both ways | `id`, `t` | every 1.5 s | n/a |

### Password challenge (plan S8)

For a room with a password the plaintext never leaves the joiner. Sequence: `AUTH` (no password) → `CHALLENGE {nonce}` → `AUTH_PROOF {proof}` → `WELCOME` or `AUTH_FAILED` (`WRONG_PASSWORD`).

`proof = hex( HMAC-SHA256( key = PBKDF2-HMAC-SHA256(password, salt = upper(roomId), 50 000 iterations, 32 bytes), message = nonce bytes ) )`

- The host draws a fresh nonce per `AUTH` from the system RNG and spends it on the first `AUTH_PROOF`, right or wrong. A proof replayed on another connection, or sent twice, fails because the nonce differs or is gone. An unanswered challenge expires after 10 s.
- The relay pipes the sockets, so the challenge works through it unchanged.
- Limitation: a desktop client joining a password-protected **browser** room through the relay server still has no password field to send, so it is refused with `WRONG_PASSWORD`; open browser rooms are unaffected.

## LAN discovery (UDP 7779)

| Type | Direction | Fields | Rate |
|---|---|---|---|
| `APEX_BEACON` | host → broadcast | `instanceId`, `roomId`, `name`, `port`, `udpPort`, `players`, `max`, `track`, `tod`, `car`, `protected` | every 450 ms while hosting |
| `ROOM_QUERY` | client → broadcast | `instanceId`, `roomId`, `replyPort` | on a search |

## Relay (desktop over the internet, TCP port 7779 on the server)

| Type | Direction | Fields | Notes |
|---|---|---|---|
| `RELAY_SUBSCRIBE_LOBBY` | client → server | none | The server replies with one `APEX_BEACON` per hosted room and keeps sending updates. |
| `RELAY_REGISTER_HOST` | host → server | `instanceId`, `roomId`, `name`, `players`, `max`, `track`, `tod`, `car`, `protected` | The server stores it and rebroadcasts it as an `APEX_BEACON`. |
| `RELAY_NEW_CLIENT` | server → host | `roomId`, `tunnelId` | A joiner arrived: the host opens a second connection for it. |
| `RELAY_BIND_HOST` | host → server | `roomId`, `tunnelId` | The server then pipes the two sockets together, replaying the client's first line. |
| `AUTH` / `HELLO` | client → server | as above | Refused early with `version_mismatch` if `v` does not match. |

## Browser messages (WebSocket `/ws`)

| Type | Direction | Fields | Validated by |
|---|---|---|---|
| `WS_SUBSCRIBE_LOBBY` | client → server | none | Server replies with `WS_ROOM_LIST` |
| `WS_ROOM_LIST` | server → all | `rooms[]`: `roomId`, `players`, `max`, `protected` | n/a |
| `WS_HOST_ROOM` | client → server | `v`, `roomId` (24 chars max), `password` (28), `name` (22), `car`, `theme`, `tod` | Server: version, field types and lengths |
| `WS_HOST_OK` | server → client | `roomId` | n/a |
| `WS_JOIN_ROOM` | client → server | `v`, `roomId`, `password`, `name`, `car` | Server: version, room exists, password, not full (8) |
| `WS_WELCOME` | server → client | `roomId`, `assignedId`, `theme`, `tod`, `roster[]` | n/a |
| `WS_AUTH_FAILED` | server → client | `reason`, and `code: "version_mismatch"` when the version is wrong | n/a |
| `WS_PEER_JOINED` / `WS_PEER_LEFT` | server → room | `id`, `name`, `car` / `id`, `name` | n/a |
| `WS_READY`, `WS_CAR_SYNC`, `WS_TRACK_SYNC` | client → server → room | `id` and `ready` / `car` / `theme`, `tod` | Server applies `ready` and `car` to the member |
| `WS_START_RACE` | host → server | `duration`, `theme`, `tod` | Server accepts it only from the host (id 0) and broadcasts `WS_COUNTDOWN` |
| `WS_COUNTDOWN` | server → room | `duration` | n/a |
| `WS_TELEM` | client → server → others | position, speed and car state | Rate and size limited by the 64 KB frame cap only (plan S9 adds sanity checks) |
| `WS_LEAVE_ROOM` | client → server | none | n/a |

Limits (plan S1): WebSocket frames up to 64 KB and always masked by the client; HTTP headers up to 8 KB, bodies up to 16 KB.

- Wire additions from M4-M10 (reconnect, ready checks, kick/ban, room list, leaderboard) are described in `docs/protocol-additions-m4-m10.md`.
