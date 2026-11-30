#include "GameWindow.h"
#include "RankedOnline.h"
#include "GarageStats.h"
#include <QSettings>
#include "FxRandom.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QFont>
#include <QRandomGenerator>
#include <QInputDialog>
#include <QtMath>

// The player picked an infotainment tab by hand: the next race opens on it (QSettings "cockpit/infoTab").
static void rememberInfotainmentTab(GameEngine& engine) {
    const InfotainmentMode mode = engine.getInfotainment().mode;
    engine.setInfotainmentDefault(mode);
    QSettings().setValue("cockpit/infoTab", static_cast<int>(mode));
}

// Keys that only make sense to a developer: renderer debug modes, pixel-size presets, CRT, infotainment shortcuts.
bool GameWindow::isDeveloperKey(int key) {
    switch (key) {
        case Qt::Key_1:
        case Qt::Key_4:
        case Qt::Key_5:
        case Qt::Key_6:
        case Qt::Key_7:
        case Qt::Key_8:
        case Qt::Key_9:
        case Qt::Key_Z:
        case Qt::Key_L:
        case Qt::Key_J:
        case Qt::Key_K:
        case Qt::Key_P:
        case Qt::Key_BracketLeft:
        case Qt::Key_BracketRight:
        case Qt::Key_I:
        case Qt::Key_Tab:
            return true;
        default:
            return false;
    }
}

