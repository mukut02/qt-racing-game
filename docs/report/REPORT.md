<!-- title
title: Apex Velocity
subtitle: Design and implementation of a first-person car racing game in C++ and Qt 6
kind: Project Report
authors: Chitrak Betal, Aritra Dutta, Sayanaditya Das, Mukut Chatterjee
rolls:
department:
institution:
guide:
date: December 2026
cover: figures/cover.jpg
-->

# Apex Velocity: Project Report

<!-- toc -->

## Abstract

Apex Velocity is an arcade racing game for the desktop, written in C++17 with Qt 6, with a lighter browser version. The player drives from a first-person cockpit (or a chase camera) against AI rivals on four circuits. The game includes a hand-written physics model with nitro, slipstream, drifting, damage and jumps, six race modes, a garage of 14 cars and 5 engines, achievements and a championship, and multiplayer over a local network, an internet relay or a ranked server. The world is drawn entirely by a software renderer built on `QPainter`, so no graphics card or 3D engine is needed. This report describes the objectives, architecture, main modules, networking, data handling, testing, the problems solved during development and the work that remains.

## 1. Introduction

### 1.1 Background

Racing games combine several areas of computer science in one program: real-time simulation, computer graphics, artificial intelligence, audio synthesis, user interface design, data persistence and networking. Building one without a commercial game engine means that each of these has to be designed and implemented directly. That makes it a suitable project for studying how the parts of an interactive, soft real-time system fit together.

### 1.2 Objectives

- Build a playable first-person racing game with a cockpit view, mirrors, a working dashboard and a head-up display.
- Render a pseudo-3D world in software at interactive frame rates.
- Write a physics model that behaves the same at any frame rate and can be tested automatically.
- Create AI rivals that corner, overtake, defend and stay competitive without unfair behaviour.
- Provide progression: coins, a garage, race modes, achievements and a championship.
- Support multiplayer racing on a local network and over the internet, with basic security.
- Keep game values in data files and verify behaviour with automated tests.

### 1.3 Feature summary

| Area | What the game offers |
|---|---|
| Driving | First-person cockpit and chase camera, nitro, handbrake drift, slipstream, damage, hill jumps |
| Racing | Quick race, 1 to 5 laps, five-light start or rolling start, qualifying lap, penalties |
| Modes | Classic, Time Trial, Elimination, Drift, Endurance, Championship, daily challenge |
| Content | 4 circuits, day / sunset / night, clear / rain / fog, 14 cars, 5 engines, upgrades and paint |
| Progress | Guest play, local accounts, coins, 15 achievements, best laps, replays with a ghost car |
| Multiplayer | LAN rooms, internet relay, ranked server rooms with ratings and spectators, browser rooms |
| Comfort | Key rebinding, audio mixer, graphics presets, accessibility options |

![Title screen. Guest play needs no account: two key presses lead to the starting grid.](figures/title.jpg) ![Home menu with race, multiplayer, replay, garage and settings entries.](figures/home.jpg)

### 1.4 Team and development history

The version history records contributions from Chitrak Betal, Aritra Dutta, Sayanaditya Das and Mukut Chatterjee, with commits dated from October to December 2026. Later development followed a written roadmap (`plan.md`) in which a task was marked done only when a test or a screenshot supported it.

## 2. Technology Stack

| Layer | Technology | Use in the project |
|---|---|---|
| Language | C++17 | Simulation, rendering, UI, audio and desktop networking |
| Framework | Qt 6 (6.4 or newer) | Core, Gui, Widgets, Multimedia, Network, Sql, Test |
| Build | CMake 3.16+, Ninja | Three libraries, the game, a capture tool and the tests |
| Graphics | `QPainter` software rendering | Road projection, sprites, cockpit, HUD, post effects |
| Audio | Qt Multimedia, 44.1 kHz PCM | Engine, effects and music synthesised at run time |
| Storage | SQLite (Qt Sql), `QSettings` | Accounts, progress, race history, settings |
| Server | Python (asyncio) | Relay, WebSocket rooms, accounts API, leaderboard |
| Web client | HTML5 canvas, JavaScript | Browser build sharing data files and physics |
| Testing | Qt Test, pytest, Node test runner | C++, server and JavaScript tests |
| Delivery | Git, GitHub Actions file, Docker | Version control, CI definition, server container |

Three choices shaped the design. **Qt** gives one cross-platform code base for windows, input, audio, networking and databases. **Software rendering** keeps every pixel under the program's control, runs on machines without a usable GPU and allows tests to render frames headlessly. **A standard-library Python server** can be deployed on a small free instance without a database server.

## 3. System Architecture

### 3.1 Layers

The desktop program is split into a simulation library with no graphical dependency and a user-interface library built on top of it. The same simulation can therefore run inside the game, inside a headless test or inside a replay check.

![Module architecture of Apex Velocity.](figures/architecture.svg)

### 3.2 Build targets

`apex_sim` contains the engine, track, rules, profile and server-account code. `apex_ui` adds rendering, menus, audio and peer networking. The game, the screenshot tool and the tests link against these libraries, and JSON data files are compiled into the library as Qt resources.

`CMakeLists.txt`

```cmake
target_include_directories(apex_sim PUBLIC ${APEX_SRC}/engine ${APEX_SRC}/profile ${APEX_SRC}/net)
target_link_libraries(apex_sim PUBLIC Qt6::Core Qt6::Sql Qt6::Network)
target_link_libraries(apex_sim PRIVATE apex_warnings)
```

All targets compile with `-Wall -Wextra -Wpedantic`; an option enables AddressSanitizer and UndefinedBehaviorSanitizer. `-ffast-math` is deliberately not used, because it breaks NaN checks and makes results differ between compilers.

### 3.3 Communication between modules

