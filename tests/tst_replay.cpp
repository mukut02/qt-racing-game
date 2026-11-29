#include <QRandomGenerator>
#include <QtTest>

#include "GameEngine.h"
#include "Replay.h"
#include "ReplayStore.h"
#include <QTemporaryDir>

// D7: a recorded race reproduces exactly, survives saving, and a tampered or damaged file is rejected.
class TstReplay : public QObject {
    Q_OBJECT

    static Replay record(RaceMode mode, Weather weather, quint32 seed, int car = 0, int engine = 0, bool startSeq = true) {
        ReplaySetup s;
        s.seed = seed;
        s.theme = THEME_SUNSET_COAST;
        s.timeOfDay = TIME_DAY;
        s.difficulty = DIFFICULTY_EASY;
        s.mode = static_cast<int>(mode);
        s.weather = static_cast<int>(weather);
        s.car = car;
        s.engine = engine;
        s.startSequence = startSeq;
        GameEngine e;
        Replay::configure(e, s);
        e.beginRecording(startSeq);
        QRandomGenerator rng(seed + 5);
        InputFrame cur;
        int hold = 0;
        for (int tick = 0; tick < 40000 && !e.lastReplay().finished; ++tick) {
            if (hold-- <= 0) {
                cur = InputFrame();
                cur.set(InputFrame::Throttle, rng.bounded(10) != 0);
                cur.set(InputFrame::Brake, rng.bounded(12) == 0);
                const int d = rng.bounded(3);
                cur.set(InputFrame::SteerLeft, d == 0);
                cur.set(InputFrame::SteerRight, d == 1);
                cur.set(InputFrame::Handbrake, rng.bounded(25) == 0);
                hold = rng.bounded(20, 120);
            }
            e.setInput(cur);
            e.update(GameEngine::kSimDt);
        }
        return e.lastReplay();
    }

private slots:
    void initTestCase() {
        static QTemporaryDir dir; // the best-run files of these tests never touch the user's data folder
        qputenv("APEX_REPLAY_DIR", dir.path().toUtf8());
    }

    void aRecordedRaceReplaysToTheSameStateHash() {
        const Replay r = record(RaceMode::Classic, WEATHER_CLEAR, 11);
        QVERIFY2(r.isValid(), "the scripted driver should finish the race");
        QVERIFY(r.verify());
    }

    void otherModesAndWeatherReplayToo() {
        QVERIFY(record(RaceMode::TimeTrial, WEATHER_RAIN, 21, 1, 1).verify());
        QVERIFY(record(RaceMode::Elimination, WEATHER_FOG, 22, 2, 0).verify());
        QVERIFY(record(RaceMode::Classic, WEATHER_CLEAR, 23, 0, 0, false).verify()); // no start lights
        QVERIFY(record(RaceMode::Endurance, WEATHER_CLEAR, 26, 0, 0).verify());     // tyres, fuel and pit stops (plan D8)
    }

    void aRaceIsOnlyAFewKilobytes() {
        const Replay r = record(RaceMode::Classic, WEATHER_CLEAR, 12);
        QVERIFY(r.isValid());
        const qreal seconds = r.ticks / 120.0;
        QVERIFY2(r.toBytes().size() < 250.0 * seconds, qPrintable(QString("%1 bytes for %2 s").arg(r.toBytes().size()).arg(seconds))); // a normal 60-90 s race is about 10-20 KB
    }

    void savingAndLoadingKeepsEverything() {
        const Replay r = record(RaceMode::Classic, WEATHER_CLEAR, 13);
        Replay back;
        QVERIFY(Replay::fromBytes(r.toBytes(), back));
        QVERIFY(back.setup == r.setup);
        QCOMPARE(back.ticks, r.ticks);
        QCOMPARE(back.finalHash, r.finalHash);
        QCOMPARE(back.changes.size(), r.changes.size());
        QCOMPARE(back.ghost.size(), r.ghost.size());
        QVERIFY(back.verify()); // a loaded file still plays back exactly
    }

    void aChangedInputBreaksTheReplay() {
        Replay r = record(RaceMode::Classic, WEATHER_CLEAR, 14);
        QVERIFY(r.verify());
        QVERIFY(r.changes.size() > 10);
        r.changes[r.changes.size() / 2].buttons ^= InputFrame::SteerLeft | InputFrame::Throttle; // someone edits the file
        QVERIFY(!r.verify()); // the final hash no longer matches
    }

