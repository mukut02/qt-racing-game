#include <QtTest>

#include "GameData.h"

// data/*.json is embedded and loaded at first use; these checks pin the values the game depends on.
class TstGameData : public QObject {
    Q_OBJECT
private slots:
    void carsAndEnginesLoad() {
        QCOMPARE(QString(kCars[0].name), QStringLiteral("APEX GT-R"));
        QCOMPARE(kCars[0].price, 0);
        QCOMPARE(kCars[1].price, 32000);
        QCOMPARE(kCars[3].sprite, VEHICLE_SUV_BLACK);
        QCOMPARE(kCars[2].accentRgb, 0xFFB52Eu);
        QCOMPARE(kCarDisplayOrder[3], 1);
        QCOMPARE(kEngines[4].price, 45000);
        QCOMPARE(kEngines[4].horsepower, 1500);
        QCOMPARE(QString(kEngines[1].name), QStringLiteral("TWIN-TURBO V6"));
    }

    void economyMatchesTheDocumentedPayouts() {
        const int expected[] = {500, 350, 250, 160, 110, 70, 70};
        for (int pos = 1; pos <= 7; ++pos) QCOMPARE(basePositionCoins(pos), expected[pos - 1]);
        QCOMPARE(economy().startingCoins, 500);
        const CoinReward r = computeCoinReward(1, 2, true, 0); // P1, hardest tier, multiplayer, no crashes
        QCOMPARE(r.total, qRound((500 + 100) * 2.5 * 1.25));
        QCOMPARE(computeCoinReward(9, 0, false, 3).total, 70);
    }

    void tracksAndDriversLoad() {
        QCOMPARE(trackMeta(THEME_ALPINE_CLIMB).name, QStringLiteral("Alpine Summit Ridge"));
        QCOMPARE(trackMeta(THEME_ALPINE_CLIMB).difficulty, 5);
        QCOMPARE(driverData().drivers.size(), 15);
        QCOMPARE(driverData().difficulties[2].rivalCount, 15);
        QCOMPARE(driverData().drivers[0].name, QStringLiteral("VORTEX GT"));
    }

    void feelStrengthsLoadAndStayInRange() {
        const FeelData& f = feel();
        QCOMPARE(f.headOnShake, 1.0);
        QCOMPARE(f.damageFlashSeconds, 1.2);
        QVERIFY(f.headOnShake > f.rearEndShake && f.rearEndShake > f.sideswipeShake);
        QVERIFY(f.sideswipeShake > f.hardLandingShake && f.hardLandingShake > 0.0);
        for (qreal v : {f.headOnShake, f.rearEndShake, f.sideswipeShake, f.hardLandingShake}) QVERIFY(v >= 0.0 && v <= 1.0);
        QVERIFY(f.impactShakeDecayPerSecond > 0.0);
        QVERIFY(f.shakeGain > 0.0 && f.shakeMagnitudeMax > 0.0);
        QVERIFY(f.damageFlashSeconds > 0.2); // the white flash window is the last 0.2 s
    }

    void ceremonyStrengthsLoadAndStayInRange() {
        const FeelData::Ceremony& c = feel().ceremony;
        QCOMPARE(c.flybySeconds, 2.6);
        QCOMPARE(c.finishSlowScale, 0.3);
        QCOMPARE(c.orbitPeriodSeconds, 12.0);
        QCOMPARE(c.splitPopSeconds, 2.5);
        QVERIFY(c.flybyReducedSeconds < c.flybySeconds);
        QVERIFY(c.finishSlowScale > 0.0 && c.finishSlowScale < 1.0);
        QVERIFY(c.orbitSide >= 0.0 && c.orbitHeight >= 0.0 && c.orbitPullBack >= 0.0);
        QVERIFY(c.orbitRampSeconds > 0.0 && c.finalSectorBannerSeconds > 0.0);
    }

    void juiceStrengthsLoadAndStayInRange() {
        const FeelData::Juice& j = feel().juice;
        QCOMPARE(j.hitStopScale, 0.15);
        QCOMPARE(j.hitStopSeconds, 0.075);
        QCOMPARE(j.fovSpeedStartKmh, 180.0);
        QCOMPARE(j.fovSpeedFullKmh, 300.0);
        QCOMPARE(j.tickerRows, 3);
        QVERIFY(j.hitStopScale >= 0.05 && j.hitStopScale <= 1.0);
        QVERIFY(j.hitStopSeconds >= 0.06 && j.hitStopSeconds <= 0.09);
        QVERIFY(j.hitStopMinSeverity >= 0.0 && j.hitStopMinSeverity <= 1.0);
        QVERIFY(j.hitStopCooldownSeconds >= 0.0);
        QVERIFY(j.fovSpeedFullKmh > j.fovSpeedStartKmh);
        QVERIFY(j.fovSpeedMax >= 0.0 && j.fovSpeedMax <= 0.2);
        QVERIFY(j.fovMax >= 0.0 && j.fovMax <= 0.2);
        QVERIFY(j.fovBoostKick >= 0.0 && j.fovNearMissPulse >= 0.0 && j.fovPulseSeconds > 0.0);
        QVERIFY(j.fovSmoothingPerSecond > 0.0);
        QVERIFY(j.kerbShakePx >= 0.0 && j.kerbShakeSeconds > 0.0 && j.kerbCooldownSeconds >= 0.0);
        QVERIFY(j.bannerMinSeconds > 0.0 && j.bannerMaxSeconds > j.bannerMinSeconds);
        QVERIFY(j.tickerRows >= 1 && j.tickerSeconds > 0.0);
    }

    void tyreAndFuelDataLoad() {
        const TyreFuelData& t = tyreFuel();
        QCOMPARE(t.compounds.size(), 3);
        QCOMPARE(t.compounds[0].id, QStringLiteral("soft"));
        QCOMPARE(t.compounds[2].wearRate, 0.6);
        QCOMPARE(t.fuelTank, 100.0);
        QCOMPARE(t.pitEntryFraction, 0.30);
        QCOMPARE(t.pitLength, 6000.0);
        QCOMPARE(t.rivalMaxSlowdown, 0.04);
    }

    void everyDifficultyHasEnoughDrivers() {
        for (const DifficultySpec& d : driverData().difficulties) QVERIFY(d.rivalCount <= driverData().drivers.size());
    }
};

QTEST_GUILESS_MAIN(TstGameData)
#include "tst_gamedata.moc"