Input travels into the engine as a small value, `InputFrame`: one bit per button plus an analog steering axis. The engine reports what happened (collision, near miss, overtake, lap complete, take-off, nitro start and so on) as `EngineEvent` values through a callback. Audio and the interface react to those events, so the simulation never calls them directly.

`src/engine/InputFrame.h`

```cpp
struct InputFrame {
    enum Button : quint16 {
        Throttle = 1 << 0,
        Brake = 1 << 1,
        SteerLeft = 1 << 2,
        SteerRight = 1 << 3,
        Handbrake = 1 << 4,
        LookBack = 1 << 5,
        LookLeft = 1 << 6,
        LookRight = 1 << 7,
        Horn = 1 << 8,
        Nitro = 1 << 9, // the Alt boost (plan: nitro); recorded in replays like every other button
    };

    quint16 buttons = 0;
    // ...
};
```

## 4. Project Structure

```text
qt-racing-game/
├── CMakeLists.txt        build configuration
├── src/
│   ├── main.cpp          entry point (also --benchmark)
│   ├── engine/           simulation: physics, track, AI, race rules, replays
│   ├── render/           software renderer and procedural artwork
│   ├── ui/               window, menus, HUD logic, settings, results, replay viewer
│   ├── net/              LAN, relay and ranked-server clients, interpolation
│   ├── audio/            real-time synthesiser
│   └── profile/          local accounts and progress (SQLite)
├── data/                 cars, engines, tracks, drivers, economy, feel (JSON + schemas)
├── tests/                Qt Test suites and golden physics traces
├── server/               Python relay and account server with its tests
├── web/                  browser build and shared physics module
├── tools/                screenshot capture, load test, LAN check, generators
└── docs/                 design notes, protocol, security, this report
```

| Folder | Source files | Lines | Responsibility |
|---|---|---|---|
| `src/engine` | 30 | 6,798 | Simulation and rules |
| `src/render` | 16 | 10,827 | Drawing the world, cars, cockpit and HUD |
| `src/ui` | 32 | 10,100 | Screens, input and presentation |
| `src/net` | 7 | 3,073 | Desktop networking |
| `src/audio`, `src/profile` | 5 | 1,462 | Sound and persistence |
| `tests` | 58 | 10,346 | C++ and JavaScript tests |
| `server` | 34 | 6,630 | Server and server tests |

*Counts cover tracked `.cpp`, `.h`, `.py`, `.js` and `.sh` files, plus `.json` where present; golden data is excluded. The browser page `web/index.html` adds 2,879 lines.*

## 5. Core Engine and Game Loop

### 5.1 Fixed time step

Frame times vary from machine to machine. If physics used the frame time directly, a slow computer would produce different cornering and collisions. The game therefore advances the simulation in fixed steps of 1/120 s. Real time is added to an accumulator, whole steps are taken from it, and the remainder is used to blend the last two states when drawing.

`src/engine/FixedStepper.h`

```cpp
class FixedStepper {
public:
    static constexpr double kSimDt = 1.0 / 120.0; // simulation step, seconds
    static constexpr int kMaxStepsPerFrame = 8;   // spiral-of-death guard

    // Adds `frameDt` seconds and returns how many simulation steps to run this frame (0..kMaxStepsPerFrame).
    // Time beyond the cap is dropped, so a long stall slows the game down instead of freezing it.
    int advance(double frameDt) {
        m_accumulator += std::max(0.0, frameDt);
        int steps = 0;
        while (m_accumulator >= kSimDt && steps < kMaxStepsPerFrame) {
            m_accumulator -= kSimDt;
            ++steps;
        }
        if (steps == kMaxStepsPerFrame && m_accumulator >= kSimDt) {
            m_accumulator = 0.0;
        }
        return steps;
    }

    // Fraction (0..1) of a step the render clock is ahead of the last simulated state.
    double alpha() const { return m_accumulator / kSimDt; }

    // Used while paused: nothing is stepped and no time is banked for later.
    void reset() { m_accumulator = 0.0; }

private:
    double m_accumulator = 0.0;
};
```

The cap of eight steps per frame prevents a "spiral of death": after a long stall, the game slows down briefly instead of trying to simulate all the lost time.

### 5.2 The frame

A precise Qt timer calls `GameWindow::onGameLoop`. It measures elapsed time, steps the engine, interpolates the render state, updates the audio, exchanges network data and requests a repaint.

`src/ui/GameWindow.cpp`

```cpp
    const int steps = m_stepper.advance(rawDt * m_timeScale); // slow motion after the finish (plan G6)
    const bool timeSplits = splitsLive();
    for (int i = 0; i < steps; ++i) {
        const PlayerCar& before = m_engine.getPlayer();
        const qreal z0 = before.worldZ, t0 = before.raceTime;
        m_engine.update(GameEngine::kSimDt);
        if (timeSplits) {
            checkSplitCrossing(z0, m_engine.getPlayer().worldZ, t0); // reads only (plan G6)
        }
    }
m_engine.updateRenderState(m_stepper.alpha());
```

`m_timeScale` gives a slow-motion finish without changing the physics step. Pausing simply means not stepping.

### 5.3 Determinism and replays

Randomness used by the simulation comes from one generator seeded per race; cosmetic effects and asset generation use separate generators. As a result, the same seed and the same sequence of `InputFrame` values give the same race. `GameEngine::stateHash()` condenses the state into 64 bits so that tests can compare two runs tick by tick. Replays store only the setup and the inputs, play back at 0.25x to 4x speed, drive the ghost car, and are rejected if the file was damaged or altered.

## 6. Tracks and Rendering

### 6.1 Track model