void GameWindow::keyPressEvent(QKeyEvent* event) {
    if (m_rebindIndex >= 0) { // a Controls row is waiting for a key (plan G10); nothing else sees it
        handleRebindKey(event);
        if (UiScreen* t = m_ui.top()) {
            if (t->title == "CONTROLS") {
                syncControlsScreen(t); // the row shows the new key straight away
            }
        }
        update();
        return;
    }
    if (m_net.failed && handleNetCallKey(event->key())) { // Retry / Back on a failed join (plan G12)
        update();
        return;
    }
    if (m_ranked && m_ranked->overlayActive() && !event->isAutoRepeat() && m_ranked->handleKey(event->key())) { // ranked race: Esc and the result card
        update();
        return;
    }
    if (m_viewer.active()) { // the replay list and playback keys; nothing reaches the car (plan D7)
        if (!event->isAutoRepeat() || event->key() == Qt::Key_Left || event->key() == Qt::Key_Right) {
            m_viewer.handleKey(event->key(), m_engine);
        }
        if (m_viewer.exitRequested()) {
            closeReplayViewer();
        }
        update();
        return;
    }
    if (m_qualifying.state() == QualifyingSession::State::Done) { // the result card: start the race, drive again, or leave (plan D12)
        if (!event->isAutoRepeat()) {
            handleQualifyingAction(m_qualifying.handleKey(event->key()));
        }
        update();
        return;
    }
    if (m_flybyActive) { // any key skips the fly-by, and the key is used up: no throttle, no false start (plan G6)
        if (!event->isAutoRepeat()) {
            endFlyby();
        }
        update();
        return;
    }
    if (m_resultsOpen && handleResultsKey(event)) {
        return;
    }
    noteOnboardingKey(event->key());
    if (m_pauseOpen && handlePauseKey(event)) {
        return;
    }
    if (event->key() == Qt::Key_F12 && m_devMode) { // developer overlay
        m_devOverlay = !m_devOverlay;
        update();
        return;
    }
    if (event->key() == Qt::Key_F11) { // full screen toggle (plan R6): back to the last windowed or borderless mode
        if (!event->isAutoRepeat()) {
            applyWindowMode(m_windowMode == 2 ? m_lastWindowedMode : 2);
        }
        update();
        return;
    }
    if (!m_devMode && !m_showMainMenu && isDeveloperKey(event->key())) {
        return; // not for players; see Settings (plan G10) for the useful ones
    }
    if (m_showTitle) { // any confirm key leaves the title for the main menu (Quick Race is the focused action)
        const int tk = event->key();
        if (tk == Qt::Key_Return || tk == Qt::Key_Enter || tk == Qt::Key_Space) {
            m_showTitle = false;
            m_engine.setInput(InputFrame());
            m_engine.resetPlayer(); // the attract race must not leak into the real one
            m_showMainMenu = true;
            m_menuOpacity = 0.0;
            openHome();
            update();
        }
        return;
    }
    if (m_homeOpen && m_showMainMenu && !m_isTransitioningToRace) {
        m_ui.handleKey(event->key(), event->text());
        update();
        return;
    }
    if (menuUiOn()) { // Race Setup, the garage and the account on the UI kit (plan G3, B1-B3)
        syncMenuScreen(); // the choices show what the game holds now, even before the next paint
        const bool used = m_menuUi.handleKey(event->key(), event->text());
        flushMenuDeferred();
        if (used) {
            update();
            return;
        }
    }
    if (m_showMainMenu && (m_showAccountModal || !m_engine.getProfile().isLoggedIn)) {
        int k = event->key();
        if (k == Qt::Key_Tab || k == Qt::Key_Down || k == Qt::Key_Up) {
            m_loginFocusField = (m_loginFocusField == 0) ? 1 : 0;
            update();
            return;
        }
        if (k == Qt::Key_Return || k == Qt::Key_Enter) {
            submitAccountLoginOrRegister();
            update();
            return;
        }
        if (k == Qt::Key_Escape && m_engine.getProfile().isLoggedIn) {
            m_showAccountModal = false;
            update();
            return;
        }
        if (k == Qt::Key_Backspace) {
            if (m_loginFocusField == 0 && !m_loginUsername.isEmpty()) {
                m_loginUsername.chop(1);
            } else if (m_loginFocusField == 1 && !m_loginPassword.isEmpty()) {
                m_loginPassword.chop(1);
            }
            update();
            return;
        }
        QString txt = event->text();
        if (!txt.isEmpty() && txt[0].isPrint() && k != Qt::Key_Tab && k != Qt::Key_Return && k != Qt::Key_Enter) {
            if (m_loginFocusField == 0 && m_loginUsername.length() < 24) {
                m_loginUsername += txt;
            } else if (m_loginFocusField == 1 && m_loginPassword.length() < 32) {
                m_loginPassword += txt;
            }
            update();
            return;
        }
        return;
    }

    // First-person tilt keys: held keys repeat, so an auto-repeat is accepted only 60 ms after the last step.
    // A fresh press always applies. Handled before the auto-repeat filter below, which drops every other repeat.
    switch (event->key()) {
        case Qt::Key_PageDown: // look down / up, Home resets (saved)
        case Qt::Key_Equal:
        case Qt::Key_Plus:
        case Qt::Key_PageUp:
        case Qt::Key_Minus: {
            if (event->isAutoRepeat() && m_pitchRepeat.isValid() && m_pitchRepeat.elapsed() < 60) {
                return;
            }
            const bool down = event->key() == Qt::Key_PageDown || event->key() == Qt::Key_Equal || event->key() == Qt::Key_Plus;
            m_pitchRepeat.restart();
            nudgeCockpitPitch(down ? +0.03 : -0.03, false);
            return;
        }
        default:
            break;
    }

    if (event->isAutoRepeat()) {
        QWidget::keyPressEvent(event);
        return;
    }

    // Rebound keys: the switch below knows the default keys, so a key now bound to an action is turned into that
    // action's default key, and a default key that was moved away does nothing (plan G10).
    bool movedAway = false;
    const int key = m_keys.canonicalKey(event->key(), &movedAway);
    if (movedAway) {
        return;
    }
    switch (key) {
        case Qt::Key_W:
        case Qt::Key_Up:
            m_keyGas = true;
            m_engine.setThrottle(true);
            break;
        case Qt::Key_S:
        case Qt::Key_Down:
            m_keyBrake = true;
            m_engine.setBrake(true);
            break;
        case Qt::Key_A:
        case Qt::Key_Left:
            m_engine.setSteerLeft(true);
            break;
        case Qt::Key_D:
        case Qt::Key_Right:
            m_engine.setSteerRight(true);
            break;
        case Qt::Key_B:
            m_engine.setLookBack(true);
            break;
        case Qt::Key_Q:
            m_engine.setLookLeft(true);
            break;
        case Qt::Key_E:
            m_engine.setLookRight(true);
            break;
        case Qt::Key_X:
            m_engine.toggleWipers();
            break;
        case Qt::Key_Space:
            m_engine.setHandbrake(true);
            break;
        case Qt::Key_H:
            m_engine.setHorn(true);
            break;
        case Qt::Key_Alt: // nitro: hold with the throttle (rebindable in Settings > Controls)
            m_engine.setNitro(true);
            break;
        case Qt::Key_N:
            m_engine.cycleTimeOfDay();
            NetworkManager::instance().notifyTrackChange(
                static_cast<int>(m_engine.getCurrentTheme()),
                static_cast<int>(m_engine.getTimeOfDay()));
            break;
        case Qt::Key_1:
            m_engine.toggleZBuffer3DMode();
            update();
            break;
        case Qt::Key_2:
            m_engine.toggleAdas();
            update();
            break;
        case Qt::Key_3:
            m_engine.toggleArGuides();
            update();
            break;
        case Qt::Key_4:
            m_engine.cyclePixelSize(1);
            update();
            break;
        case Qt::Key_P:
            m_engine.toggleMusicPlay();
            break;
        case Qt::Key_BracketRight:
            m_engine.nextMusicTrack();
            break;
        case Qt::Key_BracketLeft:
            m_engine.prevMusicTrack();
            break;
        case Qt::Key_I:
            m_engine.nextWebPage();
            break;
        case Qt::Key_Tab:
            m_engine.cycleInfotainmentMode();
            rememberInfotainmentTab(m_engine);
            break;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (m_showMainMenu && !m_isTransitioningToRace) {
                startTransitionToRace(false);
                update();
            }
            break;
        case Qt::Key_M:
        case Qt::Key_T:
        case Qt::Key_Escape:
            if (event->key() == Qt::Key_Escape && !m_showMainMenu && !m_isTransitioningToRace) {
                openPauseMenu(); // Esc during a race pauses; M / T still open the full menu
                break;
            }
            if (m_showMainMenu && !m_isTransitioningToRace) {
                startTransitionToRace(false);
            } else {
                m_isTransitioningToRace = false;
                m_showMainMenu = true;
            }
            update();
            break;
        case Qt::Key_O:
            showMenuTab(2);
            m_isTransitioningToRace = false;
            m_showMainMenu = true;
            update();
            break;
        case Qt::Key_F8: // mute / unmute all sound (M is taken by the menu)
            m_audio.toggleMute();
            break;
        case Qt::Key_F5:
            NetworkManager::instance().sendChat("Nice driving!");
            break;
        case Qt::Key_F6:
            NetworkManager::instance().sendChat("Eat my dust!");
            break;
        case Qt::Key_F7:
            NetworkManager::instance().sendChat("See you at the finish line!");
            break;
        case Qt::Key_Home:
            nudgeCockpitPitch(0.0, true);
            break;
        case Qt::Key_U: { // broadcast panels: standings tower and track map
            const bool shown = m_broadcastOverride >= 0 ? m_broadcastOverride == 1 : m_engine.getPlayer().thirdPersonView;
            m_broadcastOverride = shown ? 0 : 1;
            update();
            break;
        }
        case Qt::Key_C:
        case Qt::Key_V:
            m_broadcastOverride = -1; // each camera starts from its own default layout
            m_engine.toggleCameraView();
            update();
            break;
        case Qt::Key_G:
            m_engine.toggleAdas();
            update();
            break;
        case Qt::Key_F:
            m_engine.toggleArGuides();
            update();
            break;
        case Qt::Key_Z:
        case Qt::Key_L:
            m_engine.toggleZBuffer3DMode();
            update();
            break;
        case Qt::Key_J:
            m_engine.cyclePixelSize(1);
            update();
            break;
        case Qt::Key_K:
            m_engine.toggleCrtScanlines();
            update();
            break;
        case Qt::Key_5:
            m_engine.setPixelSizePreset(0);
            update();
            break;
        case Qt::Key_6:
            m_engine.setPixelSizePreset(1);
            update();
            break;
        case Qt::Key_7:
            m_engine.setPixelSizePreset(2);
            update();
            break;
        case Qt::Key_8:
            m_engine.setPixelSizePreset(3);
            update();
            break;
        case Qt::Key_9:
            m_engine.setPixelSizePreset(4);
            update();
            break;
        case Qt::Key_Y:
            m_engine.fieldRepair();
            update();
            break;
        case Qt::Key_F1:
            handleCarSelectionOrPurchase(0);
            break;
        case Qt::Key_F2:
            handleCarSelectionOrPurchase(1);
            break;
        case Qt::Key_F3:
            handleCarSelectionOrPurchase(2);
            break;
        case Qt::Key_F4:
            handleCarSelectionOrPurchase(3);
            break;
        case Qt::Key_R:
            if (NetworkManager::instance().isConnected()) {
                networkRematch();
            } else {
                m_engine.beginStartSequence(); // offline restart runs the lights again
            }
            break;
        default:
            QWidget::keyPressEvent(event);
            break;
    }
}

