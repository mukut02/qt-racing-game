#include <QtTest>

#include "GameEngine.h"
#include "Tuning.h"

class TstSlipstreamDrift : public QObject {
    Q_OBJECT

    static GameEngine* engineWithRival(qreal gap, qreal dx, qreal speed) {
        auto* e = new GameEngine;
        e->setSeed(4);
        e->resetPlayer();
        PlayerCar& p = e->getPlayerMutable();
        p.worldZ = 8000.0;
        p.x = 0.0;
        p.speed = speed;
        e->getTrafficMutable().resize(1);
        NPCCar& n = e->getTrafficMutable()[0];
        n.worldZ = p.worldZ + gap;
        n.x = n.targetX = dx;
        n.speed = n.maxSpeed = 0.0; // parked: the geometry stays fixed while we measure
        return e;
    }
    static qreal draft(qreal gap, qreal dx, qreal speed, int ticks = 240) {
        QScopedPointer<GameEngine> e(engineWithRival(gap, dx, speed));
        for (int i = 0; i < ticks; ++i) {
            e->getPlayerMutable().worldZ = 8000.0; // hold the gap
            e->getPlayerMutable().speed = speed;
            e->updateSlipstreamForTest();
        }
        return e->getPlayer().slipstreamStrength;
    }

private slots:
    // ---------------- D4
    void noDraftOutsideTheCone() {
        QCOMPARE(draft(tuning::kSlipstreamConeUnits + 300, 0.0, 150.0), 0.0); // too far
        QCOMPARE(draft(1000.0, 0.6, 150.0), 0.0);                             // wrong lane
        QCOMPARE(draft(-500.0, 0.0, 150.0), 0.0);                             // car is behind us
        QCOMPARE(draft(1000.0, 0.0, 60.0), 0.0);                              // too slow
    }
    void closerAndFasterMeansStrongerDraft() {
        QVERIFY(draft(400.0, 0.0, 150.0) > draft(1500.0, 0.0, 150.0));
        QVERIFY(draft(800.0, 0.0, 200.0) > draft(800.0, 0.0, 100.0));
        QVERIFY(draft(400.0, 0.0, 190.0) <= tuning::kSlipstreamMax + 1e-9);
    }
    void drawingRampsUpAndFadesOutGradually() {
        QScopedPointer<GameEngine> e(engineWithRival(500.0, 0.0, 170.0));
        qreal prev = 0;
        for (int i = 0; i < 30; ++i) { // a quarter second
            e->getPlayerMutable().worldZ = 8000.0;
            e->getPlayerMutable().speed = 170.0;
            e->updateSlipstreamForTest();
        }
        prev = e->getPlayer().slipstreamStrength;
        QVERIFY(prev > 0.0 && prev < 0.5);          // not instant
        e->getTrafficMutable()[0].worldZ = 80000.0; // the car vanishes
        e->updateSlipstreamForTest();
        QVERIFY(e->getPlayer().slipstreamStrength > prev - 0.02); // fading, not dropping
    }
    void draftAddsAcceleration() {
        auto speedAfter = [](bool withRival) {
            GameEngine e;
            e.setSeed(4);
            e.resetPlayer();
            e.getPlayerMutable().worldZ = 8000.0;
            e.getPlayerMutable().speed = 150.0;
            e.getTrafficMutable().resize(1);
            NPCCar& n = e.getTrafficMutable()[0];
            n.worldZ = withRival ? 8700.0 : 80000.0;
            n.speed = n.maxSpeed = 160.0;
            e.setThrottle(true);
            for (int i = 0; i < 120; ++i) {
                if (withRival) { // pinned: stays in the cone, in the player's lane
                    NPCCar& r = e.getTrafficMutable()[0];
                    r.worldZ = e.getPlayer().worldZ + 700.0;
                    r.x = r.targetX = e.getPlayer().x;
                }
                e.update(GameEngine::kSimDt);
            }
            return e.getPlayer().speed;
        };
        QVERIFY(speedAfter(true) > speedAfter(false));
    }

