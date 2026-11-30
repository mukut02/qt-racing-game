# Multiplayer: finishing plan

Branch `work/mp-finish` (local clone `../mp-push-clone`), on top of `plan/hill-physics`. A box is ticked only after the
change builds and its check passes.

## Gaps, in order

- [x] 1. LAN: when the host leaves mid-race, say "HOST LEFT, RACE ENDED" and show the results up to that moment (M4).
- [x] 2. Lobby chat: type a message in the LAN lobby and the ranked lobby, 200 characters, rate limited (M6).
- [x] 3. Lobby says which path it is on: local network (LAN) or online (internet), with one line each (M1).
- [x] 4. Two-window network test covers a lap race: the host's lap count reaches the joiner.
- [x] 5. Find why `tst_ranked_online` sometimes fails, and fix it. *(Not reproduced: 18 of 18 passes, 8 of them with every core
  busy. The test checked "still on the grid" inside a 2 s countdown, the one window a loaded machine can miss; it is 5 s now.)*
- [x] 6. Ranked online: send the race time as a best lap, and show a best-lap board per track (M8).
- [x] 7. Spinner and plain reason while hosting and while reaching the relay (G12).
- [x] 8. Watch a ranked race as a spectator (M6).
- [x] 9. Five-minute relay load test with the numbers written down (M10). *(Run locally, in [loadtest.md](loadtest.md): 50 rooms
  x 8 players saturates one server process; the 50 ms latency target is not met on this laptop.)*

## Checks and delivery

- [x] Clean build, quick launch, networking tests, `tools/lan_check.sh` in `lan` and `relay` mode.
- [x] Merged with the newest `plan/hill-physics` (steering work lands there in parallel), checks repeated.
- [ ] Pushed to GitHub without force (waits for the owner: no write access to `mukut02/qt-racing-game`).

## Not part of this work

- Two real computers on real Wi-Fi, and a relay on the real internet: needs the owner's hardware.
- TLS (S6): an open decision about the network classes.