void GameWindow::keyReleaseEvent(QKeyEvent* event) {
    if (event->isAutoRepeat()) {
        QWidget::keyReleaseEvent(event);
        return;
    }

    bool movedAway = false;
    const int key = m_keys.canonicalKey(event->key(), &movedAway);
    if (movedAway) {
        return;
    }
    switch (key) {
        case Qt::Key_W:
        case Qt::Key_Up:
            m_keyGas = false;
            m_engine.setThrottle(m_mouseGas);
            break;
        case Qt::Key_S:
        case Qt::Key_Down:
            m_keyBrake = false;
            m_engine.setBrake(m_mouseBrake);
            break;
        case Qt::Key_A:
        case Qt::Key_Left:
            m_engine.setSteerLeft(false);
            break;
        case Qt::Key_D:
        case Qt::Key_Right:
            m_engine.setSteerRight(false);
            break;
        case Qt::Key_B:
            m_engine.setLookBack(false);
            break;
        case Qt::Key_Q:
            m_engine.setLookLeft(false);
            break;
        case Qt::Key_E:
            m_engine.setLookRight(false);
            break;
        case Qt::Key_Space:
            m_engine.setHandbrake(false);
            break;
        case Qt::Key_H:
            m_engine.setHorn(false);
            break;
        case Qt::Key_Alt:
            m_engine.setNitro(false);
            break;
        default:
            QWidget::keyReleaseEvent(event);
            break;
    }
}

