#include <QRandomGenerator>
#include <QtTest>

#include "GameEngine.h"
#include "Replay.h"

// D7: a recorded race plays back through the engine at 0.25x to 4x, pauses, and ends on the recorded hash.
class TstReplayPlayback : public QObject {
    Q_OBJECT

    static Replay record(quint32 seed) {
        ReplaySetup s;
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
