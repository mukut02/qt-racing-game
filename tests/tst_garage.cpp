#include <QDateTime>
#include <QDir>
#include <QRandomGenerator>
#include <QtTest>

#include "GameEngine.h"
#include "GarageStats.h"
#include "PlayerProfile.h"
#include "RasterAssets.h"
#include "RasterRenderer.h"
#include <QDir>
#include <QImage>

// D13: bought upgrades and liveries (profile, persistence, prices), the garage's stat numbers, the turntable maths and
// the palette-swap liveries.
class TstGarage : public QObject {
    Q_OBJECT

    static QString uniqueUser() {
        static int n = 0;
        return QStringLiteral("garage_%1_%2").arg(QDateTime::currentMSecsSinceEpoch() % 100000000).arg(++n);
    }
    static PlayerProfile makeProfile(int coins = 100000, quint32 cars = 0xF, int wins = 0) {
        PlayerProfile p;
        p.load();
        QString err;
        const QString name = uniqueUser();
        if (!p.registerAccount(name, "password123", err)) qFatal("register: %s", qPrintable(err));
        p.coins = coins;
        p.ownedCars = cars;
        p.wins = wins;
        p.save();
        return p;
    }

private slots:
    void initTestCase() { RasterAssets::instance().initialize(); }

    void dataTablesLoad() {
        for (int c = 0; c < kCarCount; ++c) {
            QCOMPARE(kCars[c].liveries[0].price, 0);
            QVERIFY(!kCars[c].liveries[0].recolour);
            for (int l = 1; l < kLiveriesPerCar; ++l) QVERIFY(kCars[c].liveries[l].recolour);
            QVERIFY(qstrlen(kCars[c].liveries[1].name) > 0);
        }
        QCOMPARE(upgradePrice(UpgradeTyres, 1), 900);
        QCOMPARE(upgradePrice(UpgradeEngine, 3), 8500);
        QCOMPARE(upgradePrice(UpgradeEngine, 4), 0);
        quint64 expectFactory = 0;
        for (int c = 0; c < kCarCount; ++c) expectFactory |= quint64(1) << (c * kLiveriesPerCar);
        QCOMPARE(factoryLiveryMask(), expectFactory);
    }

    void upgradesAreBoughtOneLevelAtATimeAndKept() {
        PlayerProfile p = makeProfile(20000);
        const QString user = p.username;
        QCOMPARE(p.nextUpgradePrice(0, UpgradeTyres), 900);
        QVERIFY(p.buyUpgrade(0, UpgradeTyres));
        QCOMPARE(p.coins, 20000 - 900);
        QCOMPARE(p.upgradeLevel(0, UpgradeTyres), 1);
        QCOMPARE(p.nextUpgradePrice(0, UpgradeTyres), 2400);
        QVERIFY(p.buyUpgrade(0, UpgradeTyres));
        QVERIFY(p.buyUpgrade(0, UpgradeTyres));
        QCOMPARE(p.upgradeLevel(0, UpgradeTyres), 3);
        QVERIFY(!p.buyUpgrade(0, UpgradeTyres)); // maxed out
        QCOMPARE(p.nextUpgradePrice(0, UpgradeTyres), 0);
        QCOMPARE(p.coins, 20000 - 900 - 2400 - 5200);
        // The engine gets the levels.
        GameEngine e;
        e.getProfileMutable() = p;
        e.syncGarageFromProfile();
        QCOMPARE(e.carUpgrades(0).levels[UpgradeTyres], 3);
        // Signing out and back in finds them.
        p.logout();
        QString err;
        PlayerProfile q;
        q.load();
        QVERIFY(q.loginAccount(user, "password123", err));
        QCOMPARE(q.upgradeLevel(0, UpgradeTyres), 3);
        QCOMPARE(q.coins, 20000 - 900 - 2400 - 5200);
    }

    void upgradesNeedTheCarAndTheCoins() {
        PlayerProfile p = makeProfile(1000, 0x1); // only the starter car
        QVERIFY(!p.buyUpgrade(1, UpgradeTyres));  // not owned
        QVERIFY(p.buyUpgrade(0, UpgradeTyres));   // 900
        QVERIFY(!p.buyUpgrade(0, UpgradeTyres));  // 2,400 with 100 left
        QCOMPARE(p.coins, 100);
        QVERIFY(!p.buyUpgrade(-1, 0));
        QVERIFY(!p.buyUpgrade(0, 9));
    }

