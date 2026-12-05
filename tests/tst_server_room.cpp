#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

#include "PythonServer.h"
#include "ServerAccount.h"
#include "ServerRoomClient.h"

// Plans M4 to M8 from the desktop side: ServerRoomClient and ServerAccount against the REAL relay server (the Python
// process in server/), started on a free port with a throw-away database. Needs python3; skips without it.
class TstServerRoom : public QObject {
    Q_OBJECT

    PythonServer m_srv;
    quint16 m_port = 0;
    QString m_endpoint;

    static quint16 freePort() { return PythonServer::freePort(); }

    template <class F> static bool waitFor(F cond, int ms = 6000) { return QTest::qWaitFor(cond, ms); }

    static QString uniqueName(const char* base) { return QStringLiteral("%1%2").arg(base).arg(QDateTime::currentMSecsSinceEpoch() % 1000000); }

    // A room on its own name, so the tests do not share state.
    static QString roomName() {
        static int n = 0;
        return QStringLiteral("R-%1-%2").arg(QDateTime::currentMSecsSinceEpoch() % 100000).arg(++n);
    }

private slots:
    void initTestCase() {
        if (!m_srv.start()) QSKIP("python3 or the relay server is not available");
        m_port = m_srv.port();
        m_endpoint = m_srv.endpoint();
    }

    void cleanupTestCase() { m_srv.stop(); }

    void hostJoinReadyCheckAndTheServerStartsTheRace() {
        const QString room = roomName();
        ServerRoomClient host, guest;
        host.setEndpoint(m_endpoint);
        guest.setEndpoint(m_endpoint);
        QSignalSpy hostCount(&host, &ServerRoomClient::countdown), guestCount(&guest, &ServerRoomClient::countdown);
        QSignalSpy checks(&guest, &ServerRoomClient::readyCheckStarted);
        QSignalSpy refused(&host, &ServerRoomClient::authFailed), notices(&host, &ServerRoomClient::notice);
        host.hostRoom(room, "", "Hosty", 1, 2, 0);
        if (!waitFor([&] { return host.inRoom(); }, 30000)) { // has failed only on CI macOS: say what both ends saw
            const QString why = refused.isEmpty() ? QString() : refused.first().first().toString();
            const QString note = notices.isEmpty() ? QString() : notices.last().first().toString();
            QFAIL(qPrintable(QStringLiteral("no room: state %1, refused '%2', notice '%3'\n%4")
                                 .arg(int(host.state())).arg(why, note, QString::fromUtf8(m_srv.report()))));
        }
        QCOMPARE(host.myId(), 0);
        QVERIFY(host.isHost());
        QVERIFY(!host.resumeToken().isEmpty());
        QCOMPARE(host.theme(), 2);
        guest.joinRoom(room, "", "Guesty", 0);
        QVERIFY(waitFor([&] { return guest.inRoom(); }));
        QCOMPARE(guest.myId(), 1);
        QVERIFY(!guest.isHost());
        QVERIFY(!guest.resumeToken().isEmpty());
        QCOMPARE(guest.theme(), 2); // the room's track came with the welcome
        QVERIFY(waitFor([&] { return host.roster().size() == 2; }));
        QCOMPARE(guest.roster().size(), 2);

        // Only the host's ready check counts; everyone ready starts the race with the server's seed and start time.
        host.startReadyCheck(30);
        QVERIFY(waitFor([&] { return !checks.isEmpty(); }));
        QVERIFY(guest.readyCheckActive());
        guest.setReady(true);
        QVERIFY(waitFor([&] { return !guestCount.isEmpty() && !hostCount.isEmpty(); }));
        const ServerCountdown a = hostCount.first().first().value<ServerCountdown>();
        const ServerCountdown b = guestCount.first().first().value<ServerCountdown>();
        QCOMPARE(a.raceId, b.raceId);
        QCOMPARE(a.seed, b.seed);
        QVERIFY(a.seed != 0);
        QCOMPARE(a.startAtMs - a.serverTimeMs, qint64(3500));
        QCOMPARE(a.raceId.size(), 16);
    }

