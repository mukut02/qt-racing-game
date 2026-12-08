#include <QtTest>
#include <QProcess>

#include "GameData.h"
#include "GameWindow.h"
#include "NetworkManager.h"

// Two real game windows, each in its own process, race each other: one hosts, one joins.
// By default the joiner is a child process on this machine. APEX_LAN_ROLE=host|join runs one side only, so that
// tools/lan_check.sh can put the two sides on different network stacks, as two PCs on one WiFi would be.
namespace {
constexpr int kHostCar = 5; // one of the newer cars, so the other screen must pick its body from cars.json
constexpr int kJoinCar = 2;

NPCCar opponent(GameWindow& w) {
    for (const NPCCar& c : w.getEngine().getTraffic()) {
        if (c.isRemotePlayer) return c;
    }
    return NPCCar();
}
// Set APEX_LAN_SHOTS to a folder to save what each side's window shows (for a look by eye).
void shot(GameWindow& w, const QString& name) {
    const QString dir = qEnvironmentVariable("APEX_LAN_SHOTS");
    if (!dir.isEmpty()) w.grab().save(dir + "/" + name + ".png");
}
} // namespace

class TstLanRace : public QObject {
    Q_OBJECT
private slots:
    void race() {
        const QString role = qEnvironmentVariable("APEX_LAN_ROLE", "both");
        const bool hosting = role != "join";

        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.show();
        // The way a player gets there: title, Home, LAN MULTIPLAYER (the fourth button).
        QTest::keyClick(&w, Qt::Key_Return);
        QTRY_VERIFY(w.isHomeOpen());
        for (int i = 0; i < 3; ++i) QTest::keyClick(&w, Qt::Key_Down);
        QTest::qWait(300);
        shot(w, role + "_home");
        QTest::keyClick(&w, Qt::Key_Return);
        QTRY_VERIFY(!w.isHomeOpen());
        GameEngine& e = w.getEngine();
        const PlayerCar& me = e.getPlayer();
        NetworkManager& net = NetworkManager::instance();
        // APEX_LAN_RELAY=host:port: both sides go through the relay server, as two players on different networks do.
        const QString relay = qEnvironmentVariable("APEX_LAN_RELAY");
        if (!relay.isEmpty()) {
            net.setRelayServerEndpoint(relay);
            QTRY_VERIFY_WITH_TIMEOUT(net.isRelayConnected(), 10000);
        }
        e.setSelectedCar(hosting ? kHostCar : kJoinCar);
        net.notifyCarChange(me.selectedCar);

        QProcess joiner;
        if (hosting) {
            // Not the defaults: the joiner has to take these from the host.
            e.setDifficulty(DIFFICULTY_PRO);
            e.setWeather(WEATHER_RAIN);
            e.setLaps(2);
            QVERIFY(net.startHostRoom("APEX-101", "1234"));
            if (role == "both") {
                QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
                env.insert("APEX_LAN_ROLE", "join");
                env.insert("APEX_DB_PATH", env.value("APEX_DB_PATH") + ".join");
                joiner.setProcessEnvironment(env);
                joiner.setProcessChannelMode(QProcess::ForwardedChannels);
                joiner.start(QCoreApplication::applicationFilePath(), {});
                QVERIFY(joiner.waitForStarted());
            }
            QTRY_VERIFY_WITH_TIMEOUT(net.getPeers().size() == 1, 30000);
            // Lobby chat both ways. A long message arrives cut to the limit.
            QTRY_VERIFY_WITH_TIMEOUT(!net.chatLog().isEmpty() && net.chatLog().last().contains("hello from the joiner"), 15000);
            // The joiner's number is whatever seat the host gave it: a second connection attempt can leave it P3.
            const QString seat = QStringLiteral("[P%1]").arg(net.getPeers().constBegin().key() + 1);
            QVERIFY2(net.chatLog().last().startsWith(seat), qPrintable(net.chatLog().join(" | ")));
            net.sendChat(QString(500, 'x'));
            QVERIFY(net.chatLog().last().endsWith(": " + QString(kChatMaxChars, 'x')));
            QTest::qWait(700);
            shot(w, "host_lobby");
            w.startNetworkRace();
        } else {
            net.joinRoom("APEX-101", "1234");
            QTRY_VERIFY_WITH_TIMEOUT(net.isClient(), 15000);
            net.sendChat("hello from\nthe joiner");
            QTRY_VERIFY_WITH_TIMEOUT(!net.chatLog().isEmpty() && net.chatLog().last().endsWith(": " + QString(kChatMaxChars, 'x')), 15000);
            QVERIFY(net.chatLog().first().contains("hello from the joiner"));
            shot(w, "join_lobby");
        }

        // The countdown holds both cars, then one green light starts both clocks.
        QTRY_VERIFY_WITH_TIMEOUT(!me.raceGo, 20000);
        QCOMPARE(me.speed, 0.0);
        QCOMPARE(me.raceTime, 0.0);
        QTRY_VERIFY_WITH_TIMEOUT(me.raceGo, 10000);
        QCOMPARE(int(e.getDifficulty()), int(DIFFICULTY_PRO));
        QCOMPARE(int(e.weather()), int(WEATHER_RAIN));
        QCOMPARE(e.lapCount(), 2); // the joiner never chose it: it came with the host's countdown
        QTest::qWait(1200);
        QVERIFY2(me.raceTime > 0.9, "the clock runs from the green light, not from the first throttle");
        QCOMPARE(e.getTraffic().size(), 1); // humans only
        QCOMPARE(int(opponent(w).type), int(kCars[hosting ? kJoinCar : kHostCar].sprite));
        qInfo() << role << "finish line" << me.finishLineZ;

        // Both drive; each sees the other move.
        QTest::keyPress(&w, Qt::Key_Up);
        QTRY_VERIFY_WITH_TIMEOUT(me.worldZ > 1000.0, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(opponent(w).worldZ > 500.0, 15000);

        shot(w, role + "_race");

        // The host crosses first, the joiner four seconds later.
        if (!hosting) QTest::qWait(4000);
        e.getPlayerMutable().worldZ = me.finishLineZ - 150.0;
        QTRY_VERIFY_WITH_TIMEOUT(me.raceFinished, 20000);
        QTest::keyRelease(&w, Qt::Key_Up);
        QTRY_VERIFY_WITH_TIMEOUT(opponent(w).hasFinished && opponent(w).finishTime > 0.0, 30000);
        QTest::qWait(300);
        const qreal mine = me.finishTime;
        const qreal theirs = opponent(w).finishTime;
        qInfo() << role << "my time" << mine << "opponent time" << theirs << "position" << me.currentPosition;
        QVERIFY(hosting ? mine < theirs : mine > theirs);
        const QVector<RaceStandingEntry> table = e.getRaceStandings();
        QCOMPARE(table.size(), 2);
        QCOMPARE(table[0].isPlayer, hosting);

        QTest::qWait(2500);
        shot(w, role + "_results");

        // Next race from the results screen: only the host can start it, and it restarts both.
        if (hosting) {
            QTRY_VERIFY_WITH_TIMEOUT(w.isResultsOpen(), 10000);
            QTest::qWait(1500);
            QTest::keyClick(&w, Qt::Key_Return);
        }
        QTRY_VERIFY_WITH_TIMEOUT(!me.raceFinished && !me.raceGo, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(me.raceGo, 10000);
        QVERIFY(!w.isResultsOpen());
        QCOMPARE(e.getTraffic().size(), 1);
        QCOMPARE(int(e.getDifficulty()), int(DIFFICULTY_PRO));
        QCOMPARE(e.lapCount(), 2);

        if (hosting) {
            QTest::qWait(1500);
            net.disconnectSession();
            if (role == "both") {
                QVERIFY(joiner.waitForFinished(20000));
                QCOMPARE(joiner.exitCode(), 0);
            }
        } else {
            // The host leaves in the middle of the second race: it ends there, unpaid, with the result on screen.
            const int coins = e.getProfile().coins;
            QTRY_VERIFY_WITH_TIMEOUT(!net.isConnected(), 15000);
            QTRY_VERIFY_WITH_TIMEOUT(opponent(w).isRemotePlayer == false, 5000); // no parked ghost after the host leaves
            QVERIFY(me.raceFinished && me.raceEndedEarly);
            QCOMPARE(me.totalRacers, 2);
            QTRY_VERIFY_WITH_TIMEOUT(w.isResultsOpen(), 10000);
            QTest::qWait(3500);
            shot(w, "join_host_left");
            QCOMPARE(me.totalRacers, 2);
            QCOMPARE(me.lastRaceCoinsEarned, 0);
            QCOMPARE(e.getProfile().coins, coins);
            QTest::keyClick(&w, Qt::Key_Return);
            QTRY_VERIFY_WITH_TIMEOUT(!w.isResultsOpen() && !me.raceFinished, 5000);
        }
    }
};

QTEST_MAIN(TstLanRace)
#include "tst_lan_race.moc"
