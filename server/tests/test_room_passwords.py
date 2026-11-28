import json

import apex_relay_server as srv
from conftest import WsClient


async def host(server, pw="letmein-room"):
    c = await WsClient.connect(server)
    await c.send({"type": "WS_HOST_ROOM", "roomId": "PW-ROOM", "password": pw})
    await c.recv_type("WS_HOST_OK")
    return c


async def test_plaintext_password_is_never_stored(server):
    c = await host(server)
    stored = srv.WS_ROOMS["PW-ROOM"]["password"]
    assert stored.startswith("pbkdf2_sha256$") and "letmein-room" not in stored
    await c.close()


async def test_password_is_not_in_status_room_list_or_welcome(server):
    from conftest import http_request
    h = await host(server)
    guest = await WsClient.connect(server)
    await guest.send({"type": "WS_JOIN_ROOM", "roomId": "PW-ROOM", "password": "letmein-room"})
    welcome = await guest.recv_type("WS_WELCOME")
    lst = await guest.recv_type("WS_ROOM_LIST")
    _, status = await http_request(server, "GET", "/status")
    for blob in (json.dumps(welcome), json.dumps(lst), status.decode()):
        assert "letmein-room" not in blob and "pbkdf2" not in blob
    assert lst["rooms"][0]["protected"] is True
    await h.close()
    await guest.close()


async def test_correct_and_wrong_passwords(server):
    h = await host(server)
    bad = await WsClient.connect(server)
    await bad.send({"type": "WS_JOIN_ROOM", "roomId": "PW-ROOM", "password": "wrong"})
    assert "Passkey" in (await bad.recv_type("WS_AUTH_FAILED"))["reason"]
    ok = await WsClient.connect(server)
    await ok.send({"type": "WS_JOIN_ROOM", "roomId": "PW-ROOM", "password": "letmein-room"})
    await ok.recv_type("WS_WELCOME")
    for c in (h, bad, ok):
        await c.close()


async def test_open_rooms_need_no_password(server):
    h = await host(server, pw="")
    assert srv.WS_ROOMS["PW-ROOM"]["password"] == ""
    g = await WsClient.connect(server)
    await g.send({"type": "WS_JOIN_ROOM", "roomId": "PW-ROOM"})
    await g.recv_type("WS_WELCOME")
    await h.close()
    await g.close()


def test_same_password_in_two_rooms_hashes_differently():
    assert srv.hash_room_password("A", "pw-1234") != srv.hash_room_password("B", "pw-1234")
