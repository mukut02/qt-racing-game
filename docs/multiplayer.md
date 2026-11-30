# Multiplayer: three paths

| Path | Who | Transport | When to use it |
|---|---|---|---|
| **Local network (LAN)** | Desktop to desktop | UDP beacon on port 7779 for discovery, then direct TCP (default 7777) and UDP (7778 host, 7780 client) | Same Wi-Fi or Ethernet. Lowest latency, no server. |
| **Online (relay server)** | Desktop to desktop over the internet | Both sides connect out to the relay (`server/apex_relay_server.py`, TCP) which pipes the sockets together | Friends on different networks. The host needs no open port. |
| **Browser (WebSocket)** | Browser to browser | WebSocket `/ws` on the same server, rooms kept in server memory | Playing the web build. Browsers and desktop players are not in the same rooms today (plan M9 covers cross-play). |

In the UI, Multiplayer should say "Online (internet)" or "Local network (LAN)" with a one-line explanation each. The labels are not changed yet (they belong to the menu rebuild, plan G3).

How a LAN or relay session works:

1. The host picks a room ID and an optional password and starts listening. It sends `APEX_BEACON` every 450 ms on the LAN, or registers with the relay (`RELAY_REGISTER_HOST`).
2. A joiner finds rooms from beacons or from the relay lobby, then sends `AUTH` with `v`, the room ID and the password.
3. The host checks the version, room ID and password, and answers `WELCOME` or `AUTH_FAILED`.
4. Everyone exchanges `READY`, `CAR_SYNC` and `TRACK_SYNC`. The host sends `COUNTDOWN_START`.
5. During the race each player sends its own `TELEM` (and a UDP datagram). Every game simulates its own car and shows the others from the latest packets (client authority).

Message details, field lists and rates are in [protocol.md](protocol.md). Known gaps, in plan order: telemetry is not sanity-checked (S9), room passwords still travel in the clear (S8), remote cars are smoothed but not time-stamped (M3), and a dropped connection ends the race (M4).

## Ranked online (desktop in a server room)

Home > RANKED ONLINE connects the desktop game to a room that the multiplayer server runs, instead of a peer-to-peer
room. The server then picks the seed and the start time, decides the finishing order, pays the prize from its own
result and rates the account (Glicko-2), so these races count. Sign in (or create an account) first: without a server
account the race is played but not rated or paid. The screens are: the room list (players, track, ping, lock), host or
join, the lobby (roster with ready and reconnect states, ready check, force start, kick and ban for the host), the race
with the server's 3-2-1-GO, the server's result card with the prize and your rating, and the leaderboard. A dropped
connection is resumed for 14 s with the resume token, and the car sits ghosted with its hazards on meanwhile.
The wire messages are in [protocol-additions-m4-m10.md](protocol-additions-m4-m10.md). Peer-to-peer and LAN rooms are
unchanged and unrated.