    void aGuestCannotStartButTheHostCanForceIt() {
        const QString room = roomName();
        ServerRoomClient host, guest;
        host.setEndpoint(m_endpoint);
        guest.setEndpoint(m_endpoint);
        QSignalSpy count(&guest, &ServerRoomClient::countdown);
        host.hostRoom(room, "", "H", 0, 0, 1);
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        guest.joinRoom(room, "", "G", 0);
        QVERIFY(waitFor([&] { return guest.inRoom(); }));
        guest.startRace();
        QTest::qWait(400);
        QVERIFY(count.isEmpty());
        host.startRace();
        QVERIFY(waitFor([&] { return !count.isEmpty(); }));
    }

    void aKickedPlayerIsOutAndABannedAccountCannotComeBack() {
        const QString room = roomName();
        ServerAccount acct;
        acct.setEndpoint(m_endpoint);
        QSignalSpy ok(&acct, &ServerAccount::signedInOk);
        const QString user = uniqueName("bannee");
        acct.registerAccount(user, "password123");
        QVERIFY(waitFor([&] { return !ok.isEmpty(); }));

        ServerRoomClient host, guest;
        host.setEndpoint(m_endpoint);
        guest.setEndpoint(m_endpoint);
        guest.setAccountToken(acct.token());
        QSignalSpy kicked(&guest, &ServerRoomClient::kicked);
        host.hostRoom(room, "", "H", 0, 0, 1);
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        guest.joinRoom(room, "", user, 0);
        QVERIFY(waitFor([&] { return guest.inRoom(); }));
        host.ban(guest.myId());
        QVERIFY(waitFor([&] { return !kicked.isEmpty(); }));
        QCOMPARE(kicked.first().first().toString(), QStringLiteral("banned"));
        QCOMPARE(guest.state(), ServerRoomClient::State::Closed);
        QSignalSpy denied(&guest, &ServerRoomClient::authFailed);
        guest.joinRoom(room, "", user, 0);
        QVERIFY(waitFor([&] { return !denied.isEmpty(); }));
        QVERIFY(denied.first().first().toString().contains("banned"));
    }

    void aGuestCannotKick() {
        const QString room = roomName();
        ServerRoomClient host, a, b;
        for (ServerRoomClient* c : {&host, &a, &b}) c->setEndpoint(m_endpoint);
        host.hostRoom(room, "", "H", 0, 0, 1);
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        a.joinRoom(room, "", "A", 0);
        b.joinRoom(room, "", "B", 0);
        QVERIFY(waitFor([&] { return a.inRoom() && b.inRoom(); }));
        a.kick(b.myId());
        QTest::qWait(400);
        QVERIFY(b.inRoom());
    }

    void aDroppedConnectionResumesTheSameSeat() {
        const QString room = roomName();
        ServerRoomClient host, guest;
        host.setEndpoint(m_endpoint);
        guest.setEndpoint(m_endpoint);
        QSignalSpy hostSawState(&host, &ServerRoomClient::peerState);
        QSignalSpy reconnected(&guest, &ServerRoomClient::reconnected);
        host.hostRoom(room, "", "H", 0, 0, 1);
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        guest.joinRoom(room, "", "G", 2);
        QVERIFY(waitFor([&] { return guest.inRoom(); }));
        const int seat = guest.myId();
        guest.simulateConnectionLossForTest();
        QCOMPARE(guest.state(), ServerRoomClient::State::Reconnecting);
        QVERIFY(waitFor([&] { return !hostSawState.isEmpty(); }));
        QCOMPARE(hostSawState.first().at(1).toBool(), false); // the car is ghosted while the seat is held
        QVERIFY(waitFor([&] { return !reconnected.isEmpty(); }));
        QCOMPARE(guest.state(), ServerRoomClient::State::InRoom);
        QCOMPARE(guest.myId(), seat);
        QCOMPARE(guest.roster().size(), 2);
        QVERIFY(waitFor([&] { return hostSawState.size() >= 2; }));
        QCOMPARE(hostSawState.at(1).at(1).toBool(), true);
    }

    void aResumeWithAWrongTokenFailsCleanly() {
        const QString room = roomName();
        ServerRoomClient host, guest;
        host.setEndpoint(m_endpoint);
        guest.setEndpoint(m_endpoint);
        QSignalSpy failed(&guest, &ServerRoomClient::reconnectFailed);
        host.hostRoom(room, "", "H", 0, 0, 1);
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        guest.joinRoom(room, "", "G", 0);
        QVERIFY(waitFor([&] { return guest.inRoom(); }));
        guest.setResumeTokenForTest("not-the-token");
        guest.simulateConnectionLossForTest();
        QVERIFY(waitFor([&] { return !failed.isEmpty(); }));
        QCOMPARE(guest.state(), ServerRoomClient::State::Closed);
    }

