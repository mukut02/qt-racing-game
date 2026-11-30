#include <functional>
#include <QPixmap>
#include <QtTest>

#include "GameWindow.h"
#include "FxRandom.h"
#include "RasterRenderer.h"
#include "RasterAssets.h"

// Mirrors and contact shadows (offscreen renders): the side mirrors show a car placed behind, the rear mirror reacts to speed,
// the staggered mirror updates run without trouble, and the chase-view shadow is lighter when the car is in the air.
// When APEX_SCREENSHOT_DIR is set, the pictures are saved there for inspection.
class TstMirrors : public QObject {
    Q_OBJECT

    static void save(const QImage& img, const char* name) {
        if (qEnvironmentVariableIsSet("APEX_SCREENSHOT_DIR"))
            img.save(QString("%1/%2.png").arg(qEnvironmentVariable("APEX_SCREENSHOT_DIR"), name));
    }

    // One offscreen frame on an empty road (TimeTrial), the player at worldZ 9000, with the scene set up by tweak.
    static QImage shot(bool third, qreal speed, const std::function<void(GameEngine&)>& tweak, const char* name = nullptr) {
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
        p.worldZ = 9000.0;
        p.speed = speed;
        if (tweak) tweak(e);
        QPixmap px(1280, 720);
        w.render(&px);
        const QImage img = px.toImage();
        if (name) save(img, name);
        return img;
    }

    // A single rival, placed behind (negative relZ) at lateral x.
    static std::function<void(GameEngine&)> carBehind(qreal lat, qreal relZ) {
        return [lat, relZ](GameEngine& e) {
            QVector<NPCCar>& t = e.getTrafficMutable();
            t.clear();
            NPCCar n;
            n.type = VEHICLE_SPORTS_RED;
            n.speed = n.maxSpeed = 120.0;
            n.racerName = "R";
            n.worldZ = 9000.0 + relZ;
            n.x = n.targetX = lat;
            t.append(n);
        };
    }

    static int diffIn(const QImage& a, const QImage& b, const QRect& r) {
        int d = 0;
        for (int y = r.top(); y <= r.bottom(); y += 2)
            for (int x = r.left(); x <= r.right(); x += 2) d += (a.pixel(x, y) != b.pixel(x, y));
        return d;
    }

    static int darkIn(const QImage& img, const QRect& r) {
        int n = 0;
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x) n += (qGray(img.pixel(x, y)) <= 30);
        return n;
    }

