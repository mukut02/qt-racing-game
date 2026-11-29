"""Plan M10: the load test script (tools/loadtest.py). A tiny run checks it end to end; the full run is a manual step."""
import os
import sys

import pytest

TOOLS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools")
sys.path.insert(0, TOOLS)
import loadtest  # noqa: E402


def test_percentiles_interpolate():
    values = list(range(1, 101))                   # 1..100
    assert loadtest.percentile(values, 50) == pytest.approx(50.5)
    assert loadtest.percentile(values, 95) == pytest.approx(95.05)
    assert loadtest.percentile([7.0], 99) == 7.0
    assert loadtest.percentile([], 50) is None


def test_arguments_have_the_plan_defaults_and_are_checked():
    args = loadtest.parse_args([])
    assert (args.rooms, args.players, args.hz, args.seconds) == (50, 8, 30.0, 300.0)
    with pytest.raises(SystemExit):
        loadtest.parse_args(["--players", "9"])
    with pytest.raises(SystemExit):
        loadtest.parse_args(["--seconds", "0"])


async def test_a_small_run_delivers_every_packet(server):
    args = loadtest.parse_args(["--port", str(server), "--rooms", "2", "--players", "3", "--hz", "20",
                                "--seconds", "1"])
    result = await loadtest.run(args)
    assert result["rooms"] == 2 and result["rooms_failed_to_set_up"] == 0
    assert result["telemetry_sent"] == 2 * 3 * 20
    assert result["telemetry_expected_receipts"] == result["telemetry_sent"] * 2
    assert result["telemetry_dropped"] == 0
    assert result["latency_ms"]["samples"] == result["telemetry_received"] > 0
    assert result["note"] == "local run"
