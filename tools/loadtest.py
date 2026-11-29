#!/usr/bin/env python3
"""Asyncio load test for the browser WebSocket relay (plan M10).

Each room has one host and the rest guests. Every driver sends WS_TELEM at --hz for --seconds. Each frame carries the
sender's clock, so receivers measure relay latency (both ends run on the same machine, so the clocks agree). The
result is printed as JSON and, with --json-out, written to a file.

The defaults are the plan's full run: 50 rooms x 8 players, 30 Hz, 5 minutes. A local short run is for checking the
script and finding hotspots. It is not the Render instance, so label its numbers as local.

    python tools/loadtest.py --port 7779 --rooms 10 --players 4 --seconds 20 --server-pid 12345
"""
import argparse
import asyncio
import base64
import json
import math
import os
import resource
import struct
import sys
import time

PROTOCOL_VERSION = 1          # keep in step with PROTOCOL_VERSION in server/apex_relay_server.py
TARGET_P95_MS = 50.0          # the plan's example target for the Render instance size
CLK_TCK = os.sysconf("SC_CLK_TCK") if hasattr(os, "sysconf") else 100


def percentile(values, pct: float):
    """Linear-interpolated percentile (pct in 0..100). None for an empty list."""
    if not values:
        return None
    ordered = sorted(values)
    k = (len(ordered) - 1) * pct / 100.0
    lo, hi = math.floor(k), math.ceil(k)
    return ordered[lo] + (ordered[hi] - ordered[lo]) * (k - lo)


