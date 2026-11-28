#include <QtTest>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include "NetworkManager.h"
#include "PlayerProfile.h"
#include "GameData.h"

// Account database tests (PlayerProfile) and LAN room authentication tests (NetworkManager).
// The database path comes from APEX_DB_PATH (set by apex_add_test), so no real data is touched.
class TstNetworkAuth : public QObject {
    Q_OBJECT

    static constexpr quint16 kTcpPort = 17777;
    static constexpr quint16 kUdpPort = 17778;
    const QString kRoom = QStringLiteral("APEX-TEST-ROOM");
    const QString kPass = QStringLiteral("SuperSecret123");

    static QString uniqueUser() {
        return QStringLiteral("TestRacer_%1").arg(QDateTime::currentMSecsSinceEpoch() % 1000000);
    }

    // Connects to the test host, sends an AUTH packet and returns the first reply object.
    QJsonObject authenticate(const QString& roomId, const QString& pass, QTcpSocket& sock, int version = kProtocolVersion) {
        sock.connectToHost(QHostAddress::LocalHost, kTcpPort);
        if (!sock.waitForConnected(3000)) {
            return {};
        }
        QJsonObject auth;
        auth["type"] = "AUTH";
        if (version >= 0) auth["v"] = version; // a negative version means "send no v at all" (an old client)
        auth["roomId"] = roomId;
        auth["password"] = pass;
        auth["name"] = "TesterBot";
        auth["carModel"] = 1;
        auth["udpPort"] = 17780;
        sock.write(QJsonDocument(auth).toJson(QJsonDocument::Compact) + "\n");
        sock.flush();
        if (!QTest::qWaitFor([&] { return sock.canReadLine(); }, 3000)) {
            return {};
        }
        return QJsonDocument::fromJson(sock.readLine().trimmed()).object();
    }

private slots:
    // ---------------- accounts ----------------
    void registerNew() {
        PlayerProfile p;
        p.load();
        QString err;
        QVERIFY2(p.registerAccount(uniqueUser(), "TurboPass99", err), qPrintable(err));
        QVERIFY(p.isLoggedIn);
        QCOMPARE(p.coins, 500);
    }

    void duplicateUserRejected() {
        PlayerProfile p;
        p.load();
        QString err;
        const QString user = uniqueUser();
        QVERIFY2(p.registerAccount(user, "TurboPass99", err), qPrintable(err));
        p.logout();
        QVERIFY(!p.registerAccount(user, "OtherPass123", err));
        QVERIFY(!err.isEmpty());
    }

    void raceRewardAndPurchasePersist() {
        PlayerProfile p;
        p.load();
        QString err;
        const QString user = uniqueUser();
        QVERIFY2(p.registerAccount(user, "TurboPass99", err), qPrintable(err));

        p.recordRace(1, 1000); // P1 win: 500 + 1000
        QCOMPARE(p.coins, 1500);
        QCOMPARE(p.wins, 1);
        QVERIFY(p.buyEngine(1)); // TWIN-TURBO V6 costs 1,400
        QVERIFY(p.ownsEngine(1));
        QCOMPARE(p.coins, 100);
        p.logout();

        QVERIFY2(p.loginAccount(user, "TurboPass99", err), qPrintable(err));
        QCOMPARE(p.coins, 100);
        QCOMPARE(p.wins, 1);
        QVERIFY(p.ownsEngine(1));
    }

    void loginBadPassword() {
        PlayerProfile p;
        p.load();
        QString err;
        const QString user = uniqueUser();
        QVERIFY2(p.registerAccount(user, "TurboPass99", err), qPrintable(err));
        p.logout();
        QVERIFY(!p.loginAccount(user, "WrongPassword!", err));
        QVERIFY(!p.isLoggedIn);
        QVERIFY(!err.isEmpty());
    }

    void loginUnknownUser() {
        PlayerProfile p;
        p.load();
        QString err;
        QVERIFY(!p.loginAccount("nobody_" + uniqueUser(), "whatever123", err));
        QVERIFY(!p.isLoggedIn);
    }

    void buyWithTooFewCoinsRejected() {
        PlayerProfile p;
        p.load();
        QString err;
        QVERIFY2(p.registerAccount(uniqueUser(), "TurboPass99", err), qPrintable(err));
        const int before = p.coins;
        QVERIFY(!p.buyEngine(3)); // far above the starting 500 coins
        QCOMPARE(p.coins, before);
        QVERIFY(!p.ownsEngine(3));
    }

    // ---------------- LAN room authentication ----------------
    void roomAuth_wrongRoomId() {
        NetworkManager& net = NetworkManager::instance();
        QVERIFY(net.startHostRoom(kRoom, kPass, kTcpPort, kUdpPort));
        QTcpSocket sock;
        const QJsonObject reply = authenticate("WRONG-ROOM-ID", kPass, sock);
        QCOMPARE(reply["type"].toString(), QStringLiteral("AUTH_FAILED"));
    }

    void roomAuth_wrongPassword() {
        QTcpSocket sock;
        const QJsonObject reply = authenticate(kRoom, "INCORRECT-PASSWORD", sock);
        QCOMPARE(reply["type"].toString(), QStringLiteral("AUTH_FAILED"));
    }

    void roomAuth_oldClientWithoutVersionIsRefused() {
        QTcpSocket sock;
        const QJsonObject reply = authenticate(kRoom, kPass, sock, -1);
        QCOMPARE(reply["type"].toString(), QStringLiteral("AUTH_FAILED"));
        QCOMPARE(reply["code"].toString(), QStringLiteral("version_mismatch"));
        QVERIFY(reply["reason"].toString().contains("Update required"));
    }

    void roomAuth_wrongVersionIsRefused() {
        QTcpSocket sock;
        const QJsonObject reply = authenticate(kRoom, kPass, sock, kProtocolVersion + 1);
        QCOMPARE(reply["code"].toString(), QStringLiteral("version_mismatch"));
    }

    void roomAuth_validCredentials() {
        QTcpSocket sock;
        const QJsonObject reply = authenticate(kRoom, kPass, sock);
        QCOMPARE(reply["type"].toString(), QStringLiteral("WELCOME"));
        QCOMPARE(reply["roomId"].toString().toUpper(), kRoom);
        QTRY_COMPARE_WITH_TIMEOUT(NetworkManager::instance().getConnectedPlayerCount(), 2, 3000);
    }
};

QTEST_MAIN(TstNetworkAuth)
#include "tst_network_auth.moc"
