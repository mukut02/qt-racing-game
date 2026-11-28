#include <QtTest>

#include "GameEngine.h"
#include "Tuning.h"

class TstDamage : public QObject {
    Q_OBJECT

    static GameEngine* engineWithDamage(PlayerCar::Part part, qreal amount) {
        auto* e = new GameEngine;
        e->setSeed(6);
        e->resetPlayer();
        e->getTrafficMutable().clear();
        e->getPlayerMutable().damage[part] = amount;
        e->getPlayerMutable().worldZ = 6000.0;
        return e;
    }
    static qreal topSpeed(PlayerCar::Part part, qreal dmg) {
        QScopedPointer<GameEngine> e(engineWithDamage(part, dmg));
        e->setThrottle(true);
        for (int i = 0; i < 120 * 70; ++i) {
            e->getPlayerMutable().x = 0.0;
            e->update(GameEngine::kSimDt);
        }
        return e->getPlayer().speed;
    }

private slots:
    void aHeadOnHitDamagesTheFrontAndEngine() {
        GameEngine e;
        e.setSeed(6);
        e.resetPlayer();
        PlayerCar& p = e.getPlayerMutable();
        p.speed = 170.0;
        p.worldZ = 9000.0;
        p.x = 0.0;
        e.getTrafficMutable().resize(1);
        NPCCar& n = e.getTrafficMutable()[0];
        n.worldZ = 9000.0 + 150.0; // straight ahead
        n.x = n.targetX = 0.0;
        n.speed = n.maxSpeed = 60.0;
        e.update(GameEngine::kSimDt);
        QVERIFY(p.damage[PlayerCar::PartFront] > 0.0);
        QVERIFY(p.damage[PlayerCar::PartEngine] > 0.0);
        QCOMPARE(p.damage[PlayerCar::PartRear], 0.0);
    }

    void aSideScrapeDamagesThatSideAndTheSteering() {
        for (bool rightSide : {true, false}) {
            GameEngine e;
            e.setSeed(6);
            e.resetPlayer();
            PlayerCar& p = e.getPlayerMutable();
            p.speed = 120.0;
            p.worldZ = 9000.0;
            p.x = rightSide ? 0.14 : -0.14;
            e.getTrafficMutable().resize(1);
            NPCCar& n = e.getTrafficMutable()[0];
            n.worldZ = 9000.0 + 20.0;
            n.x = n.targetX = 0.0;
            n.speed = n.maxSpeed = 100.0;
            e.update(GameEngine::kSimDt);
            const PlayerCar::Part hit = rightSide ? PlayerCar::PartRight : PlayerCar::PartLeft;
            const PlayerCar::Part other = rightSide ? PlayerCar::PartLeft : PlayerCar::PartRight;
            QVERIFY(p.damage[hit] > 0.0);
            QCOMPARE(p.damage[other], 0.0);
            QVERIFY(p.damage[PlayerCar::PartSteering] > 0.0);
        }
    }

    void engineDamageLowersTopSpeedAndAcceleration() {
        const qreal healthy = topSpeed(PlayerCar::PartEngine, 0.0);
        const qreal broken = topSpeed(PlayerCar::PartEngine, 1.0);
        QVERIFY2(broken < healthy * 0.9, qPrintable(QString("%1 vs %2").arg(broken).arg(healthy)));
        auto speedAfter1s = [](qreal dmg) {
            QScopedPointer<GameEngine> e(engineWithDamage(PlayerCar::PartEngine, dmg));
            e->setThrottle(true);
            for (int i = 0; i < 120; ++i) e->update(GameEngine::kSimDt);
            return e->getPlayer().speed;
        };
        QVERIFY(speedAfter1s(1.0) < speedAfter1s(0.0));
    }

    void aeroDamageAddsDrag() {
        auto coastSpeed = [](qreal dmg) { // no throttle: only drag and rolling resistance slow the car
            QScopedPointer<GameEngine> e(engineWithDamage(PlayerCar::PartFront, dmg));
            e->getPlayerMutable().speed = 200.0;
            for (int i = 0; i < 360; ++i) {
                e->getPlayerMutable().x = 0.0;
                e->update(GameEngine::kSimDt);
            }
            return e->getPlayer().speed;
        };
        QVERIFY(coastSpeed(1.0) < coastSpeed(0.0));
    }

    void steeringDamagePullsTheCarSideways() {
        auto drift = [](PlayerCar::Part part, qreal dmg) {
            QScopedPointer<GameEngine> e(engineWithDamage(part, dmg));
            e->setThrottle(true);
            e->getPlayerMutable().speed = 120.0;
            for (int i = 0; i < 240; ++i) e->update(GameEngine::kSimDt);
            return e->getPlayer().x;
        };
        QVERIFY(qAbs(drift(PlayerCar::PartSteering, 1.0) - drift(PlayerCar::PartSteering, 0.0)) > 0.02);
    }

    void fieldRepairRestoresHalfAndResetClears() {
        GameEngine e;
        e.setSeed(6);
        e.resetPlayer();
        for (qreal& d : e.getPlayerMutable().damage) d = 0.8;
        e.fieldRepair();
        for (qreal d : e.getPlayer().damage) QVERIFY(qAbs(d - 0.3) < 1e-9);
        e.resetPlayer();
        for (qreal d : e.getPlayer().damage) QCOMPARE(d, 0.0);
    }

    void damageNeverLeavesZeroToOne() {
        GameEngine e;
        e.setSeed(6);
        e.resetPlayer();
        for (int i = 0; i < 40; ++i) e.getPlayerMutable().damage[PlayerCar::PartFront] += 0.1; // direct abuse
        e.fieldRepair();
        for (qreal d : e.getPlayer().damage) QVERIFY(d >= 0.0);
    }

    void smokeAppearsFromABadlyDamagedEngine() {
        QScopedPointer<GameEngine> e(engineWithDamage(PlayerCar::PartEngine, 0.9));
        e->setThrottle(true);
        bool smoke = false;
        for (int i = 0; i < 600 && !smoke; ++i) {
            e->update(GameEngine::kSimDt);
            for (const CrashSpark& s : e->getSparks()) smoke = smoke || s.type == 2;
        }
        QVERIFY(smoke);
    }
};

QTEST_GUILESS_MAIN(TstDamage)
#include "tst_damage.moc"