    void liveriesAreBoughtEquippedAndGatedByWins() {
        PlayerProfile p = makeProfile(10000);
        QVERIFY(p.ownsLivery(0, 0));
        QCOMPARE(p.equippedLivery(0), 0);
        QVERIFY(!p.equipLivery(0, 1)); // not owned yet
        const int price = kCars[0].liveries[1].price;
        QVERIFY(p.buyLivery(0, 1));
        QCOMPARE(p.coins, 10000 - price);
        QVERIFY(p.equipLivery(0, 1));
        QCOMPARE(p.equippedLivery(0), 1);
        QVERIFY(!p.buyLivery(0, 1)); // already owned
        // The win-gated one is free but needs the wins.
        QVERIFY(kCars[0].liveries[3].unlockWins > 0 && kCars[0].liveries[3].price == 0);
        QVERIFY(!p.liveryUnlocked(0, 3));
        QVERIFY(!p.buyLivery(0, 3));
        p.wins = kCars[0].liveries[3].unlockWins;
        QVERIFY(p.liveryUnlocked(0, 3));
        QVERIFY(p.buyLivery(0, 3));
        QCOMPARE(p.coins, 10000 - price); // free
        QVERIFY(p.equipLivery(0, 3));
        // It survives a sign-in. (wins are saved with the profile)
        p.save();
        const QString user = p.username;
        p.logout();
        QString err;
        PlayerProfile q;
        q.load();
        QVERIFY(q.loginAccount(user, "password123", err));
        QCOMPARE(q.equippedLivery(0), 3);
        QVERIFY(q.ownsLivery(0, 1) && q.ownsLivery(0, 3) && !q.ownsLivery(0, 2));
    }

    void aLiveryOfAnUnownedCarCannotBeBought() {
        PlayerProfile p = makeProfile(50000, 0x1);
        QVERIFY(!p.buyLivery(2, 1));
        QVERIFY(!p.ownsLivery(2, 1));
    }

    void statsMatchTheEngineForRandomBuilds() {
        QRandomGenerator rng(7);
        GameEngine e;
        for (int i = 0; i < 40; ++i) {
            const int car = rng.bounded(kCarCount), eng = rng.bounded(kEngineCount);
            CarUpgrades u;
            for (int& lv : u.levels) lv = rng.bounded(kUpgradeLevels + 1);
            e.setCarUpgrades(car, u);
            e.getPlayerMutable().selectedEngine = eng;
            e.getPlayerMutable().selectedCar = car;
            e.setSelectedEngine(eng);
            e.setSelectedCar(car);
            const PlayerCar& pc = e.getPlayer();
            const garage::CarStats s = garage::statsFor(car, eng, u, PlayerCar().brakeRate);
            QCOMPARE(s.topSpeed, pc.maxSpeed);
            QCOMPARE(s.accel, pc.accelRate);
            QCOMPARE(s.handling, pc.gripMultiplier);
            QCOMPARE(s.braking, pc.brakeRate);
        }
    }

    void nextLevelRaisesExactlyOneStat() {
        CarUpgrades u;
        const qreal b = PlayerCar().brakeRate;
        const garage::CarStats now = garage::statsFor(0, 0, u, b);
        const garage::CarStats brakes = garage::statsAfterNext(0, 0, u, UpgradeBrakes, b);
        QVERIFY(brakes.braking > now.braking);
        QCOMPARE(brakes.topSpeed, now.topSpeed);
        QCOMPARE(brakes.accel, now.accel);
        QCOMPARE(brakes.handling, now.handling);
        u.levels[UpgradeTyres] = kUpgradeLevels;
        const garage::CarStats maxed = garage::statsAfterNext(0, 0, u, UpgradeTyres, b); // nothing more to add
        QCOMPARE(maxed.handling, garage::statsFor(0, 0, u, b).handling);
    }

    void turntableCrossFadesSideAndEnd() {
        const garage::TurntableView side = garage::turntable(0);
        QCOMPARE(side.sideScale, 1.0);
        QVERIFY(side.endScale < 1e-9);
        QVERIFY(side.sideFacingLeft);
        const garage::TurntableView rear = garage::turntable(90);
        QVERIFY(rear.sideScale < 1e-9);
        QCOMPARE(rear.endScale, 1.0);
        QVERIFY(rear.endIsRear);
        QVERIFY(!garage::turntable(180).sideFacingLeft);
        QVERIFY(!garage::turntable(270).endIsRear);
        const garage::TurntableView mid = garage::turntable(45);
        QVERIFY(qAbs(mid.sideAlpha + mid.endAlpha - 1.0) < 1e-9); // the fade always adds to one
        QVERIFY(qAbs(garage::turntable(30).sideScale - garage::turntable(-30).sideScale) < 1e-9);
    }