A circuit is a list of road segments, each 200 world units long, carrying a curve value, an elevation, scenery on both sides and sector information. Four builder functions assemble the Pacific Coast, Alpine Summit, Neo City and Red Rock circuits from straights, curves, hills and rolling hills. Sine easing makes bends and crests begin and end smoothly.

`src/engine/Track.cpp`

```cpp
// Ease in / ease out curvature
qreal factor = qSin(M_PI * (i / (qreal)num));
seg.curve = curve * factor;
seg.roadBank = -seg.curve * 0.11 + 0.025 * qSin(seg.index * 0.16);
seg.elevation = m_currentY;
```

### 6.2 Projection

The renderer uses segment-based pseudo-3D projection. For each visible segment it accumulates the curve into a sideways offset, then applies a perspective scale that is inversely proportional to depth. The same scale converts world position into screen position and road width. Segments are drawn with fog that blends distant road into the horizon colour.

`src/render/RoadRenderer.cpp`

```cpp
seg.p1.scale = camDepth / p1CamZ;
seg.p2.scale = camDepth / p2CamZ;

qreal p1CamX = seg.p1.worldX - camX;
qreal p2CamX = seg.p2.worldX - camX;

const qreal swing = isMirror ? 0.0 : m_yawShiftPx; // the whole projected world turns with the camera
seg.p1.screenX = qRound((w / 2.0) + swing + (seg.p1.scale * p1CamX * (w / 2.0)));
seg.p1.screenY = qRound(currentHorizon - (seg.p1.scale * (seg.p1.worldY - eyeHeight) * (h / 2.0)));
seg.p1.screenW = qRound(seg.p1.scale * roadWidth * (w / 2.0));
```

### 6.3 Render pipeline

Each frame draws, in order: sky and mountain backdrop, road and terrain, roadside scenery and cars, the cockpit with mirrors and dashboard (or the chase-view car), post effects, and finally the HUD and menus. The world can be rendered at a lower internal resolution while the HUD stays sharp. Separate paths handle the rear view and the two side-window glances. Artwork such as cars, scenery, dials and backdrops is generated by code at start-up instead of being loaded from image files.

![First-person cockpit view with mirrors, dials, infotainment screen and pedals.](figures/cockpit.jpg)

![Third-person chase camera with standings tower, track map and telemetry pod.](figures/chase.jpg)

### 6.4 Time of day, weather and camera effects

Three lighting settings tint the sky, scenery and cockpit interior. At night, streetlights cast beams and pools of light and signs glow. Rain lowers grip and starts the wipers; fog shortens the draw distance. The camera turns with the car's heading, shakes on impacts, and zooms slightly at speed. These motion effects can be switched off.

![Day.](figures/tod_day.jpg) ![Sunset.](figures/tod_sunset.jpg) ![Night.](figures/tod_night.jpg)

![Night scenery in the chase view.](figures/night.jpg) ![Side-window glance to the left, showing roadside structures.](figures/glance.jpg)

## 7. Vehicle Physics and Steering

### 7.1 Units and tuning

Positions along the road are in world units (62 per metre) and sideways position is in lane units, with the road spanning -1 to +1. Speed is converted to road movement by one formula shared by the player, the rivals and the network interpolator. Constants are named and documented in `Tuning.h`.

### 7.2 Acceleration

Net acceleration is the sum of engine power (which falls as speed approaches the top speed), a torque bonus that depends on the engine and speed band, slipstream and nitro, minus braking, aerodynamic drag (proportional to speed squared), rolling resistance, hill gradient and off-road losses.

`src/engine/GameEngine.cpp`

```cpp
qreal topRef = qMax(215.0, m_player.maxSpeed + 18.0);
qreal powerFactor = qBound(0.38, 1.0 - (m_player.speed / topRef), 1.0);
qreal engineBandBonus = (m_player.speed < 95.0)
                            ? m_player.lowSpeedTorqueBonus
                            : ((m_player.speed > 130.0) ? m_player.highSpeedBoostBonus : (m_player.lowSpeedTorqueBonus * 0.35));
accel = ((m_player.accelRate + engineBandBonus) * powerFactor + (m_player.slipstreamStrength * tuning::kSlipstreamAccelKmhPerS)) *
        (1.0 - tuning::kEnginePowerLoss * m_player.damage[PlayerCar::PartEngine]);
```

### 7.3 Steering

Steering went through several iterations after play-testing, because a car that moves sideways directly from the key press feels as if it slides. In the final model the input first ramps (fine control near the centre, then faster to full lock), the car's *heading* then swings towards a target angle, and sideways movement is derived from that heading. Turn-in angle and rate depend on speed, the sideways rate is capped, and a stationary car cannot move sideways.

`src/engine/GameEngine.cpp`

```cpp
const qreal shaped = m_player.steerTarget * (0.40 + 0.60 * qAbs(m_player.steerTarget));
// Speed-sensitive (plan K9): a slow car swings its nose further and quicker, a fast one stays planted.
const qreal kmh = qAbs(m_player.speed);
const qreal yawMax = tuning::steerBySpeed(kmh, tuning::kYawSlowRad, tuning::kYawFastRad);
const qreal yawTarget = shaped * yawMax;
const bool straightening = qAbs(yawTarget) < qAbs(m_player.heading) || yawTarget * m_player.heading < 0.0;
const qreal yawRate = straightening ? tuning::steerBySpeed(kmh, tuning::kYawStraightenSlowPerS, tuning::kYawStraightenFastPerS)
                                    : tuning::steerBySpeed(kmh, tuning::kYawTurnInSlowPerS, tuning::kYawTurnInFastPerS);
m_player.heading += (yawTarget - m_player.heading) * qMin(1.0, yawRate * dt);
```

In bends, a gentle outward force proportional to curvature and speed pushes the car; the optional driving assist reduces it from 0.26 to 0.10.

