#include "GameWindow.h"
#include <QFont>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>

// Pause menu (plan G5): Esc during a race. Resume / Restart / Controls / Settings / Quit to menu.
// In an online race the simulation keeps running (others are still racing); the menu says so.
namespace {
const char* kPauseItems[] = {"RESUME", "RESTART", "CONTROLS", "SETTINGS", "QUIT TO MENU"};
constexpr int kPauseItemCount = 5;
constexpr int kSettingsRows = 7; // four sliders, mute, speed units, post effects
} // namespace

bool GameWindow::pauseStopsTheSimulation() const {
    return !NetworkManager::instance().isConnected();
}

void GameWindow::openPauseMenu() {
    m_pauseOpen = true;
    m_pausePage = 0;
    m_pauseIndex = 0;
    if (pauseStopsTheSimulation()) m_engine.setPaused(true);
    // Let go of every control so nothing sticks while the menu is up.
    m_keyGas = m_keyBrake = m_mouseGas = m_mouseBrake = false;
    m_engine.setInput(InputFrame());
    update();
}

void GameWindow::closePauseMenu() {
    m_pauseOpen = false;
    m_engine.setPaused(false);
    update();
}

void GameWindow::activatePauseItem(int index) {
    switch (index) {
        case 0:
            closePauseMenu();
            break;
        case 1: // Restart: the same as pressing R
            closePauseMenu();
            if (NetworkManager::instance().isConnected()) {
                m_engine.resetPlayer();
                NetworkManager::instance().resetPeersToStartingGrid(m_engine);
            } else {
                m_engine.beginStartSequence();
            }
            break;
        case 2:
            m_pausePage = 1;
            break;
        case 3:
            m_pausePage = 2;
            break;
        case 4: // Quit to menu
            closePauseMenu();
            m_isTransitioningToRace = false;
            m_showMainMenu = true;
            m_menuOpacity = 1.0;
            openHome();
            break;
    }
    update();
}

// Returns true if the key was handled (the pause menu owns the keyboard while it is open).
bool GameWindow::handlePauseKey(QKeyEvent* e) {
    const int k = e->key();
    if (m_pausePage != 0) { // sub-pages
        if (k == Qt::Key_Escape || k == Qt::Key_Backspace) {
            m_pausePage = 0;
            update();
            return true;
        }
        if (m_pausePage == 2) { // Settings: four volume sliders and mute
            if (k == Qt::Key_Up)
                m_settingsIndex = (m_settingsIndex + kSettingsRows - 1) % kSettingsRows;
            else if (k == Qt::Key_Down)
                m_settingsIndex = (m_settingsIndex + 1) % kSettingsRows;
            else if (k == Qt::Key_Left || k == Qt::Key_Right || k == Qt::Key_Return || k == Qt::Key_Enter) {
                MixerSettings m = m_audio.volumes();
                const qreal d = (k == Qt::Key_Left) ? -0.1 : 0.1;
                switch (m_settingsIndex) {
                    case 0:
                        m.master = qBound(0.0, m.master + d, 1.0);
                        break;
                    case 1:
                        m.music = qBound(0.0, m.music + d, 1.0);
                        break;
                    case 2:
                        m.engine = qBound(0.0, m.engine + d, 1.0);
                        break;
                    case 3:
                        m.sfx = qBound(0.0, m.sfx + d, 1.0);
                        break;
                    case 4:
                        m.muted = !m.muted;
                        break;
                    case 5:
                        m_mph = !m_mph;
                        QSettings().setValue("gameplay/mph", m_mph);
                        break;
                    case 6:
                        m_postFx = !m_postFx;
                        QSettings().setValue("graphics/postfx", m_postFx);
                        break;
                }
                m_audio.setVolumes(m);
            }
            update();
        }
        return true;
    }
    if (k == Qt::Key_Escape) {
        closePauseMenu();
        return true;
    }
    if (k == Qt::Key_Up || k == Qt::Key_W)
        m_pauseIndex = (m_pauseIndex + kPauseItemCount - 1) % kPauseItemCount;
    else if (k == Qt::Key_Down || k == Qt::Key_S)
        m_pauseIndex = (m_pauseIndex + 1) % kPauseItemCount;
    else if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
        activatePauseItem(m_pauseIndex);
        return true;
    }
    update();
    return true;
}

QRect GameWindow::pauseItemRect(int i) const {
    const int w = qMin(420, width() - 40);
    const int h = 46;
    return QRect((width() - w) / 2, height() / 3 + i * (h + 10), w, h);
}

bool GameWindow::handlePauseMouse(const QPoint& pos) {
    if (m_pausePage != 0) {
        m_pausePage = 0;
        update();
        return true;
    }
    for (int i = 0; i < kPauseItemCount; ++i) {
        if (pauseItemRect(i).contains(pos)) {
            m_pauseIndex = i;
            activatePauseItem(i);
            return true;
        }
    }
    return true;
}