    void aChangedSeedBreaksTheReplay() {
        Replay r = record(RaceMode::Classic, WEATHER_CLEAR, 15);
        r.setup.seed ^= 1;
        QVERIFY(!r.verify());
    }

    void damagedFilesAreRejectedWithoutCrashing() {
        const QByteArray good = record(RaceMode::Classic, WEATHER_CLEAR, 16).toBytes();
        Replay out;
        QVERIFY(!Replay::fromBytes(QByteArray(), out));
        QVERIFY(!Replay::fromBytes("not a replay at all", out));
        QVERIFY(!Replay::fromBytes(good.left(good.size() / 2), out)); // truncated
        QByteArray wrongVersion = good;
        wrongVersion[5] = char(wrongVersion[5] + 1);
        QVERIFY(!Replay::fromBytes(wrongVersion, out));
        QByteArray hostileCount = good; // a huge entry count must not allocate gigabytes
        for (int i = 0; i < hostileCount.size() - 8 && i < 200; ++i) {
            if (i > 40) hostileCount[i] = char(0xFF);
        }
        Replay::fromBytes(hostileCount, out); // either answer is fine; it must return
        QVERIFY(true);
    }

    void ghostSamplesFollowTheCarForward() {
        const Replay r = record(RaceMode::TimeTrial, WEATHER_CLEAR, 17);
        QVERIFY(r.isValid());
        QVERIFY(qAbs(r.ghost.size() - int(r.ticks / kGhostEvery)) <= 1);
        for (int i = 1; i < r.ghost.size(); ++i) QVERIFY(r.ghost[i].z >= r.ghost[i - 1].z - 0.01f);
        QVERIFY(r.ghost.last().z > 100000.0f);
    }

    // ---------------- best runs and the ghost
    void onlyAFasterRunReplacesTheBest() {
        Replay a = record(RaceMode::TimeTrial, WEATHER_CLEAR, 31, 3, 0);
        QVERIFY(a.isValid());
        a.setup.car = 3; // keep this test's file apart from the others
        double previous = -1;
        QVERIFY(ReplayStore::saveIfBest(a, &previous)); // the first run is always the best
        QCOMPARE(previous, 0.0);
        Replay slower = a;
        slower.finishTime = a.finishTime + 5.0;
        QVERIFY(!ReplayStore::saveIfBest(slower, &previous));
        QCOMPARE(previous, a.finishTime);
        Replay faster = a;
        faster.finishTime = a.finishTime - 2.0;
        QVERIFY(ReplayStore::saveIfBest(faster, &previous));
        const auto loaded = ReplayStore::loadBest(a.setup);
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->finishTime, faster.finishTime);
    }

    void unfinishedAndDamagedRunsAreNotKept() {
        Replay r;
        r.setup.car = 2;
        QVERIFY(!ReplayStore::saveIfBest(r)); // not finished
        QVERIFY(!ReplayStore::loadBest(r.setup).has_value());
        QFile f(ReplayStore::fileFor(r.setup));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("garbage");
        f.close();
        QVERIFY(!ReplayStore::loadBest(r.setup).has_value()); // a damaged file means "no best", not a crash
    }

    void theGhostFollowsTheRecordedCar() {
        const Replay r = record(RaceMode::TimeTrial, WEATHER_CLEAR, 32, 1, 0);
        QVERIFY(r.isValid());
        GameEngine e;
        ReplaySetup s = r.setup;
        s.seed = 99; // a different race: the ghost is just a path
        Replay::configure(e, s);
        e.setGhost(r.ghost);
        QVERIFY(e.hasGhost());
        QVERIFY(e.ghostCar().isGhost);
        // run the clock to about 30 s and compare with the sample at that time
        e.getPlayerMutable().raceTime = 30.0;
        e.getPlayerMutable().startActive = false;
        e.getPlayerMutable().raceGo = true;
        e.update(GameEngine::kSimDt);
        const int idx = int(30.0 * 120.0 / kGhostEvery);
        QVERIFY2(qAbs(e.ghostCar().worldZ - r.ghost[idx].z) < 60.0, qPrintable(QString("%1 vs %2").arg(e.ghostCar().worldZ).arg(r.ghost[idx].z)));
        // the ghost is not part of the race
        for (const NPCCar& n : e.getTraffic()) QVERIFY(!n.isGhost);
        e.clearGhost();
        QVERIFY(!e.hasGhost());
    }
};

QTEST_MAIN(TstReplay)
#include "tst_replay.moc"
