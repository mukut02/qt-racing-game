#include "GameWindow.h"
#include <QFont>
#include <QPainter>

// Network status (plan G12). A call that waits on the network shows a spinner with a label. After 10 s with no answer
// it stops and says why, with Retry and Back, instead of a free-text banner. The Home badge is drawn from state only,
// so building or painting the menu never makes a call.

namespace {
constexpr qint64 kNetTimeoutMs = 10000;
}

void GameWindow::beginNetCall(const QString& label, std::function<void()> start, std::function<bool()> done, const QString& timeoutReason) {
    m_net = NetCall();
    m_net.active = true;
    m_net.label = label;
    m_net.start = start;
    m_net.done = done;
    m_net.timeoutReason = timeoutReason;
    m_net.since.start();
    m_netRetryRect = QRect();
    m_netBackRect = QRect();
    if (start) {
        start(); // may fail at once (for example, a bad address); the failure is recorded in that case
    }
}

void GameWindow::failNetCall(const QString& reason) {
    if (!m_net.active) {
        return; // only the call we are waiting for counts; a denied peer on our host does not
    }
    m_net.active = false;
    m_net.failed = true;
    m_net.failure = plainNetReason(reason);
    m_lastCallFailed = true;
}

void GameWindow::endNetCall() {
    m_net = NetCall();
    m_netRetryRect = QRect();
    m_netBackRect = QRect();
}

// Called every frame from the game loop.
void GameWindow::tickNetCall() {
    if (!m_net.active) {
        return;
    }
    if (m_net.done ? m_net.done() : NetworkManager::instance().isConnected()) {
        endNetCall(); // the spinner's job is done
        const NetworkManager& net = NetworkManager::instance();
        if (!net.isHost() || !net.getRelayServerEndpoint().isEmpty()) { // opening a LAN room asks no server anything
            m_lastCallFailed = false;
            m_lastCallOk = true;
        }
        return;
    }
    if (m_net.since.elapsed() >= kNetTimeoutMs) {
        const QString keepOpen = m_net.timeoutReason;
        if (keepOpen.isEmpty()) {
            NetworkManager::instance().disconnectSession(); // stop waiting for the attempt
        }
        m_net.active = false;
        m_net.failed = true;
        m_net.failure = !keepOpen.isEmpty() ? keepOpen : QStringLiteral("No reply from the server after 10 seconds. Check the server address and your connection.");
        m_lastCallFailed = true;
    }
}

QString GameWindow::plainNetReason(const QString& reason) {
    const QString s = reason.toLower();
    if (s.contains("version")) {
        return QStringLiteral("This game and the server run different versions. Update one of them.");
    }
    if (s.contains("passkey") || s.contains("password")) {
        return QStringLiteral("The passkey is wrong for this room.");
    }
    if (s.contains("full")) {
        return QStringLiteral("The room is full.");
    }
    if (s.contains("not found") || s.contains("no room") || s.contains("unknown room")) {
        return QStringLiteral("No room with that ID was found.");
    }
    if (s.contains("refused") || s.contains("unreachable") || s.contains("connect")) {
        return QStringLiteral("No server answered. Check the server address, and that the server is running.");
    }
    if (s.contains("denied")) {
        return QStringLiteral("The room refused this player.");
    }
    return QStringLiteral("The server said: %1").arg(reason);
}

// Draws the spinner or the failure panel in `area` (widget coordinates). Retry and Back rectangles are stored for clicks.
void GameWindow::renderNetCall(QPainter& p, const QRect& area) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (m_net.active) {
        p.setBrush(QColor(16, 48, 72, 235));
        p.setPen(QPen(QColor(0, 220, 255), 1.5));
        p.drawRoundedRect(area, 5, 5);
        // Spinner: a 270 degree arc turning about once a second.
        const QRect ring(area.left() + 12, area.center().y() - 9, 18, 18);
        p.setPen(QPen(QColor(0, 235, 255), 3.0, Qt::SolidLine, Qt::RoundCap));
        const int angle = int((m_net.since.elapsed() / 3) % 360);
        p.drawArc(ring, (90 - angle) * 16, -270 * 16);
        p.setFont(QFont("Arial", 10, QFont::Bold));
        p.setPen(QColor(0, 235, 255));
        p.drawText(area.adjusted(40, 0, -12, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1  (gives up after 10 s)").arg(m_net.label));
    } else if (m_net.failed) {
        p.setBrush(QColor(150, 22, 32, 235));
        p.setPen(QPen(QColor(255, 80, 90), 1.5));
        p.drawRoundedRect(area, 5, 5);
        const int btnW = 84, btnH = 26;
        m_netBackRect = QRect(area.right() - 12 - btnW, area.center().y() - btnH / 2, btnW, btnH);
        m_netRetryRect = QRect(m_netBackRect.left() - 8 - btnW, m_netBackRect.top(), btnW, btnH);
        p.setFont(QFont("Arial", 10, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(QRect(area.left() + 12, area.top(), m_netRetryRect.left() - area.left() - 20, area.height()),
                   Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, m_net.failure);
        for (const auto& pair : {std::make_pair(m_netRetryRect, QString("RETRY")), std::make_pair(m_netBackRect, QString("BACK"))}) {
            p.setBrush(QColor(40, 10, 16));
            p.setPen(QPen(QColor(255, 150, 155), 1.2));
            p.drawRoundedRect(pair.first, 5, 5);
            p.setPen(Qt::white);
            p.drawText(pair.first, Qt::AlignCenter, pair.second);
        }
    }
    p.restore();
}

void GameWindow::retryNetCall() {
    const NetCall again = m_net; // beginNetCall clears m_net
    beginNetCall(again.label, again.start, again.done, again.timeoutReason);
}

// Retry starts the same call again; Back gives up. Returns true when the click was on one of the two.
bool GameWindow::handleNetCallClick(const QPoint& pos) {
    if (!m_net.failed) {
        return false;
    }
    if (m_netRetryRect.contains(pos)) {
        retryNetCall();
        return true;
    }
    if (m_netBackRect.contains(pos)) {
        endNetCall();
        return true;
    }
    return false;
}

// Enter retries and Esc gives up, while the multiplayer tab of the main menu is open.
bool GameWindow::handleNetCallKey(int key) {
    if (!m_net.failed || !(m_showMainMenu && m_menuTab == 2)) {
        return false;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        retryNetCall();
        return true;
    }
    if (key == Qt::Key_Escape) {
        endNetCall();
        return true;
    }
    return false;
}

// The Home badge. From state only: never calls the network.
QString GameWindow::networkBadgeText(QColor* color) const {
    const NetworkManager& net = NetworkManager::instance();
    const bool serverSet = !net.getRelayServerEndpoint().isEmpty() || !net.getRemoteHostEndpoint().isEmpty();
    QString text;
    QColor c;
    if (!serverSet) {
        text = QStringLiteral("OFFLINE: no server set");
        c = QColor(255, 170, 80);
    } else if (m_lastCallFailed) {
        text = QStringLiteral("OFFLINE: last call failed");
        c = QColor(255, 110, 110);
    } else if (m_lastCallOk || net.isConnected()) {
        text = QStringLiteral("ONLINE");
        c = QColor(90, 255, 170);
    } else {
        text = QStringLiteral("NOT CHECKED: server set, no call yet");  // nothing has been asked of the server yet
        c = QColor(200, 206, 218);
    }
    if (color) {
        *color = c;
    }
    return text;
}