    // ---------------- D5
    static GameEngine* drivingEngine(qreal speed) {
        auto* e = new GameEngine;
        e->setSeed(4);
        e->resetPlayer();
        e->getTrafficMutable().clear();
        e->getPlayerMutable().speed = speed;
        e->getPlayerMutable().worldZ = 6000.0;
        return e;
    }
    void handbrakeWithSteeringCreatesASlipAngle() {
        QScopedPointer<GameEngine> e(drivingEngine(140.0));
        InputFrame f;
        f.set(InputFrame::Throttle, true);
        f.set(InputFrame::Handbrake, true);
        f.set(InputFrame::SteerRight, true);
        e->setInput(f);
        for (int i = 0; i < 90; ++i) e->update(GameEngine::kSimDt);
        QVERIFY(e->getPlayer().slipAngle > tuning::kDriftMinSlipRad);
    }
    void steeringWithoutHandbrakeStaysGripped() {
        QScopedPointer<GameEngine> e(drivingEngine(140.0));
        InputFrame f;
        f.set(InputFrame::Throttle, true);
        f.set(InputFrame::SteerRight, true);
        e->setInput(f);
        qreal worst = 0;
        for (int i = 0; i < 240; ++i) {
            e->update(GameEngine::kSimDt);
            worst = qMax(worst, qAbs(e->getPlayer().slipAngle));
        }
        QVERIFY2(worst < tuning::kDriftMinSlipRad, qPrintable(QString::number(worst)));
    }
    void counterSteeringRecoversFasterThanLettingGo() {
        auto recoveryTicks = [](bool counterSteer) {
            QScopedPointer<GameEngine> e(drivingEngine(140.0));
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            f.set(InputFrame::Handbrake, true);
            f.set(InputFrame::SteerRight, true);
            e->setInput(f);
            for (int i = 0; i < 90; ++i) e->update(GameEngine::kSimDt);
            InputFrame g;
            g.set(InputFrame::Throttle, true);
            g.set(InputFrame::SteerLeft, counterSteer);
            e->setInput(g);
            int ticks = 0;
            while (qAbs(e->getPlayer().slipAngle) > 0.05 && ticks < 2000) {
                e->update(GameEngine::kSimDt);
                ++ticks;
            }
            return ticks;
        };
        QVERIFY(recoveryTicks(true) < recoveryTicks(false));
    }
    void driftScoreBanksIntoTheScoreAndChains() {
        QScopedPointer<GameEngine> e(drivingEngine(150.0));
        int banked = 0, lastChain = -1;
        e->setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::DriftBanked) {
                banked += ev.a;
                lastChain = ev.b;
            }
        });
        const int scoreBefore = e->getPlayer().score;
        auto drift = [&](bool right) {
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            f.set(InputFrame::Handbrake, true);
            f.set(right ? InputFrame::SteerRight : InputFrame::SteerLeft, true);
            e->setInput(f);
            for (int i = 0; i < 120; ++i) {
                e->getPlayerMutable().x = 0.0;
                e->update(GameEngine::kSimDt);
            }
        };
        auto straighten = [&](int ticks) {
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            e->setInput(f);
            for (int i = 0; i < ticks; ++i) {
                e->getPlayerMutable().x = 0.0;
                e->update(GameEngine::kSimDt);
            }
        };
        drift(true);
        QVERIFY(e->getPlayer().driftScore > 0);
        straighten(240); // long enough for the slide to die out and the drift to bank
        QVERIFY(banked > 0);
        QVERIFY(e->getPlayer().score >= scoreBefore + banked);
        QCOMPARE(e->getPlayer().driftScore, 0.0);
        const int firstBank = banked;
        drift(false); // a second drift soon after chains
        straighten(240);
        QVERIFY(banked > firstBank);
        QVERIFY(lastChain >= 1);
    }
    void noDriftScoreWhenSlowOrOffRoad() {
        QScopedPointer<GameEngine> e(drivingEngine(30.0));
        InputFrame f;
        f.set(InputFrame::Handbrake, true);
        f.set(InputFrame::SteerRight, true);
        e->setInput(f);
        for (int i = 0; i < 120; ++i) e->update(GameEngine::kSimDt);
        QCOMPARE(e->getPlayer().driftScore, 0.0);
    }
};

QTEST_GUILESS_MAIN(TstSlipstreamDrift)
#include "tst_slipstream_drift.moc"
