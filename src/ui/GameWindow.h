#ifndef GAMEWINDOW_H
#define GAMEWINDOW_H

#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include "FixedStepper.h"
#include <QKeyEvent>
#include <QVector>
#include <QPoint>
#include <QPair>
#include "GameEngine.h"
#include "RasterRenderer.h"
#include "AudioSynthesizer.h"
#include "NetworkManager.h"
#include "Widgets.h"
#include "KeyBindings.h"
#include "JuiceMath.h"
#include "CaptionMath.h"
#include "ReplayViewer.h"
#include "QualifyingSession.h"
#include <QColor>
#include <QRect>
#include <functional>

class RankedOnline;
class RankedOnline;
class GameWindow : public QWidget {
    Q_OBJECT
    friend class RankedOnline;
public:
    explicit GameWindow(QWidget* parent = nullptr);
    ~GameWindow() override {
        // Closing the audio output (a member destroyed before m_ui) spins the event loop, which can deliver a paint
        // event to a half-destroyed window. Stop the timer and the UI-kit layer first so that paint does nothing risky.
        m_loopTimer.stop();
        m_homeOpen = false;
    }

    void setShowMainMenu(bool show) {
        m_showTitle = false; // callers that place the menu themselves (tools, tests) want it, not the title
        m_showMainMenu = show;
        m_isTransitioningToRace = false;
        m_menuOpacity = show ? 1.0 : 0.0;
        m_raceTransitionFlash = 0.0;
    }
    // Renders the title screen exactly as a first launch shows it (for the screenshot tool).
    bool isTitleShown() const { return m_showTitle; }
    void startBenchmark(double seconds, const QString& csvPath);
    bool broadcastPanelsShown() const {
        return m_broadcastOverride >= 0 ? m_broadcastOverride == 1 : const_cast<GameWindow*>(this)->m_engine.getPlayer().thirdPersonView;
    }
    bool usesMph() const { return m_mph; }
    bool postFxOn() const { return m_postFx; }
    void skipOnboarding() { m_onboardingDone = true; } // for tools; does not touch the saved setting
    bool onboardingDone() const { return m_onboardingDone; }
    int onboardingStep() const { return m_obStep; }
    bool isHomeOpen() const { return m_homeOpen; }
    void startNetworkRace(); // host: countdown for everybody, with this screen's track, tier and weather
    bool isResultsOpen() const { return m_resultsOpen; }
    bool isPauseOpen() const { return m_pauseOpen; }
    bool isPauseSettingsShown() const { return m_pauseOpen && m_pausePage == 2 && !m_ui.empty(); }
    bool isMainMenuShown() const { return m_showMainMenu; }
    GameEngine& getEngine() { return m_engine; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private slots:
    void onGameLoop();

private:
    void renderMainMenuOverlay(QPainter& p);
    void renderAccountLoginOverlay(QPainter& p, int w, int h);
    void renderRaceTransitionOverlay(QPainter& p);
    void startTransitionToRace(bool resetPlayerFirst = false);
    void networkRematch();   // restart or next race while connected
    void selectTrack(TrackTheme theme);
    void handleCarSelectionOrPurchase(int carIdx);
    void handleEngineSelectionOrPurchase(int engineIdx);
    void submitAccountLoginOrRegister();

    GameEngine m_engine;
    RasterRenderer m_renderer;
    RankedOnline* m_ranked = nullptr; // ranked online races on the multiplayer server (plans M4 to M8)
    AudioSynthesizer m_audio;

    QTimer m_loopTimer;
    QElapsedTimer m_frameTimer;
    qreal m_lastDt = 0.016;
    FixedStepper m_stepper; // turns real frame time into fixed 1/120 s simulation steps
    qreal m_menuAnimTime = 0.0;

    bool m_keyGas = false;
    bool m_keyBrake = false;
    bool m_mouseGas = false;
    bool m_mouseBrake = false;
    QPoint m_mousePos = QPoint(-1, -1);
    QRect m_brakePedalRect;
    QRect m_gasPedalRect;

    // Title screen (plan G2): the first thing a player sees. An AI drives behind it ("attract mode").
    // Developer mode (--dev or APEX_DEV=1): unlocks the developer hotkeys and the F12 overlay (plan G4).
    // --benchmark (plan R1)
    bool m_benchActive = false;
    double m_benchSeconds = 0, m_benchElapsed = 0;
    QString m_benchPath;
    void benchmarkTick(double frameSeconds);
    // First-race coaching (plan G9)
    bool m_onboardingDone = false, m_onboardingPrepared = false, m_obBraked = false, m_obCamera = false;
    int m_obStep = 0;
    bool onboardingActive() const;
    void prepareFirstRace();
    void finishOnboarding();
    void noteOnboardingKey(int key);
    void updateOnboarding();
    void renderOnboarding(QPainter& p);
    // Best runs and ghost (plan D7)
    bool m_replaySaved = false, m_newBest = false;
    double m_previousBest = 0.0;
    void prepareGhost();
    void saveFinishedRun();
    // Home menu on the UI kit (plan G3)
    UiStack m_ui;
    bool m_homeOpen = false;
    void openHome();
    void cycleRaceMode();
    void startDaily();
    void cycleWeather();
public:
    // The label of the focused home-menu button (for tests).
    QString homeFocusLabel() const {
        const UiScreen* t = m_ui.top();
        const UiWidget* f = t ? t->focused() : nullptr;
        if (const auto* b = dynamic_cast<const UiButton*>(f)) {
            return b->label;
        }
        if (const auto* g = dynamic_cast<const UiToggle*>(f)) {
            return g->label;
        }
        if (const auto* s = dynamic_cast<const UiSlider*>(f)) {
            return s->label;
        }
        if (const auto* field = dynamic_cast<const UiTextField*>(f)) {
            return field->label;
        }
        return QString();
    }
    // Menu screens on the UI kit (plan G3, B1-B3): Race Setup, then the Garage and the account. They sit in m_menuUi,
    // apart from the Home stack, and run only while the main menu is shown on tab 0 or 1. The online tab (2) keeps
    // the older code. A widget never swaps the screen it is running in: it queues the change in m_menuDeferred.
    // The label of the focused menu-screen widget (for tests).
    QString menuFocusLabel() const;
    bool menuUiShown() const;
    bool menuUiOn() const { return menuUiShown() && !m_isTransitioningToRace; }
    void showMenuTab(int tab);
    void flushMenuDeferred();
    void renderMenuUi(QPainter& p);
    void syncRaceSetup(UiScreen* top);
    void syncMenuScreen() {
        if (UiScreen* t = m_menuUi.top()) {
            syncRaceSetup(t);
        }
    }
    void syncMenuScreenSize();
    std::unique_ptr<UiScreen> buildRaceSetupScreen(const QRect& area);
    std::unique_ptr<UiScreen> buildChampionshipScreen(const QRect& area); // the season screen (plan D6)
    void addMenuTabBar(UiScreen& s, const QRect& area);
    std::unique_ptr<UiScreen> buildMenuScreen(const QRect& area); // the screen for m_menuTab (0 race setup, 1 garage)
    std::unique_ptr<UiScreen> buildGarageScreen(const QRect& area);
    void paintGarageBanner(QPainter& p, const QRect& r);
    // Tuning & Paint (plan D13), in TuningScreen.cpp
    std::unique_ptr<UiScreen> buildTuningScreen(const QRect& area);
    void syncTuning(UiScreen* top);
    void paintTuningStage(QPainter& p, const QRect& r, bool focused);
    void paintTuningStats(QPainter& p, const QRect& r);
    void tuningBuyUpgrade(int part);
    void tuningActivateLivery(int idx);
    void openTuning();
    void closeTuning();
    bool m_tuningOpen = false;
    qreal m_tuningTurn = 0.0;  // turntable angle in degrees
    qreal m_tuningHold = 0.0;  // seconds the manual turn holds before the table turns by itself again
    void paintCarRow(QPainter& p, const QRect& area, bool focused);
    void paintEngineRow(QPainter& p, const QRect& area, bool focused);
    void paintGaragePreview(QPainter& p, const QRect& R);
    void setMenuScreen(std::unique_ptr<UiScreen> s, int focus); // focus < 0 keeps the screen's own
    UiStack m_menuUi;
    std::function<void()> m_menuDeferred;
    QSize m_menuBuiltFor;
private:
    std::unique_ptr<UiScreen> buildProfileScreen();
    void renderHome(QPainter& p);
    // Settings (plan G10): a root page with one screen per section, shared by Home and the pause menu.
    std::unique_ptr<UiScreen> buildSettingsRoot();
    std::unique_ptr<UiScreen> buildControlsScreen();
    std::unique_ptr<UiScreen> buildAudioScreen();
    std::unique_ptr<UiScreen> buildGraphicsScreen();
    std::unique_ptr<UiScreen> buildGameplayScreen();
    std::unique_ptr<UiScreen> buildAccessibilityScreen();
    void openPauseSettings();
    int paintUiPage(QPainter& p, UiScreen* top, int topY); // returns the row height it used
    void syncControlsScreen(UiScreen* top);
    QString controlsRowLabel(int actionIndex) const;
    void beginRebind(int actionIndex);
    bool handleRebindKey(QKeyEvent* e);
    KeyBindings m_keys;
    int m_rebindIndex = -1;       // the action waiting for a key, -1 when none
    int m_rebindSwapIndex = -1;   // a conflicting rebindable action waiting for Enter to swap
    int m_rebindSwapKey = 0;
    QString m_rebindNote;
    int m_windowMode = 0;         // 0 windowed, 1 borderless, 2 fullscreen (plan G10, "graphics/windowMode")
    int m_lastWindowedMode = 0;   // the last 0 or 1 mode, which F11 returns to from full screen (plan R6)
    int m_scaleMode = 0;          // pixel-preset scaling: 0 integer fit (default), 1 stretch smooth (plan R4, "graphics/scaleMode")
    int m_frameCapFps = 120;      // loop rate: 120, 60 or 30 fps, i.e. a 8, 16 or 33 ms timer (plan R9, "graphics/frameCap")
    void applyWindowMode(int mode);
    void applyGraphicsFromSettings();
    // Network status (plan G12): a spinner with a label, a timeout with Retry and Back, and the Home badge.
    struct NetCall {
        bool active = false;
        bool failed = false;
        QString label;   // "Joining room APEX-101..."
        QString failure; // plain-language reason shown with Retry and Back
        QElapsedTimer since;
        std::function<void()> start; // runs again on Retry
        std::function<bool()> done; // the call succeeded; empty means "a room was joined"
        // Set for a call that must leave the session open when it times out (hosting, reaching the online server).
        QString timeoutReason;
    };
    NetCall m_net;
    bool m_lastCallFailed = false; // the badge says "last call failed" until a later call connects
    bool m_lastCallOk = false;     // a call has connected at least once this session
    QRect m_netRetryRect, m_netBackRect;
    void beginNetCall(const QString& label, std::function<void()> start, std::function<bool()> done = {},
                      const QString& timeoutReason = {});
    void failNetCall(const QString& reason);
    void retryNetCall();
    void endNetCall();
    void tickNetCall();
    bool handleNetCallClick(const QPoint& pos);
    bool handleNetCallKey(int key);
    void renderNetCall(QPainter& p, const QRect& area);
    static QString plainNetReason(const QString& reason);
public:
    QString networkBadgeText(QColor* color = nullptr) const;
    KeyBindings& keyBindings() { return m_keys; }
    QString rebindNote() const { return m_rebindNote; }
    bool isRebinding() const { return m_rebindIndex >= 0; }
    int windowMode() const { return m_windowMode; }
    int scaleMode() const { return m_scaleMode; }
    int frameCapFps() const { return m_frameCapFps; }
    int frameCapMs() const { return m_loopTimer.interval(); }
    int drawSegments() const { return m_renderer.drawSegments(); }
    int sceneryDensity() const { return m_renderer.sceneryDensity(); }
    bool netCallActive() const { return m_net.active; }
    bool netCallFailed() const { return m_net.failed; }
    // Results screen (plan G6)
    bool m_resultsOpen = false;
    qreal m_cockpitPitch = 0.06; // first-person view tilt, saved in QSettings ("camera/cockpitPitch")
    QElapsedTimer m_pitchRepeat;  // time since the last tilt step, so held PageUp/PageDown repeat slowly
    void nudgeCockpitPitch(qreal delta, bool reset);
    qreal m_hudScale = 1.0;
    bool m_highContrast = false, m_colorBlind = false, m_reducedMotion = false; // Accessibility (plan G15)
    bool m_captionsOn = false;      // sound-cue captions (plan G15, src/ui/Captions.cpp), "access/captions"
    captions::Tracker m_captions;
    void updateCaptions(qreal rawDt);
    void renderCaptions(QPainter& p);
    bool m_windshieldHud = false;        // Settings > Gameplay: the speed hologram on the windshield (plan G8)
    bool m_mph = false, m_postFx = true; // Settings (plan G10), persisted in QSettings
    int m_broadcastOverride = -1; // -1 follow the camera, 0 hide, 1 show (plan G8)
    qreal m_finishedFor = 0, m_resultsT = 0;
    int m_resultsTicks = 0;
    bool promotionEarned() const;
    void updateResults(qreal dt);
    // Race-flow ceremony (plan G6, src/ui/Ceremony.cpp). Presentation only: the simulation still steps in kSimDt units,
    // and slow motion only changes how much real time is fed to the stepper.
    bool m_ceremonyOn = true;     // APEX_CEREMONY=0 turns off the fly-by, slow motion and orbit (splits stay on)
    qreal m_sinceFinish = -1.0;   // real seconds since the finish line was crossed, -1 while racing
    qreal m_timeScale = 1.0;      // presentation time scale for this frame (1 = normal)
    void updateCeremonyClock(qreal rawDt);
    bool slowMotionAllowed() const;
    // Game feel (plan G7, src/ui/Ceremony.cpp and GameWindow.cpp). Every channel is presentation only.
    bool raceLive() const;        // a race is on screen: not the title, not the menus (except the ignition fade), not Home
    void updateJuice(qreal rawDt); // per frame: kerb and boost edges, the FOV kick, the decays and the delayed beep
    void rumble(qreal strength, int ms); // gamepad and wheel force feedback: no-op until G13
    qreal m_kerbFlash = 0.0, m_kerbShake = 0.0; // kerb streak and shake timers (seconds)
    int m_kerbSide = 1;
    bool m_boostOn = false;
    qreal m_pendingBeepLeft = -1.0; // the finish chime's second tone, 160 ms after the first
    qreal m_pendingBeepHz = 1320.0;
    // Overtake, drift and ticker feel (plan G7)
    struct Chime { qreal delay, hz, seconds; };
    QVector<Chime> m_chimes;        // notes still to play: the overtake phrase
    qreal m_overtakeAge = -1.0;     // seconds since the last overtake, -1 when none is showing
    int m_overtakeGained = 0;
    qreal m_driftMeterAlpha = 0.0;  // fades in while drifting
    qreal m_driftBankedAlpha = 0.0; // the banked score stays on the meter while this fades
    int m_driftBankedPoints = 0;
    qreal m_driftSquealShown = 0.0; // the slip-driven tyre sound level handed to the audio
    // Hit-stop (plan G7, A5): a short slow-motion on a heavy collision, offline and never in reduced motion.
    qreal m_hitStopLeft = 0.0, m_hitStopCool = 0.0; // real seconds left in the slow-down, and its cooldown
    bool hitStopAllowed() const;
    // FOV kick (plan G7, A6): the road's lens widens with speed, boost and near misses, eased per frame.
    qreal m_fovShown = 1.0;   // the scale in use this frame (1 = normal lens)
    qreal m_pulseAge = -1.0;  // seconds since the last near miss, -1 when no pulse is running
    // Sector splits (plan G6): three presentation-only splits at finishLineZ * k / 3; the finish is split 3. Times are
    // race time (penalties not added), stored per track, mode, difficulty and car in QSettings, offline only.
    int m_splitNext = 1;                // 1..3 the next split to cross; 4 once the finish is in
    qreal m_splitTimes[3] = {0, 0, 0};  // this run
    qreal m_splitBest[3] = {0, 0, 0};   // stored bests when the race started, 0 = none yet
    bool m_splitBestLoaded = false;
    struct SplitPop {
        QString text;
        int kind = 0;   // 0 no comparison, 1 faster than the best (green), 2 slower (red)
        qreal age = 0;  // real seconds since it appeared
        bool live = false;
    } m_splitPop;
    // Lap races time whole laps instead of sectors, against the stored best lap of the same track, mode, difficulty and car.
    int m_lapsSeen = 0;          // completed laps already shown
    qreal m_lapBest = 0.0;       // the stored best lap when this race started, 0 = none
    bool m_lapBestLoaded = false;
    void checkLapCompleted();
    void chooseLaps(int laps);
    // Announcements (plan G7): one centre banner and a ticker. The engine's lastAnnouncement and the FINAL SECTOR call
    // both go through this queue, so two texts never sit in the centre at once.
    juice::BannerQueue m_banners;
    QString m_seenAnn;                  // the engine's lastAnnouncement on the last frame
    qreal m_seenAnnTimer = 0.0;         // and its timer then
    void syncAnnouncements(qreal rawDt);
    bool splitsLive() const;
    void resetSplits();
    // Pre-race fly-by (plan G6): a crane shot down from behind the grid with the track card. Any key or click skips it.
    bool m_flybyActive = false;
    bool m_flybyEnabled = true;   // QSettings "ceremony/flyby"
    qreal m_flybyT = 0.0;         // real seconds into the fly-by
    qreal m_flybyDur = 0.0;       // its length (reduced motion: the short static card)
    bool flybyAllowed() const;
    void beginFlyby();
    void endFlyby();
    void renderFlybyCard(QPainter& p);
    RasterRenderer::CameraRig cameraRigNow() const;
    void loadSplitBests();
    void checkSplitCrossing(qreal z0, qreal z1, qreal t0);
    void renderCeremonyOverlays(QPainter& p);
    // Achievement pop-ups (plan D15): one card per unlock in the top-right corner, from the engine's Achievement event.
    struct Toast {
        QString name, detail;
        qreal age = 0; // real seconds on screen
    };
    QVector<Toast> m_toasts;
    void renderToasts(QPainter& p);
public:
    RankedOnline* rankedOnline() const { return m_ranked; }
    const ReplayViewer& replayViewer() const { return m_viewer; }
    std::unique_ptr<UiScreen> bestLapsScreenForTest() { return buildBestLapsScreen(); }
    void showReplayViewer() { openReplayViewer(); } // the Home menu's REPLAYS button (plan D7)
    const QualifyingSession& qualifyingSession() const { return m_qualifying; }
    void showTuning() { openTuning(); }             // Garage > TUNING & PAINT (plan D13)
    bool tuningOpen() const { return m_tuningOpen; }
    void setTuningTurn(qreal degrees) { m_tuningTurn = degrees; m_tuningHold = 1e9; } // fixes the turntable (tests)
    void setPreviewCar(int car) { m_previewCarIdx = qBound(0, car, kCarCount - 1); }
    qreal timeScale() const { return m_timeScale; }
    // The engine's event hook (plan E7, G7): audio and game feel react here. Public so tests can send events.
    void onEngineEvent(const EngineEvent& ev);
    int toastCount() const { return int(m_toasts.size()); } // plan D15 (tests)
    qreal fovShown() const { return m_fovShown; }     // the road's FOV scale now (1 = normal) (plan G7)
    qreal kerbFlashShown() const { return m_kerbFlash; }
    qreal hitStopLeft() const { return m_hitStopLeft; } // seconds of hit-stop still to run (plan G7)
    bool ceremonyOn() const { return m_ceremonyOn; }
    int splitsCrossed() const { return m_splitNext - 1; }
    qreal splitTime(int k) const { return (k >= 1 && k <= 3) ? m_splitTimes[k - 1] : 0.0; }
    bool finalSectorBannerShown() const { return m_banners.centreText() == QStringLiteral("FINAL SECTOR"); }
    QString centreBannerText() const { return m_banners.centreText(); } // plan G7 (tests)
    int tickerCount() const { return m_banners.tickerCount(); }
    bool flybyActive() const { return m_flybyActive; }
    QString garageBannerText() const { return m_garageBannerText; } // plan G3 B2 (tests)
    bool garageBannerIsError() const { return m_garageBannerIsError; }
private:
    // Replay viewer and the timed qualifying lap (plan D7, D12). Their code is in ReplayViewer.cpp and QualifyingSession.cpp.
    ReplayViewer m_viewer;
    QualifyingSession m_qualifying;
    std::unique_ptr<UiScreen> buildBestLapsScreen();
    void openReplayViewer();
    void closeReplayViewer();
    void cycleStartStyle();
    void handleQualifyingAction(QualifyingSession::Action a);
    void resultsAction(int action);
    bool handleResultsKey(QKeyEvent* e);
    void renderResultsOverlay(QPainter& p);
    // Pause menu (plan G5)
    bool m_pauseOpen = false;
    int m_pausePage = 0; // 0 menu, 1 controls, 2 settings
    int m_pauseIndex = 0;
    bool pauseStopsTheSimulation() const;
    void openPauseMenu();
    void closePauseMenu();
    void activatePauseItem(int index);
    bool handlePauseKey(QKeyEvent* e);
    bool handlePauseMouse(const QPoint& pos);
    QRect pauseItemRect(int i) const;
    void renderPauseOverlay(QPainter& p);
    bool m_devMode = false;
    bool m_devOverlay = false;
    static bool isDeveloperKey(int key);
    bool m_showTitle = true;
    qreal m_titleTime = 0;
    void renderTitleOverlay(QPainter& p);
    void renderStartLights(QPainter& p);
    void driveAttractMode();
    bool m_showMainMenu = true;
    bool m_isTransitioningToRace = false;
    qreal m_menuOpacity = 1.0;
    qreal m_raceTransitionFlash = 0.0;

    // Menu Tabs: 0 = Race & Circuits, 1 = Garage (Cars & Engines), 2 = Multiplayer Lobby
    int m_menuTab = 0;
    bool m_showMultiplayerTab = false;
    QRect m_soloTabBtn;
    QRect m_garageTabBtn;
    QRect m_mpTabBtn;

    // Garage Preview & Shop Status Banner
    int m_previewCarIdx = 0;
    int m_previewEngineIdx = 0;
    QString m_garageBannerText;
    bool m_garageBannerIsError = false;
    qreal m_garageBannerTimer = 0.0;

    QRect m_resumeBtn;

    QRect m_mpCarButtons[4]; // the four lobby car buttons on screen (a sliding window of the kCarCount cars)
    QRect m_mpTrackButtons[4];
    QRect m_mpLapsButton;
    QRect m_readyBtn;
    QRect m_startMpBtn;
    QRect m_disconnectBtn;
    QRect m_chatBtn; // LAN lobby: type a message

    // Room ID, Password & Cross-LAN / WAN Relay variables
    QString m_hostRoomId = "APEX-101";
    QString m_hostRoomPassword = "1234";
    QString m_joinRoomId = "APEX-101";
    QString m_joinRoomPassword = "1234";
    QString m_lastAuthError;
    qreal m_authErrorTimer = 0.0;

    // Room & WAN UI Rectangles
    QRect m_editNameBtn;
    QRect m_relayServerBtn;
    QRect m_remoteHostBtn;
    QRect m_hostRoomIdBox;
    QRect m_hostRandomIdBtn;
    QRect m_hostPassBox;
    QRect m_createRoomBtn;

    QRect m_joinRoomIdBox;
    QRect m_joinPassBox;
    QRect m_enterRoomBtn;
    QVector<QPair<QRect, QString>> m_discoveredRoomChips;

    // User Account Login & Registration Portal (SQLite Database backed)
    bool m_showAccountModal = true;
    bool m_loginRegisterMode = false; // false = Sign In, true = Create New Account
    int m_loginFocusField = 0;        // 0 = Username, 1 = Password
    bool m_showPasswordPlain = false;
    QString m_loginUsername;
    QString m_loginPassword;
    QString m_loginStatusMsg;
    bool m_loginStatusIsError = false;

    QRect m_accountBadgeRect;
    QRect m_loginSignInTabRect;
    QRect m_loginRegisterTabRect;
    QRect m_loginUserBoxRect;
    QRect m_loginPassBoxRect;
    QRect m_loginShowPassRect;
    QRect m_loginSubmitBtnRect;
    QRect m_registerDirectBtnRect;
    QRect m_loginCloseBtnRect;
    QVector<QPair<QRect, QString>> m_savedUserChips;
};

#endif // GAMEWINDOW_H