![Steering comparison frames: straight and full lock, in cockpit and chase views.](figures/steering.jpg)

### 7.4 Nitro

Holding Alt burns a nitro bar for extra acceleration and a 10 % higher top speed. The bar drains in 4 s and refills in 45 s, locks briefly when empty, and loses effect while steering hard or sliding. All values come from `data/feel.json`.

`src/engine/GameEngine.cpp`

```cpp
const qreal baseCap = qBound(180.0, p.maxSpeed, 250.0) * (1.0 - tuning::kEngineTopSpeedLoss * p.damage[PlayerCar::PartEngine]);
const qreal nitroCap = baseCap * (1.0 + n.topSpeedBonus);
const qreal taper = qBound(0.0, (nitroCap - p.speed) / (0.5 * nitroCap), 1.0);
qreal grip = weatherGrip();
if (m_tyresFuel) {
    grip *= p.tyreGrip;
}
const qreal traction = qBound(0.25, 1.0 - n.steerPenalty * qAbs(p.steerAngle) - n.slipPenalty * qAbs(p.slipAngle), 1.0) * qMin(1.0, grip);
return n.accelKmhPerS * taper * traction * (1.0 - tuning::kEnginePowerLoss * p.damage[PlayerCar::PartEngine]);
```

### 7.5 Slipstream, drifting and damage

Driving inside a cone behind another car (under about 30 m) builds a draft over 0.8 s that adds up to 22 km/h per second of acceleration. Pulling the handbrake reduces rear grip so that steering creates a slip angle; time spent drifting scores points that chain up to a 3x multiplier. Damage is tracked per part: engine damage lowers power and top speed, aerodynamic damage adds drag, and a bent steering arm pulls the car to one side.

### 7.6 Hill jumps

At more than 110 km/h, if the road falls away faster than gravity can pull the car down, it takes off. In the air there is no engine, brake or slope force and steering is reduced to 35 %. A hard landing costs health.

`src/engine/GameEngine.cpp`

```cpp
const qreal roadVy = smoothRoadSlope(p.worldZ) * worldSpeed / dt; // how fast the road surface rises under the car
const qreal roadAcc = p.roadVyKnown ? (roadVy - p.prevRoadVy) / dt : 0.0;
p.prevRoadVy = roadVy;
p.roadVyKnown = true;

if (!p.airborne) {
    if (p.speed >= tuning::kAirMinKmh && !p.isWrecked && p.crashTimer <= 0.0 && roadAcc < -tuning::kAirGravity) {
        p.airborne = true;
        p.airHeight = 0.0;
        p.airVy = 0.0;
        p.airTime = 0.0;
        notify({EngineEvent::Takeoff, 0, 0, 0});
        // ...
    }
}
```

![A jump over a crest in the chase view.](figures/air.jpg) ![Collision with sparks, camera shake and a damage flash.](figures/crash.jpg)

### 7.7 Collisions

Contact is decided purely from world positions: two car footprints overlap along the road and across the lanes. The result therefore cannot depend on the camera or the screen resolution. The response separates the cars along the axis of least penetration. A front-to-rear hit exchanges momentum with a low restitution; a side hit pushes both cars apart according to their mass and scrubs speed.

`src/engine/GameEngine.cpp`

```cpp
const bool closing = playerBehind ? d > 0 : d < 0;
if (closing) {
    const qreal e = 0.25; // restitution: the cars part, they do not bounce
    m_player.speed = qMax(qMin(oldSpeed, 30.0), (mp * vp + mass * vn - mass * e * d) / total);
    npc.speed = qMax(0.0, (mp * vp + mass * vn + mp * e * d) / total);
    // ...
}
```

## 8. Rival Artificial Intelligence

### 8.1 Behaviour

Each rival has a name, a base speed and acceleration, a *consistency* value and an *aggression* value (`data/drivers.json`). A small state machine drives it, using the engine's seeded generator so that races remain reproducible.

| State | Behaviour |
|---|---|
| Cruise | Drive at its own pace on a clear road |
| Follow | Match speed behind a slower car |
| Overtake | Move to a clear neighbouring lane and pass |
| Defend | An aggressive driver moves once per straight to cover a car closing from behind |
| Brake for corner | Slow to the speed the coming bend allows |
| Recover | After a mistake, run wide and rejoin at reduced speed |

### 8.2 Corner speed and pace

The AI looks 14 segments ahead for the sharpest bend and limits speed with `v = 230 × skill / (1 + 0.14 × |curve|)`. Each rival's top speed follows the player's car, so that buying a faster car does not make races trivial. Bounded "rubber banding" adjusts it by a few percent according to the gap, changes by at most 3 % per second, and is disabled in multiplayer and in the final tenth of a race.

`src/engine/RivalAI.cpp`

```cpp
qreal rubberBandFactor(qreal gap, qreal raceProgress, int difficulty, bool multiplayer, qreal previous, qreal dt) {
    qreal target = 1.0;
    if (!multiplayer && raceProgress < 0.90 && (gap > 300.0 || gap < -300.0)) {
        // Full strength from 2800 units apart; nothing within 300.
        const DriverData::Pace& pace = driverData().pace;
        const int d = qBound(0, difficulty, 2);
        const qreal over = qBound(0.0, (qAbs(gap) - 300.0) / 2500.0, 1.0);
        target = gap > 0 ? 1.0 - pace.easeOff[d] * over : 1.0 + pace.catchUp[d] * over;
    }
    // Smooth: move at most 3% per second towards the target so the change is never noticeable as a jump.
    const qreal step = 0.03 * dt;
    return previous + qBound(-step, target - previous, step);
}
```

### 8.3 Fairness rule

