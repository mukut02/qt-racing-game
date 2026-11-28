import json
import logging

import apex_relay_server as srv
from conftest import WsClient, http_json

SECRET_PASSWORD = "Sup3rSecretPassw0rd"
WRONG_PASSWORD = "Wr0ngSecretPassw0rd"


def formatted(caplog):
    fmt = srv.JsonFormatter()
    return [fmt.format(r) for r in caplog.records if r.name == "apex"]


def events(caplog):
    return [json.loads(line)["event"] for line in formatted(caplog)]


async def test_account_and_room_events_are_logged(server, caplog):
    caplog.set_level(logging.INFO, logger="apex")
    await http_json(server, "POST", "/api/register", {"username": "LogRacer", "password": SECRET_PASSWORD})
    await http_json(server, "POST", "/api/login", {"username": "LogRacer", "password": SECRET_PASSWORD})
    await http_json(server, "POST", "/api/login", {"username": "LogRacer", "password": WRONG_PASSWORD})
    host = await WsClient.connect(server)
    await host.send({"type": "WS_HOST_ROOM", "roomId": "LOG-ROOM", "password": "roompass-secret"})
    await host.recv_type("WS_HOST_OK")
    joiner = await WsClient.connect(server)
    await joiner.send({"type": "WS_JOIN_ROOM", "roomId": "LOG-ROOM", "password": "roompass-secret"})
    await joiner.recv_type("WS_WELCOME")
    await host.close()
    await joiner.close()
    got = events(caplog)
    for wanted in ("register", "login_ok", "login_fail", "room_create", "room_join"):
        assert wanted in got, (wanted, got)


async def test_no_secret_ever_reaches_the_logs(server, caplog):
    caplog.set_level(logging.DEBUG, logger="apex")
    _, reg = await http_json(server, "POST", "/api/register", {"username": "LogRacer", "password": SECRET_PASSWORD})
    token = reg["token"]
    await http_json(server, "POST", "/api/login", {"username": "LogRacer", "password": WRONG_PASSWORD})
    await http_json(server, "POST", "/api/save_profile", {"token": token, "coins": 5, "password": SECRET_PASSWORD})
    host = await WsClient.connect(server)
    await host.send({"type": "WS_HOST_ROOM", "roomId": "LOG-ROOM", "password": "roompass-secret"})
    await host.recv_type("WS_HOST_OK")
    await host.close()

    text = "\n".join(formatted(caplog)) + "\n" + caplog.text
    for secret in (SECRET_PASSWORD, WRONG_PASSWORD, token, "roompass-secret"):
        assert secret not in text, f"secret leaked into the logs: {secret[:6]}..."
    assert text.strip()                      # and something was logged at all


def test_json_formatter_emits_one_valid_object_per_line():
    rec = logging.LogRecord("apex", logging.INFO, __file__, 1, "x", None, None)
    rec.event, rec.fields = "login_ok", {"user": "bob", "ip": "1.2.3.4"}
    out = srv.JsonFormatter().format(rec)
    obj = json.loads(out)
    assert "\n" not in out
    assert obj["event"] == "login_ok" and obj["user"] == "bob" and obj["level"] == "info" and obj["ts"]


def test_setup_logging_writes_to_a_rotating_file_when_configured(tmp_path, monkeypatch):
    log_file = tmp_path / "apex.log"
    monkeypatch.setenv("APEX_LOG_FILE", str(log_file))
    lg = logging.getLogger("apex")
    saved = list(lg.handlers), lg.propagate
    lg.handlers.clear()
    try:
        srv.setup_logging()
        srv.log_event("unit_test", detail=1)
        for h in lg.handlers:
            h.flush()
        assert json.loads(log_file.read_text().splitlines()[-1])["event"] == "unit_test"
    finally:
        for h in list(lg.handlers):
            lg.removeHandler(h)
            h.close()
        lg.handlers.extend(saved[0])
        lg.propagate = saved[1]