    void theClockIsAlignedToTheServer() {
        const QString room = roomName();
        ServerRoomClient host;
        host.setEndpoint(m_endpoint);
        QSignalSpy synced(&host, &ServerRoomClient::clockSynced);
        host.hostRoom(room, "", "H", 0, 0, 1);
        QVERIFY(waitFor([&] { return !synced.isEmpty(); }));
        QVERIFY(host.pingMs() >= 0 && host.pingMs() < 500);
        // The server and this test run on one machine: the aligned server time is the wall clock within a moment.
        QVERIFY(qAbs(host.serverNowMs() - QDateTime::currentMSecsSinceEpoch()) < 1500);
    }

    void theRoomListShowsRoomsWithLockPingAndNoSecrets() {
        const QString room = roomName();
        ServerRoomClient host;
        host.setEndpoint(m_endpoint);
        host.hostRoom(room, "secret", "H", 0, 3, 1, "Friday night");
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        ServerAccount acct;
        acct.setEndpoint(m_endpoint);
        QSignalSpy list(&acct, &ServerAccount::roomsFetched);
        acct.fetchRooms();
        QVERIFY(waitFor([&] { return !list.isEmpty(); }));
        const auto rooms = list.first().first().value<QVector<ServerRoomInfo>>();
        const ServerRoomInfo* mine = nullptr;
        for (const ServerRoomInfo& r : rooms)
            if (r.roomId == room) mine = &r;
        QVERIFY(mine);
        QVERIFY(mine->protectedRoom);
        QCOMPARE(mine->name, QStringLiteral("Friday night"));
        QCOMPARE(mine->track, 3);
        QCOMPARE(mine->players, 1);
        QVERIFY(mine->pingMs >= 0);
        // A wrong password is refused with a reason; the right one gets in.
        ServerRoomClient guest;
        guest.setEndpoint(m_endpoint);
        QSignalSpy denied(&guest, &ServerRoomClient::authFailed);
        guest.joinRoom(room, "wrong", "G", 0);
        QVERIFY(waitFor([&] { return !denied.isEmpty(); }));
        guest.joinRoom(room, "secret", "G", 0);
        QVERIFY(waitFor([&] { return guest.inRoom(); }));
    }

    void anUnreachableServerIsReportedNotHung() {
        ServerRoomClient c;
        c.setEndpoint(QStringLiteral("127.0.0.1:%1").arg(freePort())); // nothing listens there
        QSignalSpy failed(&c, &ServerRoomClient::authFailed);
        c.joinRoom("X", "", "G", 0);
        QVERIFY(waitFor([&] { return !failed.isEmpty(); }));
        QCOMPARE(failed.first().at(1).toString(), QStringLiteral("unreachable"));
        QCOMPARE(c.state(), ServerRoomClient::State::Closed);
    }

    void wrongProtocolVersionIsAnUpdateRequired() {
        // Talk to the real server with a raw socket and a bad version, through the same client line format.
        QTcpSocket s;
        s.connectToHost(QHostAddress::LocalHost, m_port);
        QVERIFY(s.waitForConnected(2000));
        s.write("{\"type\":\"AUTH\",\"v\":999,\"roomId\":\"X\",\"name\":\"n\"}\n");
        QVERIFY(waitFor([&] { return s.canReadLine(); }));
        QVERIFY(QString::fromUtf8(s.readLine()).contains("version_mismatch"));
    }

