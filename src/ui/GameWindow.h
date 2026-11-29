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

class GameWindow : public QWidget {
    Q_OBJECT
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
    bool isResultsOpen() const { return m_resultsOpen; }
    bool isPauseOpen() const { return m_pauseOpen; }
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
    void renderGarageTab(QPainter& p, int contentX, int contentW, int topY, int h);
    void renderRaceTransitionOverlay(QPainter& p);
    void startTransitionToRace(bool resetPlayerFirst = false);
    void selectTrack(TrackTheme theme);
    void handleCarSelectionOrPurchase(int carIdx);
    void handleEngineSelectionOrPurchase(int engineIdx);
    void submitAccountLoginOrRegister();

    GameEngine m_engine;
    RasterRenderer m_renderer;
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
        const auto* b = t ? dynamic_cast<const UiButton*>(t->focused()) : nullptr;
        return b ? b->label : QString();
    }
private:
    std::unique_ptr<UiScreen> buildSettingsScreen();
    std::unique_ptr<UiScreen> buildProfileScreen();
    void renderHome(QPainter& p);
    // Results screen (plan G6)
    bool m_resultsOpen = false;
    qreal m_cockpitPitch = 0.06; // first-person view tilt, saved in QSettings ("camera/cockpitPitch")
    QElapsedTimer m_pitchRepeat;  // time since the last tilt step, so held PageUp/PageDown repeat slowly
    void nudgeCockpitPitch(qreal delta, bool reset);
    qreal m_hudScale = 1.0;
    bool m_highContrast = false, m_colorBlind = false, m_reducedMotion = false; // Accessibility (plan G15)
    bool m_mph = false, m_postFx = true; // Settings (plan G10), persisted in QSettings
    int m_broadcastOverride = -1; // -1 follow the camera, 0 hide, 1 show (plan G8)
    qreal m_finishedFor = 0, m_resultsT = 0;
    int m_resultsTicks = 0;
    bool promotionEarned() const;
    void updateResults(qreal dt);
    void resultsAction(int action);
    bool handleResultsKey(QKeyEvent* e);
    void renderResultsOverlay(QPainter& p);
    // Pause menu (plan G5)
    bool m_pauseOpen = false;
    int m_pausePage = 0; // 0 menu, 1 controls, 2 settings
    int m_pauseIndex = 0;
    int m_settingsIndex = 0;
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
    QRect m_openGarageQuickBtn;

    // Garage Preview & Shop Status Banner
    int m_previewCarIdx = 0;
    int m_previewEngineIdx = 0;
    QString m_garageBannerText;
    bool m_garageBannerIsError = false;
    qreal m_garageBannerTimer = 0.0;

    QRect m_diffButtons[3];
    QRect m_todButtons[3];
    QRect m_carButtons[4];
    QRect m_garageCarCards[4];
    QRect m_garageEngineCards[5];
    QRect m_trackCards[4];
    QRect m_resumeBtn;
    QRect m_repairBtn;
    QRect m_lightsBtn;

    QRect m_mpCarButtons[4];
    QRect m_mpTrackButtons[4];
    QRect m_readyBtn;
    QRect m_startMpBtn;
    QRect m_disconnectBtn;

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
