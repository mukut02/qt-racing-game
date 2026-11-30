#include "ServerAccount.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

ServerAccount::ServerAccount(QObject* parent) : QObject(parent) {
    qRegisterMetaType<QVector<ServerRoomInfo>>("QVector<ServerRoomInfo>");
    qRegisterMetaType<QVector<LeaderboardRow>>("QVector<LeaderboardRow>");
}

void ServerAccount::setEndpoint(const QString& hostPort) {
    QString s = hostPort.trimmed();
    if (s.startsWith(QLatin1String("http://"))) s = s.mid(7);
    const int slash = s.indexOf(QLatin1Char('/'));
    if (slash >= 0) s = s.left(slash);
    if (s.isEmpty()) s = QStringLiteral("127.0.0.1");
    if (!s.contains(QLatin1Char(':'))) s += QStringLiteral(":7779");
    m_base = QStringLiteral("http://") + s;
}

void ServerAccount::post(const QString& path, const QJsonObject& body, std::function<void(int, const QJsonObject&)> done) {
    QNetworkRequest req{QUrl(m_base + path)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(8000);
    if (!m_token.isEmpty()) req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    QNetworkReply* reply = m_net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const bool netFail = reply->error() != QNetworkReply::NoError && status == 0;
        reply->deleteLater();
        done(netFail ? 0 : status, obj);
    });
}

void ServerAccount::applyProfile(const QJsonObject& o) {
    m_token = o.value("token").toString(m_token);
    m_username = o.value("username").toString(m_username);
    m_coins = o.value("coins").toInt(m_coins);
    m_races = o.value("races").toInt(m_races);
    m_wins = o.value("wins").toInt(m_wins);
    m_podiums = o.value("podiums").toInt(m_podiums);
    m_ownedCars = quint32(o.value("ownedCars").toDouble(m_ownedCars)) | 1u;
    m_ownedEngines = quint32(o.value("ownedEngines").toDouble(m_ownedEngines)) | 1u;
}

void ServerAccount::authenticate(const QString& path, const QString& username, const QString& password) {
    const QString user = username.trimmed();
    post(path, QJsonObject{{"username", user}, {"password", password}}, [this, user, password, path](int status, const QJsonObject& o) {
        if (status == 0) {
            emit signInFailed(QStringLiteral("Could not reach the server"));
        } else if (!o.value("ok").toBool()) {
            emit signInFailed(o.value("error").toString(QStringLiteral("The server refused the sign-in")));
        } else if (path.endsWith(QLatin1String("register")) && o.value("token").toString().isEmpty()) {
            authenticate(QStringLiteral("/api/login"), user, password); // an older server answers a register without a token
        } else {
            applyProfile(o);
            m_password = password;
            emit signedInOk(m_username);
        }
    });
}

void ServerAccount::signIn(const QString& username, const QString& password) { authenticate(QStringLiteral("/api/login"), username, password); }
void ServerAccount::registerAccount(const QString& username, const QString& password) { authenticate(QStringLiteral("/api/register"), username, password); }

void ServerAccount::signOut() {
    m_token.clear();
    m_username.clear();
    m_password.clear();
    m_coins = m_races = m_wins = m_podiums = 0;
}

void ServerAccount::claimRace(const QString& raceId, int position) {
    if (!signedIn()) {
        emit claimFailed(QStringLiteral("Sign in to the server first"));
        return;
    }
    const int before = m_coins;
    // The server ignores the position and the coins for a race id: it pays its own stored result, bounded by the
    // economy. The coins field only has to not be lower than that result, so it is sent at its ceiling.
    const QJsonObject body{{"raceRecord", QJsonObject{{"raceId", raceId}, {"position", position}}},
                           {"coins", 2000000000}, {"races", m_races + 1}, {"wins", m_wins + (position == 1 ? 1 : 0)},
                           {"podiums", m_podiums + (position >= 1 && position <= 3 ? 1 : 0)}};
    post(QStringLiteral("/api/save_profile"), body, [this, before, raceId](int status, const QJsonObject& o) {
        if (status == 0) {
            emit claimFailed(QStringLiteral("Could not reach the server"));
            return;
        }
        if (!o.value("ok").toBool()) {
            emit claimFailed(o.value("error").toString(QStringLiteral("The server did not accept the claim")));
            return;
        }
        // Read the account back: the save does not say what was paid.
        post(QStringLiteral("/api/login"), QJsonObject{{"username", m_username}, {"password", m_password}},
             [this, before, raceId](int st, const QJsonObject& p) {
                 if (st == 0 || !p.value("ok").toBool()) {
                     emit claimFailed(QStringLiteral("Claimed, but the account could not be read back"));
                     return;
                 }
                 const QString keep = m_token;
                 applyProfile(p);
                 m_token = p.value("token").toString(keep);
                 emit claimed(m_coins - before, m_coins, raceId);
             });
    });
}

