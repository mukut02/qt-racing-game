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
} // namespace

bool GameWindow::pauseStopsTheSimulation() const {
    return !NetworkManager::instance().isConnected();
}

void GameWindow::openPauseMenu() {
    m_pauseOpen = true;
    m_pausePage = 0;
    m_pauseIndex = 0;
    if (pauseStopsTheSimulation()) {
        m_engine.setPaused(true);
    }
    // Let go of every control so nothing sticks while the menu is up.
    m_keyGas = m_keyBrake = m_mouseGas = m_mouseBrake = false;
    m_engine.setInput(InputFrame());
    update();
}

void GameWindow::closePauseMenu() {
    if (m_pausePage == 2) { // the settings pages live in the UI stack; drop them with the menu
        m_ui = UiStack();
        m_pausePage = 0;
    }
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
            openPauseSettings();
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
    if (m_pausePage == 2) { // Settings: the shared settings pages, Esc goes back one page
        if (m_ui.empty()) {
            m_pausePage = 0;
        } else {
            m_ui.handleKey(k, e->text());
            if (m_ui.empty()) {
                m_pausePage = 0; // Back on the root page returns to the pause menu
            }
        }
        update();
        return true;
    }
    if (m_pausePage != 0) { // Controls: the keyboard picture
        if (k == Qt::Key_Escape || k == Qt::Key_Backspace) {
            m_pausePage = 0;
            update();
            return true;
        }
        update();
        return true;
    }
    if (k == Qt::Key_Escape) {
        closePauseMenu();
        return true;
    }
    if (k == Qt::Key_Up || k == Qt::Key_W) {
        m_pauseIndex = (m_pauseIndex + kPauseItemCount - 1) % kPauseItemCount;
    } else if (k == Qt::Key_Down || k == Qt::Key_S) {
        m_pauseIndex = (m_pauseIndex + 1) % kPauseItemCount;
    } else if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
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
    if (m_pausePage == 2) {
        if (!m_ui.empty()) {
            m_ui.mousePress(pos);
        }
        if (m_ui.empty()) {
            m_pausePage = 0;
        }
        update();
        return true;
    }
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
    const bool settingsPage = m_pausePage == 2 && !m_ui.empty();
    p.drawText(QRect(0, height() / 8, w, height() / 10), Qt::AlignCenter,
               m_pausePage == 1 ? QString("CONTROLS") : (settingsPage ? m_ui.top()->title : QString("PAUSED")));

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
        // Settings: the same pages as on the Home menu (SettingsScreens.cpp).
        if (settingsPage) {
            paintUiPage(p, m_ui.top(), height() / 4);
        }
        p.setFont(QFont("Arial", 11));
        p.setPen(QColor(140, 160, 185));
        p.drawText(QRect(0, height() - 60, w, 30), Qt::AlignCenter, "UP / DOWN to choose, ENTER to open or change, ESC to go back");
    }
    p.restore();
}
