# Relay load test (plan M10)

Script: `tools/loadtest.py`. Asyncio WebSocket clients: one host and guests per room, each driver sending `WS_TELEM`
at a fixed rate. Each packet carries the sender's clock, so receivers measure one-way relay latency. Both ends must
share a machine for that to mean anything, so only local runs have latency numbers.

```bash
# plan's full shape (5 minutes; run it against the Render size, or a separate load machine)
python tools/loadtest.py --host <host> --port 7779 --rooms 50 --players 8 --hz 30 --seconds 300

# short local check, with the server's CPU and memory (Linux pid)
python tools/loadtest.py --port 7779 --rooms 10 --players 4 --hz 30 --seconds 20 --server-pid <pid>
```

## Targets

| Measure | Target | Source |
|---|---|---|
| Relay latency p95 (one way) | under 50 ms | plan M10 example, Render instance size |
| Relay latency p99 (one way) | under 100 ms | set here |
| Telemetry dropped | 0 | set here (measured by the client, see "Caveats") |
| Server CPU at 50 rooms x 8 players, 30 Hz | under 70% of one core | set here |
| Server resident memory | under 256 MB | set here |

The script's `targets.met` field checks the p95 and the drop count. The other targets are read from the same JSON.

## Results (local, not the Render instance)

Machine: the development box, one Python process for the server. Both runs were made after the hotspot fixes below.

| Run | Rooms x players | Hz | Seconds | Sent | Received / expected | Dropped | p50 / p95 / p99 ms | Server CPU | Server RSS |
|---|---|---|---|---|---|---|---|---|---|
| A | 10 x 4 | 30 | 20 | 24,000 | 72,000 / 72,000 | 0 | 1.83 / 2.95 / 3.53 | 11.5% of one core | 30.6 MB |
| B | 50 x 8 | 30 | 10 | 120,000 | 812,623 / 840,000 | 27,377 (see caveats) | 826 / 1,650 / 1,941 | 98.3% of one core | 34.9 MB |

Run B is saturated. The server and the load generator were both near 100% CPU, so the latency numbers are queueing
delay, not relay time. An earlier run of the same shape, before the lobby-only room list and the XOR change, gave
p95 of about 350 ms with no drops. Treat the 50 x 8 figures as "over the limit of one Python process on this box",
not as the relay's latency.

### The full five-minute run (plan shape, local)

50 rooms x 8 players, 30 Hz, 300 s, on the development laptop (12 cores; one server process, one load process).

| Sent | Received / expected | Dropped | p50 / p95 / p99 ms | Server CPU | Server RSS |
|---|---|---|---|---|---|
| 3,600,000 | 23,577,058 / 25,200,000 | 1,622,942 (6.4%, see caveats) | 8,095 / 26,064 / 30,613 | 99.3% of one core | 48 MB |

All 50 rooms set up, memory stayed at 48 MB, and the server logged no errors and no `slow_client_dropped`. The latency
target is **not met**: both processes sat at one full core for the whole run, so the queues grew for five minutes.
One server process on this laptop cannot carry this shape.

## What the local runs say

- At 10 x 4 the relay is far inside the targets: p95 3 ms, about one eighth of a core, 31 MB.
- One process saturates somewhere around 80,000 to 85,000 telemetry deliveries per second on this box. The 50 x 8
  shape at 30 Hz needs 840,000 deliveries per 10 s, so it is beyond that ceiling.
- The plan's p95 target at 50 x 8 is not met locally. It needs either the Render instance with the load
  generator on a separate machine, or more than one server process (rooms split across processes).

## Hotspots fixed

Found by running the 50 x 8 shape locally and reading the server's behaviour under load:

1. **Slow readers stalled every broadcast.** Fan-out awaited `drain()` for each recipient in turn, so one socket that
   stopped reading blocked the whole room list. Fan-out now writes without waiting, and a socket more than 1 MiB
   behind is dropped (`WS_MAX_BACKLOG`, logged as `slow_client_dropped`).
2. **The room list was sent to everyone on every change.** It now goes only to connections outside a room, and a
   player gets one snapshot when they join (`send_room_snapshot`). Cost used to grow with rooms times connections.
3. **Each recipient got its own JSON encode.** A message to a room, or the room list, is now encoded once.
4. **Unmasking was a per-byte Python loop**, run on every incoming frame. It is now one integer XOR per frame, which
   is byte-for-byte the same. This cut p95 in the 50 x 8 run from about 450 ms to about 350 ms.

## Caveats

- **Dropped counts at shutdown are not server drops.** The client stops reading one second after the last packet.
  Anything still queued in the saturated client at that point is counted as dropped. The server logged no
  `slow_client_dropped` in run B.
- **The client is part of the measurement.** Latency is measured on the same machine, and the client parses every
  delivered frame in Python. At 50 x 8 the client was at 100% CPU, so its queueing is included.
- **The five-minute run is local only.** A measurement of the deployed relay needs the Render instance and a separate
  load machine.
- **Clients and server share the clock.** A remote run has to use a different latency method (for example, the
  server's own timestamps).
