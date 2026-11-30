#include "GameWindow.h"
#include "RankedOnline.h"
#include "ReplayStore.h"
#include <QSettings>
#include <QCoreApplication>
#include "Tuning.h"
#include "PresentMath.h"
#include "FrameProfiler.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QFont>
#include <QRandomGenerator>
#include <QInputDialog>
#include <QtMath>
#include <algorithm>

GameWindow::GameWindow(QWidget* parent)
    : QWidget(parent) {
    setWindowTitle("APEX VELOCITY - First Person Qt Racing Simulator");
    resize(1280, 720);
    setMinimumSize(640, 360);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    m_onboardingDone = QSettings().value("onboardingDone", false).toBool();
    {
        // Older saves used 0.02 steps: snap to the current 0.03 grid, then clamp to the range.
        const qreal saved = QSettings().value("camera/cockpitPitch", 0.06).toDouble();
        const qreal snapped = qRound((0.06 + qRound((saved - 0.06) / 0.03) * 0.03) * 100.0) / 100.0;
        m_cockpitPitch = qBound(-0.12, snapped, 0.27);
    }
    {
        const int savedMode = QSettings().value("game/raceMode", 0).toInt();
        if (savedMode > 0 && savedMode < kRaceModeCount) {
            m_engine.setRaceMode(static_cast<RaceMode>(savedMode));
        }
    }
    {
        const int savedStyle = QSettings().value("game/startStyle", 0).toInt();
        if (savedStyle > 0 && savedStyle < kStartStyleCount) {
            m_engine.setStartStyle(static_cast<StartStyle>(savedStyle));
        }
    }
    {
        const int savedWeather = QSettings().value("game/weather", 0).toInt();
        if (savedWeather > 0 && savedWeather < kWeatherCount) {
            m_engine.setWeather(static_cast<Weather>(savedWeather));
        }
    }
    m_engine.setLaps(QSettings().value("game/laps", 1).toInt()); // clamped by the engine
    m_ranked = new RankedOnline(*this);
    m_hudScale = QSettings().value("access/hudScale", 1.0).toDouble();
    m_highContrast = QSettings().value("access/highContrast", false).toBool();
    m_colorBlind = QSettings().value("access/colorBlind", false).toBool();
    m_reducedMotion = QSettings().value("access/reducedMotion", false).toBool();
    m_captionsOn = QSettings().value("access/captions", false).toBool();
    m_mph = QSettings().value("gameplay/mph", false).toBool();
    {
        // Gameplay defaults (plan G10): the difficulty a new session starts on and whether the steering assist is on.
        const int diff = QSettings().value("gameplay/difficulty", int(m_engine.getDifficulty())).toInt();
        if (diff >= 0 && diff <= int(DIFFICULTY_PRO) && diff != int(m_engine.getDifficulty())) {
            m_engine.setDifficulty(static_cast<GameDifficulty>(diff));
        }
        m_engine.setAdasEnabled(QSettings().value("gameplay/assist", false).toBool());
        m_engine.getPlayerMutable().arGuidesEnabled = QSettings().value("gameplay/racingLine", true).toBool(); // the green and yellow guides
    }
    m_windshieldHud = QSettings().value("gameplay/windshieldHud", false).toBool();
    m_postFx = QSettings().value("graphics/postfx", true).toBool();
    m_ceremonyOn = qEnvironmentVariable("APEX_CEREMONY") != QStringLiteral("0"); // plan G6
    m_flybyEnabled = QSettings().value("ceremony/flyby", true).toBool();
    applyGraphicsFromSettings(); // pixel size, CRT and window mode (plan G10)
    {
        // The infotainment tab the player last chose by hand; absent means the GPS default.
        const int savedTab = QSettings().value("cockpit/infoTab", -1).toInt();
        if (savedTab >= 0 && savedTab < 4) {
            m_engine.setInfotainmentDefault(static_cast<InfotainmentMode>(savedTab));
        }
    }

    // Initialize procedural raster assets
    RasterAssets::instance().initialize();

    // Initialize audio synthesizer
    m_audio.initialize();

    // Sounds and game feel that follow engine events (plan G6, E7 hook, G7 channels)
    m_engine.setEventListener([this](const EngineEvent& ev) { onEngineEvent(ev); });

    // Initialize SQLite User Account Login state
    m_previewCarIdx = m_engine.getPlayer().selectedCar;
    m_previewEngineIdx = m_engine.getPlayer().selectedEngine;
    m_devMode = qEnvironmentVariableIsSet("APEX_DEV") || QCoreApplication::arguments().contains(QStringLiteral("--dev"));
    m_engine.setDevHud(m_devMode);

    // Guest play is the default: no sign-in wall. An account is offered from the menu ("sign in to save online").
    if (!m_engine.getProfile().isLoggedIn) {
        m_engine.getProfileMutable().loginGuest();
        m_engine.syncGarageFromProfile();
        m_engine.setSelectedCar(m_engine.getProfile().selectedCar);
        m_engine.setSelectedEngine(m_engine.getProfile().selectedEngine);
        m_previewCarIdx = m_engine.getProfile().selectedCar;
        m_previewEngineIdx = m_engine.getProfile().selectedEngine;
    }
    m_showAccountModal = false;
    // Start on the title screen with a quiet attract-mode race behind it.
    m_showTitle = true;
    m_showMainMenu = false;
    m_menuOpacity = 0.0;
    QStringList existingUsers = m_engine.getProfile().listRegisteredUsernames();
    if (existingUsers.isEmpty()) {
        m_loginRegisterMode = true; // Default to Create Account if DB has no users yet
    } else {
        m_loginRegisterMode = false;
        m_loginUsername = existingUsers.first();
        m_loginFocusField = 1; // Focus password box for quick sign-in
    }
    // Multiplayer Network Signals
    NetworkManager& net = NetworkManager::instance();
    if (!m_engine.getProfile().driverName.isEmpty()) {
        net.setLocalPlayerName(m_engine.getProfile().driverName);
    }
    if (!m_engine.getProfile().relayServer.isEmpty()) {
        net.setRelayServerEndpoint(m_engine.getProfile().relayServer);
    }
    net.notifyCarChange(m_engine.getPlayer().selectedCar);
    connect(&net, &NetworkManager::authFailed, this, [this](const QString& reason) {
        m_lastAuthError = reason;
        m_authErrorTimer = 6.0;
        failNetCall(reason); // the join panel says why, with Retry and Back (plan G12)
        m_engine.getPlayerMutable().lastAnnouncement = QString("AUTH FAILED: %1").arg(reason);
        m_engine.getPlayerMutable().announcementTimer = 3.5;
        update();
    });
    connect(&net, &NetworkManager::hostDiscovered, this, [this](const DiscoveredHost&) {
        if (m_showMainMenu) {
            update();
        }
    });
    connect(&net, &NetworkManager::peerJoined, this, [this](int peerId, const QString& peerName) {
        m_engine.getPlayerMutable().lastAnnouncement = QString("DRIVER [P%1] %2 JOINED ROOM").arg(peerId + 1).arg(peerName);
        m_engine.getPlayerMutable().announcementTimer = 3.5;
        NetworkManager::instance().resetPeersToStartingGrid(m_engine);
        update();
    });
    connect(&net, &NetworkManager::peerLeft, this, [this](int peerId, const QString& peerName) {
        m_engine.getPlayerMutable().lastAnnouncement = QString("DRIVER [P%1] %2 LEFT ROOM").arg(peerId + 1).arg(peerName);
        m_engine.getPlayerMutable().announcementTimer = 3.0;
        m_engine.removeRemotePlayer(peerId);
        update();
    });
    connect(&net, &NetworkManager::hostLeft, this, [this](bool duringRace) {
        if (!duringRace || m_engine.getPlayer().raceFinished) {
            return; // in the lobby, or the result is already in
        }
        if (m_pauseOpen) {
            closePauseMenu();
        }
        if (m_engine.endRaceEarly()) { // mid-race: the results screen shows the order as it stood
            m_showMainMenu = false;
            m_isTransitioningToRace = false;
            m_menuOpacity = 0.0;
        } else { // still on the countdown: back to the lobby
            m_engine.resetPlayer();
            m_isTransitioningToRace = false;
            m_showMainMenu = true;
            m_menuOpacity = 1.0;
            showMenuTab(2);
        }
        update();
    });
    connect(&net, &NetworkManager::peerReadyChanged, this, [this](int, bool) {
        update();
    });
    connect(&net, &NetworkManager::carSyncRequested, this, [this](int, int) {
        NetworkManager::instance().resetPeersToStartingGrid(m_engine);
        update();
    });
    connect(&net, &NetworkManager::trackSyncRequested, this, [this](int theme, int tod) {
        m_engine.setTrackTheme(static_cast<TrackTheme>(theme));
        m_engine.setTimeOfDay(static_cast<TimeOfDay>(tod));
        NetworkManager::instance().resetPeersToStartingGrid(m_engine);
        update();
    });
    connect(&net, &NetworkManager::raceRulesReceived, this, [this](int difficulty, int weather, int laps) {
        m_engine.setNetworkRace(true);
        m_engine.setLaps(laps); // clamped by the engine
        m_engine.setDifficulty(static_cast<GameDifficulty>(qBound(0, difficulty, 2)));
        m_engine.setWeather(static_cast<Weather>(qBound(0, weather, 2)));
    });
    connect(&net, &NetworkManager::countdownStarted, this, [this](qreal) {
        if (m_pauseOpen) {
            closePauseMenu(); // the next race starts for everybody, whatever this screen shows
        }
        m_resultsOpen = false;
        m_showTitle = false;
        m_homeOpen = false;
        m_engine.setNetworkRace(true);
        m_engine.clearDaily();
        m_banners.clear(); // a rematch starts without the last race's finish banner
        startTransitionToRace(true);
        m_engine.holdForNetworkStart();
        update();
    });
    connect(&net, &NetworkManager::raceStarted, this, [this]() {
        startTransitionToRace(false);
        m_engine.greenForNetworkStart();
        m_engine.getPlayerMutable().lastAnnouncement = "GREEN LIGHT - RACE STARTED";
        m_engine.getPlayerMutable().announcementTimer = 2.0;
        update();
    });
    connect(&net, &NetworkManager::raceRestarted, this, [this]() {
        m_engine.resetPlayer();
        NetworkManager::instance().resetPeersToStartingGrid(m_engine);
        update();
    });
    connect(&net, &NetworkManager::chatMessageReceived, this, [this](const QString& sender, const QString& msg) {
        m_engine.getPlayerMutable().lastAnnouncement = QString("RADIO %1: %2").arg(sender).arg(msg);
        m_engine.getPlayerMutable().announcementTimer = 3.5;
        update();
    });
    connect(&net, &NetworkManager::statusMessage, this, [this](const QString& msg, bool isError) {
        m_engine.getPlayerMutable().lastAnnouncement = (isError ? "ALERT: " : "STATUS: ") + msg;
        m_engine.getPlayerMutable().announcementTimer = 3.0;
        update();
    });

    // High Refresh Rate Smooth Game Loop (up to 120 FPS capable)
    connect(&m_loopTimer, &QTimer::timeout, this, &GameWindow::onGameLoop);
    m_frameTimer.start();
    m_loopTimer.setTimerType(Qt::PreciseTimer);
    m_loopTimer.start(1000 / m_frameCapFps); // the frame cap (plan R9): 8, 16 or 33 ms
}