class Ws:
    """Minimal RFC 6455 client: masked text frames out, text frames in."""

    def __init__(self, reader, writer):
        self.reader, self.writer = reader, writer

    @classmethod
    async def connect(cls, host: str, port: int):
        reader, writer = await asyncio.open_connection(host, port)
        key = base64.b64encode(os.urandom(16)).decode()
        writer.write((f"GET /ws HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                      f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        await writer.drain()
        while (await asyncio.wait_for(reader.readline(), 10)) not in (b"\r\n", b""):
            pass
        return cls(reader, writer)

    def send_nowait(self, obj: dict):
        payload = json.dumps(obj, separators=(",", ":")).encode("utf-8")
        mask = os.urandom(4)
        n = len(payload)
        header = bytearray([0x81])
        if n < 126:
            header.append(0x80 | n)
        elif n < 65536:
            header.append(0x80 | 126)
            header.extend(struct.pack("!H", n))
        else:
            header.append(0x80 | 127)
            header.extend(struct.pack("!Q", n))
        keystream = (mask * (n // 4 + 1))[:n]
        masked = (int.from_bytes(payload, "big") ^ int.from_bytes(keystream, "big")).to_bytes(n, "big") if n else b""
        self.writer.write(bytes(header) + mask + masked)

    async def send(self, obj: dict):
        self.send_nowait(obj)
        await self.writer.drain()

    async def recv(self):
        """The next text frame as a dict, or None when the socket has closed."""
        while True:
            try:
                hdr = await self.reader.readexactly(2)
                length = hdr[1] & 0x7F
                if length == 126:
                    length = struct.unpack("!H", await self.reader.readexactly(2))[0]
                elif length == 127:
                    length = struct.unpack("!Q", await self.reader.readexactly(8))[0]
                data = await self.reader.readexactly(length)
            except (asyncio.IncompleteReadError, ConnectionError):
                return None
            if hdr[0] & 0x0F == 0x1:
                return json.loads(data)

    def start_reader(self, pid: int, stats: "Stats"):
        """Reads this socket for the whole run, as a browser does. Telemetry from the others is timed here; replies
        that the setup waits for go to the inbox. Anything else (the lobby list) is dropped."""
        self.inbox = asyncio.Queue()

        async def loop():
            while True:
                msg = await self.recv()
                if msg is None:
                    self.inbox.put_nowait(None)
                    return
                kind = msg.get("type")
                if kind == "WS_TELEM":
                    if msg.get("id") != pid and "t" in msg:
                        stats.received += 1
                        stats.latencies_ms.append((time.time() - msg["t"]) * 1000.0)
                elif kind in ("WS_HOST_OK", "WS_WELCOME", "WS_AUTH_FAILED"):
                    self.inbox.put_nowait(msg)

        self.reader_task = asyncio.ensure_future(loop())

    async def wait_for(self, mtype: str, timeout: float = 10):
        async def find():
            while True:
                msg = await self.inbox.get()
                if msg is None or msg.get("type") == mtype:
                    return msg
        return await asyncio.wait_for(find(), timeout)

    def close(self):
        self.writer.close()


class Stats:
    def __init__(self):
        self.latencies_ms = []
        self.received = 0


class Room:
    def __init__(self, rid: str):
        self.rid = rid
        self.members = []            # (pid, Ws)
        self.sent = 0


async def connect_room(host: str, port: int, rid: str, players: int, stats: Stats) -> Room:
    room = Room(rid)
    h = await Ws.connect(host, port)
    h.start_reader(0, stats)
    await h.send({"type": "WS_HOST_ROOM", "v": PROTOCOL_VERSION, "roomId": rid, "name": "LoadHost"})
    await h.wait_for("WS_HOST_OK")
    room.members.append((0, h))
    for k in range(1, players):
        g = await Ws.connect(host, port)
        g.start_reader(k, stats)
        await g.send({"type": "WS_JOIN_ROOM", "v": PROTOCOL_VERSION, "roomId": rid, "name": f"Load{k}"})
        welcome = await g.wait_for("WS_WELCOME")
        room.members.append((welcome["assignedId"], g))
    return room


async def send_telemetry(ws: Ws, pid: int, room: Room, hz: float, seconds: float):
    """One driver: a packet every 1/hz seconds on a fixed schedule, so slow sends show up as lateness, not drift."""
    interval = 1.0 / hz
    start = time.monotonic()
    i = 0
    while i * interval < seconds:
        delay = start + i * interval - time.monotonic()
        if delay > 0:
            await asyncio.sleep(delay)
        ws.send_nowait({"type": "WS_TELEM", "id": pid, "z": int(i * 80), "x": 0.0, "s": 150, "c": 0,
                        "t": time.time()})
        i += 1
        if i % 8 == 0:
            await ws.writer.drain()
    await ws.writer.drain()
    room.sent += i


def read_proc(pid: int):
    """(cpu seconds, resident MB, peak resident MB) for a Linux process, or None if it cannot be read."""
    try:
        with open(f"/proc/{pid}/stat", encoding="utf-8") as f:
            fields = f.read().rsplit(")", 1)[1].split()
        cpu = (int(fields[11]) + int(fields[12])) / CLK_TCK          # utime + stime, in seconds
        rss = peak = 0.0
        with open(f"/proc/{pid}/status", encoding="utf-8") as f:
            for line in f:
                if line.startswith("VmRSS:"):
                    rss = int(line.split()[1]) / 1024.0
                elif line.startswith("VmHWM:"):
                    peak = int(line.split()[1]) / 1024.0
        return cpu, rss, peak
    except (OSError, IndexError, ValueError):
        return None


async def run(args) -> dict:
    stats = Stats()
    setup = await asyncio.gather(*[connect_room(args.host, args.port, f"LT-{r:03d}", args.players, stats)
                                   for r in range(args.rooms)], return_exceptions=True)
    rooms = [r for r in setup if isinstance(r, Room)]
    failed = len(setup) - len(rooms)
    await asyncio.sleep(0.5)                                         # let the room list settle before measuring

    server_before = read_proc(args.server_pid) if args.server_pid else None
    cpu_before = resource.getrusage(resource.RUSAGE_SELF)
    wall_start = time.monotonic()
    senders = [send_telemetry(ws, pid, room, args.hz, args.seconds) for room in rooms for pid, ws in room.members]
    await asyncio.gather(*senders)
    await asyncio.sleep(1.0)                                         # the last packets are still in flight
    wall = time.monotonic() - wall_start
    for room in rooms:
        for _, ws in room.members:
            ws.close()
    await asyncio.gather(*[ws.reader_task for room in rooms for _, ws in room.members], return_exceptions=True)

    cpu_after = resource.getrusage(resource.RUSAGE_SELF)
    client_cpu = (cpu_after.ru_utime + cpu_after.ru_stime) - (cpu_before.ru_utime + cpu_before.ru_stime)
    server_after = read_proc(args.server_pid) if args.server_pid else None
    expected = sum(room.sent * (len(room.members) - 1) for room in rooms)   # each packet reaches the other seats
    sent = sum(room.sent for room in rooms)
    lat = stats.latencies_ms
    result = {
        "note": "local run" if args.host in ("127.0.0.1", "localhost", "::1") else "remote run",
        "rooms": len(rooms),
        "rooms_failed_to_set_up": failed,
        "players_per_room": args.players,
        "telemetry_hz": args.hz,
        "seconds": args.seconds,
        "clients": sum(len(r.members) for r in rooms),
        "telemetry_sent": sent,
        "telemetry_expected_receipts": expected,
        "telemetry_received": stats.received,
        "telemetry_dropped": max(0, expected - stats.received),
        "latency_ms": {"samples": len(lat), "p50": _r(percentile(lat, 50)), "p95": _r(percentile(lat, 95)),
                       "p99": _r(percentile(lat, 99)), "max": _r(max(lat) if lat else None)},
        "client_cpu_s": round(client_cpu, 2),
        "wall_s": round(wall, 2),
    }
    if server_before and server_after:
        cpu_s = server_after[0] - server_before[0]
        result["server"] = {"cpu_s": round(cpu_s, 2), "cpu_pct_of_one_core": round(100.0 * cpu_s / max(wall, 1e-6), 1),
                            "rss_mb": round(server_after[1], 1), "peak_rss_mb": round(server_after[2], 1)}
    p95 = result["latency_ms"]["p95"]
    result["targets"] = {"p95_under_ms": TARGET_P95_MS,
                         "met": p95 is not None and p95 < TARGET_P95_MS and result["telemetry_dropped"] == 0}
    return result


def _r(value):
    return None if value is None else round(value, 2)


def parse_args(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port", type=int, default=7779)
    p.add_argument("--rooms", type=int, default=50)
    p.add_argument("--players", type=int, default=8, help="drivers per room, 2 to 8")
    p.add_argument("--hz", type=float, default=30.0, help="telemetry packets per driver per second")
    p.add_argument("--seconds", type=float, default=300.0, help="how long each driver sends")
    p.add_argument("--server-pid", type=int, default=0, help="Linux pid of the server, to record its CPU and memory")
    p.add_argument("--json-out", default="", help="also write the JSON result to this file")
    args = p.parse_args(argv)
    if not 2 <= args.players <= 8:
        p.error("--players must be between 2 and 8")
    if args.rooms < 1 or args.hz <= 0 or args.seconds <= 0:
        p.error("--rooms, --hz and --seconds must be positive")
    return args


def main(argv=None) -> int:
    args = parse_args(argv)
    result = asyncio.run(run(args))
    text = json.dumps(result, indent=2)
    print(text)
    if args.json_out:
        with open(args.json_out, "w", encoding="utf-8") as f:
            f.write(text + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
