#include "ServerRoomClient.h"
#include "NetworkManager.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace {
constexpr int kMaxLineBytes = 256 * 1024; // a line longer than this is not the server: drop the connection
}

QString ServerRoomClient::stateName(State s) {
    switch (s) {
        case State::Idle: return QStringLiteral("idle");
        case State::Connecting: return QStringLiteral("connecting");
        case State::InRoom: return QStringLiteral("in room");
        case State::Reconnecting: return QStringLiteral("reconnecting");
        case State::Closed: return QStringLiteral("closed");
    }
    return QString();
}

ServerRoomClient::ServerRoomClient(QObject* parent) : QObject(parent) {
    qRegisterMetaType<ServerCountdown>("ServerCountdown");
    qRegisterMetaType<ServerRaceResult>("ServerRaceResult");
    qRegisterMetaType<PeerTelemetry>("PeerTelemetry");
    qRegisterMetaType<ServerRoomClient::State>("ServerRoomClient::State");
    m_clock.start();
    m_resumeTimer.setInterval(kResumeRetryMs);
    connect(&m_resumeTimer, &QTimer::timeout, this, &ServerRoomClient::onResumeTimer);
    m_pingTimer.setInterval(2500);
    connect(&m_pingTimer, &QTimer::timeout, this, &ServerRoomClient::onPingTimer);
}

ServerRoomClient::~ServerRoomClient() {
    closeSocket();
}

void ServerRoomClient::setEndpoint(const QString& hostPort) {
    QString s = hostPort.trimmed();
    if (s.startsWith(QLatin1String("http://"))) s = s.mid(7);
    const int slash = s.indexOf(QLatin1Char('/'));
    if (slash >= 0) s = s.left(slash);
    const int colon = s.lastIndexOf(QLatin1Char(':'));
    quint16 port = 7779;
    if (colon > 0) {
        bool ok = false;
        const int p = s.mid(colon + 1).toInt(&ok);
        if (ok && p > 0 && p < 65536) port = quint16(p);
        s = s.left(colon);
    }
    m_host = s.isEmpty() ? QStringLiteral("127.0.0.1") : s;
    m_port = port;
}

void ServerRoomClient::setState(State s) {
    if (m_state == s) return;
    m_state = s;
    emit stateChanged(s);
}

void ServerRoomClient::resetRoom() {
    m_roster.clear();
    m_myId = -1;
    m_hostId = -1;
    m_readyDeadlineMs = 0;
    m_resumeToken.clear();
}

static_assert(ServerRoomClient::kProtocolVersion == ::kProtocolVersion, "server rooms and LAN must speak the same protocol version");

// ---- opening lines -------------------------------------------------------------------------------------------------
void ServerRoomClient::hostRoom(const QString& roomId, const QString& password, const QString& playerName, int car, int theme, int timeOfDay,
                                const QString& roomName, const QString& mode, int difficulty) {
    closeSocket();
    resetRoom();
    m_leaving = false;
    m_roomId = roomId.trimmed().toUpper();
    m_intent = Intent::Host;
    m_firstLine = QJsonObject{{"type", "HOST_ROOM"}, {"v", kProtocolVersion}, {"roomId", m_roomId}, {"password", password},
                              {"name", playerName}, {"carModel", car}, {"trackTheme", theme}, {"timeOfDay", timeOfDay},
                              {"roomName", roomName}, {"mode", mode}, {"difficulty", difficulty}};
    if (!m_token.isEmpty()) m_firstLine["token"] = m_token;
    setState(State::Connecting);
    openSocket();
}

void ServerRoomClient::joinRoom(const QString& roomId, const QString& password, const QString& playerName, int car, bool spectator) {
    closeSocket();
    resetRoom();
    m_leaving = false;
    m_roomId = roomId.trimmed().toUpper();
    m_intent = Intent::Join;
    m_firstLine = QJsonObject{{"type", "AUTH"}, {"v", kProtocolVersion}, {"roomId", m_roomId}, {"password", password},
                              {"name", playerName}, {"carModel", car}, {"udpPort", 0}, {"spectator", spectator}};
    if (!m_token.isEmpty()) m_firstLine["token"] = m_token;
    setState(State::Connecting);
    openSocket();
}

