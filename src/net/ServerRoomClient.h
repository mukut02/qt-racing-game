#ifndef SERVERROOMCLIENT_H
#define SERVERROOMCLIENT_H

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTcpSocket>
#include <QTimer>
#include <QVector>

// A desktop client in a room that the SERVER runs (plans M4 to M8). It speaks the desktop line protocol to the relay
// port (docs/protocol-additions-m4-m10.md): it can host, join and resume a room, and because the server owns the room
// it picks the seed and the start time, decides the finishing order, pays from its own result and rates the account.
// A dropped connection is resumed within the server's 15 s grace period with the resume token. This class carries no
// game logic: it turns lines into signals and calls into lines, so it can be tested against the real server.
struct ServerRosterEntry {
    int id = 0;
    QString name;
    int car = 0;
    bool ready = false;
    QString role = QStringLiteral("player"); // or "spectator"
    bool connected = true;
};

struct ServerCountdown {
    QString raceId;
    quint32 seed = 0;
    qint64 serverTimeMs = 0; // the server's clock when it sent this
    qint64 startAtMs = 0;    // the server's clock at the green light
    qreal duration = 3.5;
    int theme = 0;
    int timeOfDay = 1;
    QString mode;
};

struct ServerResultRow {
    int id = 0;
    QString name;
    int position = 0;
    qint64 timeMs = -1; // -1 for a car that did not finish
    bool finished() const { return timeMs >= 0; }
};

struct ServerRaceResult {
    QString raceId;
    QString mode;
    int track = 0;
    QVector<ServerResultRow> rows;
    int positionOf(int id) const {
        for (const ServerResultRow& r : rows)
            if (r.id == id) return r.position;
        return 0;
    }
};

struct PeerTelemetry {
    int id = 0;
    qreal z = 0, x = 0, speed = 0;
    int car = 0;
    bool finished = false;
    qreal finishTime = 0;
    qint64 receivedMs = 0; // local monotonic ms
};

class ServerRoomClient : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Connecting, InRoom, Reconnecting, Closed };
    // Seconds the client keeps trying to resume a dropped seat. The server holds it for 15 s; stop a little before.
    static constexpr int kResumeWindowSeconds = 14;
    static constexpr int kResumeRetryMs = 800;
    static constexpr int kProtocolVersion = 2; // must equal NetworkManager.h and the server (checked in the .cpp)

    explicit ServerRoomClient(QObject* parent = nullptr);
    ~ServerRoomClient() override;

    // The relay port of the server (plain TCP, "host" or "host:port", default 7779).
    void setEndpoint(const QString& hostPort);
    // The account's session token (from ServerAccount): needed for ratings, payouts and bans. Guests play unrated.
    void setAccountToken(const QString& token) { m_token = token; }

    void hostRoom(const QString& roomId, const QString& password, const QString& playerName, int car, int theme, int timeOfDay,
                  const QString& roomName = QString(), const QString& mode = QStringLiteral("classic"), int difficulty = 0);
    void joinRoom(const QString& roomId, const QString& password, const QString& playerName, int car, bool spectator = false);
    void leaveRoom();

    // Room controls
    void setReady(bool ready);
    void startReadyCheck(int timeoutSeconds);
    void startRace(qreal countdownSeconds = 3.5);
    void kick(int id);
    void ban(int id);
    void syncTrack(int theme, int timeOfDay);
    void setCar(int car);
    void sendChat(const QString& text);
    void sendTelemetry(qreal z, qreal x, qreal speed, int car, bool finished, qreal finishTime);
    void sendPing();

    // State
    State state() const { return m_state; }
    bool inRoom() const { return m_state == State::InRoom; }
    int myId() const { return m_myId; }
    bool isHost() const { return m_hostId >= 0 && m_hostId == m_myId; }
    int hostId() const { return m_hostId; }
    QString roomId() const { return m_roomId; }
    const QVector<ServerRosterEntry>& roster() const { return m_roster; }
    int theme() const { return m_theme; }
    int timeOfDay() const { return m_tod; }
    QString mode() const { return m_mode; }
    QString resumeToken() const { return m_resumeToken; }
    bool readyCheckActive() const { return m_readyDeadlineMs > 0; }
    qint64 readyDeadlineMs() const { return m_readyDeadlineMs; } // on the server's clock
    // The server's clock now, from the best ping so far. 0 offset until the first answer.
    qint64 serverNowMs() const { return localMs() + m_clockOffsetMs; }
    qint64 clockOffsetMs() const { return m_clockOffsetMs; }
    qint64 pingMs() const { return m_bestRttMs; }
    qint64 localMs() const { return m_clock.isValid() ? m_clock.elapsed() : 0; }
    // Local monotonic ms at which the server's `serverMs` happens: used to start the lights on the shared green.
    qint64 localMsAt(qint64 serverMs) const { return serverMs - m_clockOffsetMs; }
    static QString stateName(State s);
    // Test hooks: cut the connection without leaving (as a network drop would), and corrupt the resume token.
    void simulateConnectionLossForTest() { if (m_socket) m_socket->abort(); onDisconnected(); }
    void setResumeTokenForTest(const QString& t) { m_resumeToken = t; }