A car level with or behind the player is not visible in the front view, so a collision it causes looks like a crash from nowhere. After a rival moves, the engine checks whether that movement created the overlap and, if so, cancels it. Contacts the player causes still count.

`src/engine/GameEngine.cpp`

```cpp
const bool fromBehind = wrapped(oldZ - m_playerZBeforeTick) <= -halfLen && qAbs(oldX - m_playerXBeforeTick) < halfWidth;
// A rival still spinning from an earlier hit must not drive back into the player from behind either.
if (fromBehind || (npc.isCrashing && relZ < 0 && npc.speed > m_player.speed)) {
    npc.worldZ -= relZ + halfLen + 0.5; // caught up from behind: stay on the bumper at the player's speed
    npc.speed = qMin(npc.speed, qMax(0.0, m_player.speed));
    npc.isBraking = true;
    // ...
}
```

![A car in the blind spot: it appears in the side glass and the mirror warning lights up.](figures/blindspot.jpg "small")

### 8.4 Measured effect of the pace change

A scripted driver using nitro raced four seeded races per cell. The table shows the average finishing position after the change (grid of 6, 10 and 16 cars).

| Car | Easy | Normal | Pro |
|---|---|---|---|
| APEX GT-R | 1.0 | 3.0 | 5.8 |
| Porsche 918 Spyder | 1.0 | 1.0 | 6.8 |
| Bugatti Chiron SS 300+ | 1.0 | 1.0 | 5.8 |

## 9. Game Content and Modes

### 9.1 Race setup, cars and engines

The setup screen selects difficulty (Rookie with 5 rivals, Pro Circuit with 9, World Championship with 15), time of day, lap count, car and circuit. A standard race on the full distance is at least 240,000 world units (about 3.9 km), scaled to 65 % on Rookie and 82 % on Pro Circuit; lap races of 1 to 5 laps report each lap time and the best lap.

![Race setup: difficulty, time of day, laps, car and one of four circuits.](figures/setup.jpg)

There are 14 cars: four original designs and ten modelled on real hypercars (McLaren 720S, Porsche 911 Turbo S and 918 Spyder, Lamborghini Aventador SVJ, Ferrari SF90 Stradale and LaFerrari, Koenigsegg Agera RS, Bugatti Veyron SS and Chiron SS 300+, Rimac Nevera). A script converts published power, mass and acceleration figures into game values, which keeps the real cars in their real order. Each needs both coins and career wins. The names are trademarks of their owners and are used only for this non-commercial academic project.

| Engine | Power (hp) | Price (coins) |
|---|---|---|
| Street I4 Turbo | 280 | free |
| Twin-Turbo V6 | 420 | 1,400 |
| Supercharged V8 | 610 | 7,500 |
| Hybrid V10 KERS | 780 | 22,000 |
| Quad-Turbo W16 | 1,500 | 45,000 |

![Garage tuning screen with turntable, performance bars, upgrades and paint.](figures/garage.jpg)

### 9.2 Race modes

Each mode is a subclass of `RaceRules`. The engine calls it at fixed points, so adding a mode does not require changing the physics.

`src/engine/RaceRules.h`

```cpp
virtual void onStart(GameEngine&) {}                       // the grid has just been built
virtual void onTick(GameEngine&, qreal /*dt*/) {}          // once per simulation step
virtual void onEvent(GameEngine&, const EngineEvent&) {}   // something happened (collision, overtake, ...)
virtual bool isFinished(const GameEngine&) const;          // default: the player crossed the line
virtual int scoreFor(const GameEngine&, int position) const; // championship-style points for a finishing position
virtual QVector<RaceStandingEntry> resultsTable(const GameEngine&) const;
```

| Mode | Rule | Coin multiplier |
|---|---|---|
| Classic | First to the finish; a top-three result promotes the difficulty | 1.0 |
| Time Trial | No rivals, race the clock and the ghost | 0.5 |
| Elimination | The last car is removed on a timer | 0.9 |
| Drift | Score drift points against the clock | 0.6 |
| Endurance | Longer race with tyre wear, fuel and pit stops | 0.9 |
| Championship | Four circuits with a points table | 1.0 |

### 9.3 Economy, penalties and achievements

A new player starts with 500 coins. Finishing positions pay 500, 350, 250, 160 and 110 coins (70 below fifth), plus 100 for a clean race, multiplied by difficulty (1.0, 1.5, 2.5), mode and a 1.25 multiplayer bonus. Cutting the track, causing a collision or jumping the start adds time penalties. Fifteen achievements, from finishing a first race to completing seven daily challenges, unlock once and appear as pop-ups.

![Results screen with race time, penalties, lap times, payout and unlocked achievements.](figures/results.jpg) ![Championship season standings and the next circuit.](figures/championship.jpg)

![Final standings table with achievement pop-ups in the top-right corner.](figures/toasts.jpg "small")

## 10. HUD, User Interface and Audio

### 10.1 Head-up display

The top bar is ordered by importance: position, sector and distance, speed, gear and time, the gap to the car ahead, a cue showing the direction and sharpness of the next corner, the nitro meter, health and score. In the cockpit, the dials, shift lights, warning lamps, mirrors and a four-tab centre screen (web, music, GPS, car) provide further information. The chase view adds a standings tower and a track map.

![HUD in the cockpit view.](figures/hud_cockpit.jpg)

![Corner cue and nitro meter states: charging, burning, locked and full.](figures/nitro.jpg "medium")

### 10.2 Menu system

Menus are built from a small widget kit (button, toggle, slider, text field, segmented control, list and custom widget). A `UiScreen` owns its widgets and manages keyboard focus and mouse hover, and a `UiStack` handles navigation between screens. Because the kit takes synthetic key and mouse events, it can be tested without a person.

`src/ui/Widgets.h`