void GameWindow::startTransitionToRace(bool resetPlayerFirst) {
    if (NetworkManager::instance().isConnected() && m_engine.raceMode() != RaceMode::Classic) {
        m_engine.setRaceMode(RaceMode::Classic); // online races are Classic
    }
    prepareFirstRace();
    if (resetPlayerFirst) {
        m_engine.resetPlayer();
        if (NetworkManager::instance().isConnected()) {
            NetworkManager::instance().resetPeersToStartingGrid(m_engine);
        }
    }
    if (m_showMainMenu && !NetworkManager::instance().isConnected() && !m_showTitle) {
        if (m_qualifying.active()) {
            m_qualifying.cancel(m_engine);
        }
        if (m_engine.startStyle() == StartStyle::Qualifying) {
            m_qualifying.begin(m_engine); // a solo timed lap sets the grid first (plan D12)
        }
        prepareGhost();
        m_engine.beginStartSequence(); // offline: the five-lights start
        if (flybyAllowed()) {
            beginFlyby(); // the fly-by runs before the lights (plan G6)
        }
    }
    if (m_showMainMenu) {
        m_isTransitioningToRace = true;
        if (m_menuOpacity < 0.2) {
            m_menuOpacity = 1.0;
        }
        m_raceTransitionFlash = 1.0;
        if (m_engine.getPlayer().announcementTimer <= 0.1) {
            m_engine.getPlayerMutable().lastAnnouncement =
                QString("IGNITION SEQUENCE // %1").arg(m_engine.getTrack().getInfo().name.toUpper());
            m_engine.getPlayerMutable().announcementTimer = 2.2;
        }
    } else {
        m_isTransitioningToRace = false;
        m_menuOpacity = 0.0;
        m_raceTransitionFlash = 0.65;
    }
}

