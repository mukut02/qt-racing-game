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
};

QTEST_MAIN(TstCameraView)
#include "tst_camera_view.moc"
