import apex_relay_server as srv
from conftest import http_request


async def test_root_serves_the_web_game(server):
    status, body = await http_request(server, "GET", "/")
    assert status == 200
    assert b"APEX VELOCITY" in body and b"<canvas" in body


async def test_assets_are_served_from_the_web_root(server):
    status, body = await http_request(server, "GET", "/assets/wheel.png")
    assert status == 200 and body.startswith(b"\x89PNG")


async def test_missing_asset_is_404(server):
    status, _ = await http_request(server, "GET", "/assets/nope.png")
    assert status == 404


async def test_web_root_can_be_overridden(server, tmp_path, monkeypatch):
    (tmp_path / "index.html").write_text("<html>custom root</html>")
    monkeypatch.setenv("APEX_WEB_ROOT", str(tmp_path))
    status, body = await http_request(server, "GET", "/")
    assert status == 200 and b"custom root" in body


def test_default_web_root_is_the_sibling_web_folder(monkeypatch):
    monkeypatch.delenv("APEX_WEB_ROOT", raising=False)
    assert srv.web_root().endswith("/web")


async def test_shared_physics_module_is_served_as_javascript(server):
    from conftest import http_request
    status, body = await http_request(server, "GET", "/js/physics.js")
    assert status == 200 and b"export function step" in body
    assert (await http_request(server, "GET", "/js/nope.js"))[0] == 404
    assert (await http_request(server, "GET", "/js/../apex_relay_server.py"))[0] == 404
