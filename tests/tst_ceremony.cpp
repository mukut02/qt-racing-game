#include <QtTest>

#include "CeremonyMath.h"
#include "FixedStepper.h"
#include "GameData.h"

// The race-flow ceremony maths (plan G6). Pure functions: no window, no simulation state.
class TstCeremony : public QObject {
    Q_OBJECT
private slots:
    void timeScaleHoldsThenEasesBack() {
        const FeelData::Ceremony& c = feel().ceremony;
        QCOMPARE(ceremony::timeScale(-1.0, c), 1.0); // not finished
        QCOMPARE(ceremony::timeScale(0.0, c), 0.3);
        QCOMPARE(ceremony::timeScale(0.5, c), 0.3);
        QCOMPARE(ceremony::timeScale(1.0, c), 0.3);
        QCOMPARE(ceremony::timeScale(1.25, c), 0.65); // halfway through the 0.5 s ease: smoothstep(0.5) = 0.5
        QCOMPARE(ceremony::timeScale(1.5, c), 1.0);
        QCOMPARE(ceremony::timeScale(2.0, c), 1.0);
    }

    void flybyStartsHighBehindAndEndsInChase() {
        const FeelData::Ceremony& c = feel().ceremony;
        const qreal T = c.flybySeconds;
        const ceremony::Rig start = ceremony::flybyRig(0.0, T, c);
        QCOMPARE(start.zOffset, -c.flybyStartBehind);
        QCOMPARE(start.heightOffset, c.flybyStartHeight);
        QCOMPARE(start.xOffsetNorm, c.flybyStartSide);
        const ceremony::Rig end = ceremony::flybyRig(T, T, c);
        QCOMPARE(end.zOffset, 0.0);
        QCOMPARE(end.heightOffset, 0.0);
        QCOMPARE(end.xOffsetNorm, 0.0);
        // The rig is monotone in progress (the ease never overshoots).
        qreal last = start.heightOffset;
        for (int i = 1; i <= 20; ++i) {
            const qreal h = ceremony::flybyRig(T * i / 20.0, T, c).heightOffset;
            QVERIFY(h <= last + 1e-9);
            QVERIFY(h >= 0.0);
            last = h;
        }
    }

    void orbitRampsInAndSwings() {
        const FeelData::Ceremony& c = feel().ceremony;
        const ceremony::Rig none = ceremony::orbitRig(0.0, c);
        QCOMPARE(none.heightOffset, 0.0);
        QCOMPARE(none.zOffset, 0.0);
        QCOMPARE(none.xOffsetNorm, 0.0);
        const ceremony::Rig full = ceremony::orbitRig(c.orbitRampSeconds, c);
        QCOMPARE(full.heightOffset, c.orbitHeight);
        QCOMPARE(full.zOffset, -c.orbitPullBack);
        // A quarter period in (tau = 3 s with the default numbers, when the ramp is complete) the car is at the far side.
        const ceremony::Rig quarter = ceremony::orbitRig(c.orbitPeriodSeconds * 0.25, c);
        QVERIFY(qAbs(quarter.xOffsetNorm - c.orbitSide) < 1e-6);
    }

    void splitCrossTimeInterpolatesWithinOneStep() {
        const qreal dt = FixedStepper::kSimDt;
        QCOMPARE(ceremony::splitCrossTime(100.0, 200.0, 5.0, 150.0), 5.0 + 0.5 * dt);
        QCOMPARE(ceremony::splitCrossTime(100.0, 200.0, 5.0, 100.0), 5.0);
        QCOMPARE(ceremony::splitCrossTime(100.0, 200.0, 5.0, 300.0), 5.0 + dt); // clamped to the step
        QCOMPARE(ceremony::splitCrossTime(100.0, 100.0, 5.0, 100.0), 5.0);     // no movement: no division
    }

    void slowMotionStillStepsTheSimulationWithWholeSteps() {
        // Slow motion feeds the stepper scaled frame time, so it runs fewer whole steps but never a fractional one.
        FixedStepper s;
        int steps = 0;
        for (int i = 0; i < 10; ++i) steps += s.advance(0.1 * 0.3);
        QCOMPARE(steps, 36);
    }
};

QTEST_GUILESS_MAIN(TstCeremony)
#include "tst_ceremony.moc"
