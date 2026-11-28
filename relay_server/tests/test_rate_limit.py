import asyncio
import json

import apex_relay_server as srv
import pytest


class FakeClock:
    def __init__(self, t=1000.0):
        self.t = t

    def __call__(self):
        return self.t

    def advance(self, seconds):
        self.t += seconds


@pytest.fixture
def clock(monkeypatch):
    c = FakeClock()
    monkeypatch.setattr(srv, "CLOCK", c)
    srv.reset_rate_limits()
    return c


# ---------------------------------------------------------------- token bucket
def test_bucket_allows_ten_then_blocks(clock):
    b = srv.TokenBuckets(10)
    assert all(b.allow("k")[0] for _ in range(10))
    ok, retry = b.allow("k")
    assert not ok and 1 <= retry <= 6


def test_bucket_refills_over_time(clock):
    b = srv.TokenBuckets(10)
    for _ in range(10):
        b.allow("k")
    assert not b.allow("k")[0]
    clock.advance(6.1)                      # one token every 6 s
    assert b.allow("k")[0]
    assert not b.allow("k")[0]
    clock.advance(60)
    assert sum(b.allow("k")[0] for _ in range(20)) == 10      # full again, never more than capacity


def test_keys_are_independent(clock):
    b = srv.TokenBuckets(2)
    b.allow("a")
    b.allow("a")
    assert not b.allow("a")[0]
    assert b.allow("b")[0]


def test_idle_entries_are_evicted(clock):
    b = srv.TokenBuckets(10)
    for i in range(100):
        b.allow(f"ip:{i}")
    assert len(b.buckets) == 100
    clock.advance(srv.IDLE_EVICT_SECONDS + 120)
    b.allow("fresh")
    assert set(b.buckets) == {"fresh"}


# ---------------------------------------------------------------- lockout
def test_lockout_after_five_failures_with_growing_backoff(clock):
    lo = srv.LoginLockout()
    for _ in range(4):
        lo.record_failure("bob")
    assert lo.retry_after("bob") == 0
    lo.record_failure("bob")                       # 5th
    first = lo.retry_after("bob")
    assert first == 2
    clock.advance(first)
    assert lo.retry_after("bob") == 0
    lo.record_failure("bob")                       # 6th
    assert lo.retry_after("bob") == 4
    for _ in range(30):
        lo.record_failure("bob")
    assert lo.retry_after("bob") == srv.LOCKOUT_MAX_SECONDS      # capped at 15 minutes


def test_success_resets_the_failure_count(clock):
    lo = srv.LoginLockout()
    for _ in range(4):
        lo.record_failure("bob")
    lo.record_success("bob")
    lo.record_failure("bob")
    assert lo.retry_after("bob") == 0


# ---------------------------------------------------------------- proxy header handling
class FakeWriter:
    def get_extra_info(self, name):
        return ("10.1.2.3", 5555)


def test_forwarded_for_is_ignored_by_default(monkeypatch):
    monkeypatch.delenv("TRUST_PROXY", raising=False)
    assert srv.client_ip(FakeWriter(), {"x-forwarded-for": "6.6.6.6"}) == "10.1.2.3"


def test_forwarded_for_first_entry_is_used_behind_a_trusted_proxy(monkeypatch):
    monkeypatch.setenv("TRUST_PROXY", "1")
    assert srv.client_ip(FakeWriter(), {"x-forwarded-for": "6.6.6.6, 7.7.7.7"}) == "6.6.6.6"
    assert srv.client_ip(FakeWriter(), {}) == "10.1.2.3"


# ---------------------------------------------------------------- over HTTP
async def post_login(port, username, password, headers=""):
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    body = json.dumps({"username": username, "password": password}).encode()
    writer.write(f"POST /api/login HTTP/1.1\r\nHost: x\r\n{headers}Content-Length: {len(body)}\r\n\r\n".encode() + body)
    await writer.drain()
    raw = await reader.read()
    writer.close()
    head, _, rest = raw.partition(b"\r\n\r\n")
    status = int(head.split()[1])
    hdrs = {k.lower(): v for k, v in (ln.split(": ", 1) for ln in head.decode().split("\r\n")[1:])}
    return status, hdrs, json.loads(rest)


async def test_ip_rate_limit_returns_429_with_retry_after(server, clock):
    for i in range(10):
        status, _, _ = await post_login(server, f"nobody{i}", "whatever1", "")    # distinct names: no lockout involved
        assert status == 200
    status, hdrs, body = await post_login(server, "someone-else", "whatever1")
    assert status == 429
    assert int(hdrs["retry-after"]) >= 1
    assert body["ok"] is False and body["retryAfter"] == int(hdrs["retry-after"])
    clock.advance(7)
    status, _, _ = await post_login(server, "someone-else", "whatever1")
    assert status == 200


async def test_per_username_limit_applies_across_ips(server, clock, monkeypatch):
    monkeypatch.setenv("TRUST_PROXY", "1")
    srv.db_register_user("Victim1", "secret123")
    srv.reset_rate_limits()                                 # registering above used one token
    for i in range(10):                                     # successes, so the failure lockout stays out of it
        status, _, _ = await post_login(server, "Victim1", "secret123", f"X-Forwarded-For: 9.9.9.{i}\r\n")
        assert status == 200
    status, _, _ = await post_login(server, "Victim1", "secret123", "X-Forwarded-For: 9.9.9.200\r\n")
    assert status == 429                                    # new IP, same username


async def test_lockout_blocks_even_the_correct_password(server, clock, monkeypatch):
    monkeypatch.setenv("TRUST_PROXY", "1")
    srv.db_register_user("Racer1", "secret123")
    for i in range(5):
        status, _, body = await post_login(server, "Racer1", "wrong-pass", f"X-Forwarded-For: 1.1.1.{i}\r\n")
        assert status == 200 and body["ok"] is False
    status, hdrs, _ = await post_login(server, "Racer1", "secret123", "X-Forwarded-For: 1.1.1.99\r\n")
    assert status == 429 and int(hdrs["retry-after"]) == 2
    clock.advance(2.1)
    status, _, body = await post_login(server, "Racer1", "secret123", "X-Forwarded-For: 1.1.1.99\r\n")
    assert status == 200 and body["ok"] is True
    # success reset the counter: one more wrong attempt does not lock
    status, _, body = await post_login(server, "Racer1", "wrong-pass", "X-Forwarded-For: 1.1.1.98\r\n")
    assert status == 200
    status, _, body = await post_login(server, "Racer1", "secret123", "X-Forwarded-For: 1.1.1.97\r\n")
    assert status == 200 and body["ok"] is True


async def test_register_is_rate_limited_too(server, clock):
    async def register(name):
        reader, writer = await asyncio.open_connection("127.0.0.1", server)
        body = json.dumps({"username": name, "password": "longenough1"}).encode()
        writer.write(f"POST /api/register HTTP/1.1\r\nContent-Length: {len(body)}\r\n\r\n".encode() + body)
        await writer.drain()
        raw = await reader.read()
        writer.close()
        return int(raw.split()[1])
    statuses = [await register(f"user{i:03d}") for i in range(11)]
    assert statuses[:10] == [200] * 10 and statuses[10] == 429