// The player's lap choice (Race Setup, Championship, the LAN lobby), remembered between sessions.
void GameWindow::chooseLaps(int laps) {
    m_engine.clearDaily();
    m_engine.setLaps(laps);
    QSettings().setValue("game/laps", m_engine.laps());
    if (NetworkManager::instance().isConnected()) {
        NetworkManager::instance().resetPeersToStartingGrid(m_engine);
    }
}

void GameWindow::startNetworkRace() {
    NetworkManager& net = NetworkManager::instance();
    net.notifyTrackChange(static_cast<int>(m_engine.getCurrentTheme()), static_cast<int>(m_engine.getTimeOfDay()));
    net.startRaceCountdown(static_cast<int>(m_engine.getDifficulty()), static_cast<int>(m_engine.weather()), m_engine.laps());
}

// One player cannot restart a network race alone (their clock would restart too).
void GameWindow::networkRematch() {
    m_resultsOpen = false;
    if (NetworkManager::instance().isHost()) {
        startNetworkRace();
        return;
    }
    m_isTransitioningToRace = false; // the joiner waits in the lobby for the host's countdown
    m_showMainMenu = true;
    m_menuOpacity = 1.0;
    showMenuTab(2);
    m_engine.getPlayerMutable().lastAnnouncement = "WAITING FOR THE HOST TO START THE NEXT RACE";
    m_engine.getPlayerMutable().announcementTimer = 3.5;
}