void ServerRoomClient::leaveRoom() {
    m_leaving = true;
    m_resumeTimer.stop();
    m_pingTimer.stop();
    if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState) {
        sendLine(QJsonObject{{"type", "LEAVE"}});
        m_socket->flush();
    }
    closeSocket();
    resetRoom();
    m_intent = Intent::None;
    setState(State::Idle);
}

// ---- socket --------------------------------------------------------------------------------------------------------
void ServerRoomClient::openSocket() {
    closeSocket();
    m_buffer.clear();
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &ServerRoomClient::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ServerRoomClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ServerRoomClient::onDisconnected);
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) { onSocketError(); });
    m_socket->connectToHost(m_host, m_port);
}

void ServerRoomClient::closeSocket() {
    if (!m_socket) return;
    m_socket->disconnect(this);
    m_socket->abort();
    m_socket->deleteLater();
    m_socket = nullptr;
}

void ServerRoomClient::onConnected() {
    sendLine(m_firstLine);
}

void ServerRoomClient::sendLine(const QJsonObject& obj) {
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) return;
    m_socket->write(QJsonDocument(obj).toJson(QJsonDocument::Compact) + "\n");
}

void ServerRoomClient::onReadyRead() {
    if (!m_socket) return;
    m_buffer += m_socket->readAll();
    if (m_buffer.size() > kMaxLineBytes && !m_buffer.contains('\n')) { // not a line protocol: stop listening
        closeSocket();
        giveUp();
        return;
    }
    int nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(nl).trimmed();
        m_buffer.remove(0, nl + 1);
        if (line.isEmpty()) continue;
        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (doc.isObject()) handleLine(doc.object());
    }
}

void ServerRoomClient::onSocketError() {
    if (m_state == State::Connecting) { // the server is not there
        const QString detail = m_socket ? m_socket->errorString() : QString();
        closeSocket();
        emit authFailed(QStringLiteral("Could not reach the server at %1:%2 (%3)").arg(m_host).arg(m_port).arg(detail), QStringLiteral("unreachable"));
        setState(State::Closed);
    }
    // A failed resume attempt is handled by the resume timer; an established connection ends in onDisconnected.
}

void ServerRoomClient::onDisconnected() {
    if (m_leaving || m_state == State::Closed || m_state == State::Idle) return;
    if (m_state == State::InRoom && !m_resumeToken.isEmpty()) {
        beginResume(); // the server holds the seat for 15 s: come back with the token
        return;
    }
    if (m_state == State::Reconnecting) return; // a retry's socket dropped: the timer tries again
    closeSocket();
    setState(State::Closed);
}

// ---- reconnect (plan M4) -------------------------------------------------------------------------------------------
void ServerRoomClient::beginResume() {
    m_pingTimer.stop();
    closeSocket();
    m_intent = Intent::Resume;
    m_firstLine = QJsonObject{{"type", "RESUME"}, {"v", kProtocolVersion}, {"roomId", m_roomId}, {"resumeToken", m_resumeToken}};
    m_resumeStarted.start();
    setState(State::Reconnecting);
    emit reconnecting(kResumeWindowSeconds);
    openSocket();
    m_resumeTimer.start();
}

void ServerRoomClient::onResumeTimer() {
    if (m_state != State::Reconnecting) {
        m_resumeTimer.stop();
        return;
    }
    const int left = kResumeWindowSeconds - int(m_resumeStarted.elapsed() / 1000);
    if (left <= 0) {
        giveUp();
        return;
    }
    emit reconnecting(left);
    if (!m_socket || m_socket->state() == QAbstractSocket::UnconnectedState) openSocket(); // try again
}