```cpp
template <class T, class... A> T* add(A&&... args) {
    auto w = std::make_unique<T>(std::forward<A>(args)...);
    T* raw = w.get();
    m_widgets.push_back(std::move(w));
    if (m_focus < 0 && raw->focusable()) {
        m_focus = int(m_widgets.size()) - 1;
    }
    return raw;
}
```

### 10.3 Settings and accessibility

Settings cover key rebinding with conflict detection and swapping, audio levels, speed units, window mode, render scale, draw distance, frame cap and quality presets. Accessibility options include HUD size, high contrast, a colour-blind palette, reduced motion and flashing, and sound captions.

![Key rebinding screen.](figures/controls.jpg) ![Accessibility options.](figures/accessibility.jpg)

| Action | Keys | Action | Keys |
|---|---|---|---|
| Accelerate / brake | W, S or Up, Down | Change camera | C, V |
| Steer | A, D or Left, Right | Look back / left / right | B, Q, E |
| Handbrake | Space | Tilt view | PageUp, PageDown, Home |
| Nitro | Alt | Assist / racing line | G, F |
| Horn / wipers | H, X | Pause | Esc |

### 10.4 Audio synthesis

No recorded samples are used. An `AudioGenerator` fills 16-bit stereo buffers at 44.1 kHz. Engine pitch follows the firing frequency (RPM / 60 × cylinders / 2), and harmonics build up under throttle; a sudden RPM drop produces a gear-shift thump and a limiter chops the note at the red line. The mixer adds wind, tyre squeal, kerb rumble, crashes, positional rival engines with a Doppler effect, and procedural music. A silent back end lets the game run on machines without an audio device.

`src/audio/AudioSynthesizer.cpp`

```cpp
const qreal engineFreq = (m_rpm / 60.0) * (m_voice.cylinders / 2.0);
const qreal rpmNorm = qBound(0.0, (m_rpm - m_voice.idleRpm) / qMax(1.0, m_voice.redlineRpm - m_voice.idleRpm), 1.0);
// Load: under throttle the upper harmonics and the exhaust note build; off throttle it settles to a duller idle.
const qreal load = m_throttle ? 1.0 : 0.25;
const qreal engineVol = (m_throttle ? 0.30 : 0.16) + 0.08 * rpmNorm;
const qreal h2 = 0.25 + 0.35 * m_voice.harmonicMix * load;
const qreal h3 = 0.10 + 0.30 * m_voice.harmonicMix * load * (0.5 + 0.5 * m_voice.exhaustMix);
```

![Dashboard music player with its live spectrum analyser.](figures/music.jpg "small")

## 11. Multiplayer Networking

### 11.1 Three connection paths

| Path | Players | Transport | Use |
|---|---|---|---|
| Local network | Desktop, up to 8 | UDP discovery, direct TCP and UDP | Same Wi-Fi, no server |
| Relay | Desktop, up to 8 | Both sides connect out over TCP; the server joins the sockets | Different networks, no open port on the host |
| Server rooms | Desktop ranked and browser | Lines over TCP or WebSocket; the server owns the room | Ratings, leaderboard, spectators |

![Multiplayer connection paths.](figures/network.svg)

### 11.2 Session protocol

Desktop messages are one JSON object per line over TCP, and the join message carries a protocol version (currently 2) so that mismatched builds are told to update. A host announces its room with a UDP beacon every 450 ms. The sequence is: join request, password challenge (if any), welcome with the player list, ready and car selection, countdown, racing, and results.

| Message | Direction | Purpose |
|---|---|---|
| `APEX_BEACON` | host to network | Advertise room ID, players, track |
| `AUTH`, `CHALLENGE`, `AUTH_PROOF` | joiner and host | Join and prove the password |
| `WELCOME`, `PEER_JOINED`, `PEER_LEFT` | host to players | Room membership |
| `READY`, `CAR_SYNC`, `TRACK_SYNC` | all | Lobby state |
| `COUNTDOWN_START`, `RACE_RESTART` | host to players | Synchronised start |
| `TELEM` | each player | Position, speed and car state, about 33 times a second |
| `CHAT`, `PING`, `PONG` | all | Chat and latency |

![LAN lobby on the joining computer: eight grid slots, roles and ping.](figures/lan_lobby.jpg)

### 11.3 Telemetry and interpolation

Each game simulates its own car and sends its state both over TCP and as a compact binary UDP datagram.

`src/net/NetworkManager.h`

```cpp
struct TelemetryPacket {
    uint32_t magic;       // 0x41504558 ("APEX")
    uint8_t peerId;       // 0 for Host, 1-7 for clients
    uint32_t sequence;    // Monotonic packet ID
    uint32_t timestampMs; // Elapsed ms for round-trip latency
    float worldZ;
    float x;
    float speed;
    float steerAngle;
    float pitchG;
    float rollG;
    float skidAngle;
    uint8_t carModel;
    uint8_t flags; // bit 0: isBraking, 1: isCrashing, 2: hazardLights, 3: horn, 4: hasFinished
    float finishTime;
    float health;
};
```

Packets arrive late, unevenly or not at all. The receiver keeps a short history of snapshots and draws each remote car about 100 ms in the past, blending between the two snapshots around that moment. If data stops, it extrapolates for at most 250 ms. The class also reports jitter and packet loss, and uses no GUI or socket types, so tests can simulate bad networks.

`src/net/SnapshotBuffer.h`

```cpp
auto hi = std::lower_bound(m_snaps.begin(), m_snaps.end(), t, [](const NetSnapshot& a, qint64 v) { return a.senderMs < v; });
auto lo = hi - 1;
const qreal f = qreal(t - lo->senderMs) / qreal(hi->senderMs - lo->senderMs);
out.senderMs = t;
out.z = lo->z + (hi->z - lo->z) * f;
out.x = lo->x + (hi->x - lo->x) * f;
out.speed = lo->speed + (hi->speed - lo->speed) * f;
```

