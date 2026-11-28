# Architecture

```mermaid
flowchart LR
  subgraph sim["apex_sim (Core + Sql + Network, no GUI)"]
    Engine["GameEngine\nfixed 1/120 s step"]
    Track["Track"]
    Data["GameData\n(data/*.json)"]
    Profile["PlayerProfile\n(local SQLite)"]
  end
  subgraph ui["apex_ui (Gui, Widgets, Multimedia)"]
    Window["GameWindow\nloop, menus, input"]
    Render["RasterRenderer\nRasterAssets"]
    Audio["AudioSynthesizer"]
    Net["NetworkManager"]
  end
  Server["server/apex_relay_server.py\nHTTP + WebSocket + relay + SQLite"]
  Web["web/index.html"]
  Window -->|InputFrame, kSimDt| Engine
  Engine -->|EngineEvent callback| Window
  Window -->|getRenderPlayer / getRenderTraffic| Render
  Window --> Audio
  Window --> Net
  Engine --> Track
  Engine --> Data
  Engine --> Profile
  Net <-->|TCP/UDP, relay| Server
  Web <-->|HTTP, WebSocket| Server
  Server -->|/data, /assets| Web
```

## Tick loop

`GameWindow::onGameLoop` measures real time, and `FixedStepper` turns it into whole 1/120 s steps (at most 8 per frame). Each step calls `GameEngine::update(kSimDt)` with the current `InputFrame`. After stepping, `updateRenderState(alpha)` blends the previous and current state, and the renderers read `getRenderPlayer()` / `getRenderTraffic()`. Pause means "do not step".

## Event flow

The engine reports `Collision`, `NearMiss`, `Overtake`, `SectorComplete`, `Finish` and `GearChange` through `setEventListener` (and the older Qt signals). Audio and UI react to them; game feel (plan G7) will hook in here.

## Randomness

Simulation: `GameEngine::m_rng`, seeded per race and logged. Cosmetic: `fxRng()`. Assets: `assetRng()` (fixed seed). Security: `QRandomGenerator::system()`. Same seed plus same inputs gives the same `stateHash()` (`tst_determinism`).

## Data files

`data/*.json` (cars, engines, tracks, rivals, economy) are embedded in `apex_sim`, read by the server (`car_prices()`, `economy()`) and fetched by the web client from `/data/`. Schemas are in `data/schema/` and validated by `server/tests/test_data_files.py`.

## How `web/` maps to the C++ modules

| Web | C++ |
|---|---|
| `updatePhysics`, `TUNING` | `GameEngine`, `Tuning.h` (the two physics models have diverged, see plan E9) |
| `CARS`, `ENGINES`, `ECONOMY` | `GameData` (same JSON) |
| canvas drawing | `RasterRenderer`, `RasterAssets` (the web uses PNGs exported by `tools/capture_screenshots --export-assets`) |
| `ws` messages | `NetworkManager` (see [protocol.md](protocol.md)) |
| login and profile calls | `PlayerProfile` is local only; online accounts are in the server |
