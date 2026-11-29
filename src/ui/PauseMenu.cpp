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
        // A picture of the keyboard: each key is a cap with the action under the letter.
        const int u = qBound(54, width() / 17, 84);
        const int x0 = width() / 2 - 4 * u - 20, y0 = height() / 5;
        auto cap = [&](int gx, int gy, int gw, const QString& key, const QString& what, const QColor& c) {
            const QRect r(x0 + gx * u / 2, y0 + gy * u, gw * u / 2 - 6, u - 6);
            p.setBrush(QColor(c.red() / 4, c.green() / 4, c.blue() / 4, 230));
            p.setPen(QPen(c, 1.8));
            p.drawRoundedRect(r, 8, 8);
            p.setPen(Qt::white);
            p.setFont(QFont("Arial", qMax(11, u / 4), QFont::Bold));
            p.drawText(r.adjusted(0, 4, 0, -r.height() / 2), Qt::AlignCenter, key);
            p.setPen(c.lighter(150));
            p.setFont(QFont("Arial", qMax(8, u / 7), QFont::Bold));
            p.drawText(r.adjusted(2, r.height() / 2 - 4, -2, 0), Qt::AlignHCenter | Qt::AlignTop, what);
        };
        const QColor drive(0, 220, 255), look(255, 200, 70), extra(150, 170, 200);
        cap(2, 0, 2, "W", "GAS", drive);
        cap(0, 1, 2, "A", "LEFT", drive);
        cap(2, 1, 2, "S", "BRAKE", drive);
        cap(4, 1, 2, "D", "RIGHT", drive);
        cap(0, 0, 2, "Q", "LOOK L", look);
        cap(4, 0, 2, "E", "LOOK R", look);
        cap(0, 2, 8, "SPACE", "HANDBRAKE / DRIFT", drive);
        cap(8, 0, 2, "C", "CAMERA", look);
        cap(8, 1, 2, "B", "BACK", look);
        cap(10, 0, 2, "H", "HORN", extra);
        cap(10, 1, 2, "G", "ASSIST", extra);
        cap(12, 0, 2, "F", "LINE", extra);
        cap(12, 1, 2, "Y", "REPAIR", extra);
        cap(8, 2, 2, "U", "PANELS", extra);
        cap(10, 2, 2, "ESC", "PAUSE", extra);
        cap(12, 2, 2, "F8", "MUTE", extra);
        p.setFont(QFont("Arial", 12));
        p.setPen(QColor(210, 222, 240));
        p.drawText(QRect(0, y0 + 3 * u + 10, w, 26), Qt::AlignCenter, "The arrow keys do the same as W A S D.   PAGE UP / PAGE DOWN tilt the cockpit view, HOME resets it.");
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