private slots:
    // A car 300 m behind, alongside, must show in the left mirror when it is on the left and in the right mirror when on the right.
    void carBehindShowsInBothSideMirrors() {
        const QRect leftMirror(20, 320, 160, 100), rightMirror(1100, 320, 160, 100);
        const QImage none = shot(false, 120.0, nullptr, "mirror_none");
        const QImage again = shot(false, 120.0, nullptr); // control: the same empty scene, rendered again
        const QImage left = shot(false, 120.0, carBehind(-0.5, -300.0), "mirror_car_left");
        const QImage right = shot(false, 120.0, carBehind(0.5, -300.0), "mirror_car_right");
        const int control = diffIn(none, again, leftMirror) + diffIn(none, again, rightMirror);
        const int dl = diffIn(none, left, leftMirror);
        const int dr = diffIn(none, right, rightMirror);
        QVERIFY2(dl > 40 && dl > control, qPrintable(QString("left mirror diff %1 with a car on the left (control %2)").arg(dl).arg(control)));
        QVERIFY2(dr > 40 && dr > control, qPrintable(QString("right mirror diff %1 with a car on the right (control %2)").arg(dr).arg(control)));
    }

    // The rear-view mirror is different at 250 km/h than at 50 km/h (motion blur and vignette grow with speed).
    void rearMirrorChangesWithSpeed() {
        const QRect rear(480, 18, 320, 90);
        const QImage slow = shot(false, 50.0, nullptr, "rear_50kmh");
        const QImage fast = shot(false, 250.0, nullptr, "rear_250kmh");
        const int d = diffIn(slow, fast, rear);
        QVERIFY2(d > 200, qPrintable(QString("rear mirror diff %1").arg(d)));
    }

    // The two side mirrors refresh on alternating frames (updateLeft / updateRight staggered); eight frames in a row must render cleanly.
    void staggeredSideMirrorsRunEightFrames() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.setShowMainMenu(false);
        GameEngine& e = w.getEngine();
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setTimeOfDay(TIME_DAY);
        e.setRaceMode(RaceMode::TimeTrial);
        PlayerCar& p = e.getPlayerMutable();
        p.thirdPersonView = false;
        p.worldZ = 9000.0;
        p.speed = 150.0;
        for (int f = 0; f < 8; ++f) {
            carBehind(f % 2 ? 0.5 : -0.5, -300.0 - 20.0 * f)(e);
            QPixmap px(1280, 720);
            w.render(&px);
            QVERIFY(!px.isNull());
            QVERIFY(px.toImage().pixel(640, 360) != 0);
        }
    }

    // The contact shadow under the car in chase view is lighter and smaller in the air (airHeight 300) than on the ground.
    void shadowFadesInTheAir() {
        const QRect under(640 - 120, 720 - 30, 240, 28);
        const QImage ground = shot(true, 120.0, [](GameEngine& e) { e.getPlayerMutable().airHeight = 0.0; }, "shadow_ground");
        const QImage air = shot(true, 120.0, [](GameEngine& e) { e.getPlayerMutable().airHeight = 300.0; }, "shadow_air");
        const int dg = darkIn(ground, under), da = darkIn(air, under);
        QVERIFY2(dg > da + 20, qPrintable(QString("dark pixels on ground %1, in the air %2").arg(dg).arg(da)));
    }

    // The road's projection for one cockpit or chase frame at a given FOV scale (plan G7). Seeded, so two renders match.
    static QImage renderWithScenery(int level) {
        seedFxRng(20260101);
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setTimeOfDay(TIME_DAY);
        e.setRaceMode(RaceMode::TimeTrial);
        PlayerCar& p = e.getPlayerMutable();
        p.worldZ = 9000.0;
        p.speed = 150.0;
        RasterRenderer r;
        r.setSceneryDensity(level);
        QImage img(1280, 720, QImage::Format_RGB32);
        QPainter painter(&img);
        r.render(painter, e, 1280, 720, 0.016);
        painter.end();
        return img;
    }

    // Scenery density (plan R9): level 0 is the shipped look, thinner levels draw fewer roadside objects, and the
    // setting is clamped to 0..2.
    void sceneryDensityThinsTheRoadside() {
        RasterAssets::instance().initialize();
        const QImage full = renderWithScenery(0);
        QCOMPARE(diffIn(full, renderWithScenery(0), QRect(0, 0, 1280, 720)), 0);
        QVERIFY2(diffIn(full, renderWithScenery(2), QRect(0, 0, 1280, 720)) > 500, "sparse scenery drew the same frame");
        RasterRenderer r;
        r.setSceneryDensity(9);
        QCOMPARE(r.sceneryDensity(), 2);
    }

    static QImage renderWithFov(qreal fov, bool third) {
        seedFxRng(20260101);
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setTimeOfDay(TIME_DAY);
        e.setRaceMode(RaceMode::TimeTrial);
        PlayerCar& p = e.getPlayerMutable();
        p.thirdPersonView = third;
        p.worldZ = 9000.0;
        p.speed = 150.0;
        RasterRenderer r;
        r.setFovScale(fov);
        QImage img(1280, 720, QImage::Format_RGB32);
        QPainter painter(&img);
        r.render(painter, e, 1280, 720, 0.016);
        painter.end();
        return img;
    }

    // FOV kick (plan G7): a wider scale changes the road in the cockpit, but the rear-view mirror is drawn at scale 1.
    void fovScaleChangesTheRoadNotTheRearMirror() {
        RasterAssets::instance().initialize();
        const QImage a = renderWithFov(1.0, false);
        const QImage b = renderWithFov(1.10, false);
        QCOMPARE(diffIn(a, b, QRect(480, 18, 320, 90)), 0); // the rear-view mirror (CockpitRenderer.cpp)
        QVERIFY2(diffIn(a, b, QRect(0, 300, 1280, 400)) > 1000, "the road did not change with the FOV scale");
        QCOMPARE(renderWithFov(1.0, true).width(), 1280); // the chase view renders at the same scale
    }

    // Scenery density (plan R9): the default draws everything, and thinning changes the frame.
    static QImage renderWithDensity(int level, bool setIt) {
        seedFxRng(20260101);
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setTimeOfDay(TIME_DAY);
        e.setRaceMode(RaceMode::TimeTrial);
        PlayerCar& p = e.getPlayerMutable();
        p.thirdPersonView = true;
        p.worldZ = 9000.0;
        p.speed = 150.0;
        RasterRenderer r;
        if (setIt) r.setSceneryDensity(level);
        QImage img(1280, 720, QImage::Format_RGB32);
        QPainter painter(&img);
        r.render(painter, e, 1280, 720, 0.016);
        painter.end();
        return img;
    }

    void sceneryDensityThinsOnlyWhenAsked() {
        RasterAssets::instance().initialize();
        const QImage dflt = renderWithDensity(0, false);
        QCOMPARE(renderWithDensity(0, true), dflt); // FULL is the unchanged default
        QCOMPARE(RasterRenderer().sceneryDensity(), 0);
        QVERIFY2(diffIn(dflt, renderWithDensity(2, true), QRect(0, 0, 1280, 720)) > 500, "sparse scenery drew the same frame");
    }
};

QTEST_MAIN(TstMirrors)
#include "tst_mirrors.moc"
