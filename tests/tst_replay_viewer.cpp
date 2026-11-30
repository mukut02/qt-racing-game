#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include "GameEngine.h"
#include "ReplayStore.h"
#include "ReplayViewer.h"
#include "GameWindow.h"
#include <QDir>
#include <QPixmap>

// D7: the replay viewer: list, play, pause, speed, seek, cameras, and leaving everything as it found it.
class TstReplayViewer : public QObject {
    Q_OBJECT

    static Replay record(quint32 seed) {
        ReplaySetup s;
        s.seed = seed;
        s.theme = THEME_ALPINE_CLIMB;
        s.timeOfDay = TIME_DAY;
        s.difficulty = DIFFICULTY_EASY;
        s.mode = 0;
        s.startSequence = true;
        GameEngine e;
        Replay::configure(e, s);
        e.beginRecording(true);
        InputFrame in;
        in.set(InputFrame::Throttle, true);
        for (int tick = 0; tick < 60000 && !e.lastReplay().finished; ++tick) {
            e.setInput(in);
            e.update(GameEngine::kSimDt);
        }
        return e.lastReplay();
    }

private slots:
    void helpers() {
        QCOMPARE(ReplayViewer::clock(63.41), QStringLiteral("1:03.4"));
        QCOMPARE(ReplayViewer::clock(-2.0), QStringLiteral("0:00.0"));
        QCOMPARE(ReplayViewer::nextSpeed(1.0, +1), 2.0);
        QCOMPARE(ReplayViewer::nextSpeed(4.0, +1), 4.0);
        QCOMPARE(ReplayViewer::nextSpeed(0.25, -1), 0.25);
        QCOMPARE(ReplayViewer::nextSpeed(1.0, -1), 0.5);
    }

    void listsLastRaceAndSavedRunsAndWatchesOne() {
        QTemporaryDir dir;
        qputenv("APEX_REPLAY_DIR", dir.path().toUtf8());
        const Replay r = record(51);
        QVERIFY(r.isValid());
        QVERIFY(ReplayStore::saveIfBest(r));
        QCOMPARE(ReplayStore::listAll().size(), 1);

        GameEngine e;
        e.setTrackTheme(THEME_NEON_METROPOLIS); // not the replay's track
        e.setRaceMode(RaceMode::Elimination);
        e.setStartStyle(StartStyle::Rolling);
        CarUpgrades mine;
        mine.levels[UpgradeTyres] = 2;
        e.setCarUpgrades(0, mine);
        const int coins = e.getProfile().coins;

        ReplayViewer v;
        QVERIFY(!v.active());
        v.open(e, &r);
        QCOMPARE(v.phase(), ReplayViewer::Phase::Browsing);
        QCOMPARE(v.entryCount(), 2); // the race just driven and the saved best
        QVERIFY(v.handleKey(Qt::Key_Down, e));
        QCOMPARE(v.selected(), 1);
        QVERIFY(v.handleKey(Qt::Key_Up, e));
        QVERIFY(v.handleKey(Qt::Key_Return, e));
        QCOMPARE(v.phase(), ReplayViewer::Phase::Watching);
        QCOMPARE(e.getCurrentTheme(), THEME_ALPINE_CLIMB); // the engine is in the recorded race
        QCOMPARE(e.raceMode(), RaceMode::Classic);
        QVERIFY(e.playbackMode());

        // Playback runs, pauses and changes speed.
        v.update(e, 12.0); // past the lights
        const quint64 z1 = e.stateHash();
        v.handleKey(Qt::Key_Space, e); // pause
        v.update(e, 5.0);
        QCOMPARE(e.stateHash(), z1);
        v.handleKey(Qt::Key_Space, e); // play
        v.handleKey(Qt::Key_BracketRight, e);
        v.update(e, 2.0);
        QVERIFY(e.stateHash() != z1);

        // Cameras: chase, cockpit, TV.
        QCOMPARE(v.camera(), ReplayViewer::Camera::Chase);
        QVERIFY(e.getPlayer().thirdPersonView);
        QVERIFY(!v.cameraRig(e).active);
        v.handleKey(Qt::Key_C, e);
        QCOMPARE(v.camera(), ReplayViewer::Camera::Cockpit);
        QVERIFY(!e.getPlayer().thirdPersonView);
        v.handleKey(Qt::Key_C, e);
        QCOMPARE(v.camera(), ReplayViewer::Camera::Tv);
        const RasterRenderer::CameraRig rig = v.cameraRig(e);
        QVERIFY(rig.active);
        QVERIFY(rig.zOffset < 0.0 && rig.zOffset > -6500.0); // a fixed point behind the car

        // Seeking is exact: the same moment twice is the same state.
        v.handleKey(Qt::Key_R, e);
        v.handleKey(Qt::Key_Right, e);
        v.handleKey(Qt::Key_Right, e);
        const quint64 h = e.stateHash(); // 10 s in
        v.update(e, 3.0);
        QVERIFY(e.stateHash() != h);
        v.handleKey(Qt::Key_R, e);
        v.handleKey(Qt::Key_Right, e);
        v.handleKey(Qt::Key_Right, e);
        QCOMPARE(e.stateHash(), h);

        // Watching to the end pays and saves nothing.
        v.handleKey(Qt::Key_BracketRight, e);
        v.handleKey(Qt::Key_BracketRight, e);
        for (int i = 0; i < 4000 && e.getPlayer().raceFinished == false; ++i) v.update(e, 0.5);
        QVERIFY(e.getPlayer().raceFinished);
        QCOMPARE(e.getProfile().coins, coins);

        // Esc leaves to the list, and the garage and settings are back as they were.
        v.handleKey(Qt::Key_Escape, e);
        QCOMPARE(v.phase(), ReplayViewer::Phase::Browsing);
        QCOMPARE(e.getCurrentTheme(), THEME_NEON_METROPOLIS);
        QCOMPARE(e.raceMode(), RaceMode::Elimination);
        QCOMPARE(e.startStyle(), StartStyle::Rolling);
        QCOMPARE(e.carUpgrades(0).levels[UpgradeTyres], 2);
        QVERIFY(!e.playbackMode());
        v.handleKey(Qt::Key_Escape, e);
        QVERIFY(v.exitRequested());
        v.close(e);
        QVERIFY(!v.active());
        qunsetenv("APEX_REPLAY_DIR");
    }

