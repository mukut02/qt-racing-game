#include <QPixmap>
#include <QSettings>
#include <QtTest>
#include <functional>

#include "GameWindow.h"

// Cockpit dashboard probes: warning lights (K3), pedals (K4), the camera hint (K6a) and the infotainment default (K6b).
// Every frame is 1280 x 720 in daylight with the car at rest, so the only differences between two frames are the ones
// the test changes. When APEX_SCREENSHOT_DIR is set the frames are saved there for a visual check.
class TstCockpitDash : public QObject {
    Q_OBJECT

    static QImage renderWith(const std::function<void(PlayerCar&)>& setup, const QString& shotName = QString()) {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(false);
        GameEngine& e = w.getEngine();
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setTimeOfDay(TIME_DAY);
        e.setRaceMode(RaceMode::TimeTrial); // an empty road
        PlayerCar& p = e.getPlayerMutable();
        p.thirdPersonView = false;
        p.worldZ = 9000.0;
        p.speed = 0;
        p.rpm = 900;
        p.raceTime = 10.0; // past the self-test and the camera hint
        setup(p);
        QPixmap px(1280, 720);
        w.render(&px);
        QImage img = px.toImage();
        if (!shotName.isEmpty() && qEnvironmentVariableIsSet("APEX_SCREENSHOT_DIR"))
            img.save(qEnvironmentVariable("APEX_SCREENSHOT_DIR") + "/" + shotName);
        return img;
    }

    // Number of pixels (sampled every 2) that differ between two frames inside a rectangle.
    static int diffIn(const QImage& a, const QImage& b, const QRect& r) {
        int diff = 0;
        for (int y = r.top(); y < r.bottom(); y += 2)
            for (int x = r.left(); x < r.right(); x += 2) diff += (a.pixel(x, y) != b.pixel(x, y));
        return diff;
    }

private slots:
    // K3: a damaged engine lights the warning lamps just right of the tachometer.
    void engineDamageLightsWarningLamps() {
        const QImage lit = renderWith([](PlayerCar& p) { p.damage[PlayerCar::PartEngine] = 0.6; }, "cockpit_engine_damage.png");
        const QImage dark = renderWith([](PlayerCar&) {}, "cockpit_no_damage.png");
        const QRect lampColumn(505, 460, 30, 160); // beside the tachometer, clear of its face
        const int diff = diffIn(lit, dark, lampColumn);
        QVERIFY2(diff > 150, qPrintable(QString("lamp column differs by %1 samples").arg(diff)));
    }

    // K4: holding the throttle or the brake presses the matching pedal, so its pixels change.
    void pressedPedalsMove() {
        const QImage rest = renderWith([](PlayerCar&) {});
        const QImage gas = renderWith([](PlayerCar& p) { p.isAccelerating = true; }, "cockpit_pedal_throttle.png");
        const QImage brake = renderWith([](PlayerCar& p) { p.isBraking = true; }, "cockpit_pedal_brake.png");
        const QRect gasPedal(1150, 598, 130, 122), brakePedal(1060, 600, 110, 120);
        QVERIFY2(diffIn(gas, rest, gasPedal) > 200, qPrintable(QString("throttle pedal differs by %1").arg(diffIn(gas, rest, gasPedal))));
        QVERIFY2(diffIn(brake, rest, brakePedal) > 200, qPrintable(QString("brake pedal differs by %1").arg(diffIn(brake, rest, brakePedal))));
    }

    // K6a: the camera button names the view the C key switches to, and the old "3RD PERSON VIEW" text is gone from the
    // cockpit. The text is checked through the helper the HUD draws with, since the pixels cannot be read back as text.
    void cameraHintNamesTheOtherView() {
        PlayerCar cockpit;
        cockpit.thirdPersonView = false;
        cockpit.raceTime = 3.0;
        QCOMPARE(RasterRenderer::cameraHintText(cockpit), QString("CHASE [C]"));
        cockpit.raceTime = 6.5; // the hint is only shown for the first six seconds of a race
        QVERIFY(RasterRenderer::cameraHintText(cockpit).isEmpty());

        PlayerCar chase;
        chase.thirdPersonView = true;
        chase.raceTime = 30.0;
        QCOMPARE(RasterRenderer::cameraHintText(chase), QString("1ST PERSON VIEW [C]"));
        QVERIFY(!RasterRenderer::cameraHintText(chase).contains("3RD PERSON"));
        QVERIFY(!RasterRenderer::cameraHintText(cockpit).contains("3RD PERSON"));
    }

    // K6b: a new race opens on the GPS tab; a tab the player chose by hand is remembered in QSettings.
    void raceStartsOnGpsUnlessChosen() {
        QSettings settings;
        const QVariant previous = settings.value("cockpit/infoTab");
        settings.remove("cockpit/infoTab");
        {
            GameWindow w;
            w.skipOnboarding();
            w.setShowMainMenu(false);
            w.getEngine().setRaceMode(RaceMode::TimeTrial);
            QCOMPARE(static_cast<int>(w.getEngine().getInfotainment().mode), static_cast<int>(INFO_MODE_RADAR));
        }
        // The player clicks the CAR tab of the infotainment screen (1280 x 720 cockpit: the strip is at y 505..527, the
        // tabs are 88 px wide from x 615). The choice is stored and the next race opens on it.
        {
            GameWindow w;
            w.skipOnboarding();
            w.resize(1280, 720);
            w.setShowMainMenu(false);
            w.getEngine().setRaceMode(RaceMode::TimeTrial);
            w.getEngine().getPlayerMutable().thirdPersonView = false;
            QTest::mouseClick(&w, Qt::LeftButton, Qt::NoModifier, QPoint(923, 516));
            QCOMPARE(static_cast<int>(w.getEngine().getInfotainment().mode), static_cast<int>(INFO_MODE_CAR));
            QCOMPARE(settings.value("cockpit/infoTab").toInt(), static_cast<int>(INFO_MODE_CAR));
        }
        {
            GameWindow w;
            w.skipOnboarding();
            w.setShowMainMenu(false);
            w.getEngine().setRaceMode(RaceMode::TimeTrial);
            QCOMPARE(static_cast<int>(w.getEngine().getInfotainment().mode), static_cast<int>(INFO_MODE_CAR));
        }
        if (previous.isValid()) settings.setValue("cockpit/infoTab", previous);
        else settings.remove("cockpit/infoTab");
    }
};

QTEST_MAIN(TstCockpitDash)
#include "tst_cockpit_dash.moc"
