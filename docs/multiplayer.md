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
