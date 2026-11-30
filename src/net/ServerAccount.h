#ifndef SERVERACCOUNT_H
#define SERVERACCOUNT_H

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QVector>

// The player's account on the multiplayer server, over HTTP on the same port as the relay (plans M5, M7, M8): sign in
// (the session token that makes a race rated and a payout claimable), the public room list, the leaderboard, and the
// claim of a race's payout by its race id. The server decides every number; this class only asks.
struct ServerRoomInfo {
    QString roomId;
    QString name;
    int players = 0, max = 8, spectators = 0;
    int track = 0;
    bool locked = false;    // a race is running: no joining
    bool protectedRoom = false; // needs a password
    QString region;
    qint64 pingMs = -1;     // measured by the client (time to fetch the list), not reported by the server
};

struct LeaderboardRow {
    int rank = 0;
    QString username;
    int rating = 0;
    int rd = 0;
    int races = 0;
    qint64 lapMs = 0; // best-lap boards only
};

class ServerAccount : public QObject {
    Q_OBJECT
public:
    explicit ServerAccount(QObject* parent = nullptr);

    // "host" or "host:port" of the server's relay port (HTTP is served there too); default port 7779.
    void setEndpoint(const QString& hostPort);
    QString baseUrl() const { return m_base; }

    bool signedIn() const { return !m_token.isEmpty(); }
    QString token() const { return m_token; }
    QString username() const { return m_username; }
    int serverCoins() const { return m_coins; }
    int serverRaces() const { return m_races; }
    int serverWins() const { return m_wins; }
    int serverPodiums() const { return m_podiums; }
    quint32 serverOwnedCars() const { return m_ownedCars; }
    quint32 serverOwnedEngines() const { return m_ownedEngines; }

    void signIn(const QString& username, const QString& password);
    void registerAccount(const QString& username, const QString& password);
    void signOut();
    // Claims the payout of a finished server race. The server pays from its own stored result (once); the position
    // and coins in the request are only what an honest client would say. `signedIn()` must be true.
    void claimRace(const QString& raceId, int position);
    // Sends a finished lap for the track's best-lap board (plan M8). The server checks the car and the time, and keeps
    // the fastest per account, track, mode and car. `signedIn()` must be true.
    void submitBestLap(const QString& mode, int track, int car, qint64 lapMs);
    void fetchRooms();
    void fetchLeaderboard(const QString& mode, int track = -1, int page = 1, int pageSize = 20);

signals:
    void signedInOk(const QString& username);
    void signInFailed(const QString& reason);
    void claimed(int coinsGained, int newServerCoins, const QString& raceId);
    void claimFailed(const QString& reason);
    void bestLapSaved(qint64 bestMs);
    void bestLapRefused(const QString& reason);
    void roomsFetched(const QVector<ServerRoomInfo>& rooms);
    void roomsFailed(const QString& reason);
    void leaderboardFetched(const QVector<LeaderboardRow>& rows, int total, bool bestLaps);
    void leaderboardFailed(const QString& reason);

private:
    void post(const QString& path, const QJsonObject& body, std::function<void(int status, const QJsonObject&)> done);
    void applyProfile(const QJsonObject& o);
    void authenticate(const QString& path, const QString& username, const QString& password);

    QNetworkAccessManager m_net;
    QString m_base = QStringLiteral("http://127.0.0.1:7779");
    QString m_token, m_username;
    QString m_password; // kept in memory for this run only, to read the account back after a claim; never stored
    int m_coins = 0, m_races = 0, m_wins = 0, m_podiums = 0;
    quint32 m_ownedCars = 1, m_ownedEngines = 1;
};
Q_DECLARE_METATYPE(QVector<ServerRoomInfo>)
Q_DECLARE_METATYPE(QVector<LeaderboardRow>)

#endif // SERVERACCOUNT_H
