#include <QDir>
#include <QPixmap>
#include <QtTest>

#include "GameWindow.h"

// Camera view probe (play-test feedback): renders the first-person view on the steepest crest and dip of the hilliest
// circuit and, when APEX_SHOT_DIR is set, saves the pictures so the view can be inspected.
class TstCameraView : public QObject {
    Q_OBJECT

    static void findHills(const Track& t, int& crestZ, int& dipZ) {
        const int len = t.getInfo().segmentLength;
        qreal bestUp = 0, bestDown = 0;
        crestZ = dipZ = 20 * len;
        for (int i = 20; i < t.trackLength() / len - 30; ++i) {
            const qreal slope = t.getSegment(i + 3).elevation - t.getSegment(i).elevation;
            if (slope > bestUp) { bestUp = slope; dipZ = i * len; }       // climbing: the crest hides what is beyond
            if (-slope > bestDown) { bestDown = -slope; crestZ = i * len; } // dropping away
        }
    }

private slots:
    void firstPersonOnHills() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(false);
        GameEngine& e = w.getEngine();
        e.setTrackTheme(THEME_ALPINE_CLIMB);
        e.setTimeOfDay(TIME_DAY);
        PlayerCar& p = e.getPlayerMutable();
        p.thirdPersonView = false;
        int crest = 0, dip = 0;
        findHills(e.getTrack(), crest, dip);
        p.wipersActive = true;
        p.wiperAngle = 36.0; // mid-sweep, so both rest and swept positions can be judged
        const char* names[2] = {"hill_up", "hill_down"};
        const int zs[2] = {dip, crest};
        for (int k = 0; k < 2; ++k) {
            p.worldZ = zs[k] - 900;
            p.speed = 120;
            QPixmap shot(1280, 720);
            w.render(&shot);
            QVERIFY(!shot.isNull());
            if (qEnvironmentVariableIsSet("APEX_SHOT_DIR")) shot.save(QString("%1/view_%2.png").arg(qEnvironmentVariable("APEX_SHOT_DIR"), names[k]));
        }
    }

    // The cockpit at night with the wheel turned and the engine near the limiter: dash tint, strips, hands, shift lights.
    void nightCockpitRenders() {
        auto render = [](TimeOfDay tod) {
            GameWindow w;
            w.skipOnboarding();
            w.resize(1280, 720);
            w.setShowMainMenu(false);
            GameEngine& e = w.getEngine();
            e.setTrackTheme(THEME_NEON_METROPOLIS);
            e.setTimeOfDay(tod);
            PlayerCar& p = e.getPlayerMutable();
            p.thirdPersonView = false;
            p.worldZ = 12000.0;
            p.speed = 210.0;
            p.rpm = 7600;
            p.gear = 5;
            p.steerAngle = 0.6;
            QPixmap px(1280, 720);
            w.render(&px);
            if (qEnvironmentVariableIsSet("APEX_SHOT_DIR")) px.save(QString("%1/view_tod%2.png").arg(qEnvironmentVariable("APEX_SHOT_DIR")).arg(int(tod)));
            return px.toImage();
        };
        const QImage day = render(TIME_DAY), night = render(TIME_NIGHT), sunset = render(TIME_SUNSET);
        QVERIFY(day != night && day != sunset && night != sunset);
        // the dash itself is darker at night: compare a patch of dashboard wood on the right of the console
        auto lum = [](const QImage& i) { return qGray(i.pixel(1150, 640)); };
        QVERIFY2(lum(night) < lum(day), qPrintable(QString("night %1 day %2").arg(lum(night)).arg(lum(day))));
    }

    // Blind spots: a car beside or just behind you must show in the side glass, and an amber warning must light the mirror.
    void carsBesideAreSeenAndWarned() {
        auto render = [](bool cars) {
            GameWindow w;
            w.skipOnboarding();
            w.resize(1280, 720);
            w.setShowMainMenu(false);
            GameEngine& e = w.getEngine();
            e.setTrackTheme(THEME_SUNSET_COAST);
            e.setTimeOfDay(TIME_DAY);
            e.setRaceMode(RaceMode::TimeTrial); // an empty road: the only cars are the ones placed here
            PlayerCar& p = e.getPlayerMutable();
            p.thirdPersonView = false;
            p.worldZ = 9000.0;
            p.x = 0.05;
            p.speed = 120.0;
            if (cars) {
                auto& t = e.getTrafficMutable();
                t.resize(3);
                for (NPCCar& n : t) {
                    n.speed = n.maxSpeed = 120.0;
                    n.type = VEHICLE_SPORTS_RED;
                    n.racerName = "R"; // a rival, so the cars are drawn like the others
                }
                t[0].worldZ = 9000.0 - 80.0;  t[0].x = t[0].targetX = -0.55; // alongside on the left
                t[1].worldZ = 9000.0 - 420.0; t[1].x = t[1].targetX = 0.55;  // behind on the right
                t[2].worldZ = 9000.0 + 200.0; t[2].x = t[2].targetX = -0.55; // just ahead on the left
            }
            QPixmap px(1280, 720);
            w.render(&px);
            if (cars && qEnvironmentVariableIsSet("APEX_SHOT_DIR")) px.save(qEnvironmentVariable("APEX_SHOT_DIR") + "/view_blindspot.png");
            return px.toImage();
        };
        const QImage with = render(true), without = render(false);
        // left side glass (x 0..180, y 100..440) differs when a car is beside you
        int diffLeft = 0, diffRight = 0;
        for (int y = 100; y < 440; y += 2) {
            for (int x = 0; x < 180; x += 2) diffLeft += (with.pixel(x, y) != without.pixel(x, y));
            for (int x = 1100; x < 1280; x += 2) diffRight += (with.pixel(x, y) != without.pixel(x, y));
        }
        QVERIFY2(diffLeft > 300, qPrintable(QString::number(diffLeft)));
        QVERIFY2(diffRight > 100, qPrintable(QString::number(diffRight)));
        // the amber warning edge glow appears on the left screen edge
        const QColor edge(with.pixel(8, 250));
        QVERIFY2(edge.red() > edge.blue() + 25, qPrintable(edge.name()));
    }

    // In the air the camera rises with the car, in both views, and the picture still holds together.
    void airborneViewsRender() {
        for (bool third : {false, true}) {
            auto render = [third](qreal height) {
                GameWindow w;
                w.skipOnboarding();
                w.resize(1280, 720);
                w.setShowMainMenu(false);
                GameEngine& e = w.getEngine();
                e.setTrackTheme(THEME_SUNSET_COAST);
                e.setTimeOfDay(TIME_DAY);
                e.setRaceMode(RaceMode::TimeTrial);
                PlayerCar& p = e.getPlayerMutable();
                p.thirdPersonView = third;
                p.worldZ = 11200.0;
                p.speed = 190.0;
                p.airborne = height > 0;
                p.airHeight = height;
                p.landingShake = 0.0;
                QPixmap px(1280, 720);
                w.render(&px);
                if (height > 0 && qEnvironmentVariableIsSet("APEX_SHOT_DIR")) px.save(QString("%1/view_air_%2.png").arg(qEnvironmentVariable("APEX_SHOT_DIR"), third ? "chase" : "cockpit"));
                return px.toImage();
            };
            const QImage ground = render(0.0), air = render(380.0);
            int diff = 0;
            for (int y = 100; y < 600; y += 3)
                for (int x = 0; x < 1280; x += 3) diff += (ground.pixel(x, y) != air.pixel(x, y));
            QVERIFY2(diff > 2000, qPrintable(QString("%1 view: %2").arg(third ? "chase" : "cockpit").arg(diff)));
        }
    }

    // D7: the ghost shows up in the chase view as a see-through car.
    void ghostIsDrawn() {
        auto render = [](bool ghost) {
            GameWindow w;
            w.skipOnboarding();
            w.resize(1280, 720);
            w.setShowMainMenu(false);
            GameEngine& e = w.getEngine();
            e.setTrackTheme(THEME_SUNSET_COAST);
            e.setTimeOfDay(TIME_DAY);
            e.setRaceMode(RaceMode::TimeTrial); // an empty road, so any difference is the ghost
            PlayerCar& p = e.getPlayerMutable();
            p.thirdPersonView = true;
            p.worldZ = 9000.0;
            p.speed = 100.0;
            if (ghost) e.setGhost(QVector<GhostSample>(40, GhostSample{11500.0f, -0.25f}));
            QPixmap px(1280, 720);
            w.render(&px);
            if (ghost && qEnvironmentVariableIsSet("APEX_SHOT_DIR")) px.save(qEnvironmentVariable("APEX_SHOT_DIR") + "/ghost_view.png");
            return px.toImage();
        };
        const QImage with = render(true), without = render(false);
        int diff = 0;
        for (int y = 100; y < 600; y += 2)
            for (int x = 0; x < 1280; x += 2)
                if (with.pixel(x, y) != without.pixel(x, y)) ++diff;
        QVERIFY2(diff > 40, qPrintable(QString::number(diff)));
    }
};

QTEST_MAIN(TstCameraView)
#include "tst_camera_view.moc"
