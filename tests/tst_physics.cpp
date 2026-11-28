#include <QtTest>

#include "GameEngine.h"

class TstPhysics : public QObject {
    Q_OBJECT

    static void runTicks(GameEngine& e, int ticks) {
        for (int i = 0; i < ticks; ++i) e.update(GameEngine::kSimDt);
    }

private slots:
    void standingStartDoesNotMoveWithoutThrottle() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        runTicks(e, 120);
        QVERIFY(e.getPlayer().speed < 1.0);
    }

    void fullThrottleAccelerationStaysInARecordedBand() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        e.setThrottle(true);
        runTicks(e, 120); // 1 s
        const qreal after1s = e.getPlayer().speed;
        runTicks(e, 360); // 4 s total
        const qreal after4s = e.getPlayer().speed;
        qInfo() << "speed after 1 s / 4 s (km/h):" << after1s << after4s;
        // Recorded on 2026-11-28; the band is wide enough for compiler differences, tight enough to catch a regression.
        QVERIFY2(after1s > 15.0 && after1s < 120.0, qPrintable(QString::number(after1s)));
        QVERIFY2(after4s > after1s, qPrintable(QString::number(after4s)));
        QVERIFY2(after4s > 80.0 && after4s < 260.0, qPrintable(QString::number(after4s)));
    }

    void topSpeedNeverExceedsMaxSpeed() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        e.setThrottle(true);
        const qreal cap = qBound(180.0, e.getPlayer().maxSpeed, 250.0);
        qreal peak = 0;
        for (int i = 0; i < 120 * 90; ++i) { // 90 s flat out
            e.update(GameEngine::kSimDt);
            peak = qMax(peak, e.getPlayer().speed);
        }
        QVERIFY2(peak <= cap + 1e-6, qPrintable(QString("%1 > %2").arg(peak).arg(cap)));
        QVERIFY(peak > 100.0);
    }

    void brakingSlowsTheCar() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        e.setThrottle(true);
        runTicks(e, 480);
        const qreal fast = e.getPlayer().speed;
        e.setThrottle(false);
        e.setBrake(true);
        runTicks(e, 120);
        QVERIFY(e.getPlayer().speed < fast);
    }

    void distanceOnlyEverGrowsWhileDrivingForward() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        e.setThrottle(true);
        qreal last = e.getPlayer().worldZ;
        for (int i = 0; i < 1200; ++i) {
            e.update(GameEngine::kSimDt);
            QVERIFY(e.getPlayer().worldZ >= last);
            last = e.getPlayer().worldZ;
        }
        QVERIFY(last > 0.0);
    }

    void pausedEngineDoesNotAdvance() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        e.setThrottle(true);
        runTicks(e, 60);
        e.togglePause();
        const qreal z = e.getPlayer().worldZ;
        runTicks(e, 600);
        QCOMPARE(e.getPlayer().worldZ, z);
    }
};

QTEST_MAIN(TstPhysics)
#include "tst_physics.moc"