void GameWindow::focusOutEvent(QFocusEvent* event) {
    Q_UNUSED(event);
    endFlyby(); // losing focus ends the fly-by first, then pauses as usual
    if (!m_showMainMenu && !m_showTitle && !m_pauseOpen && !m_isTransitioningToRace) {
        openPauseMenu(); // losing focus pauses
    }
    m_keyGas = false;
    m_keyBrake = false;
    m_mouseGas = false;
    m_mouseBrake = false;
    m_engine.setThrottle(false);
    m_engine.setBrake(false);
    m_engine.setSteerLeft(false);
    m_engine.setSteerRight(false);
    m_engine.setHandbrake(false);
    m_engine.setNitro(false);
    m_engine.setLookBack(false);
    m_engine.setLookLeft(false);
    m_engine.setLookRight(false);
    m_engine.setHorn(false);
    QWidget::focusOutEvent(event);
}

void GameWindow::mousePressEvent(QMouseEvent* event) {
    if (m_flybyActive) { // a click skips the fly-by too (plan G6)
        endFlyby();
        update();
        return;
    }
    if (m_pauseOpen) {
        handlePauseMouse(event->pos());
        return;
    }
    if (m_showTitle) {
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        keyPressEvent(&enter);
        return;
    }
    QPoint pos = event->pos();
    m_mousePos = pos;
    if (handleNetCallClick(pos)) { // Retry / Back on a failed join (plan G12)
        update();
        return;
    }

    if (m_homeOpen && m_showMainMenu && !m_isTransitioningToRace) {
        m_ui.mousePress(pos);
        update();
        return;
    }
    if (menuUiOn() && !m_accountBadgeRect.contains(pos)) { // the account badge still opens the account overlay
        syncMenuScreen();
        m_menuUi.mousePress(pos);
        flushMenuDeferred();
        update();
        return;
    }
    if (m_showMainMenu && !m_isTransitioningToRace) {
        // If Account Login / Register Modal is active, handle its interactions exclusively
        if (m_showAccountModal || !m_engine.getProfile().isLoggedIn) {
            if (m_loginSignInTabRect.contains(pos)) {
                m_loginRegisterMode = false;
                m_loginStatusMsg.clear();
                update();
                return;
            }
            if (m_loginRegisterTabRect.contains(pos)) {
                m_loginRegisterMode = true;
                m_loginStatusMsg.clear();
                update();
                return;
            }
            if (m_loginUserBoxRect.contains(pos)) {
                m_loginFocusField = 0;
                bool ok = false;
                QString text = QInputDialog::getText(
                    this,
                    m_loginRegisterMode ? "Create Account - Username" : "Sign In - Username",
                    "Enter Driver Account Username:",
                    QLineEdit::Normal,
                    m_loginUsername,
                    &ok);
                if (ok) {
                    m_loginUsername = text.trimmed();
                    m_loginFocusField = 1;
                }
                update();
                return;
            }
            if (m_loginPassBoxRect.contains(pos)) {
                m_loginFocusField = 1;
                bool ok = false;
                QString text = QInputDialog::getText(
                    this,
                    m_loginRegisterMode ? "Create Account - Password" : "Sign In - Password",
                    "Enter Account Password (min 4 chars):",
                    m_showPasswordPlain ? QLineEdit::Normal : QLineEdit::Password,
                    m_loginPassword,
                    &ok);
                if (ok) {
                    m_loginPassword = text;
                }
                update();
                return;
            }
            if (m_loginShowPassRect.contains(pos)) {
                m_showPasswordPlain = !m_showPasswordPlain;
                update();
                return;
            }
            if (m_loginSubmitBtnRect.contains(pos)) {
                m_loginRegisterMode = false;
                submitAccountLoginOrRegister();
                update();
                return;
            }
            if (m_registerDirectBtnRect.contains(pos)) {
                m_loginRegisterMode = true;
                submitAccountLoginOrRegister();
                update();
                return;
            }
            if (m_engine.getProfile().isLoggedIn && m_loginCloseBtnRect.contains(pos)) {
                m_showAccountModal = false;
                update();
                return;
            }
            for (const auto& chip : m_savedUserChips) {
                if (chip.first.contains(pos)) {
                    m_loginUsername = chip.second;
                    m_loginPassword.clear();
                    m_loginRegisterMode = false;
                    m_loginFocusField = 1;
                    m_loginStatusMsg = QString("Selected account '%1'. Enter password to sign in.").arg(chip.second);
                    m_loginStatusIsError = false;
                    update();
                    return;
                }
            }
            return;
        }

        // Top-Left Driver Account Badge click -> Open Switch Account / Logout Portal
        if (m_accountBadgeRect.contains(pos)) {
            m_showAccountModal = true;
            m_loginPassword.clear();
            m_loginStatusMsg = QString("Currently signed in as '%1'. Sign into another account or create a new one.")
                                   .arg(m_engine.getProfile().username);
            m_loginStatusIsError = false;
            update();
            return;
        }

        if (m_soloTabBtn.contains(pos)) {
            showMenuTab(0);
            update();
            return;
        }
        if (m_garageTabBtn.contains(pos)) {
            showMenuTab(1);
            m_previewCarIdx = m_engine.getPlayer().selectedCar;
            m_previewEngineIdx = m_engine.getPlayer().selectedEngine;
            update();
            return;
        }
        if (m_mpTabBtn.contains(pos)) {
            showMenuTab(2);
            update();
            return;
        }

        if (m_showMultiplayerTab || m_menuTab == 2) {
            NetworkManager& net = NetworkManager::instance();

            if (m_editNameBtn.contains(pos)) {
                bool ok = false;
                QString text = QInputDialog::getText(this, "Driver Callsign", "Enter your Driver Callsign:", QLineEdit::Normal, net.getLocalPlayerName(), &ok);
                if (ok && !text.trimmed().isEmpty()) {
                    net.setLocalPlayerName(text.trimmed());
                    m_engine.getProfileMutable().driverName = text.trimmed();
                    m_engine.getProfileMutable().save();
                    update();
                }
                return;
            }

            if (m_relayServerBtn.contains(pos)) {
                bool ok = false;
                QString curRelay = net.getRelayServerEndpoint().isEmpty() ? "127.0.0.1:7779" : net.getRelayServerEndpoint();
                QString text = QInputDialog::getText(
                    this,
                    "Cloud / Cross-LAN Relay Server",
                    "Enter Relay Server host:port to connect across any two LANs (or leave blank for LAN-only):",
                    QLineEdit::Normal,
                    curRelay,
                    &ok);
                if (ok) {
                    net.setRelayServerEndpoint(text.trimmed());
                    m_engine.getProfileMutable().relayServer = net.getRelayServerEndpoint();
                    m_engine.getProfileMutable().save();
                    if (net.getRelayServerEndpoint().isEmpty()) {
                        endNetCall();
                    } else {
                        beginNetCall(
                            "Reaching the online server...", [] { NetworkManager::instance().retryRelay(); },
                            [] { return NetworkManager::instance().isRelayConnected(); },
                            "No online server answered at that address. Check it, and that the server is running.");
                    }
                    update();
                }
                return;
            }

            if (m_remoteHostBtn.contains(pos)) {
                bool ok = false;
                QString text = QInputDialog::getText(
                    this,
                    "Direct Remote Host IP / Domain",
                    "Enter Remote Host IP:port or Tunnel (e.g. 203.0.113.5:7777 or AUTO):",
                    QLineEdit::Normal,
                    net.getRemoteHostEndpoint(),
                    &ok);
                if (ok) {
                    net.setRemoteHostEndpoint(text.trimmed().isEmpty() ? "AUTO" : text.trimmed());
                    update();
                }
                return;
            }

            // Multiplayer Lobby Supercar Selector (respects unlocked cars)
            const int firstCar = garage::carWindowFirst(m_engine.getPlayer().selectedCar, 4);
            for (int k = 0; k < 4; ++k) {
                if (m_mpCarButtons[k].contains(pos)) {
                    handleCarSelectionOrPurchase(kCarDisplayOrder[firstCar + k]);
                    return;
                }
            }

            // Multiplayer Lobby Circuit Selector (available pre-connection or to Host)
            for (int t = 0; t < 4; ++t) {
                if (m_mpTrackButtons[t].contains(pos)) {
                    if (!net.isConnected() || net.isHost()) {
                        selectTrack(static_cast<TrackTheme>(t));
                        update();
                    }
                    return;
                }
            }

            if (m_mpLapsButton.contains(pos)) {
                if (!net.isConnected() || net.isHost()) {
                    chooseLaps(m_engine.laps() % kMaxLaps + 1);
                    update();
                }
                return;
            }

            if (!net.isConnected()) {
                if (m_hostRoomIdBox.contains(pos)) {
                    bool ok = false;
                    QString text = QInputDialog::getText(this, "Room ID", "Enter Room ID:", QLineEdit::Normal, m_hostRoomId, &ok);
                    if (ok && !text.trimmed().isEmpty()) {
                        m_hostRoomId = text.trimmed().toUpper();
                        update();
                    }
                    return;
                }
                if (m_hostRandomIdBtn.contains(pos)) {
                    static const QString prefixes[] = {"APEX", "TURBO", "VORTEX", "DRIFT", "NITRO", "CYBER", "HYPER", "MACH"};
                    int pfx = fxRng().generate() % 8;
                    int num = fxRng().bounded(100, 999);
                    m_hostRoomId = QString("%1-%2").arg(prefixes[pfx]).arg(num);
                    update();
                    return;
                }
                if (m_hostPassBox.contains(pos)) {
                    bool ok = false;
                    QString text = QInputDialog::getText(this, "Room Password", "Enter Room Password (leave blank for open room):", QLineEdit::Normal, m_hostRoomPassword, &ok);
                    if (ok) {
                        m_hostRoomPassword = text.trimmed();
                        update();
                    }
                    return;
                }
                if (m_createRoomBtn.contains(pos)) {
                    m_lastAuthError.clear();
                    net.notifyCarChange(m_engine.getPlayer().selectedCar);
                    net.notifyTrackChange(
                        static_cast<int>(m_engine.getCurrentTheme()),
                        static_cast<int>(m_engine.getTimeOfDay()));
                    beginNetCall(
                        QString("Opening room %1...").arg(m_hostRoomId),
                        [this] {
                            NetworkManager& n = NetworkManager::instance();
                            if (n.isHost() && n.getRoomId() == m_hostRoomId.trimmed().toUpper()) {
                                n.retryRelay(); // the room is already open: only the online server is missing
                            } else if (!n.startHostRoom(m_hostRoomId, m_hostRoomPassword, 7777, 7778)) {
                                m_net.active = false;
                                m_net.failed = true;
                                m_net.failure = "Could not open the room. Another game on this computer may be using port 7777 or 7778.";
                            }
                        },
                        [] {
                            const NetworkManager& n = NetworkManager::instance();
                            return n.isHost() && (n.getRelayServerEndpoint().isEmpty() || n.isRelayHostLinked());
                        },
                        "The online server did not answer. The room is open on the local network only.");
                    tickNetCall(); // a LAN-only room is open at once
                    update();
                    return;
                }
                for (const auto& chip : m_discoveredRoomChips) {
                    if (chip.first.contains(pos)) {
                        m_joinRoomId = chip.second;
                        update();
                        return;
                    }
                }
                if (m_joinRoomIdBox.contains(pos)) {
                    bool ok = false;
                    QString text = QInputDialog::getText(this, "Room ID to Join", "Enter Room ID to join:", QLineEdit::Normal, m_joinRoomId, &ok);
                    if (ok && !text.trimmed().isEmpty()) {
                        m_joinRoomId = text.trimmed().toUpper();
                        update();
                    }
                    return;
                }
                if (m_joinPassBox.contains(pos)) {
                    bool ok = false;
                    QString text = QInputDialog::getText(this, "Room Password", "Enter Room Password:", QLineEdit::Password, m_joinRoomPassword, &ok);
                    if (ok) {
                        m_joinRoomPassword = text.trimmed();
                        update();
                    }
                    return;
                }
                if (m_enterRoomBtn.contains(pos)) {
                    m_lastAuthError.clear();
                    net.notifyCarChange(m_engine.getPlayer().selectedCar);
                    // The spinner, the 10 s timeout and Retry / Back are in NetStatus.cpp (plan G12).
                    beginNetCall(QString("Joining room %1...").arg(m_joinRoomId), [this] {
                        NetworkManager::instance().joinRoom(m_joinRoomId, m_joinRoomPassword);
                    });
                    update();
                    return;
                }
            } else {
                if (m_readyBtn.contains(pos)) {
                    net.setReady(!net.isLocalReady());
                    update();
                    return;
                }
                if (m_startMpBtn.contains(pos)) {
                    if (net.isHost()) {
                        startNetworkRace();
                    }
                    update();
                    return;
                }
                if (m_chatBtn.contains(pos)) {
                    bool ok = false;
                    const QString text = QInputDialog::getText(this, "Chat", QString("Message to the room (up to %1 characters):").arg(kChatMaxChars),
                                                               QLineEdit::Normal, QString(), &ok);
                    if (ok) {
                        net.sendChat(text);
                        update();
                    }
                    return;
                }
                if (m_disconnectBtn.contains(pos)) {
                    net.disconnectSession();
                    m_engine.clearAllRemotePlayers();
                    update();
                    return;
                }
            }
            if (m_resumeBtn.contains(pos)) {
                startTransitionToRace(false);
                update();
                return;
            }
            return;
        }

        return; // the menu screens took the click above
    }

    int w = width();
    int h = height();
    const PlayerCar& player = m_engine.getPlayer();

    // Finish Line Scoreboard Action Button Click
    if (player.raceFinished) {
        int bw = qMin(660, w - 40);
        int bh = 408;
        int bx = (w - bw) / 2;
        int by = (h - bh) / 2 - 10;
        QRect footRect(bx + 14, by + bh - 38, bw - 28, 26);
        if (footRect.contains(pos)) {
            if (NetworkManager::instance().isConnected()) {
                networkRematch();
            } else {
                m_engine.resetPlayer();
            }
            update();
            return;
        }
    }

    // Touchscreen Dashboard Center Console Interaction (Web browser, Music player, GPS radar)
    int pitchOffset = qRound(player.pitchG * 90.0);
    int rollOffset = qRound(player.rollG * 60.0);
    int vibX = (player.vibration > 0) ? (fxRng().generate() % 5 - 2) : 0;
    int vibY = (player.vibration > 0) ? (fxRng().generate() % 5 - 2) : 0;
    int dashX = rollOffset + vibX;
    int dashY = pitchOffset + vibY;
    qreal scaleX = w / 1280.0;
    qreal scaleY = h / 720.0;
    int sx = dashX + qRound(615 * scaleX);
    int sy = dashY + qRound(505 * scaleY);
    int sw = qRound(355 * scaleX);
    int sh = qRound(175 * scaleY);
    QRect screenRect(sx, sy, sw, sh);

    // Top HUD Camera View Switch Button
    QRect camSwitchBtn(276, 30, 180, 16); // the camera pill in the top bar's last row (RasterRenderer::renderHUD)
    if (camSwitchBtn.contains(pos)) {
        m_engine.toggleCameraView();
        update();
        return;
    }

    // Top-Center Interactive Feature Pills: [1] 3D MESH, [2] ADAS, [3] AR GAP, [4] PIXEL
    {
        int btnW = 132, btnH = 22, btnGap = 8;
        int totalW = 4 * btnW + 3 * btnGap;
        int startX = (w / 2) - totalW / 2;
        int btnY = 114; // under the rear-view mirror, matching RasterRenderer::renderHUD
        for (int i = 0; i < 4; ++i) {
            QRect r(startX + i * (btnW + btnGap), btnY, btnW, btnH);
            if (r.contains(pos)) {
                if (!m_devMode && (i == 0 || i == 3)) {
                    break; // developer toggles are hidden for players
                }
                if (i == 0) {
                    m_engine.toggleZBuffer3DMode();
                } else if (i == 1) {
                    m_engine.toggleAdas();
                } else if (i == 2) {
                    m_engine.toggleArGuides();
                } else if (i == 3) {
                    m_engine.cyclePixelSize(1);
                }
                update();
                return;
            }
        }
    }

    if (!m_engine.isThirdPersonView() && screenRect.contains(pos)) {
        int contentY = sy + 24;

        // 1. Top Mode Tabs: [WEB] [MUSIC] [GPS] [CAR]
        if (pos.y() >= sy && pos.y() < contentY) {
            int tabW = sw / 4;
            int tabIdx = (pos.x() - sx) / tabW;
            if (tabIdx >= 0 && tabIdx < 4) {
                m_engine.setInfotainmentMode(static_cast<InfotainmentMode>(tabIdx));
                rememberInfotainmentTab(m_engine);
                update();
                return;
            }
        }

        const InfotainmentState& info = m_engine.getInfotainment();

        // 2. Mode: WEB BROWSER
        if (info.mode == INFO_MODE_WEB) {
            QRect urlBar(sx + 4, contentY + 2, sw - 8, 19);
            if (urlBar.contains(pos)) {
                m_engine.nextWebPage();
                update();
                return;
            }

            int catY = contentY + 24;
            int pillW = (sw - 18) / 4;
            for (int c = 0; c < 4; ++c) {
                int px = sx + 4 + c * (pillW + 3);
                QRect pRect(px, catY, pillW, 16);
                if (pRect.contains(pos)) {
                    m_engine.setWebPage(c);
                    update();
                    return;
                }
            }

            int pageY = catY + 19;
            int pageH = sh - (pageY - sy) - 4;
            QRect pageRect(sx + 4, pageY, sw - 8, pageH);
            if (pageRect.contains(pos)) {
                m_engine.nextWebPage();
                update();
                return;
            }
        }
        // 3. Mode: MUSIC PLAYER
        else if (info.mode == INFO_MODE_MUSIC) {
            int scrubY = contentY + 84;
            int btnW = 55;
            int btnH = 18;
            int btnY = scrubY + 18;
            int btnStartX = (sw - (3 * btnW + 2 * 10)) / 2 + sx;

            QRect prevBtn(btnStartX, btnY, btnW, btnH);
            QRect playBtn(btnStartX + btnW + 10, btnY, btnW, btnH);
            QRect nextBtn(btnStartX + 2 * (btnW + 10), btnY, btnW, btnH);
            QRect artRect(sx + 10, contentY + 8, 52, 52);

            if (prevBtn.contains(pos)) {
                m_engine.prevMusicTrack();
                update();
                return;
            }
            if (playBtn.contains(pos) || artRect.contains(pos)) {
                m_engine.toggleMusicPlay();
                update();
                return;
            }
            if (nextBtn.contains(pos)) {
                m_engine.nextMusicTrack();
                update();
                return;
            }

            int scrubW = sw - 24;
            QRect scrubHit(sx + 12, scrubY - 4, scrubW, 16);
            if (scrubHit.contains(pos)) {
                qreal frac = (qreal)(pos.x() - (sx + 12)) / scrubW;
                m_engine.seekMusic(frac);
                update();
                return;
            }
        }
        // 4. GPS / CAR mode
        else {
            m_engine.cycleInfotainmentMode();
            rememberInfotainmentTab(m_engine);
            update();
            return;
        }
    }

    // 5. Sport Racing Pedals & Mouse Throttle / Brake Select
    m_brakePedalRect = QRect(w - 215, h - 110, 85, 82);
    m_gasPedalRect = QRect(w - 115, h - 122, 75, 96);

    if (m_gasPedalRect.contains(pos) || event->button() == Qt::LeftButton) {
        m_mouseGas = true;
        m_engine.setThrottle(true);
        update();
        return;
    }
    if (m_brakePedalRect.contains(pos) || event->button() == Qt::RightButton) {
        m_mouseBrake = true;
        m_engine.setBrake(true);
        update();
        return;
    }

    QWidget::mousePressEvent(event);
}