void GameWindow::onGameLoop() {
    // Real elapsed time, measured precisely. Only the cap guards against huge stalls (window drag, breakpoint).
    const qint64 elapsedNs = m_frameTimer.nsecsElapsed();
    m_frameTimer.restart();
    qreal rawDt = qMin(elapsedNs / 1.0e9, 0.25);

    if (m_authErrorTimer > 0) {
        m_authErrorTimer -= rawDt;
    }
    if (m_garageBannerTimer > 0) {
        m_garageBannerTimer -= rawDt;
    }
    tickNetCall(); // spinner timeout and join success (plan G12)

    // UI animation and presentation use the real frame time. The simulation uses fixed steps (below).
    const qreal dt = qBound(0.001, rawDt, tuning::kMaxFrameDt);
    m_lastDt = dt;
    FrameProfiler::instance().endFrame(rawDt * 1000.0);
    if (m_benchActive) {
        benchmarkTick(rawDt);
    }
    m_menuAnimTime += dt;
    if (m_showMainMenu && m_tuningOpen) { // the tuning turntable keeps turning unless the player just turned it
        if (m_tuningHold > 0.0) {
            m_tuningHold -= dt;
        } else {
            m_tuningTurn += 22.0 * dt;
        }
        if (m_tuningTurn >= 360.0) {
            m_tuningTurn -= 360.0;
        }
        if (m_tuningTurn < 0.0) {
            m_tuningTurn += 360.0;
        }
    }

    // Smooth Menu-to-Race Fade & Ignition Transition
    if (m_isTransitioningToRace) {
        m_menuOpacity -= dt * 1.85; // ~0.54s smooth cinematic fade-out to race view
        if (m_menuOpacity <= 0.0) {
            m_menuOpacity = 0.0;
            m_isTransitioningToRace = false;
            m_showMainMenu = false;
        }
    } else if (m_showMainMenu) {
        m_menuOpacity = qMin(1.0, m_menuOpacity + dt * 4.5);
    } else {
        m_menuOpacity = qMax(0.0, m_menuOpacity - dt * 4.5);
    }

    if (m_raceTransitionFlash > 0.0) {
        m_raceTransitionFlash = qMax(0.0, m_raceTransitionFlash - dt * 1.35);
    }

    NetworkManager& net = NetworkManager::instance();
    updateResults(dt);
    updateOnboarding();
    if (m_flybyActive) {
        if (m_showMainMenu && !m_isTransitioningToRace) {
            endFlyby(); // the menu came back: the fly-by is over
        } else if (!m_showMainMenu && !m_pauseOpen) {
            m_flybyT += dt; // the clock waits for the menu fade and for pause
        }
        if (m_flybyActive && m_flybyT >= m_flybyDur) {
            endFlyby();
        }
    }
    if (m_showTitle) {
        m_titleTime += dt;
        driveAttractMode();
    }
    bool activeGameplay = (!m_showMainMenu || m_isTransitioningToRace);
    if (m_viewer.active()) { // the replay viewer drives the engine itself (plan D7)
        m_viewer.update(m_engine, rawDt);
        if (m_viewer.exitRequested()) {
            closeReplayViewer();
        }
    }
    const bool viewing = m_viewer.active();

    // Hold vehicles on starting grid during pre-race 3-2-1 countdown
    if (m_engine.networkRace() != net.isConnected()) {
        m_engine.setNetworkRace(net.isConnected());
        if (!net.isConnected()) {
            m_engine.clearAllRemotePlayers(); // the host left: no parked ghost cars
        }
    }
    bool countdownLocked = net.isConnected() && (net.getCountdownTimer() > 0.0);
    if (countdownLocked) {
        m_engine.setThrottle(false);
        m_engine.setBrake(false);
        m_engine.getPlayerMutable().speed = 0.0;
    } else if (activeGameplay && !m_showTitle && !viewing) {
        m_engine.setThrottle(m_keyGas || m_mouseGas);
        m_engine.setBrake(m_keyBrake || m_mouseBrake);
    }

    // Network Telemetry & Sync Update
    net.update(dt, m_engine);
    if (net.isConnected()) {
        net.sendTelemetry(m_engine.getPlayer());
    }

    if (m_ranked && m_ranked->raceActive()) {
        m_ranked->update(rawDt); // the server holds the start; remote cars and telemetry
    }
    updateCeremonyClock(rawDt);
    if (activeGameplay) {
        if (m_engine.isPaused() || m_flybyActive || viewing) {
            m_stepper.reset(); // paused, or the fly-by is running: no stepping and no banked time (the lights wait too)
        } else if (!countdownLocked) {
            APEX_PROFILE(Sim);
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
        }
        m_engine.updateRenderState(m_stepper.alpha());

        const PlayerCar& p = m_engine.getPlayer();
        m_audio.setEngineVoice(p.selectedEngine);
        m_audio.updateEngine(p.rpm, p.isAccelerating, p.isBraking, p.speed);
        m_audio.setHorn(p.hornActive);
        m_audio.setNitro(p.nitroActive && !m_engine.isPaused());
        m_audio.setSurface(qMax(qAbs(p.steerAngle) * qBound(0.0, (p.speed - 60.0) / 120.0, 1.0) * (p.isBraking ? 1.0 : 0.6), m_driftSquealShown),
                           p.isOffroad || (qAbs(p.x) > 0.88 && qAbs(p.x) <= 1.04));

        // The three nearest rivals within earshot: pan from lateral offset, loudness from distance, Doppler from closing speed.
        RivalVoice voices[kRivalVoices];
        int used = 0;
        QVector<const NPCCar*> near;
        for (const NPCCar& n : m_engine.getTraffic()) {
            if (qAbs(n.worldZ - p.worldZ) < 1500.0) {
                near.append(&n);
            }
        }
        std::sort(near.begin(), near.end(), [&](const NPCCar* a, const NPCCar* b) { return qAbs(a->worldZ - p.worldZ) < qAbs(b->worldZ - p.worldZ); });
        for (const NPCCar* n : near) {
            if (used >= kRivalVoices) {
                break;
            }
            const qreal dz = n->worldZ - p.worldZ;
            const qreal closing = (p.speed - n->speed) * (dz > 0 ? 1.0 : -1.0) / 3.6; // m/s, positive when approaching
            voices[used].pan = float(qBound(-1.0, (n->x - p.x) * 1.5, 1.0));
            voices[used].gain = float(1.0 / (1.0 + qAbs(dz) / 180.0));
            voices[used].pitch = float(qBound(0.8, 1.0 + closing / 120.0, 1.25));
            ++used;
        }
        m_audio.setRivals(voices, used);
    } else {
        m_audio.setSurface(0, false);
        m_audio.setRivals(nullptr, 0);
        m_audio.updateEngine(850, false, false, 0); // Subtle showroom idle purr in menu
        m_audio.setHorn(false);
    }

    // Synchronize procedural synthwave music and 16-band visualizer
    const InfotainmentState& info = m_engine.getInfotainment();
    m_audio.updateMusic(info.currentTrack, info.isPlaying, info.volume, raceLive(), !m_banners.centreText().isEmpty());
    qreal vizLevels[16];
    m_audio.getVisualizer(vizLevels, 16);
    m_engine.setVisualizerLevels(vizLevels, 16);

    updateCaptions(rawDt);    // sound-cue captions (plan G15)
    updateJuice(rawDt);       // kerb and boost edges, decays, the FOV kick (plan G7)
    syncAnnouncements(rawDt); // announcements into the centre-banner queue (plan G7)

    update(); // Request repaint
}