void GameWindow::renderPauseOverlay(QPainter& p) {
    p.save();
    p.fillRect(rect(), QColor(3, 6, 14, 200)); // dims the frame
    p.setRenderHint(QPainter::Antialiasing, true);
    const int w = width();
    QFont title("Arial", qMax(20, height() / 20), QFont::Black);
    p.setFont(title);
    p.setPen(Qt::white);
    p.drawText(QRect(0, height() / 8, w, height() / 10), Qt::AlignCenter, m_pausePage == 1 ? "CONTROLS" : (m_pausePage == 2 ? "SETTINGS" : "PAUSED"));

    if (!pauseStopsTheSimulation()) {
        p.setFont(QFont("Arial", 11, QFont::Bold));
        p.setPen(QColor(255, 195, 45));
        p.drawText(QRect(0, height() / 8 + height() / 10, w, 30), Qt::AlignCenter, "ONLINE RACE: the race keeps running while this menu is open");
    }

    if (m_pausePage == 0) {
        QFont f("Arial", 15, QFont::Bold);
        p.setFont(f);
        for (int i = 0; i < kPauseItemCount; ++i) {
            const QRect r = pauseItemRect(i);
            const bool sel = (i == m_pauseIndex);
            p.setBrush(sel ? QColor(0, 200, 235, 70) : QColor(20, 28, 42, 220));
            p.setPen(QPen(sel ? QColor(0, 235, 255) : QColor(70, 86, 110), sel ? 2.0 : 1.2));
            p.drawRoundedRect(r, 8, 8);
            p.setPen(sel ? Qt::white : QColor(190, 205, 225));
            p.drawText(r, Qt::AlignCenter, kPauseItems[i]);
        }
    } else if (m_pausePage == 1) {
        p.setFont(QFont("Arial", 12));
        p.setPen(QColor(210, 222, 240));
        const char* lines[] = {"W / UP        Throttle", "S / DOWN      Brake / reverse", "A D / LEFT RIGHT    Steer", "SPACE         Handbrake (hold while steering to drift)",
                               "C or V        Change camera", "B             Look back", "Q / E         Look left / right", "H             Horn",
                               "G             Steering assist on / off", "F             Racing line on / off", "Y             Field repair", "R             Restart race",
                               "ESC           Pause", "F8            Mute all sound", "ENTER         Confirm in menus"};
        int y = height() / 4 + 20;
        for (const char* l : lines) {
            p.drawText(QRect(width() / 2 - 260, y, 520, 24), Qt::AlignLeft | Qt::AlignVCenter, QString::fromLatin1(l));
            y += 26;
        }
        p.setPen(QColor(140, 160, 185));
        p.drawText(QRect(0, height() - 60, w, 30), Qt::AlignCenter, "ESC to go back");
    } else {
        const MixerSettings& m = m_audio.volumes();
        const char* names[kSettingsRows] = {"MASTER VOLUME", "MUSIC", "ENGINE", "EFFECTS", "MUTE ALL", "SPEED UNITS", "POST EFFECTS"};
        const qreal values[4] = {m.master, m.music, m.engine, m.sfx};
        p.setFont(QFont("Arial", 13, QFont::Bold));
        for (int i = 0; i < kSettingsRows; ++i) {
            const QRect r(width() / 2 - 230, height() / 4 + i * 54, 460, 44);
            const bool sel = (i == m_settingsIndex);
            p.setBrush(sel ? QColor(0, 200, 235, 60) : QColor(20, 28, 42, 220));
            p.setPen(QPen(sel ? QColor(0, 235, 255) : QColor(70, 86, 110), 1.6));
            p.drawRoundedRect(r, 8, 8);
            p.setPen(Qt::white);
            p.drawText(r.adjusted(14, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, names[i]);
            if (i < 4) {
                const QRect bar(r.right() - 190, r.center().y() - 5, 170, 10);
                p.fillRect(bar, QColor(36, 44, 60));
                p.fillRect(QRect(bar.left(), bar.top(), qRound(bar.width() * values[i]), bar.height()), QColor(0, 220, 255));
            } else {
                const QString v = i == 4 ? (m.muted ? "ON" : "OFF") : i == 5 ? (m_mph ? "MPH" : "KM/H") : (m_postFx ? "ON" : "OFF");
                p.drawText(r.adjusted(0, 0, -20, 0), Qt::AlignRight | Qt::AlignVCenter, v);
            }
        }
        p.setPen(QColor(140, 160, 185));
        p.drawText(QRect(0, height() - 60, w, 30), Qt::AlignCenter, "UP / DOWN to choose, LEFT / RIGHT to change, ESC to go back");
    }
    p.restore();
}
