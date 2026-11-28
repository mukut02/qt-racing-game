#include <QFile>
#include <QTextStream>
#include <QtTest>

#include "GameEngine.h"
#include "InputFrame.h"

// E5: the same seed and the same input stream must give the same simulation, tick for tick.
class TstDeterminism : public QObject {
    Q_OBJECT

    static constexpr int kTicks = 3600; // 30 s at 120 Hz
    static constexpr int kHashEvery = 60;

    // A fixed "recorded" input stream: mostly throttle, with deterministic steering, braking and horn bursts.
    static QVector<InputFrame> recordedInputs() {
        QVector<InputFrame> frames;
        frames.reserve(kTicks);
        quint32 state = 0x2545F491u;
        InputFrame f;
        f.set(InputFrame::Throttle, true);
        for (int t = 0; t < kTicks; ++t) {
            if (t % 45 == 0) { // change decisions every 0.375 s
                state = state * 1664525u + 1013904223u;
                const unsigned pick = (state >> 16) % 8;
                f.set(InputFrame::SteerLeft, pick == 0 || pick == 1);
                f.set(InputFrame::SteerRight, pick == 2 || pick == 3);
                f.set(InputFrame::Brake, pick == 4);
                f.set(InputFrame::Horn, pick == 5);
                f.set(InputFrame::Handbrake, pick == 6 && t > 600);
                f.steer = (pick == 7) ? qint8(60) : qint8(0);
            }
            frames.append(f);
        }
        return frames;
    }

    static QVector<quint64> run(const QVector<InputFrame>& inputs, quint32 seed, int overrideTick = -1) {
        GameEngine e;
        e.setSeed(seed);
        e.resetPlayer();
        QVector<quint64> hashes;
        for (int t = 0; t < inputs.size(); ++t) {
            InputFrame f = inputs[t];
            if (t == overrideTick) f.set(InputFrame::SteerLeft, !f.has(InputFrame::SteerLeft)); // a single changed press
            e.setInput(f);
            e.update(GameEngine::kSimDt);
            if ((t + 1) % kHashEvery == 0) hashes.append(e.stateHash());
        }
        return hashes;
    }

private slots:
    void sameSeedAndInputsGiveTheSameHashEverySecond() {
        const QVector<InputFrame> inputs = recordedInputs();
        const QVector<quint64> a = run(inputs, 424242);
        const QVector<quint64> b = run(inputs, 424242);
        QCOMPARE(a.size(), kTicks / kHashEvery);
        QCOMPARE(a, b);

        qInfo() << "SIM_STATE_HASH_FINAL" << QString::number(a.last(), 16);
        const QString out = qEnvironmentVariable("APEX_HASH_OUT");
        if (!out.isEmpty()) { // CI collects these per OS and compares them (a mismatch only warns)
            QFile f(out);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            QTextStream ts(&f);
            for (int i = 0; i < a.size(); ++i) ts << (i + 1) * kHashEvery << ' ' << QString::number(a[i], 16) << '\n';
        }
    }

    void hashIsSensitiveToOneChangedInput() {
        const QVector<InputFrame> inputs = recordedInputs();
        const QVector<quint64> base = run(inputs, 424242);
        const QVector<quint64> changed = run(inputs, 424242, 100);
        QVERIFY(base != changed);
        QCOMPARE(base.first(), run(inputs, 424242).first()); // before tick 100 the runs agree only if untouched...
        QVERIFY(base.last() != changed.last());              // ...and the difference is still there at the end
    }

    void aDifferentSeedGivesADifferentRun() {
        const QVector<InputFrame> inputs = recordedInputs();
        QVERIFY(run(inputs, 1).last() != run(inputs, 2).last());
    }

    void setInputAndPerButtonSettersAreEquivalent() {
        GameEngine a, b;
        a.setSeed(9);
        a.resetPlayer();
        b.setSeed(9);
        b.resetPlayer();
        InputFrame f;
        f.set(InputFrame::Throttle, true);
        f.set(InputFrame::SteerRight, true);
        a.setInput(f);
        b.setThrottle(true);
        b.setSteerRight(true);
        QCOMPARE(a.input(), b.input());
        for (int i = 0; i < 300; ++i) {
            a.update(GameEngine::kSimDt);
            b.update(GameEngine::kSimDt);
        }
        QCOMPARE(a.stateHash(), b.stateHash());
    }

    // A whole race: flat out with light weaving until the player crosses the finish line. This covers the
    // finish, reward and standings code that a 30 s run never reaches.
    void fullRaceToTheFinishLineIsDeterministic() {
        auto race = [](quint32 seed, quint64* hashAtFinish, int* positionAtFinish, int* ticks) {
            GameEngine e;
            e.setSeed(seed);
            e.setDifficulty(DIFFICULTY_EASY);   // shortest race
            e.resetPlayer();
            for (int t = 0; t < 200000; ++t) {
                InputFrame f;
                f.set(InputFrame::Throttle, true);
                f.set(InputFrame::SteerLeft, (t / 240) % 4 == 1);
                f.set(InputFrame::SteerRight, (t / 240) % 4 == 3);
                e.setInput(f);
                e.update(GameEngine::kSimDt);
                if (e.getPlayer().raceFinished) {
                    *hashAtFinish = e.stateHash();
                    *positionAtFinish = e.getPlayer().currentPosition;
                    *ticks = t;
                    return true;
                }
            }
            return false;
        };
        quint64 h1 = 0, h2 = 0;
        int pos1 = 0, pos2 = 0, t1 = 0, t2 = 0;
        QVERIFY(race(77, &h1, &pos1, &t1));
        QVERIFY(race(77, &h2, &pos2, &t2));
        QCOMPARE(h1, h2);
        QCOMPARE(pos1, pos2);
        QCOMPARE(t1, t2);
        QVERIFY(pos1 >= 1 && pos1 <= 6);
        qInfo() << "FULL_RACE_FINISH ticks" << t1 << "position" << pos1 << "hash" << QString::number(h1, 16);
    }

    void analogSteeringMovesTheCar() {
        GameEngine e;
        e.setSeed(9);
        e.resetPlayer();
        InputFrame f;
        f.set(InputFrame::Throttle, true);
        f.steer = 127;
        e.setInput(f);
        for (int i = 0; i < 360; ++i) e.update(GameEngine::kSimDt);
        QVERIFY(e.getPlayer().x > 0.0);
    }
};

QTEST_MAIN(TstDeterminism)
#include "tst_determinism.moc"