void GameWindow::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    APEX_PROFILE(Paint);
    QPainter painter(this);

    int pSize = m_engine.getPlayer().pixelSize;
    {
        RasterRenderer::HudOptions ho;
        const bool chase = m_engine.getPlayer().thirdPersonView;
        ho.broadcastPanels = m_broadcastOverride >= 0 ? m_broadcastOverride == 1 : chase;
        ho.resultsOpen = m_resultsOpen;
        ho.mph = m_mph;
        ho.windshieldHud = m_windshieldHud;
        ho.postFx = m_postFx;
        ho.hudScale = m_hudScale;
        ho.cockpitPitch = m_cockpitPitch;
        ho.hideHud = m_showTitle || m_homeOpen || m_flybyActive;
        ho.highContrast = m_highContrast;
        ho.colorBlind = m_colorBlind;
        ho.reducedMotion = m_reducedMotion;
        // Game feel (plan G7): reduced motion turns off the shake extra, the edge streaks and the FOV kick.
        ho.extraShakePx = (m_reducedMotion || m_kerbShake <= 0.0) ? 0.0 : feel().juice.kerbShakePx * m_kerbShake / feel().juice.kerbShakeSeconds;
        ho.kerbFlash = (m_reducedMotion || m_kerbFlash <= 0.0) ? 0.0 : m_kerbFlash / 0.25;
        ho.kerbSide = m_kerbSide;
        ho.streakGain = m_boostOn ? 1.5 : 1.0;
        m_renderer.setFovScale(m_reducedMotion ? 1.0 : m_fovShown);
        ho.bannerQueue = true; // announcements: one centre banner and a ticker (plan G7)
        ho.bannerText = m_banners.centreText();
        ho.bannerPrio = m_banners.centrePriority();
        ho.bannerAge = m_banners.centreAge();
        ho.ticker = m_banners.ticker();
        ho.tickerAges.clear();
        for (const auto& row : m_banners.tickerRows()) {
            ho.tickerAges.append(row.age);
        }
        ho.tickerSeconds = feel().juice.tickerSeconds;
        ho.tickerInSeconds = feel().juice.tickerInSeconds;
        ho.tickerOutSeconds = feel().juice.tickerOutSeconds;
        ho.tickerSlidePx = feel().juice.tickerSlidePx;
        ho.overtakePulse = m_reducedMotion ? 0.0 : juice::overtakePulse(m_overtakeAge, feel().juice);
        ho.overtakeGained = m_overtakeGained;
        ho.driftMeterAlpha = m_driftMeterAlpha > 0.0 ? m_driftMeterAlpha : m_driftBankedAlpha;
        ho.driftBankedPoints = m_driftBankedAlpha > 0.0 ? m_driftBankedPoints : 0;
        ho.driftSmokeMaxAlpha = feel().juice.driftSmokeMaxAlpha;
        m_renderer.setHudOptions(ho);
        m_renderer.setCameraRig(cameraRigNow()); // the fly-by and orbit cameras (plan G6); inactive otherwise
    }
    if (pSize > 1 && (!m_showMainMenu || m_isTransitioningToRace)) {
        // Render scale (plan R4b): only the world is drawn at the internal resolution (logical size / pSize), so the
        // Low presets really save fill time. The HUD and CRT lines are drawn afterwards at full window resolution, so
        // text stays sharp. The fit of the low-res world is done in device pixels (plan R5).
        const qreal dpr = devicePixelRatioF();
        const QSize devSize(qRound(width() * dpr), qRound(height() * dpr));
        const int lowW = qMax(64, width() / pSize);
        const int lowH = qMax(36, height() / pSize);
        static QImage s_lowImg;
        if (s_lowImg.size() != QSize(lowW, lowH)) {
            s_lowImg = QImage(lowW, lowH, QImage::Format_RGB32);
        }
        {
            QPainter lp(&s_lowImg);
            m_renderer.renderWorld(lp, m_engine, lowW, lowH, m_lastDt);
        }
        const QImage& lowImg = s_lowImg;

        if (m_scaleMode == 1) {
            // Stretch (smooth): fill the window with a smooth upscale of the low-res frame (plan R4).
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.drawImage(rect(), lowImg);
        } else {
            // Integer fit: the largest whole multiple that fits, centred, black letterbox around it (plan R4).
            painter.fillRect(rect(), Qt::black);
            painter.save();
            painter.scale(1.0 / dpr, 1.0 / dpr);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
            painter.drawImage(integerFitRect(devSize, lowImg.size()), lowImg);
            painter.restore();
        }
        m_renderer.renderOverlay(painter, m_engine, width(), height());
    } else {
        m_renderer.render(painter, m_engine, width(), height(), m_lastDt);
    }

    if (m_showTitle) {
        renderTitleOverlay(painter);
    }
    renderStartLights(painter);
    renderOnboarding(painter);
    renderCaptions(painter);
    renderCeremonyOverlays(painter); // split pop-ups and the FINAL SECTOR banner (plan G6)
    if (m_resultsOpen) {
        renderResultsOverlay(painter);
    }
    renderToasts(painter); // above the results screen: unlocks happen as the race ends
    if (m_pauseOpen) {
        renderPauseOverlay(painter);
    }
    if (m_ranked) {
        m_ranked->paintOverlay(painter, rect()); // countdown, reconnect notice and the server result card
    }
    m_qualifying.paint(painter, rect(), m_engine); // the timed lap and its result card (plan D12)
    m_viewer.paint(painter, rect(), m_engine);     // the replay list and the playback bar (plan D7)

    // Render Main Menu & Difficulty Overlay with smooth cubic fade opacity
    if (m_showMainMenu || m_menuOpacity > 0.005) {
        painter.save();
        qreal clamped = qBound(0.0, m_menuOpacity, 1.0);
        qreal easedOpacity = clamped * clamped * (3.0 - 2.0 * clamped);
        painter.setOpacity(easedOpacity);
        renderMainMenuOverlay(painter);
        if (m_homeOpen) {
            renderHome(painter);
        }
        painter.restore();
    }

    // Render cinematic Menu-to-Race Ignition & Visor Fade Transition Overlay
    if (m_isTransitioningToRace || m_raceTransitionFlash > 0.005) {
        renderRaceTransitionOverlay(painter);
    }

    // Network debug readout (ping, jitter, interpolation buffer, packet loss). Developer-only: APEX_DEV=1.
    if (m_devMode && m_devOverlay) {
        QString text = QString("DEV  frame %1 ms (%2 fps)  seed %3  speed %4 km/h\n").arg(m_lastDt * 1000.0, 0, 'f', 1).arg(m_lastDt > 0 ? 1.0 / m_lastDt : 0.0, 0, 'f', 0).arg(m_engine.seed()).arg(m_engine.getPlayer().speed, 0, 'f', 0);
        if (NetworkManager::instance().isConnected()) {
            text += NetworkManager::instance().debugStatsText();
        }
        painter.setPen(QColor(120, 255, 160));
        painter.setFont(QFont("monospace", 9));
        const FrameProfiler& prof = FrameProfiler::instance();
        text += QString("avg %1 ms  1%% low %2 fps  sim %3  road %4  scenery %5  cars %6  cockpit %7  hud %8  post %9 ms\n")
                    .arg(prof.averageFrameMs(), 0, 'f', 1)
                    .arg(prof.onePercentLowFps(), 0, 'f', 0)
                    .arg(prof.average(FrameProfiler::Sim), 0, 'f', 1)
                    .arg(prof.average(FrameProfiler::Road), 0, 'f', 1)
                    .arg(prof.average(FrameProfiler::Scenery), 0, 'f', 1)
                    .arg(prof.average(FrameProfiler::Cars), 0, 'f', 1)
                    .arg(prof.average(FrameProfiler::Cockpit), 0, 'f', 1)
                    .arg(prof.average(FrameProfiler::Hud), 0, 'f', 1)
                    .arg(prof.average(FrameProfiler::PostFx), 0, 'f', 1);
        // Rubber-banding per rival (plan D2): the current top-speed scale, 1.00 = no adjustment.
        QString rubber;
        for (const NPCCar& n : m_engine.getTraffic()) {
            if (n.racerName.isEmpty() || n.isRemotePlayer) {
                continue;
            }
            rubber += QString("%1 x%2  ").arg(n.racerName.left(8)).arg(n.rubberFactor, 0, 'f', 3);
        }
        if (!rubber.isEmpty()) {
            text += "rubber: " + rubber + "\n";
        }
        // Rolling 120-frame graph: one bar per frame, full height = 33 ms, the green line is 16.7 ms (60 fps).
        const QRect graph(10, height() - 190, 360, 60);
        painter.fillRect(graph, QColor(0, 0, 0, 140));
        for (int i = 0; i < prof.historyCount(); ++i) {
            const double ms = prof.historyFrameMs(i);
            const int bh = qBound(1, int(graph.height() * ms / 33.0), graph.height());
            painter.fillRect(QRect(graph.left() + i * 3, graph.bottom() - bh, 2, bh), ms > 20.0 ? QColor(255, 90, 90) : QColor(120, 255, 160));
        }
        painter.setPen(QColor(120, 255, 160, 160));
        painter.drawLine(graph.left(), graph.bottom() - int(graph.height() * 16.7 / 33.0), graph.right(), graph.bottom() - int(graph.height() * 16.7 / 33.0));
        painter.setPen(QColor(120, 255, 160));
        painter.drawText(QRect(10, height() - 125, 700, 110), Qt::AlignLeft | Qt::AlignBottom, text);
    }
}

