#include <QtTest>

#include "GameData.h"
#include "GameEngine.h"

// D13: per-car upgrade levels. Level 0 is stock and changes nothing, level 1..3 multiply one stat each.
class TstUpgrades : public QObject {
    Q_OBJECT

private slots:
    void stockLevelIsExactlyOne() {
        for (int car = 0; car < kCarCount; ++car)
            for (int part = 0; part < kUpgradePartCount; ++part) QCOMPARE(upgradeMultiplier(car, part, 0), 1.0);
    }

    void levelsComeFromCarsJsonAndIncrease() {
        for (int car = 0; car < kCarCount; ++car) {
            for (int part = 0; part < kUpgradePartCount; ++part) {
                const qreal l1 = upgradeMultiplier(car, part, 1);
                const qreal l2 = upgradeMultiplier(car, part, 2);
                const qreal l3 = upgradeMultiplier(car, part, 3);
                QVERIFY(l1 > 1.0 && l1 <= l2 && l2 <= l3 && l3 <= 1.25);
            }
        }
        QCOMPARE(upgradeMultiplier(0, UpgradeTyres, 3), kCars[0].upgrade[UpgradeTyres][2]);
        QCOMPARE(upgradeMultiplier(0, UpgradeTyres, 9), kCars[0].upgrade[UpgradeTyres][2]); // clamped to the top level
    }

    void stockCarKeepsItsNumbers() {
        GameEngine e;
        e.setSeed(31);
        e.setSelectedCar(0);
        e.setSelectedEngine(0);
        const CarSpec& car = kCars[0];
        const EngineSpec& eng = kEngines[0];
        QCOMPARE(e.getPlayer().maxSpeed, car.maxSpeed + eng.topSpeedBonus);
        QCOMPARE(e.getPlayer().accelRate, car.accel + eng.accelBonus);
        QCOMPARE(e.getPlayer().gripMultiplier, car.grip * eng.gripMod);
        QCOMPARE(e.getPlayer().brakeRate, 95.0);
    }

    void upgradesMultiplyTheSelectedCarOnly() {
        GameEngine e;
        e.setSeed(32);
        e.setSelectedCar(0);
        e.setSelectedEngine(0);
        const qreal stockTop = e.getPlayer().maxSpeed;
        const qreal stockBrake = e.getPlayer().brakeRate;

        CarUpgrades top;
        top.levels[UpgradeAero] = 3;
        top.levels[UpgradeBrakes] = 2;
        e.setCarUpgrades(0, top);
        QCOMPARE(e.carUpgrades(0).levels[UpgradeAero], 3);
        QCOMPARE(e.getPlayer().maxSpeed, (kCars[0].maxSpeed + kEngines[0].topSpeedBonus) * upgradeMultiplier(0, UpgradeAero, 3));
        QVERIFY(e.getPlayer().maxSpeed > stockTop);
        QVERIFY(e.getPlayer().brakeRate > stockBrake);

        e.setCarUpgrades(2, top); // another car: the selected one is unchanged
        QCOMPARE(e.getPlayer().maxSpeed, (kCars[0].maxSpeed + kEngines[0].topSpeedBonus) * upgradeMultiplier(0, UpgradeAero, 3));

        CarUpgrades silly;
        silly.levels[UpgradeTyres] = 99;
        silly.levels[UpgradeEngine] = -4;
        e.setCarUpgrades(0, silly);
        QCOMPARE(e.carUpgrades(0).levels[UpgradeTyres], kUpgradeLevels);
        QCOMPARE(e.carUpgrades(0).levels[UpgradeEngine], 0);
    }

    void upgradedCarsAreRecordedWithTheirLevels() {
        GameEngine e;
        e.setSeed(33);
        e.setSelectedCar(1);
        e.setCarUpgrades(1, CarUpgrades());
        e.beginStartSequence();
        QVERIFY(e.isRecording());
        CarUpgrades u;
        u.levels[UpgradeEngine] = 1;
        e.setCarUpgrades(1, u);
        e.beginStartSequence();
        QVERIFY(e.isRecording());
        QCOMPARE(e.lastReplay().setup.upgrades.size(), kCarCount * kUpgradePartCount);
        QCOMPARE(int(e.lastReplay().setup.upgrades[1 * kUpgradePartCount + UpgradeEngine]), 1);
    }
};

QTEST_MAIN(TstUpgrades)
#include "tst_upgrades.moc"
