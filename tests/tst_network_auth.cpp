#include <QtTest>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>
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
        static int n = 0; // the clock alone repeats: on Windows two calls can read the same millisecond
        return QStringLiteral("TestRacer_%1_%2").arg(QDateTime::currentMSecsSinceEpoch() % 1000000).arg(++n);
    }

    static void sendLine(QTcpSocket& sock, const QJsonObject& o) {
        sock.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n");
        sock.flush();
    }
    static QJsonObject readReply(QTcpSocket& sock) {
        if (!QTest::qWaitFor([&] { return sock.canReadLine(); }, 3000)) return {};
        return QJsonDocument::fromJson(sock.readLine().trimmed()).object();
    }
    static QJsonObject authRequest(const QString& roomId, int version) {
        QJsonObject auth;
        auth["type"] = "AUTH";
        if (version >= 0) auth["v"] = version; // a negative version means "send no v at all" (an old client)
        auth["roomId"] = roomId;
        auth["name"] = "TesterBot";
        auth["carModel"] = 1;
        auth["udpPort"] = 17780;
        return auth;
    }

    // Runs the challenge handshake and returns the final reply. The password is only used to derive the proof.
    // `challengeOut` receives the CHALLENGE message, `proofOut` the proof that was sent.
    QJsonObject authenticate(const QString& roomId, const QString& pass, QTcpSocket& sock, int version = kProtocolVersion,
                             QJsonObject* challengeOut = nullptr, QByteArray* proofOut = nullptr) {
        sock.connectToHost(QHostAddress::LocalHost, kTcpPort);
        if (!sock.waitForConnected(3000)) return {};
        sendLine(sock, authRequest(roomId, version));
        QJsonObject reply = readReply(sock);
        if (reply["type"].toString() != "CHALLENGE") return reply; // refused before any challenge
        if (challengeOut) *challengeOut = reply;
        const QByteArray nonce = QByteArray::fromHex(reply["nonce"].toString().toLatin1());
        // Independent re-implementation of the documented formula, so drift in the helper is caught.
        const QByteArray key = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, pass.toUtf8(),
                                                                  roomId.toUpper().toUtf8(), 50000, 32);
        const QByteArray proof = QMessageAuthenticationCode::hash(nonce, key, QCryptographicHash::Sha256).toHex();
        if (proofOut) *proofOut = proof;
        QJsonObject p;
        p["type"] = "AUTH_PROOF";
        p["proof"] = QString::fromLatin1(proof);
        sendLine(sock, p);
        return readReply(sock);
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

    void roomAuth_oldClientIsToldToUpdate_andNeverGetsChallenge() {
        QTcpSocket sock;
        QJsonObject challenge;
        const QJsonObject reply = authenticate(kRoom, kPass, sock, 1, &challenge);
        QCOMPARE(reply["code"].toString(), QStringLiteral("version_mismatch"));
        QVERIFY(reply["reason"].toString().contains("Update required"));
        QVERIFY(challenge.isEmpty());
    }

    void roomAuth_plaintextPasswordIsNotAccepted() {
        // A v2 AUTH that carries the password in the clear gets a challenge, never a WELCOME.
        QTcpSocket sock;
        sock.connectToHost(QHostAddress::LocalHost, kTcpPort);
        QVERIFY(sock.waitForConnected(3000));
        QJsonObject a = authRequest(kRoom, kProtocolVersion);
        a["password"] = kPass;
        sendLine(sock, a);
        QCOMPARE(readReply(sock)["type"].toString(), QStringLiteral("CHALLENGE"));
    }

    void roomAuth_proofWithoutChallengeIsRefused() {
        QTcpSocket sock;
        sock.connectToHost(QHostAddress::LocalHost, kTcpPort);
        QVERIFY(sock.waitForConnected(3000));
        QJsonObject p;
        p["type"] = "AUTH_PROOF";
        p["proof"] = "00";
        sendLine(sock, p);
        QCOMPARE(readReply(sock)["code"].toString(), QStringLiteral("WRONG_PASSWORD"));
    }

    void roomAuth_replayedNonceAndProofAreRefused() {
        // First connection: a legitimate join, remembering the challenge and proof.
        QTcpSocket good;
        QJsonObject challenge1;
        QByteArray proof1;
        QCOMPARE(authenticate(kRoom, kPass, good, kProtocolVersion, &challenge1, &proof1)["type"].toString(),
                 QStringLiteral("WELCOME"));

        // Attacker replays the sniffed proof on a new connection: the host issues a different nonce.
        QTcpSocket replay;
        replay.connectToHost(QHostAddress::LocalHost, kTcpPort);
        QVERIFY(replay.waitForConnected(3000));
        sendLine(replay, authRequest(kRoom, kProtocolVersion));
        const QJsonObject challenge2 = readReply(replay);
        QCOMPARE(challenge2["type"].toString(), QStringLiteral("CHALLENGE"));
        QVERIFY(challenge2["nonce"].toString() != challenge1["nonce"].toString());
        QJsonObject p;
        p["type"] = "AUTH_PROOF";
        p["proof"] = QString::fromLatin1(proof1);
        sendLine(replay, p);
        QCOMPARE(readReply(replay)["code"].toString(), QStringLiteral("WRONG_PASSWORD"));
    }

    void roomAuth_nonceIsSingleUse() {
        QTcpSocket sock;
        sock.connectToHost(QHostAddress::LocalHost, kTcpPort);
        QVERIFY(sock.waitForConnected(3000));
        sendLine(sock, authRequest(kRoom, kProtocolVersion));
        const QJsonObject ch = readReply(sock);
        QCOMPARE(ch["type"].toString(), QStringLiteral("CHALLENGE"));
        QJsonObject bad;
        bad["type"] = "AUTH_PROOF";
        bad["proof"] = "deadbeef";
        sendLine(sock, bad);
        QCOMPARE(readReply(sock)["code"].toString(), QStringLiteral("WRONG_PASSWORD")); // spends the nonce
        // The right proof for the spent nonce is now useless.
        QJsonObject good;
        good["type"] = "AUTH_PROOF";
        good["proof"] = QString::fromLatin1(NetworkManager::computeAuthProof(kPass, kRoom, QByteArray::fromHex(ch["nonce"].toString().toLatin1())));
        sendLine(sock, good);
        const QJsonObject r = readReply(sock);
        QVERIFY(r["type"].toString() != QStringLiteral("WELCOME"));
    }

    void proofHelpers() {
        const QByteArray n(16, 'x');
        QCOMPARE(NetworkManager::computeAuthProof("pw", "room-1", n), NetworkManager::computeAuthProof("pw", "ROOM-1", n));
        QVERIFY(NetworkManager::computeAuthProof("pw", "room", n) != NetworkManager::computeAuthProof("pw2", "room", n));
        QVERIFY(NetworkManager::constantTimeEquals("abc", "abc"));
        QVERIFY(!NetworkManager::constantTimeEquals("abc", "abd"));
        QVERIFY(!NetworkManager::constantTimeEquals("abc", "abcd"));
    }

    void roomAuth_validCredentials() {
        QTcpSocket sock;
        const QJsonObject reply = authenticate(kRoom, kPass, sock);
        QCOMPARE(reply["type"].toString(), QStringLiteral("WELCOME"));
        QCOMPARE(reply["roomId"].toString().toUpper(), kRoom);
        QTRY_VERIFY_WITH_TIMEOUT(NetworkManager::instance().getConnectedPlayerCount() >= 2, 3000);
    }
};

QTEST_MAIN(TstNetworkAuth)
#include "tst_network_auth.moc"