void GameWindow::renderRaceTransitionOverlay(QPainter& p) {
    int w = width();
    int h = height();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    qreal flash = m_reducedMotion ? 0.0 : qBound(0.0, m_raceTransitionFlash, 1.0);
    // Smooth bell curve peaking mid-transition when menu crossfades into cockpit
    qreal bell = qSin(flash * M_PI);

    // 1. Deep Visor Vignette & Cinema Shutter Bars that retract smoothly
    int shutterH = qRound(bell * 34.0);
    if (shutterH > 0) {
        p.fillRect(0, 0, w, shutterH, QColor(4, 7, 12, qRound(220 * bell)));
        p.fillRect(0, h - shutterH, w, shutterH, QColor(4, 7, 12, qRound(220 * bell)));
        p.fillRect(0, shutterH, w, 2, QColor(0, 230, 255, qRound(190 * bell)));
        p.fillRect(0, h - shutterH - 2, w, 2, QColor(40, 235, 130, qRound(190 * bell)));
    }

    // 2. Subtle Cyan-Emerald Ignition Flash Veil
    QRadialGradient veilGrad(w * 0.5, h * 0.5, qMax(w, h) * 0.65);
    veilGrad.setColorAt(0.0, QColor(0, 225, 255, qRound(38 * bell)));
    veilGrad.setColorAt(0.6, QColor(8, 16, 28, qRound(85 * bell)));
    veilGrad.setColorAt(1.0, QColor(3, 6, 12, qRound(165 * bell)));
    p.fillRect(0, 0, w, h, veilGrad);

    // 3. Telemetry Ignition HUD Banner
    if (flash > 0.05) {
        int bannerW = qMin(560, w - 80);
        int bannerH = 44;
        int bannerX = (w - bannerW) / 2;
        int bannerY = shutterH + 18;

        p.setOpacity(qBound(0.0, flash * 1.25, 1.0));
        QRect bannerRect(bannerX, bannerY, bannerW, bannerH);
        p.setBrush(QColor(8, 14, 24, 225));
        p.setPen(QPen(QColor(0, 230, 255, 190), 1.5));
        p.drawRoundedRect(bannerRect, 6, 6);

        // Animated progress sweep bar at bottom of banner
        qreal prog = 1.0 - flash;
        int fillW = qRound((bannerW - 16) * qBound(0.0, prog, 1.0));
        p.fillRect(QRect(bannerX + 8, bannerY + bannerH - 6, bannerW - 16, 3), QColor(24, 38, 56));
        p.fillRect(QRect(bannerX + 8, bannerY + bannerH - 6, fillW, 3), QColor(40, 235, 135));

        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(40, 235, 135));
        p.drawText(bannerRect.adjusted(14, 6, -14, -18), Qt::AlignLeft | Qt::AlignVCenter,
                   "IGNITION SEQUENCE  //  ENTERING LIVE COCKPIT");

        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(bannerRect.adjusted(14, 6, -14, -18), Qt::AlignRight | Qt::AlignVCenter,
                   QString("%1  @  %2")
                       .arg(m_engine.getPlayer().carModelName)
                       .arg(m_engine.getTrack().getInfo().name.toUpper()));
    }

    p.restore();
}

