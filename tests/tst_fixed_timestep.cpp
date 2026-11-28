#include <QtTest>
#include <QCryptographicHash>
#include "GameEngine.h"
#include "FixedStepper.h"

// E4: the simulation must advance in fixed steps, whatever the frame rate.
class TstFixedTimestep : public QObject {
    Q_OBJECT

    static void addReal(QByteArray& out, qreal v) { out.append(reinterpret_cast<const char*>(&v), sizeof(v)); }

    // Hash of the simulation fields only (no presentation state).
    static QByteArray stateDigest(const GameEngine& e) {
        QByteArray raw;
        const PlayerCar& p = e.getPlayer();
        for (qreal v : {p.worldZ, p.x, p.speed, p.rpm, p.steerAngle, p.boostBar, p.distanceTraveled, p.raceTime}) addReal(raw, v);
        raw.append(QByteArray::number(p.gear)).append(QByteArray::number(p.score)).append(QByteArray::number(p.health));
        for (const NPCCar& n : e.getTraffic()) {
            raw.append(QByteArray::number(n.id));
            for (qreal v : {n.worldZ, n.x, n.speed}) addReal(raw, v);
        }
        return QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex();
    }

    // Applies the same scripted input at the same simulation step, whatever the frame pattern.
    static void applyInputs(GameEngine& e, int step) {
        e.setThrottle(true);
        e.setSteerLeft(step >= 300 && step < 360);
        e.setSteerRight(step >= 600 && step < 640);
        e.setBrake(step >= 900 && step < 960);
    }

    // Feeds the engine through a FixedStepper using the given frame times until exactly `totalSteps` ran.
    template <typename NextFrame>
    static QByteArray run(int totalSteps, NextFrame nextFrame) {
        GameEngine e;
        e.setSeed(20260101);
        e.resetPlayer();
        FixedStepper stepper;
        int done = 0;
        while (done < totalSteps) {
            int steps = stepper.advance(nextFrame());
            while (steps-- > 0 && done < totalSteps) {
                applyInputs(e, done);
                e.update(GameEngine::kSimDt);
                ++done;
            }
        }
        return stateDigest(e);
    }

private slots:
    void stepsPerFrameMatchFrameTime() {
        FixedStepper s;
        QCOMPARE(s.advance(1.0 / 120.0 + 1e-9), 1);
        QCOMPARE(s.advance(1.0 / 30.0), 4);
        QCOMPARE(s.advance(0.0), 0);
    }

    void accumulatorKeepsTheRemainder() {
        FixedStepper s;
        int total = 0;
        for (int i = 0; i < 144; ++i) total += s.advance(1.0 / 144.0); // one real second at 144 fps
        QVERIFY2(total >= 119 && total <= 120, qPrintable(QString::number(total)));
    }

    void spiralOfDeathIsCapped() {
        FixedStepper s;
        QCOMPARE(s.advance(5.0), FixedStepper::kMaxStepsPerFrame);
        QVERIFY(s.alpha() < 1.0);
        QCOMPARE(s.advance(0.0), 0); // the dropped time is gone, not repaid later
    }

    void alphaStaysInUnitRange() {
        FixedStepper s;
        for (int i = 0; i < 1000; ++i) {
            s.advance(0.001 + (i % 13) * 0.0013);
            QVERIFY(s.alpha() >= 0.0 && s.alpha() < 1.0);
        }
    }

    void resetDropsBankedTime() {
        FixedStepper s;
        s.advance(0.004);
        s.reset();
        QCOMPARE(s.alpha(), 0.0);
    }

    void tenSecondsGiveBitIdenticalStateAtAnyFrameRate() {
        const int N = 1200; // 10 s of simulation at 120 Hz
        const QByteArray at30 = run(N, [] { return 1.0 / 30.0; });
        const QByteArray at60 = run(N, [] { return 1.0 / 60.0; });
        const QByteArray at144 = run(N, [] { return 1.0 / 144.0; });
        quint32 seed = 7;
        const QByteArray jitter = run(N, [&seed] {
            seed = seed * 1664525u + 1013904223u; // deterministic jitter, 2 ms to 60 ms
            return 0.002 + (seed >> 8) % 58000 / 1.0e6;
        });
        const QByteArray direct = run(N, [] { return FixedStepper::kSimDt; });

        qInfo() << "SIM_DIGEST_1200_STEPS" << direct; // compare this line before/after behaviour-neutral refactors
        QCOMPARE(at30, direct);
        QCOMPARE(at60, direct);
        QCOMPARE(at144, direct);
        QCOMPARE(jitter, direct);
    }

    void sameSeedSameRivalGrid() {
        auto grid = [](quint32 seed) {
            GameEngine e;
            e.setSeed(seed);
            e.resetPlayer();
            QByteArray raw;
            for (const NPCCar& n : e.getTraffic()) {
                raw.append(QByteArray::number(n.id)).append(QByteArray::number(n.worldZ, 'f', 6)).append(QByteArray::number(n.speed, 'f', 6));
            }
            return raw;
        };
        QVERIFY(!grid(1).isEmpty());
        QCOMPARE(grid(1), grid(1));
        // The race grid itself is fixed by design; the seed drives later randomness (traffic, damage).
        GameEngine e;
        e.setSeed(99);
        QCOMPARE(e.seed(), 99u);
        e.resetPlayer();
        QCOMPARE(e.seed(), 99u); // a pinned seed is used once...
        e.resetPlayer();
        QVERIFY(e.seed() != 0u); // ...then the next race picks a fresh one
    }

    void renderStateInterpolatesBetweenSteps() {
        GameEngine e;
        e.setSeed(5);
        e.resetPlayer();
        e.setThrottle(true);
        for (int i = 0; i < 240; ++i) e.update(GameEngine::kSimDt); // get moving
        const qreal before = e.getPlayer().worldZ;
        e.update(GameEngine::kSimDt);
        const qreal after = e.getPlayer().worldZ;
        QVERIFY(after > before);
        e.updateRenderState(0.0);
        QCOMPARE(e.getRenderPlayer().worldZ, before);
        e.updateRenderState(1.0);
        QCOMPARE(e.getRenderPlayer().worldZ, after);
        e.updateRenderState(0.5);
        QVERIFY(qAbs(e.getRenderPlayer().worldZ - (before + after) / 2.0) < 1e-9);
    }

    void renderStateDoesNotBlendAcrossAReset() {
        GameEngine e;
        e.setSeed(5);
        e.resetPlayer();
        e.setThrottle(true);
        for (int i = 0; i < 240; ++i) e.update(GameEngine::kSimDt);
        e.resetPlayer();
        QCOMPARE(e.getRenderPlayer().worldZ, e.getPlayer().worldZ);
    }
};

QTEST_MAIN(TstFixedTimestep)
#include "tst_fixed_timestep.moc"