void ServerAccount::submitBestLap(const QString& mode, int track, int car, qint64 lapMs) {
    if (!signedIn()) {
        emit bestLapRefused(QStringLiteral("Sign in to the server first"));
        return;
    }
    const QJsonObject body{{"mode", mode}, {"track", track}, {"carId", car}, {"lapMs", double(lapMs)}};
    post(QStringLiteral("/api/best_lap"), body, [this](int status, const QJsonObject& o) {
        if (status == 0) {
            emit bestLapRefused(QStringLiteral("Could not reach the server"));
        } else if (!o.value("ok").toBool()) {
            emit bestLapRefused(o.value("error").toString(QStringLiteral("The server did not accept the lap")));
        } else {
            emit bestLapSaved(qint64(o.value("bestMs").toDouble()));
        }
    });
}

void ServerAccount::fetchRooms() {
    QNetworkRequest req{QUrl(m_base + QStringLiteral("/api/rooms"))};
    req.setTransferTimeout(6000);
    auto* timer = new QElapsedTimer;
    timer->start();
    QNetworkReply* reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, timer] {
        const qint64 rtt = timer->elapsed();
        delete timer;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        reply->deleteLater();
        if (status != 200) {
            emit roomsFailed(status == 0 ? QStringLiteral("Could not reach the server") : QStringLiteral("The server answered %1").arg(status));
            return;
        }
        QVector<ServerRoomInfo> rooms;
        for (const QJsonValue v : obj.value("rooms").toArray()) {
            const QJsonObject r = v.toObject();
            ServerRoomInfo i;
            i.roomId = r.value("roomId").toString();
            i.name = r.value("name").toString(i.roomId);
            i.players = r.value("players").toInt();
            i.max = r.value("max").toInt(8);
            i.spectators = r.value("spectators").toInt();
            i.track = r.value("track").toInt();
            i.locked = r.value("locked").toBool();
            i.protectedRoom = r.value("protected").toBool();
            i.region = r.value("region").toString();
            i.pingMs = rtt; // one request to the room's server: the same for every room it lists
            rooms.append(i);
        }
        emit roomsFetched(rooms);
    });
}

void ServerAccount::fetchLeaderboard(const QString& mode, int track, int page, int pageSize) {
    QUrl url(m_base + QStringLiteral("/api/leaderboard"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("mode"), mode);
    if (track >= 0) q.addQueryItem(QStringLiteral("track"), QString::number(track));
    q.addQueryItem(QStringLiteral("page"), QString::number(qMax(1, page)));
    q.addQueryItem(QStringLiteral("pageSize"), QString::number(qBound(1, pageSize, 100)));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setTransferTimeout(6000);
    QNetworkReply* reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, track] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        reply->deleteLater();
        if (status != 200) {
            emit leaderboardFailed(status == 0 ? QStringLiteral("Could not reach the server") : QStringLiteral("The server answered %1").arg(status));
            return;
        }
        QVector<LeaderboardRow> rows;
        for (const QJsonValue v : obj.value("rows").toArray(obj.value("entries").toArray())) {
            const QJsonObject r = v.toObject();
            LeaderboardRow row;
            row.rank = r.value("rank").toInt();
            row.username = r.value("username").toString();
            row.rating = qRound(r.value("rating").toDouble());
            row.rd = qRound(r.value("rd").toDouble());
            row.races = r.value("races").toInt();
            row.lapMs = qint64(r.value("lapMs").toDouble());
            rows.append(row);
        }
        emit leaderboardFetched(rows, obj.value("total").toInt(int(rows.size())), track >= 0);
    });
}