// Time Trial races the best run on this track and car as a ghost; other modes have none.
void GameWindow::prepareGhost() {
    m_replaySaved = false;
    m_newBest = false;
    m_previousBest = 0.0;
    if (m_engine.raceMode() == RaceMode::TimeTrial) {
        ReplaySetup next = m_engine.currentSetup();
        next.laps = m_engine.nextRaceLaps(); // the ghost is set before the reset that builds the next race
        const auto best = ReplayStore::loadBest(next);
        if (best) {
            m_engine.setGhost(best->ghost);
            return;
        }
    }
    m_engine.clearGhost();
}

// Called once when the race ends: keep the run if it is the best one for this track and car.
void GameWindow::saveFinishedRun() {
    if (m_replaySaved) {
        return;
    }
    const Replay& r = m_engine.lastReplay();
    if (!r.isValid()) {
        return;
    }
    m_replaySaved = true;
    m_newBest = ReplayStore::saveIfBest(r, &m_previousBest);
}

// ---- Game feel (plan G7) ----------------------------------------------------------------------------------------------
// Each engine event has its own channels: sound here, the camera and hit-stop in updateCeremonyClock, the screen in the
// HUD (the announcement queue). Presentation only: none of this reads or writes the simulation.

// A race is on screen and running: not the title, not the menus (the ignition fade counts as racing), not Home.
bool GameWindow::raceLive() const {
    return !m_showTitle && !m_homeOpen && (!m_showMainMenu || m_isTransitioningToRace);
}

// Gamepad and wheel force feedback arrive with G13. Until then the calls mark where the rumble goes.
void GameWindow::rumble(qreal strength, int ms) {
    Q_UNUSED(strength);
    Q_UNUSED(ms);
}