void ServerRoomClient::giveUp() {
    m_resumeTimer.stop();
    m_pingTimer.stop();
    closeSocket();
    const bool wasResuming = m_state == State::Reconnecting;
    resetRoom();
    setState(State::Closed);
    if (wasResuming) emit reconnectFailed();
}

// ---- lines from the server -----------------------------------------------------------------------------------------
void ServerRoomClient::applyWelcome(const QJsonObject& o, bool resumed) {
    m_myId = o.value("peerId").toInt(o.value("assignedId").toInt(-1));
    m_hostId = o.value("host").toInt(m_hostId);
    m_theme = o.value("trackTheme").toInt(o.value("theme").toInt(m_theme));
    m_tod = o.value("timeOfDay").toInt(o.value("tod").toInt(m_tod));
    m_mode = o.value("mode").toString(m_mode);
    if (!resumed || o.contains("resumeToken")) {
        const QString t = o.value("resumeToken").toString();
        if (!t.isEmpty()) m_resumeToken = t;
    }
    m_roster.clear();
    for (const QJsonValue v : o.value("roster").toArray()) {
        const QJsonObject r = v.toObject();
        ServerRosterEntry e;
        e.id = r.value("id").toInt();
        e.name = r.value("name").toString();
        e.car = r.value("car").toInt();
        e.ready = r.value("ready").toBool();
        e.role = r.value("role").toString(QStringLiteral("player"));
        e.connected = r.value("connected").toBool(true);
        m_roster.append(e);
    }
    m_pingTimer.start();
    sendPing();
}