    // Through the window: the keys reach the viewer, never the car, and the window comes back to Home on Esc.
    void windowRoutesKeysAndPaintsTheBar() {
        QTemporaryDir dir;
        qputenv("APEX_REPLAY_DIR", dir.path().toUtf8());
        const Replay r = record(52);
        QVERIFY(ReplayStore::saveIfBest(r));
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.showReplayViewer();
        QCOMPARE(w.replayViewer().phase(), ReplayViewer::Phase::Browsing);
        QVERIFY(w.replayViewer().entryCount() >= 1);
        QPixmap list(1280, 720);
        w.render(&list);
        QTest::keyClick(&w, Qt::Key_Return); // watch the first entry
        QCOMPARE(w.replayViewer().phase(), ReplayViewer::Phase::Watching);
        const quint64 before = w.getEngine().stateHash();
        QTest::keyClick(&w, Qt::Key_Up); // speed up, not accelerate
        QCOMPARE(w.getEngine().getPlayer().speed, 0.0);
        QCOMPARE(w.getEngine().stateHash(), before);
        QPixmap bar(1280, 720);
        w.render(&bar);
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            list.save(shots + "/replay_list.png");
            bar.save(shots + "/replay_watch.png");
        }
        QTest::keyClick(&w, Qt::Key_Escape); // back to the list
        QCOMPARE(w.replayViewer().phase(), ReplayViewer::Phase::Browsing);
        QTest::keyClick(&w, Qt::Key_Escape); // out of the viewer
        QVERIFY(!w.replayViewer().active());
        qunsetenv("APEX_REPLAY_DIR");
    }

    void bestLapsScreenListsTheSavedRunsFastestFirst() {
        QTemporaryDir dir;
        qputenv("APEX_REPLAY_DIR", dir.path().toUtf8());
        GameWindow w;
        {
            auto empty = w.bestLapsScreenForTest();
            auto* list = dynamic_cast<UiList*>(empty->widget(0));
            QVERIFY(list);
            QVERIFY(list->items[0].contains("NO FINISHED RACES"));
        }
        const Replay r = record(53);
        QVERIFY(ReplayStore::saveIfBest(r));
        auto screen = w.bestLapsScreenForTest();
        auto* list = dynamic_cast<UiList*>(screen->widget(0));
        QVERIFY(list);
        QCOMPARE(list->items.size(), 1);
        QVERIFY(list->items[0].contains(QString::number(r.finishTime, 'f', 2)));
        qunsetenv("APEX_REPLAY_DIR");
    }

    void emptyListStillOpensAndLeaves() {
        QTemporaryDir dir;
        qputenv("APEX_REPLAY_DIR", dir.path().toUtf8());
        GameEngine e;
        ReplayViewer v;
        v.open(e, nullptr);
        QCOMPARE(v.entryCount(), 0);
        QVERIFY(v.handleKey(Qt::Key_Return, e)); // nothing to watch: stays on the list
        QCOMPARE(v.phase(), ReplayViewer::Phase::Browsing);
        v.handleKey(Qt::Key_Escape, e);
        QVERIFY(v.exitRequested());
        qunsetenv("APEX_REPLAY_DIR");
    }
};

QTEST_MAIN(TstReplayViewer)
#include "tst_replay_viewer.moc"