void GameWindow::onEngineEvent(const EngineEvent& ev) {
    const FeelData::Juice& j = feel().juice;
    switch (ev.type) {
    case EngineEvent::StartLight:
        m_audio.playBeep(600.0 + 40.0 * ev.a, 0.12);
        break;
    case EngineEvent::GreenFlag:
        m_audio.playBeep(1100.0, 0.45);
        break;
    case EngineEvent::Collision:
        // The banner is the engine's CRASH IMPACT text (priority 3).
        m_audio.playCrash(ev.value);
        rumble(ev.value, 120);
        if (m_captionsOn) {
            m_captions.trigger(captions::Cue::Crash);
        }
        if (ev.value >= j.hitStopMinSeverity && m_hitStopCool <= 0.0 && hitStopAllowed()) {
            m_hitStopLeft = j.hitStopSeconds;
            m_hitStopCool = j.hitStopCooldownSeconds;
        }
        break;
    case EngineEvent::NearMiss:
        if (raceLive()) {
            m_audio.playBeep(1500.0, 0.03);
            m_pulseAge = 0.0; // the FOV pulse (A6); the ticker gets the NEAR MISS text
        }
        break;
    case EngineEvent::NitroStart:
        if (raceLive()) {
            m_audio.playBeep(420.0, 0.06);
            m_chimes.append({0.06, 840.0, 0.08}); // two quick rising tones, then the roar
            m_pulseAge = 0.0;                    // and the FOV pulse
        }
        break;
    case EngineEvent::NitroEnd:
        if (raceLive() && ev.a == 1) {
            m_audio.playBeep(160.0, 0.12); // ran dry
        }
        break;
    case EngineEvent::Overtake:
        if (raceLive()) { // a rising three-note chime, a pulse on the position badge, and the engine's banner text
            const QVector<qreal> notes = juice::overtakeNotes(ev.a, j);
            m_chimes.clear();
            for (int i = 0; i < notes.size(); ++i) {
                m_chimes.append({i * j.overtakeNoteSeconds, notes[i], j.overtakeNoteSeconds * 1.6});
            }
            m_overtakeAge = 0.0;
            m_overtakeGained = ev.a;
        }
        break;
    case EngineEvent::DriftBanked:
        if (raceLive() && ev.a > 0) { // the score the meter was showing is banked: it stays a moment, and the ticker records it
            m_driftBankedPoints = ev.a;
            m_driftBankedAlpha = 1.0;
            m_banners.push(QStringLiteral("DRIFT +%1  x%2").arg(ev.a).arg(qMax(1, ev.b)), 2, 2.0);
            m_audio.playBeep(980.0, 0.05);
        }
        break;
    case EngineEvent::Landing:
        if (ev.a >= 30 && raceLive()) { // ev.a is the severity 0..100; the hard-landing banner comes from the engine
            m_audio.playBeep(70.0, 0.08);
            rumble(ev.a / 100.0, 100);
        }
        break;
    case EngineEvent::Achievement:
        if (ev.a >= 0 && ev.a < achievementDefs().size()) {
            const AchievementDef& d = achievementDefs()[ev.a];
            m_toasts.append({d.name, d.description, 0.0});
        }
        break;
    case EngineEvent::KerbHit:
        if (raceLive()) { // a thump, red and white streaks down that side and a small shake
            m_kerbSide = ev.a;
            m_kerbFlash = 0.25;
            m_kerbShake = j.kerbShakeSeconds;
            m_audio.playBeep(140.0, 0.04);
            rumble(0.25, 80);
        }
        break;
    case EngineEvent::LapComplete:
        if (raceLive() && ev.a < m_engine.lapCount()) { // the finish has its own tones
            m_audio.playBeep(ev.b ? 1320.0 : 990.0, 0.12); // higher for the final lap
        }
        break;
    case EngineEvent::BoostStart:
        if (raceLive()) {
            m_audio.playBeep(330.0, 0.08); // the draft or nitro taking hold
        }
        break;
    case EngineEvent::Finish:
        if (raceLive()) {
            m_audio.playBeep(880.0, 0.16);
            m_pendingBeepLeft = 0.16; // the second tone follows 160 ms later
            m_pendingBeepHz = 1320.0;
        }
        break;
    default:
        break;
    }
}

// Once per frame, after the fixed steps: the decays, the boost state and the finish chime's second tone.
void GameWindow::updateJuice(qreal rawDt) {
    const FeelData::Juice& j = feel().juice;
    const PlayerCar& p = m_engine.getPlayer();
    const bool live = raceLive();

    // The kerb and boost sounds come from the engine's KerbHit and BoostStart events (onEngineEvent).
    m_kerbFlash = qMax(0.0, m_kerbFlash - rawDt);
    m_kerbShake = qMax(0.0, m_kerbShake - rawDt);

    // While a boost lasts (the draft at 0.6 or more, or nitro) the speed streaks run 1.5x and the lens widens.
    m_boostOn = live && (p.slipstreamStrength >= 0.6 || p.nitroActive);

    // The overtake phrase: each note plays when its delay has run out.
    for (int i = 0; i < m_chimes.size();) {
        m_chimes[i].delay -= rawDt;
        if (m_chimes[i].delay <= 0.0) {
            m_audio.playBeep(m_chimes[i].hz, m_chimes[i].seconds);
            m_chimes.removeAt(i);
        } else {
            ++i;
        }
    }
    if (m_overtakeAge >= 0.0) {
        m_overtakeAge += rawDt;
        if (m_overtakeAge >= j.overtakePulseSeconds) {
            m_overtakeAge = -1.0;
        }
    }

    // The drift meter: in while sliding, out after the drift ends; the banked score lingers on it.
    const bool driftingNow = live && p.isDrifting && p.driftScore > 1.0;
    m_driftMeterAlpha = juice::approach(m_driftMeterAlpha, driftingNow ? 1.0 : 0.0, rawDt, driftingNow ? 14.0 : 5.0);
    if (m_driftMeterAlpha < 0.01) {
        m_driftMeterAlpha = 0.0;
    }
    if (!driftingNow && m_driftBankedAlpha > 0.0) {
        m_driftBankedAlpha = qMax(0.0, m_driftBankedAlpha - rawDt / qMax(0.1, j.driftMeterFadeSeconds));
    }
    if (driftingNow) {
        m_driftBankedAlpha = 0.0;
    }
    m_driftSquealShown = live ? juice::driftSquealLevel(p.slipAngle, p.speed, j) : 0.0;

    // The finish chime's second tone.
    if (m_pendingBeepLeft >= 0.0) {
        m_pendingBeepLeft -= rawDt;
        if (m_pendingBeepLeft < 0.0) {
            m_pendingBeepLeft = -1.0;
            m_audio.playBeep(m_pendingBeepHz, 0.2);
        }
    }

    // FOV kick (A6): the lens widens with speed, a boost and a near-miss pulse, eased so it never snaps. Reduced motion
    // keeps the normal lens.
    if (m_pulseAge >= 0.0) {
        m_pulseAge += rawDt;
        if (m_pulseAge >= j.fovPulseSeconds) {
            m_pulseAge = -1.0;
        }
    }
    const qreal fovTarget = (live && !m_reducedMotion) ? juice::fovFactor(p.speed, m_boostOn, m_pulseAge, j) : 1.0;
    m_fovShown = juice::approach(m_fovShown, fovTarget, rawDt, j.fovSmoothingPerSecond);
}