![A two-player LAN race as seen by the host.](figures/lan_race.jpg)

### 11.4 Ranked server rooms

In ranked play the server chooses the random seed and the start time, decides the finishing order, pays the prize from its own result and updates Glicko-2 ratings. A dropped player's seat is held for about 15 s and can be resumed with a token. Rooms support ready checks, kicking and banning by the host, chat, up to four spectators, a public room list and best-lap leaderboards.

![Ranked online: sign in, host, join or watch a room.](figures/ranked_browser.jpg) ![A spectator riding along with a driver during the countdown.](figures/ranked_watching.jpg)

### 11.5 Security

A room password is never sent. The host issues a random one-time number (nonce); the joiner returns an HMAC of it using a key derived from the password with 50,000 rounds of PBKDF2. A replayed proof fails because each nonce is used once, and comparison takes constant time.

`src/net/NetworkManager.cpp`

```cpp
QByteArray NetworkManager::computeAuthProof(const QString& password, const QString& roomId, const QByteArray& nonce) {
    const QByteArray key = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password.toUtf8(),
                                                              roomId.trimmed().toUpper().toUtf8(), kRoomKdfIterations, 32);
    return QMessageAuthenticationCode::hash(nonce, key, QCryptographicHash::Sha256).toHex();
}
```

The server hashes account passwords with PBKDF2-HMAC-SHA256 (600,000 iterations, random salt), issues expiring session tokens, rate-limits and locks out repeated logins, restricts web origins and message sizes, and checks race telemetry for impossible speed, position or distance.

`server/apex_relay_server.py`

```python
limit = max_car_speed_kmh() * SPEED_TOLERANCE
if spd < 0 or spd > limit:
    return "speed"
if abs(x) > ROAD_LIMIT_X:
    return "off_road"
now = CLOCK()
last = member.get("telem")
if last is not None:
    dt = max(0.0, now - last["t"])
    # Only forward jumps are checked: a restart legitimately sends the car back to the grid.
    if z - last["z"] > max_world_units_per_second(limit) * dt * DISTANCE_TOLERANCE + 400.0:
        return "teleport"
```

LAN and relay races trust each player's own telemetry, and traffic is not encrypted by the game itself; both are listed as future work.

## 12. Data, Configuration and Persistence

### 12.1 Data files

| File | Contents |
|---|---|
| `cars.json`, `engines.json` | Performance, prices, unlock rules, paint, engine sound |
| `tracks.json` | Circuit names, descriptions and ratings |
| `drivers.json` | Rival roster, difficulty settings and pace |
| `economy.json` | Payouts, multipliers, upgrade prices |
| `achievements.json` | Achievement goals |
| `feel.json` | Camera effects, ceremony timing, nitro |
| `tyres.json`, `keybindings.json` | Tyre compounds and default controls |

The same files are embedded in the desktop program, read by the server and fetched by the browser client, so prices and car values have a single source. JSON schemas in `data/schema/` are checked by the server tests.

`data/feel.json`

```json
"nitro": {
  "startBar": 0.3,
  "fillSeconds": 45,
  "drainSeconds": 4.0,
  "relockBar": 0.15,
  "accelKmhPerS": 55,
  "topSpeedBonus": 0.1,
  "steerPenalty": 0.35,
  "slipPenalty": 1.2,
  "bleedKmhPerS": 14,
  "rivalStrength": [
    0.35,
    0.7,
    1.0
  ],
  "rivalBurstSeconds": 2.5,
  "rivalFillSeconds": 30
}
```

### 12.2 Databases

The desktop keeps a local SQLite database with a `users` table (credentials, coins, owned cars and engines, selections, statistics, upgrades) and a `race_history` table. New columns are added to old databases when the program opens them. The server has its own database with versioned migrations and is the authority for online accounts, because a local file can be edited by its owner.

`src/profile/PlayerProfile.cpp`

```cpp
q.exec(QStringLiteral(
    "CREATE TABLE IF NOT EXISTS race_history ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  username TEXT NOT NULL COLLATE NOCASE,"
    "  position INTEGER NOT NULL,"
    "  coins_earned INTEGER NOT NULL,"
    "  car_id INTEGER NOT NULL,"
    "  engine_id INTEGER NOT NULL,"
    "  played_at TEXT NOT NULL"
    ");"));
```

### 12.3 Configuration

Settings are stored with `QSettings`. Environment variables control special cases: `APEX_DB_PATH` (database location), `APEX_AUDIO=null` (silent audio), `APEX_DEV=1` or `--dev` (developer overlay and keys), and `PORT` (server port). `--benchmark` runs a fixed race and writes frame times to a file.

## 13. Testing and Quality Assurance

### 13.1 Strategy

- **Unit tests** for the fixed step, track, physics, collisions, rules, upgrades and interpolation.
- **Determinism and golden traces:** a recorded physics trace must match exactly, and the JavaScript physics is replayed against the same trace.
- **Scenario harnesses:** seeded races measure how often rivals cause contact and whether they keep pace.
- **Integration tests:** two game windows race over the network, and the desktop client talks to a real Python server.
- **Headless rendering:** screens are drawn offscreen and checked for expected content; the images in this report were produced this way.
- **Static quality:** zero-warning builds, clang-format, clang-tidy and sanitizer runs.

### 13.2 Results

| Suite | Command | Result |
|---|---|---|
| C++ (58 test programs) | `ctest --test-dir build` | 58 of 58 passed in 249 s, run for this report |
| Web physics | `node --test tests/js/physics.test.mjs` | 9 of 9 passed, run for this report |
| Server (293 test functions, 31 files) | `pytest server/tests -q` | Not re-run for this report; the project log records 327 passing cases on 30 November 2026 |

