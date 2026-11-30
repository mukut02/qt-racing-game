#include <QtTest>

#include "GameEngine.h"

// Play-test feedback: keyboard steering ramps in instead of snapping, and the sideways speed is calm at high speed.
class TstSteering : public QObject {
    Q_OBJECT

    static GameEngine* freshEngine() {
        auto* e = new GameEngine;
        e->setTrackTheme(THEME_SUNSET_COAST);
        e->setSeed(1);
        e->resetPlayer();
        e->getTrafficMutable().clear();
        e->getPlayerMutable().adasEnabled = false;
        return e;
    }
    // Holds `speed` constant and the keys as given for `ticks` simulation steps (1/120 s each).
    static void drive(GameEngine& e, int ticks, bool left, bool right, qreal speed) {
        for (int i = 0; i < ticks; ++i) {
            InputFrame f;
            f.set(InputFrame::SteerLeft, left);
            f.set(InputFrame::SteerRight, right);
            e.setInput(f);
            e.getPlayerMutable().speed = speed;
            e.update(GameEngine::kSimDt);
        }
    }

private slots:
    void keyRampsToFullLockInAboutAFifthOfASecond() {
        QScopedPointer<GameEngine> e(freshEngine());
        drive(*e, 6, false, true, 125.0); // 0.05 s
        const qreal early = e->getPlayer().steerKey;
        QVERIFY2(early > 0.12 && early < 0.25, qPrintable(QString::number(early))); // 3.5/s near centre
        drive(*e, 24, false, true, 125.0); // 0.25 s in total
        QCOMPARE(e->getPlayer().steerKey, 1.0);
    }

    void releasingTheKeyCentresQuickly() {
        QScopedPointer<GameEngine> e(freshEngine());
        drive(*e, 30, false, true, 125.0);
        drive(*e, 14, false, false, 125.0); // about 0.12 s
        QCOMPARE(e->getPlayer().steerKey, 0.0);
    }

    void reversingPassesThroughCentreTwiceAsFastAsBuildingUp() {
        QScopedPointer<GameEngine> e(freshEngine());
        drive(*e, 30, false, true, 125.0); // full right
        drive(*e, 9, true, false, 125.0);  // 0.075 s of left: at 12/s it is almost at centre (building up would be at 0.55)
        QVERIFY(e->getPlayer().steerKey > 0.0 && e->getPlayer().steerKey < 0.15);
        drive(*e, 2, true, false, 125.0);
        QVERIFY(e->getPlayer().steerKey < 0.0); // across centre after 11 ticks; then it builds up at the slow 3.5/s
    }

    void aShortTapMovesTheCarOnlyALittle() {
        QScopedPointer<GameEngine> e(freshEngine());
        const qreal x0 = e->getPlayer().x;
        drive(*e, 6, false, true, 125.0);  // a 0.05 s tap
        drive(*e, 30, false, false, 125.0); // let it settle
        const qreal moved = e->getPlayer().x - x0;
        QVERIFY2(moved > 0.0 && moved < 0.12, qPrintable(QString::number(moved)));
    }

    // A 0.2 s tap at city speed is a gentle nudge, not a lane change: measured as the car moves while the key is held
    // (the car keeps drifting for about 0.1 s after release, which is not part of the tap).
    void fineControlNearCentre() {
        QScopedPointer<GameEngine> e(freshEngine());
        const qreal x0 = e->getPlayer().x;
        drive(*e, 24, false, true, 100.0);  // a 0.2 s tap
        const qreal moved = e->getPlayer().x - x0;
        QVERIFY2(moved > 0.02 && moved < 0.12, qPrintable(QString::number(moved)));
    }

    // Full lock must still change lane, at a gripped pace (plan K10): half a second at 100 km/h moves the car by more than
    // a quarter of a lane unit, so a lane (0.5) takes well under a second.
    void fullLockStillChangesLane() {
        QScopedPointer<GameEngine> e(freshEngine());
        const qreal x0 = e->getPlayer().x;
        drive(*e, 60, false, true, 100.0); // 0.5 s
        const qreal moved = e->getPlayer().x - x0;
        QVERIFY2(moved > 0.25 && moved < 0.5, qPrintable(QString::number(moved)));
    }

    void sidewaysSpeedIsCalmAtHighSpeed() {
        QScopedPointer<GameEngine> slow(freshEngine());
        QScopedPointer<GameEngine> fast(freshEngine());
        const qreal start = slow->getPlayer().x;
        drive(*slow, 60, false, true, 125.0);
        drive(*fast, 60, false, true, 250.0);
        const qreal slowMove = slow->getPlayer().x - start;
        const qreal fastMove = fast->getPlayer().x - start;
        QVERIFY(slowMove > 0.15);
        QVERIFY2(fastMove < slowMove * 1.35, qPrintable(QString("slow %1 fast %2").arg(slowMove).arg(fastMove))); // used to be about 2x
    }

    // Found by the replay tests: holding brake at the start line reversed the car behind it, the position wrapped to the far
    // end of the track and the race "finished" at once.
    void reversingBehindTheStartLineStopsAtTheLine() {
        QScopedPointer<GameEngine> e(freshEngine());
        for (int i = 0; i < 120 * 6; ++i) {
            InputFrame f;
            f.set(InputFrame::Brake, true);
            e->setInput(f);
            e->update(GameEngine::kSimDt);
        }
        QVERIFY2(e->getPlayer().worldZ >= 0.0 && e->getPlayer().worldZ < 100.0, qPrintable(QString::number(e->getPlayer().worldZ)));
        QVERIFY(!e->getPlayer().raceFinished);
        QVERIFY(e->getPlayer().speed >= 0.0);
    }

    void leftAndRightAreSymmetric() {
        QScopedPointer<GameEngine> l(freshEngine());
        QScopedPointer<GameEngine> r(freshEngine());
        const qreal start = l->getPlayer().x;
        drive(*l, 40, true, false, 150.0);
        drive(*r, 40, false, true, 150.0);
        QVERIFY(qAbs(l->getPlayer().steerKey + r->getPlayer().steerKey) < 1e-12);
        QVERIFY(l->getPlayer().x < start && r->getPlayer().x > start);
    }
};

QTEST_MAIN(TstSteering)
#include "tst_steering.moc"
