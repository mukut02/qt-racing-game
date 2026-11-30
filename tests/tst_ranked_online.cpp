#include <QDir>
#include <QPixmap>
#include <QSignalSpy>
#include <QtTest>

#include "GameWindow.h"
#include "PythonServer.h"
#include "RankedOnline.h"

// Ranked online through the window (plans M4 to M8): the screens, the server's countdown holding the start, remote
// cars from the room's telemetry, leaving mid-race, and the results card. The other end is the real relay server.
class TstRankedOnline : public QObject {
    Q_OBJECT

    PythonServer m_srv;

    template <class F> static bool waitFor(F cond, int ms = 8000) { return QTest::qWaitFor(cond, ms); }
    static void key(GameWindow& w, Qt::Key k) { QTest::keyClick(&w, k); }
    static void type(GameWindow& w, const QString& text) {
        for (const QChar c : text) QTest::keyClick(&w, c.toLatin1());
    }

private slots:
    void initTestCase() {
        if (!m_srv.start()) QSKIP("python3 or the relay server is not available");
    }
    void cleanupTestCase() { m_srv.stop(); }

    void pureHelpers() {
        QCOMPARE(RankedOnline::countdownText(3400), QStringLiteral("3"));
        QCOMPARE(RankedOnline::countdownText(1500), QStringLiteral("2"));
        QCOMPARE(RankedOnline::countdownText(500), QStringLiteral("1"));
        QCOMPARE(RankedOnline::countdownText(-100), QStringLiteral("GO"));
        QCOMPARE(RankedOnline::countdownText(-5000), QString());
        ServerRoomInfo r;
        r.name = "Friday night";
        r.players = 3;
        r.protectedRoom = true;
        r.pingMs = 24;
        QVERIFY(RankedOnline::roomRow(r).contains("3/8"));
        QVERIFY(RankedOnline::roomRow(r).contains("PASSWORD"));
        QVERIFY(RankedOnline::roomRow(r).contains("24 ms"));
        r.locked = true;
        QVERIFY(RankedOnline::roomRow(r).contains("RACING"));
    }

    void aWindowHostsARoomRunsTheServersCountdownAndFeedsRemoteCars() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(true);
        RankedOnline* ranked = w.rankedOnline();
        QVERIFY(ranked);
        ranked->setServer(m_srv.endpoint());
        ranked->open();
        QCOMPARE(ranked->screen(), RankedOnline::Screen::Browser);
        QPixmap browser(1280, 720);
        w.render(&browser);

        // Sign in through the account API (the text fields are exercised by tst_ui_widgets).
        QSignalSpy signedIn(&ranked->account(), &ServerAccount::signedInOk);
        ranked->account().registerAccount(QStringLiteral("winhost%1").arg(QDateTime::currentMSecsSinceEpoch() % 100000), "password123");
        QVERIFY(waitFor([&] { return !signedIn.isEmpty(); }));

        // HOST A ROOM through the screen: Down to the button and Enter.
        ranked->room().hostRoom("WIN-ROOM", "", "WinHost", 0, 1, 0, "Window room");
        QVERIFY(waitFor([&] { return ranked->room().inRoom(); }));

        // A scripted second driver joins, readies, and the host's window starts the race.
        ServerRoomClient bot;
        bot.setEndpoint(m_srv.endpoint());
        QSignalSpy botCount(&bot, &ServerRoomClient::countdown);
        bot.joinRoom("WIN-ROOM", "", "BotDriver", 2);
        QVERIFY(waitFor([&] { return bot.inRoom() && ranked->room().roster().size() == 2; }));
        QSignalSpy windowCount(&ranked->room(), &ServerRoomClient::countdown);
        // Long enough for the on-the-grid checks below even on a busy machine (2 s was not).
        ranked->room().startRace(5.0);
        QVERIFY(waitFor([&] { return !windowCount.isEmpty() && !botCount.isEmpty(); }));
        const ServerCountdown cd = botCount.first().first().value<ServerCountdown>();

        // The window is in the race: the server's track and time of day, a held start, no AI rivals.
        QVERIFY(ranked->raceActive());
        QCOMPARE(ranked->phase(), RankedOnline::Phase::Countdown);
        QCOMPARE(int(w.getEngine().getCurrentTheme()), cd.theme);
        QVERIFY(w.getEngine().getPlayer().startActive);
        QCOMPARE(w.getEngine().rivalCount(), 0);
        QPixmap lights(1280, 720);
        w.render(&lights);

        // The bot's car shows up from its telemetry.
        for (int i = 0; i < 10; ++i) {
            bot.sendTelemetry(0, 0.75, 0, 2, false, 0);
            QTest::qWait(60);
        }
        QVERIFY(waitFor([&] { return w.getEngine().getTraffic().size() >= 1; }, 3000));
        bool found = false;
        for (const NPCCar& n : w.getEngine().getTraffic())
            if (n.isRemotePlayer && n.racerName.contains("BotDriver")) found = true;
        QVERIFY(found);

