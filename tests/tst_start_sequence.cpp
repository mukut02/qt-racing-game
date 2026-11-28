#include <QtTest>

#include "GameEngine.h"
#include "Tuning.h"

class TstStartSequence : public QObject {
    Q_OBJECT

    static GameEngine* make(quint32 seed = 5, GameDifficulty d = DIFFICULTY_NORMAL) {
        auto* e = new GameEngine;
        e->setSeed(seed);
        e->setDifficulty(d);
        e->beginStartSequence();
        return e;
    }
    static void run(GameEngine& e, qreal seconds, bool throttle = false) {
        InputFrame f;
        f.set(InputFrame::Throttle, throttle);
        e.setInput(f);
        for (int i = 0; i < int(seconds * 120); ++i) e.update(GameEngine::kSimDt);
    }

private slots:
    void lightsComeOnOneByOneThenGo() {
        QScopedPointer<GameEngine> e(make());
        QVector<int> lit;
        bool green = false;
        e->setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::StartLight) lit.append(ev.a);
            if (ev.type == EngineEvent::GreenFlag) green = true;
        });
        run(*e, 6.0);
        QCOMPARE(lit, (QVector<int>{1, 2, 3, 4, 5}));
        QVERIFY(green);
        QVERIFY(!e->getPlayer().startActive);
        QVERIFY(e->getPlayer().raceGo);
    }

    void theHoldIsRandomWithinTheDocumentedRangeAndSeeded() {
        auto holdFor = [](quint32 seed) {
            QScopedPointer<GameEngine> e(make(seed));
            return e->getPlayer().startHold;
        };
        for (quint32 seed = 1; seed <= 30; ++seed) {
            const qreal h = holdFor(seed);
            QVERIFY(h >= tuning::kStartHoldMinS && h <= tuning::kStartHoldMaxS);
        }
        QCOMPARE(holdFor(7), holdFor(7));
        QVERIFY(holdFor(1) != holdFor(2));
    }

    void carsCannotMoveWhileTheLightsAreOn() {
        QScopedPointer<GameEngine> e(make());
        run(*e, 2.0, true); // flat out, but the lights are still on
        QVERIFY(e->getPlayer().startActive);
        QVERIFY(e->getPlayer().speed < 0.5);
        QCOMPARE(e->getPlayer().worldZ, 0.0);
        for (const NPCCar& n : e->getTraffic()) QVERIFY(n.speed < 0.5);
    }

    void rivalsLaunchOnGreenAndPlayerCanDrive() {
        QScopedPointer<GameEngine> e(make());
        run(*e, 4.0 + tuning::kStartHoldMaxS + 0.2); // lights out
        QVERIFY(e->getPlayer().raceGo);
        run(*e, 3.0, true);
        QVERIFY(e->getPlayer().speed > 20.0);
        bool someMoving = false;
        for (const NPCCar& n : e->getTraffic()) someMoving = someMoving || n.speed > 20.0;
        QVERIFY(someMoving);
    }

    void movingEarlyIsAFalseStart() {
        QScopedPointer<GameEngine> e(make());
        run(*e, 1.0, true); // throttle before the lights go out
        QVERIFY(e->getPlayer().jumpedStart);
        run(*e, 5.5, true);
        QCOMPARE(e->getPlayer().penaltySeconds, tuning::kPenaltySeconds);
    }

    void waitingForTheLightsIsClean() {
        QScopedPointer<GameEngine> e(make());
        run(*e, 5.0 + tuning::kStartHoldMaxS + 0.3);
        run(*e, 1.0, true);
        QCOMPARE(e->getPlayer().penaltySeconds, 0.0);
    }

    void noFalseStartPenaltyInRookie() {
        QScopedPointer<GameEngine> e(make(5, DIFFICULTY_EASY));
        run(*e, 1.0, true);
        run(*e, 5.5, true);
        QCOMPARE(e->getPlayer().penaltySeconds, 0.0);
    }

    void restartingRerunsTheSequence() {
        QScopedPointer<GameEngine> e(make());
        run(*e, 6.0);
        e->beginStartSequence();
        QVERIFY(e->getPlayer().startActive);
        QVERIFY(!e->getPlayer().raceGo);
        QCOMPARE(e->getPlayer().startLights, 0);
    }

    void aPlainResetDoesNotRunTheLights() { // tests and online races rely on this
        GameEngine e;
        e.resetPlayer();
        QVERIFY(!e.getPlayer().startActive);
        QVERIFY(e.getPlayer().raceGo);
    }
};

QTEST_GUILESS_MAIN(TstStartSequence)
#include "tst_start_sequence.moc"
