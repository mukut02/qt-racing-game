#include <QDir>
#include <QPixmap>
#include <QtTest>

#include "GameWindow.h"

// D13: Garage > Tuning & Paint through the window: keys buy upgrades and paint, the engine follows, the screen draws.
class TstTuningScreen : public QObject {
    Q_OBJECT

    static void resetGarage(PlayerProfile& prof) { // the account may be a leftover of an earlier run
        for (auto& car : prof.carUpgradeLevel)
            for (int& lv : car) lv = 0;
        prof.ownedLiveries = factoryLiveryMask();
        for (int& l : prof.carLivery) l = 0;
    }
    static void key(GameWindow& w, Qt::Key k) { QTest::keyClick(&w, k); }

private slots:
    void buyUpgradesAndPaintWithTheKeyboard() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(true);
        GameEngine& e = w.getEngine();
        PlayerProfile& prof = e.getProfileMutable();
        prof.coins = 50000;
        prof.ownedCars = 0xF;
        prof.wins = 0;
        resetGarage(prof);
        prof.save();
        e.setSelectedCar(0);
        w.showMenuTab(1);
        w.setPreviewCar(0);
        w.showTuning();
        QVERIFY(w.tuningOpen());
        w.setTuningTurn(20.0);
        QPixmap shot(1280, 720);
        w.render(&shot);

        // Focus opens on the tyres row. Enter buys the first tyre level.
        QCOMPARE(prof.upgradeLevel(0, UpgradeTyres), 0);
        const qreal gripBefore = e.getPlayer().gripMultiplier;
        key(w, Qt::Key_Return);
        QCOMPARE(prof.upgradeLevel(0, UpgradeTyres), 1);
        QCOMPARE(prof.coins, 50000 - 900);
        QCOMPARE(e.carUpgrades(0).levels[UpgradeTyres], 1);
        QVERIFY(e.getPlayer().gripMultiplier > gripBefore); // the car now corners better
        QVERIFY(w.garageBannerText().contains("TYRES LEVEL 1"));
        QVERIFY(!w.garageBannerIsError());
        // Down moves to the brakes; Enter again buys those.
        key(w, Qt::Key_Down);
        key(w, Qt::Key_Return);
        QCOMPARE(prof.upgradeLevel(0, UpgradeBrakes), 1);
        // Buying until the coins run out is refused with a message, not a crash.
        prof.coins = 10;
        key(w, Qt::Key_Return);
        QCOMPARE(prof.upgradeLevel(0, UpgradeBrakes), 1);
        QVERIFY(w.garageBannerIsError());
        QVERIFY(w.garageBannerText().contains("NEED"));

        // The paint row: Down to it, Right to pick a livery, Enter buys and applies it.
        prof.coins = 50000;
        key(w, Qt::Key_Down); // aero
        key(w, Qt::Key_Down); // engine
        key(w, Qt::Key_Down); // paint
        key(w, Qt::Key_Right);
        key(w, Qt::Key_Return);
        QCOMPARE(prof.equippedLivery(0), 1);
        QCOMPARE(prof.coins, 50000 - kCars[0].liveries[1].price);
        QPixmap painted(1280, 720);
        w.render(&painted);
        // A win-gated livery is refused and says why.
        key(w, Qt::Key_Right);
        key(w, Qt::Key_Right);
        key(w, Qt::Key_Return);
        QCOMPARE(prof.equippedLivery(0), 1);
        QVERIFY(w.garageBannerIsError());
        QVERIFY(w.garageBannerText().contains("WIN"));

        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            shot.save(shots + "/tuning_stock.png");
            painted.save(shots + "/tuning_painted.png");
        }
        key(w, Qt::Key_Escape); // back to the garage
        w.flushMenuDeferred();
        QVERIFY(!w.tuningOpen());
    }

    void unownedCarCannotBeTuned() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(true);
        PlayerProfile& prof = w.getEngine().getProfileMutable();
        prof.coins = 90000;
        prof.ownedCars = 0x1;
        resetGarage(prof);
        prof.save();
        w.showMenuTab(1);
        w.setPreviewCar(1); // the Vortex, not owned
        w.showTuning();
        key(w, Qt::Key_Return);
        QCOMPARE(prof.upgradeLevel(1, UpgradeTyres), 0);
        QCOMPARE(prof.coins, 90000);
        QVERIFY(w.garageBannerIsError());
        QPixmap shot(1280, 720);
        w.render(&shot);
        QVERIFY(!shot.isNull());
    }

    void everyCarAndLiveryDrawsOnTheTurntable() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(true);
        PlayerProfile& prof = w.getEngine().getProfileMutable();
        prof.ownedCars = 0xF;
        prof.ownedLiveries = ~quint64(0);
        w.showMenuTab(1);
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        for (int car = 0; car < kCarCount; ++car) {
            prof.carLivery[car] = (car % (kLiveriesPerCar - 1)) + 1;
            w.setPreviewCar(car);
            w.showTuning();
            for (int angle : {0, 45, 90, 135, 180, 270}) {
                w.setTuningTurn(angle);
                QPixmap shot(1280, 720);
                w.render(&shot);
                QVERIFY(!shot.isNull());
                if (!shots.isEmpty() && (angle == 45 || angle == 270)) shot.save(QString("%1/turntable_car%2_%3.png").arg(shots).arg(car).arg(angle));
            }
        }
    }
};

QTEST_MAIN(TstTuningScreen)
#include "tst_tuning_screen.moc"
