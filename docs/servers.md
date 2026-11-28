# Servers

Two relay implementations exist in the repo.

| | `server/apex_relay_server.py` (primary) | `tools/apex_relay_server_legacy.cpp` (legacy) |
|---|---|---|
| Accounts and save API (`/api/*`) | yes | no |
| Serves the web game and assets | yes | no |
| WebSocket rooms (`WS_*`) | yes | no |
| TCP relay messages | `RELAY_SUBSCRIBE_LOBBY`, `RELAY_REGISTER_HOST`, `APEX_BEACON`, `AUTH`/`HELLO`, `RELAY_NEW_CLIENT`, `RELAY_BIND_HOST` | the same six |
| Used by | Render and Railway deployments (see `Dockerfile`, `render.yaml`) | nothing deployed |

**Audit result (plan A6):** the Python server handles every message type the C++ relay handles, plus accounts, saving and the web client. Nothing in the C++ relay is missing from the Python server.

**Decision (plan default applied):** the legacy C++ relay (`tools/apex_relay_server_legacy.cpp`) and its CMake target were removed, because the Python server handles every message it did. It remains in git history.