    void liveryRecolorsTheBodyAndLeavesTheRest() {
        RasterAssets& a = RasterAssets::instance();
        for (int car = 0; car < kCarCount; ++car) {
            const QImage& factory = a.getLiveryVehicle(car, 0, true, false, false, false);
            QCOMPARE(&factory, &a.getVehicle(kCars[car].sprite, true, false, false, false)); // factory paint = the normal sprite
            const QImage& painted = a.getLiveryVehicle(car, 1, true, false, false, false);
            QCOMPARE(painted.size(), factory.size());
            QVERIFY(painted != factory);
            int changed = 0, same = 0, alphaChanged = 0;
            for (int y = 0; y < factory.height(); ++y) {
                for (int x = 0; x < factory.width(); ++x) {
                    const QRgb f = factory.pixel(x, y), q = painted.pixel(x, y);
                    if (qAlpha(f) != qAlpha(q)) ++alphaChanged;
                    if (qAlpha(f) > 200) (f == q ? same : changed)++;
                }
            }
            QCOMPARE(alphaChanged, 0);          // the silhouette never changes
            QVERIFY2(changed > 600, "the body should be a good part of the sprite");
            QVERIFY2(same > changed / 4, "glass, tyres, lights and trim keep their colours");
            // cached: the same object comes back
            QCOMPARE(&painted, &a.getLiveryVehicle(car, 1, true, false, false, false));
        }
    }

    void liveriesChangeTheBodyHueTowardsTheTarget() {
        RasterAssets& a = RasterAssets::instance();
        // The Vortex is red; its MIDNIGHT livery is dark blue-grey: the dominant body pixels should no longer be red.
        const int car = 1;
        const QImage& red = a.getLiveryVehicle(car, 0, true, false, false, false);
        const QImage& blue = a.getLiveryVehicle(car, 1, true, false, false, false);
        auto redShare = [](const QImage& img) {
            int red = 0, total = 0;
            for (int y = 0; y < img.height(); ++y)
                for (int x = 0; x < img.width(); ++x) {
                    const QColor c = QColor::fromRgb(img.pixel(x, y));
                    if (qAlpha(img.pixel(x, y)) < 200) continue;
                    ++total;
                    if (c.red() > 150 && c.green() < 70 && c.blue() < 80) ++red;
                }
            return total ? double(red) / total : 0.0;
        };
        QVERIFY(redShare(red) > 0.15);
        QVERIFY(redShare(blue) < redShare(red) / 4);
    }

    // The chase-view car is drawn by code, not from a sprite; its body paint follows the equipped livery too.
    void chaseViewCarWearsItsLivery() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        e.getPlayerMutable().thirdPersonView = true;
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        for (int car = 0; car < kCarCount; ++car) {
            e.getProfileMutable().ownedCars = 0xF;
            e.getProfileMutable().selectedCar = car;
            e.getPlayerMutable().selectedCar = car;
            e.setSelectedCar(car);
            auto shot = [&](int livery) {
                e.getProfileMutable().carLivery[car] = livery;
                RasterRenderer r;
                QImage img(1280, 720, QImage::Format_RGB32);
                QPainter p(&img);
                r.render(p, e, 1280, 720, 0.016);
                p.end();
                return img;
            };
            const QImage factory = shot(0), painted = shot(1);
            if (!shots.isEmpty()) {
                QDir().mkpath(shots);
                factory.copy(380, 380, 520, 340).save(QString("%1/chase_car%2_factory.png").arg(shots).arg(car));
                painted.copy(380, 380, 520, 340).save(QString("%1/chase_car%2_livery1.png").arg(shots).arg(car));
            }
            int differing = 0;
            for (int y = 400; y < 720; ++y)
                for (int x = 420; x < 860; ++x)
                    if (factory.pixel(x, y) != painted.pixel(x, y)) ++differing;
            QVERIFY2(differing > 1500, qPrintable(QString("car %1: the livery should change the body (%2 pixels)").arg(car).arg(differing)));
            e.getProfileMutable().carLivery[car] = 0;
        }
    }

    void tooHighALiveryIndexIsClamped() {
        RasterAssets& a = RasterAssets::instance();
        QCOMPARE(&a.getLiveryVehicle(0, 99, true, false, false, false), &a.getLiveryVehicle(0, kLiveriesPerCar - 1, true, false, false, false));
        QCOMPARE(&a.getLiveryVehicle(99, -4, true, false, false, false), &a.getLiveryVehicle(kCarCount - 1, 0, true, false, false, false));
    }
};

QTEST_MAIN(TstGarage)
#include "tst_garage.moc"