    void aRatedRaceEndsInAServerResultARatingAndAOneTimePayout() {
        // Two signed-in accounts race for real: about 13 s at the fastest speed the server accepts.
        ServerAccount alice, bob;
        alice.setEndpoint(m_endpoint);
        bob.setEndpoint(m_endpoint);
        QSignalSpy aliceIn(&alice, &ServerAccount::signedInOk), bobIn(&bob, &ServerAccount::signedInOk);
        const QString aName = uniqueName("alice"), bName = uniqueName("bob");
        alice.registerAccount(aName, "password123");
        bob.registerAccount(bName, "password123");
        QVERIFY(waitFor([&] { return !aliceIn.isEmpty() && !bobIn.isEmpty(); }));

        const QString room = roomName();
        ServerRoomClient host, guest;
        host.setEndpoint(m_endpoint);
        guest.setEndpoint(m_endpoint);
        host.setAccountToken(alice.token());
        guest.setAccountToken(bob.token());
        QSignalSpy hostResult(&host, &ServerRoomClient::raceResult), guestResult(&guest, &ServerRoomClient::raceResult);
        QSignalSpy count(&guest, &ServerRoomClient::countdown);
        host.hostRoom(room, "", aName, 0, 0, 1);
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        guest.joinRoom(room, "", bName, 0);
        QVERIFY(waitFor([&] { return guest.inRoom(); }));
        host.startRace();
        QVERIFY(waitFor([&] { return !count.isEmpty(); }));
        const ServerCountdown cd = count.first().first().value<ServerCountdown>();

        // Both cars drive at a legal speed; bob is faster. Positions follow the server's clock from the green light.
        QTimer drive;
        drive.setInterval(50);
        auto pos = [&](ServerRoomClient& c, qreal unitsPerSec) { return qMax<qreal>(0, unitsPerSec * (c.serverNowMs() - cd.startAtMs) / 1000.0); };
        connect(&drive, &QTimer::timeout, this, [&] {
            const qreal hz = qMin<qreal>(48000.0, pos(host, 3500.0)), gz = qMin<qreal>(48000.0, pos(guest, 3700.0));
            host.sendTelemetry(hz, 0.0, 220.0, 0, hz >= 48000.0, hz >= 48000.0 ? 13.7 : 0.0);
            guest.sendTelemetry(gz, 0.0, 220.0, 0, gz >= 48000.0, gz >= 48000.0 ? 13.0 : 0.0);
        });
        drive.start();
        QVERIFY2(waitFor([&] { return !hostResult.isEmpty() && !guestResult.isEmpty(); }, 40000), "the server should end the race");
        drive.stop();
        const ServerRaceResult r = guestResult.first().first().value<ServerRaceResult>();
        QCOMPARE(r.raceId, cd.raceId);
        QCOMPARE(r.rows.size(), 2);
        QCOMPARE(r.positionOf(guest.myId()), 1); // bob, the faster car
        QCOMPARE(r.positionOf(host.myId()), 2);
        QVERIFY(r.rows[0].finished() && r.rows[0].timeMs > 10000);

        // Ratings: bob above alice on the server's board (the update is written just after the result is sent).
        ServerAccount board;
        board.setEndpoint(m_endpoint);
        QSignalSpy rows(&board, &ServerAccount::leaderboardFetched);
        int ratingA = 0, ratingB = 0;
        QVERIFY(waitFor([&] {
            rows.clear();
            board.fetchLeaderboard("classic");
            if (!waitFor([&] { return !rows.isEmpty(); }, 2000)) return false;
            const auto list = rows.first().first().value<QVector<LeaderboardRow>>();
            for (const LeaderboardRow& row : list) {
                if (row.username == aName) ratingA = row.rating;
                if (row.username == bName) ratingB = row.rating;
            }
            return ratingA > 0 && ratingB > 0;
        }, 10000));
        QVERIFY(ratingB > ratingA);

        // The payout is claimed by race id, from the server's own result, once.
        QSignalSpy gained(&bob, &ServerAccount::claimed);
        const int before = bob.serverCoins();
        bob.claimRace(cd.raceId, 1);
        QVERIFY(waitFor([&] { return !gained.isEmpty(); }));
        const int first = gained.first().at(0).toInt();
        QVERIFY(first > 0 && first < 5000);
        QCOMPARE(bob.serverCoins(), before + first);
        gained.clear();
        bob.claimRace(cd.raceId, 1);
        QVERIFY(waitFor([&] { return !gained.isEmpty(); }));
        QCOMPARE(gained.first().at(0).toInt(), 0); // a second claim pays nothing
        // And a made-up race id pays nothing either.
        gained.clear();
        bob.claimRace("0123456789abcdef", 1);
        QVERIFY(waitFor([&] { return !gained.isEmpty(); }));
        QCOMPARE(gained.first().at(0).toInt(), 0);
    }
};

QTEST_MAIN(TstServerRoom)
#include "tst_server_room.moc"