signals:
    void stateChanged(ServerRoomClient::State state);
    void hosted(const QString& roomId);
    void welcomed();                          // joined or hosted: the roster and the room settings are known
    void rosterChanged();
    void peerJoined(int id, const QString& name);
    void peerLeft(int id, const QString& name, const QString& reason);
    void peerState(int id, bool connected, int graceSeconds);
    void readyChanged(int id, bool ready);
    void readyCheckStarted(qint64 deadlineServerMs);
    void trackChanged(int theme, int timeOfDay);
    void hostChanged(int id);
    void countdown(const ServerCountdown& c);
    void raceRefused(const QString& reason, qint64 deadlineServerMs);
    void peerTelemetry(const PeerTelemetry& t);
    void finishConfirmed(int id, qint64 timeMs);
    void raceResult(const ServerRaceResult& r);
    void chatReceived(int id, const QString& sender, const QString& text);
    void notice(const QString& text);
    void kicked(const QString& reason);       // kicked or banned: the client has left the room
    void authFailed(const QString& reason, const QString& code);
    void reconnecting(int secondsLeft);
    void reconnected();
    void reconnectFailed();
    void clockSynced(qint64 offsetMs, qint64 rttMs);

private slots:
    void onReadyRead();
    void onDisconnected();
    void onConnected();
    void onSocketError();
    void onResumeTimer();
    void onPingTimer();

private:
    enum class Intent { None, Host, Join, Resume };
    void openSocket();
    void closeSocket();
    void sendLine(const QJsonObject& obj);
    void handleLine(const QJsonObject& obj);
    void applyWelcome(const QJsonObject& o, bool resumed);
    void setState(State s);
    void beginResume();
    void giveUp();
    void resetRoom();

    QString m_host = QStringLiteral("127.0.0.1");
    quint16 m_port = 7779;
    QString m_token;
    QPointer<QTcpSocket> m_socket;
    QByteArray m_buffer;
    State m_state = State::Idle;
    Intent m_intent = Intent::None;
    QJsonObject m_firstLine; // the opening line, re-sent on connect
    QElapsedTimer m_clock;
    QElapsedTimer m_resumeStarted;
    QTimer m_resumeTimer;
    QTimer m_pingTimer;

    QString m_roomId, m_resumeToken, m_mode = QStringLiteral("classic");
    int m_myId = -1, m_hostId = -1, m_theme = 0, m_tod = 1;
    QVector<ServerRosterEntry> m_roster;
    qint64 m_readyDeadlineMs = 0;
    qint64 m_clockOffsetMs = 0;
    qint64 m_bestRttMs = -1;
    bool m_leaving = false;
};
Q_DECLARE_METATYPE(ServerCountdown)
Q_DECLARE_METATYPE(ServerRaceResult)
Q_DECLARE_METATYPE(PeerTelemetry)

#endif // SERVERROOMCLIENT_H