void GameWindow::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_mouseGas = false;
        m_engine.setThrottle(m_keyGas);
        update();
    }
    if (event->button() == Qt::RightButton) {
        m_mouseBrake = false;
        m_engine.setBrake(m_keyBrake);
        update();
    }
    QWidget::mouseReleaseEvent(event);
}

void GameWindow::mouseMoveEvent(QMouseEvent* event) {
    m_mousePos = event->pos();
    if (m_homeOpen) {
        m_ui.mouseMove(m_mousePos);
    }
    if (menuUiOn()) {
        m_menuUi.mouseMove(m_mousePos);
    }
    if (!m_showMainMenu) {
        int w = width();
        int h = height();
        m_brakePedalRect = QRect(w - 215, h - 110, 85, 82);
        m_gasPedalRect = QRect(w - 115, h - 122, 75, 96);

        if (event->buttons() & Qt::LeftButton) {
            if (!m_mouseGas) {
                m_mouseGas = true;
                m_engine.setThrottle(true);
                update();
            }
        }
        if (event->buttons() & Qt::RightButton) {
            if (!m_mouseBrake) {
                m_mouseBrake = true;
                m_engine.setBrake(true);
                update();
            }
        }
    } else {
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void GameWindow::nudgeCockpitPitch(qreal delta, bool reset) {
    m_cockpitPitch = reset ? 0.06 : qBound(-0.12, qRound((m_cockpitPitch + delta) * 100.0) / 100.0, 0.27);
    QSettings().setValue("camera/cockpitPitch", m_cockpitPitch);
    PlayerCar& p = m_engine.getPlayerMutable();
    const int steps = qRound((m_cockpitPitch - 0.06) / 0.03);
    QString text = QString::asprintf("COCKPIT TILT %+d / +7", steps);
    if (qAbs(m_cockpitPitch - 0.27) < 1e-9) {
        text += " (MAX)";
    }
    if (qAbs(m_cockpitPitch + 0.12) < 1e-9) {
        text += " (MIN)";
    }
    p.lastAnnouncement = text + "  HOME RESETS";
    p.announcementTimer = 1.2;
    update();
}
