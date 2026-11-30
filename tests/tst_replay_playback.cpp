#include <QRandomGenerator>
#include <QtTest>

#include "GameEngine.h"
#include "Replay.h"

// D7: a recorded race plays back through the engine at 0.25x to 4x, pauses, and ends on the recorded hash.
class TstReplayPlayback : public QObject {
    Q_OBJECT

    static Replay record(quint32 seed, StartStyle style = StartStyle::Standing, qreal qualLap = 0.0, int engineLevel = 0) {
        ReplaySetup s;
        s.startStyle = int(style);
        s.qualifyingLap = qualLap;
        if (engineLevel > 0) {
            s.upgrades = QByteArray(kCarCount * kUpgradePartCount, 0);
            s.upgrades[0 * kUpgradePartCount + UpgradeEngine] = char(engineLevel);
        }
        s.seed = seed;
        s.theme = THEME_SUNSET_COAST;
        s.timeOfDay = TIME_DAY;
        s.difficulty = DIFFICULTY_EASY;
        s.mode = 0;
        s.startSequence = true;
        GameEngine e;
        Replay::configure(e, s);
        e.beginRecording(true);
        QRandomGenerator rng(seed + 9);
        InputFrame cur;
        int hold = 0;
        for (int tick = 0; tick < 40000 && !e.lastReplay().finished; ++tick) {
            if (hold-- <= 0) {
                cur = InputFrame();
                cur.set(InputFrame::Throttle, rng.bounded(10) != 0);
                const int d = rng.bounded(3);
                cur.set(InputFrame::SteerLeft, d == 0);
                cur.set(InputFrame::SteerRight, d == 1);
                hold = rng.bounded(20, 120);
            }
            e.setInput(cur);
            e.update(GameEngine::kSimDt);
        }
        return e.lastReplay();
    }

private slots:
    void rollingQualifyingAndUpgradedRacesReplayExactly() {
        struct Case { StartStyle style; qreal lap; int level; };
        for (const Case& c : {Case{StartStyle::Rolling, 0.0, 0}, Case{StartStyle::Qualifying, 72.0, 0}, Case{StartStyle::Standing, 0.0, 2}}) {
            const Replay r = record(77, c.style, c.lap, c.level);
            QVERIFY2(r.isValid(), "the race should finish");
            QCOMPARE(r.setup.startStyle, qint32(c.style));
            QVERIFY(r.verify()); // a fresh engine reproduces the final hash
            Replay back;
            QVERIFY(Replay::fromBytes(r.toBytes(), back)); // and so does the saved file
            QVERIFY(back.setup == r.setup);
            QVERIFY(back.verify());
        }
    }

    void playbackKeepsTheGaragesUpgradesAndSeeksExactly() {
        const Replay r = record(78, StartStyle::Standing, 0.0, 2);
        GameEngine e;
        CarUpgrades mine;
        mine.levels[UpgradeBrakes] = 3;
        e.setCarUpgrades(0, mine);
        ReplayPlayback pb(r);
        pb.start(e);
        QCOMPARE(e.carUpgrades(0).levels[UpgradeEngine], 2); // the recorded car, not the garage's
        pb.setSpeed(4.0);
        pb.play();
        pb.advance(e, 20.0);
        const quint32 mid = pb.tick();
        QVERIFY(mid > 0);
        const quint64 midHash = e.stateHash();
        pb.seek(e, 0.0);
        QCOMPARE(pb.tick(), 0u);
        pb.seek(e, qreal(mid) / r.ticks);
        QCOMPARE(pb.tick(), mid);
        QCOMPARE(e.stateHash(), midHash);
        pb.stop(e);
        QVERIFY(e.carUpgrades(0) == mine); // the garage is back
        QCOMPARE(e.carUpgrades(0).levels[UpgradeEngine], 0);
    }

    void oldVersionOneFilesStillLoad() {
        Replay r = record(79);
        QByteArray v2 = r.toBytes();
        // Rebuild a version 1 file: same header and body, minus the three new setup fields.
        QByteArray v1;
        {
            QDataStream w(&v1, QIODevice::WriteOnly);
            w.setVersion(QDataStream::Qt_6_0);
            w << quint32(0x41505852) << quint16(1) << r.setup.seed << r.setup.theme << r.setup.timeOfDay << r.setup.difficulty << r.setup.mode
              << r.setup.weather << r.setup.car << r.setup.engine << r.setup.startSequence << r.ticks << r.finalHash << r.finishTime << r.position
              << r.finished << quint32(r.changes.size());
            for (const ReplayInputChange& c : r.changes) w << c.tick << c.buttons << c.steer;
            w << quint32(r.ghost.size());
            for (const GhostSample& g : r.ghost) w << g.z << g.x;
        }
        Replay back;
        QVERIFY(Replay::fromBytes(v1, back));
        QVERIFY(back.setup == r.setup);
        QVERIFY(back.verify());
    }

    void fullPlaybackEndsOnTheRecordedHash() {
        const Replay r = record(41);
        QVERIFY(r.isValid());
        GameEngine e;
        ReplayPlayback pb(r);
        pb.start(e);
        QVERIFY(!pb.playing());
        pb.advance(e, 100.0); // paused: nothing happens
        QCOMPARE(pb.tick(), 0u);
        pb.play();
        int guard = 0;
        while (!pb.finished() && guard++ < 100000) pb.advance(e, 0.5);
        QVERIFY(pb.finished());
        QVERIFY(!pb.playing());
        QCOMPARE(pb.tick(), r.ticks);
        QCOMPARE(e.stateHash(), r.finalHash);
    }

    void speedIsClampedAndScalesTheTickRate() {
        const Replay r = record(42);
        GameEngine slow, fast;
        ReplayPlayback a(r), b(r);
        a.start(slow);
        b.start(fast);
        a.setSpeed(0.01);
        QCOMPARE(a.speed(), ReplayPlayback::kMinSpeed);
        b.setSpeed(40.0);
        QCOMPARE(b.speed(), ReplayPlayback::kMaxSpeed);
        a.setSpeed(0.25);
        b.setSpeed(1.0);
        a.play();
        b.play();
        a.advance(slow, 1.0);
        b.advance(fast, 1.0);
        const int slowTicks = int(a.tick());
        const int fastTicks = int(b.tick());
        QVERIFY(fastTicks >= 118 && fastTicks <= 120);
        QVERIFY(qAbs(slowTicks * 4 - fastTicks) <= 4);
        QVERIFY(!slow.isRecording());
    }
};

QTEST_MAIN(TstReplayPlayback)
#include "tst_replay_playback.moc"