*Environment for the runs: Linux, Qt 6.4.2, offscreen display.*

| Test group | Examples | What it protects |
|---|---|---|
| Simulation | `tst_physics_golden`, `tst_determinism`, `tst_airborne` | Physics does not change by accident |
| Racing | `tst_rival_safety`, `tst_laps`, `tst_race_modes` | Fair and correct races |
| Interface | `tst_title_flow`, `tst_settings_ui`, `tst_ui_widgets` | Screens and input |
| Network | `tst_lan_race`, `tst_server_room`, `tst_snapshot_buffer` | Multiplayer behaviour |
| Server | `test_tamper.py`, `test_rate_limit.py`, `test_reconnect.py` | Security and room rules |

### 13.3 Load test

A script simulates rooms of drivers sending telemetry at 30 Hz to one server process on a development machine. Latency is measured one way through the relay.

| Rooms × players | Duration | p50 / p95 latency | Dropped | Server CPU |
|---|---|---|---|---|
| 10 × 4 | 20 s | 1.8 / 3.0 ms | 0 | 11.5 % of a core |
| 50 × 8 | 300 s | 8.1 s / 26.1 s | 6.4 % | 99 % of a core |

The small load meets the 50 ms target comfortably. At 50 full rooms one Python process is saturated and the target is not met; the load generator was also at full use on the same machine.

### 13.4 What has not been tested

Manual testing on two physical computers, a relay on the public internet, macOS and Windows builds, real game controllers and a live deployment have not been verified. The continuous-integration workflow is defined but has not been run for this development branch.

## 14. Challenges and Solutions

| Challenge | Cause | Solution |
|---|---|---|
| Behaviour changed with frame rate | Physics used frame time | Fixed 1/120 s step with interpolation |
| Rivals rammed the player, especially on climbs | AI searched only other rivals for the car ahead | Treat the player as a car; keep-out zone and braking backstop. Rival-at-fault contacts over 30 seeded races per scenario fell from 6 / 17 / 27 / 0 / 5 to 0 / 0 / 3 / 0 / 0 |
| "Unseen" crashes | Contact from cars outside the front view | Cancel rival movement that creates such an overlap; side-window cars and mirror warnings |
| Speed kept rising after nitro | The speed cap was lifted while throttle stayed held | Corrected cap logic in C++ and JavaScript, with tests |
| Races too easy with faster cars | Rival speed capped below the player's cars | Rival pace follows the player's car per difficulty |
| Steering felt like sliding | Sideways motion followed input too directly | Heading-first model, speed-sensitive response, lower sideways rate, stronger camera turn |
| Desktop and web physics diverged | Two separate implementations | Shared data and a golden trace replayed by both |
| Crests looked and felt flat | Car was always glued to the road | Airborne model with landing damage and camera lift |
| Jittery remote cars | Uneven packet arrival | Interpolation buffer with bounded extrapolation |
| Passwords exposed on the network | Plain password in join message | Challenge and proof protocol |
| Host leaving froze a race | No end condition for a lost host | Race ends with a clear message and the order so far |

## 15. Limitations and Future Work

- **Input devices:** gamepad, steering wheel and touch controls.
- **Network security:** encrypted transport (TLS) and telemetry validation for LAN and relay races.
- **Server scale:** several processes or a faster event loop to meet the latency target with many rooms, followed by a measured public deployment.
- **Field testing:** play sessions on two computers and over the internet, and tuning of difficulty and steering from player feedback.
- **Platforms:** continuous-integration runs and installable packages for Windows, macOS and Linux.
- **Interface:** layouts for windows smaller than about 1024 × 600.
- **Graphics:** multi-threaded road drawing and distinct body shapes for every car.
- **Licensing:** replace real car names, or obtain permission, before any public release.

## 16. Conclusion

The project delivers a complete racing game that covers simulation, software graphics, artificial intelligence, audio, interface design, persistence and networking in one C++ code base. The most valuable lessons were architectural. Separating the simulation from the interface, stepping it at a fixed rate and seeding its randomness made replays, a second implementation in JavaScript and automated measurement of AI behaviour possible. Several faults that were hard to reproduce by playing, such as unfair collisions, were fixed once they could be measured by a test. The remaining work concerns hardware testing, deployment and hardening more than missing game features.

## References

Background reading for the techniques and standards used.

1. The Qt Company, *Qt 6 Documentation*, https://doc.qt.io/qt-6/
2. G. Fiedler, "Fix Your Timestep!", https://gafferongames.com/post/fix_your_timestep/
3. J. Gordon, "How to build a racing game" (pseudo-3D road technique), https://jakesgordon.com/writing/javascript-racer/
4. M. Glickman, "Example of the Glicko-2 system", http://www.glicko.net/glicko/glicko2.pdf
5. IETF RFC 8018, *PKCS #5: Password-Based Cryptography Specification*.
6. IETF RFC 2104, *HMAC: Keyed-Hashing for Message Authentication*.
7. IETF RFC 6455, *The WebSocket Protocol*.
8. SQLite documentation, https://sqlite.org/docs.html
9. Project source and design notes: `README.md`, `plan.md`, `PROGRESS.md` and the `docs/` folder.

## Appendix A: Building and Running

On Ubuntu or Debian:

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-multimedia-dev libqt6sql6-sqlite libgl1-mesa-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ApexVelocity
ctest --test-dir build --output-on-failure
```

`./run.sh` configures, builds and starts the game in one step; `run.ps1` does the same on Windows. To race over the internet, start the server with `python3 server/apex_relay_server.py` and enter its `host:port` in the multiplayer screen. On a local network, one player creates a room and the other joins it with the same room ID and password.
