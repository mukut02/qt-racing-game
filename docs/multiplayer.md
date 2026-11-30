# Multiplayer: three paths

## Race a friend on the same Wi-Fi

Both computers need the same version of the game.

1. On both: Home, **LAN MULTIPLAYER**.
2. Host: pick a car and a track, then **create** the room (the defaults are room `APEX-101`, password `1234`).
3. Joiner: pick a car, then **join** with the same room ID and password. Rooms on the network also appear as chips.
4. Host: **start the race**. Everyone gets the host's track, difficulty and weather, a countdown, and no AI cars.
5. After the finish only the host can start the next race (Enter on the results screen).

**TYPE A MESSAGE** under the player list chats with the room (200 characters, 5 messages per 5 seconds); F5, F6 and F7
send quick messages during a race. If the host leaves, closes the game or goes silent for 10 seconds during a race, the
race ends there: the results screen shows the order at that moment, and nothing is paid or recorded.

If the room is not found: click **Direct host address** on the joiner and type the host's IP and port (for example
`192.168.1.19:7777`; the host's lobby shows its IP). A firewall on the host has to allow TCP 7777 and UDP 7778 and
7779. Guest and public Wi-Fi networks often block devices from seeing each other.

## Race over the internet

1. Run the relay on a machine both players can reach (a cloud host, or a home PC with TCP port 7779 forwarded):
   `python3 server/apex_relay_server.py` (`PORT` sets another port; standard library only).
2. Both players: in the multiplayer screen click **Online server** and type `host:port`.
3. Create and join the room as above. The lobby shows which path it is on, and says so if the server does not answer
   (the room stays open on the local network).

## Checking it

`ctest --test-dir build -R tst_lan_race` races two game windows against each other. `tools/lan_check.sh build lan`
runs the same race on two separate network stacks, and `tools/lan_check.sh build relay` with no route between the two
players, only through a relay (Linux, needs unprivileged user namespaces).

## The paths

| Path | Who | Transport | When to use it |
|---|---|---|---|
| **Local network (LAN)** | Desktop to desktop | UDP beacon on port 7779 for discovery, then direct TCP (default 7777) and UDP (7778 host, 7780 client) | Same Wi-Fi or Ethernet. Lowest latency, no server. |
| **Online (relay server)** | Desktop to desktop over the internet | Both sides connect out to the relay (`server/apex_relay_server.py`, TCP) which pipes the sockets together | Friends on different networks. The host needs no open port. |
| **Browser (WebSocket)** | Browser to browser | WebSocket `/ws` on the same server, rooms kept in server memory | Playing the web build. Browsers and desktop players are not in the same rooms today (plan M9 covers cross-play). |

The multiplayer screen names the path it is on: "local network (LAN)" or "online (internet)".

How a LAN or relay session works:

1. The host picks a room ID and an optional password and starts listening. It sends `APEX_BEACON` every 450 ms on the LAN, or registers with the relay (`RELAY_REGISTER_HOST`).
2. A joiner finds rooms from beacons or from the relay lobby, then sends `AUTH` with `v`, the room ID and the password.
3. The host checks the version, room ID and password, and answers `WELCOME` or `AUTH_FAILED`.
4. Everyone exchanges `READY`, `CAR_SYNC` and `TRACK_SYNC`. The host sends `COUNTDOWN_START`.
5. During the race each player sends its own `TELEM` (and a UDP datagram). Every game simulates its own car and shows the others from the latest packets (client authority).

Message details, field lists and rates are in [protocol.md](protocol.md). Known gaps: LAN and relay telemetry is not sanity-checked (S9 covers server rooms), chat and telemetry are not encrypted (S6), and a dropped connection ends a LAN or relay race (only ranked rooms resume a seat).

## Ranked online (desktop in a server room)

Home > RANKED ONLINE connects the desktop game to a room that the multiplayer server runs, instead of a peer-to-peer
room. The server then picks the seed and the start time, decides the finishing order, pays the prize from its own
result and rates the account (Glicko-2), so these races count. Sign in (or create an account) first: without a server
account the race is played but not rated or paid. The screens are: the room list (players, track, ping, lock), host or
join, the lobby (roster with ready and reconnect states, ready check, force start, kick and ban for the host), the race
with the server's 3-2-1-GO, the server's result card with the prize and your rating, and the leaderboard. A dropped
connection is resumed for 14 s with the resume token, and the car sits ghosted with its hazards on meanwhile.
The lobby has a chat field (type, then Enter). **WATCH SELECTED ROOM** takes one of four spectator seats: from the
next start you ride along with a driver (Left and Right switch, C switches between their cockpit and the chase view),
you send no car, and you are neither rated nor paid. A signed-in finisher's race time is also sent as a best lap;
**LEADERBOARD** steps through the ratings and each track's best laps.
The wire messages are in [protocol-additions-m4-m10.md](protocol-additions-m4-m10.md). Peer-to-peer and LAN rooms are
unchanged and unrated.