void ServerRoomClient::handleLine(const QJsonObject& o) {
    const QString type = o.value("type").toString();
    auto entry = [this](int id) -> ServerRosterEntry* {
        for (ServerRosterEntry& e : m_roster)
            if (e.id == id) return &e;
        return nullptr;
    };

    if (type == "HOST_OK") {
        m_resumeToken = o.value("resumeToken").toString();
        m_roomId = o.value("roomId").toString(m_roomId);
        m_myId = 0;
        m_hostId = 0;
        // A desktop host gets no WELCOME: the room is just us, with the settings we asked for.
        m_theme = m_firstLine.value("trackTheme").toInt(m_theme);
        m_tod = m_firstLine.value("timeOfDay").toInt(m_tod);
        m_mode = m_firstLine.value("mode").toString(m_mode);
        ServerRosterEntry me;
        me.id = 0;
        me.name = m_firstLine.value("name").toString();
        me.car = m_firstLine.value("carModel").toInt();
        me.ready = true; // the server seats a host as ready
        m_roster = {me};
        m_pingTimer.start();
        sendPing();
        setState(State::InRoom);
        emit hosted(m_roomId);
        emit welcomed();
        emit rosterChanged();
    } else if (type == "WELCOME") {
        applyWelcome(o, false);
        setState(State::InRoom);
        emit welcomed();
        emit rosterChanged();
    } else if (type == "RESUMED") {
        m_resumeTimer.stop();
        applyWelcome(o, true);
        setState(State::InRoom);
        emit reconnected();
        emit rosterChanged();
    } else if (type == "RESUME_FAILED" || type == "AUTH_FAILED") {
        const QString reason = o.value("reason").toString();
        const QString code = o.value("code").toString(type == "RESUME_FAILED" ? QStringLiteral("resume_failed") : QString());
        if (type == "RESUME_FAILED") {
            giveUp();
        } else {
            closeSocket();
            setState(State::Closed);
            emit authFailed(code == "version_mismatch" ? QStringLiteral("Update required: the server runs another protocol version") : reason, code);
        }
    } else if (type == "ROOM_FULL") {
        closeSocket();
        setState(State::Closed);
        emit authFailed(o.value("reason").toString(QStringLiteral("Room is full")), QStringLiteral("room_full"));
    } else if (type == "PEER_JOINED") {
        ServerRosterEntry e;
        e.id = o.value("id").toInt();
        e.name = o.value("name").toString();
        e.car = o.value("car").toInt();
        e.role = o.value("role").toString(QStringLiteral("player"));
        if (ServerRosterEntry* old = entry(e.id)) *old = e;
        else m_roster.append(e);
        emit peerJoined(e.id, e.name);
        emit rosterChanged();
    } else if (type == "PEER_LEFT") {
        const int id = o.value("id").toInt();
        for (int i = 0; i < m_roster.size(); ++i)
            if (m_roster[i].id == id) { m_roster.removeAt(i); break; }
        emit peerLeft(id, o.value("name").toString(), o.value("reason").toString());
        emit rosterChanged();
    } else if (type == "PEER_STATE") {
        const int id = o.value("id").toInt();
        if (ServerRosterEntry* e = entry(id)) e->connected = o.value("connected").toBool(true);
        emit peerState(id, o.value("connected").toBool(true), o.value("graceSeconds").toInt());
        emit rosterChanged();
    } else if (type == "HOST_CHANGED") {
        m_hostId = o.value("id").toInt();
        emit hostChanged(m_hostId);
    } else if (type == "READY") {
        const int id = o.value("id").toInt();
        const bool ready = o.value("ready").toBool();
        if (ServerRosterEntry* e = entry(id)) e->ready = ready;
        emit readyChanged(id, ready);
        emit rosterChanged();
    } else if (type == "READY_CHECK") {
        for (ServerRosterEntry& e : m_roster) e.ready = false; // the server clears every flag
        m_readyDeadlineMs = qint64(o.value("deadline").toDouble());
        emit readyCheckStarted(m_readyDeadlineMs);
        emit rosterChanged();
    } else if (type == "CAR_SYNC") {
        if (ServerRosterEntry* e = entry(o.value("id").toInt())) e->car = o.value("car").toInt();
        emit rosterChanged();
    } else if (type == "TRACK_SYNC") {
        m_theme = o.value("theme").toInt(m_theme);
        m_tod = o.value("tod").toInt(m_tod);
        emit trackChanged(m_theme, m_tod);
    } else if (type == "COUNTDOWN_START") {
        ServerCountdown c;
        c.raceId = o.value("raceId").toString();
        c.seed = quint32(qint64(o.value("seed").toDouble()));
        c.serverTimeMs = qint64(o.value("serverTime").toDouble());
        c.startAtMs = qint64(o.value("startAt").toDouble());
        c.duration = o.value("duration").toDouble(3.5);
        c.theme = o.value("theme").toInt(m_theme);
        c.timeOfDay = o.value("tod").toInt(m_tod);
        c.mode = o.value("mode").toString(m_mode);
        m_readyDeadlineMs = 0;
        emit countdown(c);
    } else if (type == "RACE_REFUSED") {
        emit raceRefused(o.value("reason").toString(), qint64(o.value("deadline").toDouble()));
    } else if (type == "TELEM") {
        PeerTelemetry t;
        t.id = o.value("id").toInt();
        t.z = o.value("z").toDouble();
        t.x = o.value("x").toDouble();
        t.speed = o.value("s").toDouble();
        t.car = o.value("c").toInt();
        t.finished = o.value("fin").toBool();
        t.finishTime = o.value("ft").toDouble();
        t.receivedMs = localMs();
        emit peerTelemetry(t);
    } else if (type == "FINISH") {
        emit finishConfirmed(o.value("id").toInt(), qint64(o.value("timeMs").toDouble()));
    } else if (type == "RACE_RESULT") {
        ServerRaceResult r;
        r.raceId = o.value("raceId").toString();
        r.mode = o.value("mode").toString();
        r.track = o.value("track").toInt();
        for (const QJsonValue v : o.value("results").toArray()) {
            const QJsonObject row = v.toObject();
            ServerResultRow rr;
            rr.id = row.value("id").toInt();
            rr.name = row.value("name").toString();
            rr.position = row.value("position").toInt();
            rr.timeMs = row.value("timeMs").isNull() ? -1 : qint64(row.value("timeMs").toDouble());
            r.rows.append(rr);
        }
        emit raceResult(r);
    } else if (type == "KICKED") {
        const QString reason = o.value("reason").toString(QStringLiteral("kicked"));
        m_leaving = true;
        m_pingTimer.stop();
        closeSocket();
        resetRoom();
        setState(State::Closed);
        emit kicked(reason);
    } else if (type == "CHAT") {
        emit chatReceived(o.value("id").toInt(-1), o.value("sender").toString(), o.value("text").toString());
    } else if (type == "NOTICE" || type == "CHAT_REJECTED") {
        emit notice(o.value("text").toString(o.value("reason").toString(type == "CHAT_REJECTED" ? QStringLiteral("Slow down: chat is rate limited") : QString())));
    } else if (type == "PONG") {
        const qint64 sent = qint64(o.value("t").toDouble(-1));
        const qint64 serverTime = qint64(o.value("serverTime").toDouble());
        if (sent >= 0 && serverTime > 0) {
            const qint64 now = localMs();
            const qint64 rtt = qMax<qint64>(0, now - sent);
            if (m_bestRttMs < 0 || rtt <= m_bestRttMs + 2) { // the least delayed answer is the most trustworthy
                m_bestRttMs = m_bestRttMs < 0 ? rtt : qMin(m_bestRttMs, rtt);
                m_clockOffsetMs = serverTime + rtt / 2 - now;
                emit clockSynced(m_clockOffsetMs, rtt);
            }
        }
    }
}