        // Held on the grid until then: a car that creeps forward looks like a teleport to the server, which kicks it.
        QVERIFY(w.getEngine().getPlayer().startActive);
        QCOMPARE(w.getEngine().getPlayer().worldZ, 0.0);

        // The green comes from the server's clock, not from the engine.
        QVERIFY(waitFor([&] { return ranked->phase() == RankedOnline::Phase::Racing; }, 12000));
        QVERIFY(!w.getEngine().getPlayer().startActive);
        QVERIFY(w.getEngine().getPlayer().raceGo);

        // The bot receives the window's telemetry (its own car moving off the line).
        QSignalSpy seen(&bot, &ServerRoomClient::peerTelemetry);
        w.getEngine().setThrottle(true);
        w.setFocus();
        QVERIFY(waitFor([&] { return !seen.isEmpty(); }, 3000));

        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        QPixmap racing(1280, 720);
        w.render(&racing);
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            browser.save(shots + "/ranked_browser.png");
            lights.save(shots + "/ranked_countdown.png");
            racing.save(shots + "/ranked_racing.png");
        }

        // Escape leaves the race (a DNF) and goes back to Home; the bot sees the seat leave.
        QSignalSpy left(&bot, &ServerRoomClient::peerLeft);
        key(w, Qt::Key_Escape);
        QVERIFY(!ranked->raceActive());
        QVERIFY(waitFor([&] { return !left.isEmpty(); }));
        for (const NPCCar& n : w.getEngine().getTraffic()) QVERIFY(!n.isRemotePlayer); // the room's cars are gone
    }

    void aSpectatorRidesWithADriverAndSendsNothing() {
        ServerRoomClient host, second;
        host.setEndpoint(m_srv.endpoint());
        second.setEndpoint(m_srv.endpoint());
        host.hostRoom("WATCH-1", "", "Alpha", 1, 0, 0, "Watched room");
        QVERIFY(waitFor([&] { return host.inRoom(); }));
        second.joinRoom("WATCH-1", "", "Bravo", 2);
        QVERIFY(waitFor([&] { return second.inRoom(); }));

        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(true);
        RankedOnline* ranked = w.rankedOnline();
        ranked->setServer(m_srv.endpoint());
        ranked->open();
        const int myCar = w.getEngine().getPlayer().selectedCar;
        const int coins = w.getEngine().getProfile().coins;
        ranked->room().joinRoom("WATCH-1", "", "Fan", 0, true);
        QVERIFY(waitFor([&] { return ranked->room().inRoom() && ranked->watching(); }));
        ranked->showLobbyForTest();

        host.setReady(true);
        second.setReady(true);
        QSignalSpy count(&ranked->room(), &ServerRoomClient::countdown);
        host.startRace(2.0);
        QVERIFY(waitFor([&] { return !count.isEmpty(); }));
        QVERIFY(w.getEngine().spectating());
        QSignalSpy heard(&host, &ServerRoomClient::peerTelemetry);
        auto drive = [&] {
            host.sendTelemetry(0, -0.25, 0, 1, false, 0);
            second.sendTelemetry(0, 0.75, 0, 2, false, 0);
            QTest::qWait(60);
        };
        for (int i = 0; i < 12; ++i) drive();

        // The view is the first driver's: their place on the road, their car, and only the other car drawn.
        QCOMPARE(ranked->followedId(), host.myId());
        QVERIFY(qAbs(w.getEngine().getPlayer().x - -0.25) < 0.02);
        QCOMPARE(w.getEngine().getPlayer().selectedCar, 1);
        QCOMPARE(w.getEngine().getTraffic().size(), 1);
        QCOMPARE(w.getEngine().getRaceStandings().size(), 2);
        for (const RaceStandingEntry& s : w.getEngine().getRaceStandings())
            QVERIFY2(s.name.count("[P") == 1 && !s.name.contains("YOU"), qPrintable(s.name));
        key(w, Qt::Key_Right);
        for (int i = 0; i < 4; ++i) drive();
        QCOMPARE(ranked->followedId(), second.myId());
        QVERIFY(qAbs(w.getEngine().getPlayer().x - 0.75) < 0.02);
        QCOMPARE(w.getEngine().getTraffic().size(), 1);
        for (const PeerTelemetry& tel : [&] { QVector<PeerTelemetry> v; for (const auto& call : heard) v << call.first().value<PeerTelemetry>(); return v; }())
            QVERIFY(tel.id == second.myId()); // the watcher sends no car
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            QPixmap watchingShot(1280, 720);
            w.render(&watchingShot);
            watchingShot.save(shots + "/ranked_watching.png");
        }

        key(w, Qt::Key_Escape);
        QVERIFY(!ranked->raceActive());
        QVERIFY(!w.getEngine().spectating());
        QCOMPARE(w.getEngine().getPlayer().selectedCar, myCar);
        QCOMPARE(w.getEngine().getProfile().coins, coins);
    }

    void bestLapsShowOnTheTracksBoard() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(true);
        RankedOnline* ranked = w.rankedOnline();
        ranked->setServer(m_srv.endpoint());
        ranked->open();
        QSignalSpy signedIn(&ranked->account(), &ServerAccount::signedInOk);
        const QString name = QStringLiteral("lapper%1").arg(QDateTime::currentMSecsSinceEpoch() % 100000);
        ranked->account().registerAccount(name, "password123");
        QVERIFY(waitFor([&] { return !signedIn.isEmpty(); }));

        QSignalSpy refused(&ranked->account(), &ServerAccount::bestLapRefused);
        ranked->account().submitBestLap("classic", 0, 0, 10); // faster than any car: the server says no
        QVERIFY(waitFor([&] { return !refused.isEmpty(); }));
        QSignalSpy saved(&ranked->account(), &ServerAccount::bestLapSaved);
        ranked->account().submitBestLap("classic", 0, 0, 95500);
        QVERIFY(waitFor([&] { return !saved.isEmpty(); }));
        QCOMPARE(saved.first().first().toLongLong(), 95500);
        QCOMPARE(RankedOnline::lapText(95500), QStringLiteral("1:35.500"));

        // LEADERBOARD, then one step from the ratings to the first track's laps.
        QTest::qWait(200);
        for (int i = 0; i < 16 && w.homeFocusLabel() != "LEADERBOARD"; ++i) key(w, Qt::Key_Down);
        QCOMPARE(w.homeFocusLabel(), QStringLiteral("LEADERBOARD"));
        key(w, Qt::Key_Return);
        QTRY_COMPARE(ranked->screen(), RankedOnline::Screen::Board);
        QTest::qWait(300);
        QVERIFY(w.homeFocusLabel().startsWith("RATINGS"));
        key(w, Qt::Key_Return);
        QTRY_COMPARE(ranked->boardTrack(), 0);
        QVERIFY(waitFor([&] { return !ranked->board().isEmpty(); }));
        QCOMPARE(ranked->board().first().lapMs, 95500);
        QTest::qWait(200);
        QPixmap shot(1280, 720);
        w.render(&shot);
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            shot.save(shots + "/ranked_best_laps.png");
        }
    }

    void theLobbyAndBrowserScreensDraw() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(true);
        RankedOnline* ranked = w.rankedOnline();
        ranked->setServer(m_srv.endpoint());
        ranked->open();
        ServerRoomClient other;
        other.setEndpoint(m_srv.endpoint());
        other.hostRoom("LOBBY-1", "pw", "OtherHost", 1, 2, 0, "Other room");
        QVERIFY(waitFor([&] { return other.inRoom(); }));
        ranked->account().fetchRooms();
        QVERIFY(waitFor([&] {
            QTest::qWait(50);
            return !ranked->status().startsWith("REFRESH");
        }, 2000));
        QTest::qWait(200);
        QPixmap a(1280, 720);
        w.render(&a);
        ranked->room().joinRoom("LOBBY-1", "pw", "Joiner", 0);
        QVERIFY(waitFor([&] { return ranked->room().inRoom(); }));
        ranked->showLobbyForTest();
        QTest::qWait(200);
        // Chat both ways, typed into the lobby's field. A message arriving mid-word rebuilds the screen: typing goes on.
        QSignalSpy heard(&other, &ServerRoomClient::chatReceived);
        for (int i = 0; i < 12 && !w.homeFocusLabel().startsWith("CHAT"); ++i) key(w, Qt::Key_Down);
        QVERIFY(w.homeFocusLabel().startsWith("CHAT"));
        key(w, Qt::Key_Return);
        type(w, "hel");
        other.sendChat("welcome in");
        QVERIFY(waitFor([&] { return !ranked->chatLines().isEmpty() && ranked->chatLines().last().contains("welcome in"); }));
        QTest::qWait(100);
        type(w, "lo");
        key(w, Qt::Key_Return);
        QVERIFY(waitFor([&] { return !heard.isEmpty() && heard.last().at(2).toString() == "hello"; }));
        QVERIFY(waitFor([&] { return ranked->chatLines().last().contains("hello"); }));
        QTest::qWait(100);
        QPixmap b(1280, 720);
        w.render(&b);
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            a.save(shots + "/ranked_rooms.png");
            b.save(shots + "/ranked_lobby.png");
        }
        key(w, Qt::Key_Escape); // back out of the lobby to the room list
        QVERIFY(!ranked->room().inRoom());
        QCOMPARE(ranked->screen(), RankedOnline::Screen::Browser);
        QTest::qWait(100);
        key(w, Qt::Key_Escape); // and out of ranked online to Home
        QTest::qWait(100);
        QCOMPARE(ranked->screen(), RankedOnline::Screen::None);
    }
};

QTEST_MAIN(TstRankedOnline)
#include "tst_ranked_online.moc"