// ---- calls ---------------------------------------------------------------------------------------------------------
void ServerRoomClient::setReady(bool ready) {
    sendLine(QJsonObject{{"type", "READY"}, {"ready", ready}});
    if (m_myId >= 0) {
        for (ServerRosterEntry& e : m_roster)
            if (e.id == m_myId) e.ready = ready;
    }
}
void ServerRoomClient::startReadyCheck(int timeoutSeconds) { sendLine(QJsonObject{{"type", "READY_CHECK"}, {"timeout", qBound(5, timeoutSeconds, 120)}}); }
void ServerRoomClient::startRace(qreal countdownSeconds) { sendLine(QJsonObject{{"type", "START_RACE"}, {"duration", countdownSeconds}}); }
void ServerRoomClient::kick(int id) { sendLine(QJsonObject{{"type", "KICK"}, {"id", id}}); }
void ServerRoomClient::ban(int id) { sendLine(QJsonObject{{"type", "BAN"}, {"id", id}}); }
void ServerRoomClient::syncTrack(int theme, int timeOfDay) { sendLine(QJsonObject{{"type", "TRACK_SYNC"}, {"trackTheme", theme}, {"timeOfDay", timeOfDay}}); }
void ServerRoomClient::setCar(int car) { sendLine(QJsonObject{{"type", "CAR_SYNC"}, {"car", car}}); }
void ServerRoomClient::sendChat(const QString& text) { sendLine(QJsonObject{{"type", "CHAT"}, {"text", text}}); }
void ServerRoomClient::sendPing() { sendLine(QJsonObject{{"type", "PING"}, {"t", double(localMs())}}); }
void ServerRoomClient::onPingTimer() { if (m_state == State::InRoom) sendPing(); }
void ServerRoomClient::sendTelemetry(qreal z, qreal x, qreal speed, int car, bool finished, qreal finishTime) {
    if (m_state != State::InRoom) return;
    sendLine(QJsonObject{{"type", "TELEM"}, {"id", m_myId}, {"z", z}, {"x", x}, {"s", speed}, {"c", car}, {"fin", finished}, {"ft", finishTime}});
}
