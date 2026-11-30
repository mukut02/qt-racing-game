#include <QtTest>

#include "GameData.h"
#include "GameEngine.h"
#include "Replay.h"
#include "ReplayStore.h"

// Lap races (docs/laps-plan.md): one lap is the old single run; two or more are full trips round the circuit, timed lap
// by lap, with every car's position counting up across the line.
class TstLaps : public QObject {
    Q_OBJECT

    // Steps the engine with the throttle held until the player finishes or `seconds` of simulation have passed.
    static void drive(GameEngine& e, qreal seconds) {
        InputFrame f;
        f.set(InputFrame::Throttle, true);
        const int ticks = int(seconds / GameEngine::kSimDt);
        for (int i = 0; i < ticks && !e.getPlayer().raceFinished; ++i) {
            e.setInput(f);
            e.update(GameEngine::kSimDt);
        }
    }

    QTemporaryDir m_replays;

private slots:
    void initTestCase() { qputenv("APEX_REPLAY_DIR", m_replays.path().toLocal8Bit()); }

    void theLapChoiceSetsTheFinish() {
        GameEngine e;
        e.setTrackTheme(THEME_ALPINE_CLIMB);
        QCOMPARE(e.laps(), 1);
        const qreal lap = e.getTrack().trackLength();
        const qreal oneRun = e.getPlayer().finishLineZ;
        QVERIFY(oneRun < lap);
        e.setLaps(3);
        QCOMPARE(e.lapCount(), 3);
        QCOMPARE(e.getPlayer().finishLineZ, 3 * lap);
        e.setDifficulty(DIFFICULTY_EASY); // a lap race is the same distance on every difficulty
        QCOMPARE(e.getPlayer().finishLineZ, 3 * lap);
        e.setLaps(99);
        QCOMPARE(e.laps(), kMaxLaps);
        e.setLaps(0);
        QCOMPARE(e.laps(), 1);
        e.setDifficulty(DIFFICULTY_NORMAL);
        QCOMPARE(e.getPlayer().finishLineZ, oneRun);
    }

    void clockRacesAndTheDailyStayOneLap() {
        GameEngine e;
        e.setLaps(4);
        for (RaceMode mode : {RaceMode::Drift, RaceMode::Endurance}) {
            e.setRaceMode(mode);
            QCOMPARE(e.lapCount(), 1);
            QVERIFY(!e.lapRace());
        }
        e.setRaceMode(RaceMode::Classic);
        QCOMPARE(e.lapCount(), 4);
        e.setDaily(todaysChallenge());
        e.resetPlayer();
        QCOMPARE(e.lapCount(), 1);
        e.clearDaily();
        QCOMPARE(e.lapCount(), 1); // the race on screen keeps its shape
        e.resetPlayer();
        QCOMPARE(e.lapCount(), 4);
    }

    void aLapRaceIsDrivenTimedAndReplayed() {
        GameEngine e;
        e.setTrackTheme(THEME_NEON_METROPOLIS);
        e.setRaceMode(RaceMode::TimeTrial);
        e.setLaps(3);
        e.setSeed(11);
        QVector<EngineEvent> lapEvents;
        e.setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::LapComplete) {
                lapEvents.append(ev);
            }
        });
        e.resetPlayer();
        e.beginRecording(false);
        const qreal lap = e.getTrack().trackLength();
        drive(e, 900);

        QVERIFY2(e.getPlayer().raceFinished, qPrintable(QString("stopped at %1 of %2").arg(e.getPlayer().worldZ).arg(3 * lap)));
        QVERIFY(e.getPlayer().worldZ >= 3 * lap); // never wrapped back
        QCOMPARE(e.lapTimes().size(), 3);
        QCOMPARE(lapEvents.size(), 3);
        QCOMPARE(lapEvents[0].b, 0);
        QCOMPARE(lapEvents[1].b, 1); // the final lap starts after lap 2
        const qreal sum = e.lapTimes()[0] + e.lapTimes()[1] + e.lapTimes()[2];
        QVERIFY(qAbs(sum - (e.getPlayer().finishTime - e.getPlayer().penaltySeconds)) < 0.02);
        QCOMPARE(e.bestLapTime(), *std::min_element(e.lapTimes().cbegin(), e.lapTimes().cend()));

        Replay copy;
        QVERIFY(Replay::fromBytes(e.lastReplay().toBytes(), copy));
        QCOMPARE(copy.setup.laps, 3);
        QVERIFY(copy.verify());
        QVERIFY(ReplayStore::fileFor(copy.setup).endsWith("_l3.apxr"));
        copy.setup.laps = 1;
        QVERIFY(ReplayStore::fileFor(copy.setup).endsWith(QString("_c%1.apxr").arg(copy.setup.car))); // the old name

        e.resetPlayer();
        QVERIFY(e.lapTimes().isEmpty());
        QCOMPARE(e.currentLap(), 1);
    }

    void rivalsRaceEveryLap() {
        GameEngine e;
        e.setTrackTheme(THEME_NEON_METROPOLIS);
        e.setLaps(2);
        e.setSeed(5);
        e.resetPlayer();
        const qreal lap = e.getTrack().trackLength();
        InputFrame idle; // the player stays on the grid; the rivals drive both laps
        idle.set(InputFrame::Throttle, true);
        for (int i = 0; i < 120; ++i) { // one second of throttle starts the field
            e.setInput(idle);
            e.update(GameEngine::kSimDt);
        }
        bool passedFirstLine = false;
        for (int i = 0; i < 120 * 400; ++i) {
            e.setInput(InputFrame());
            e.update(GameEngine::kSimDt);
            for (const NPCCar& c : e.getTraffic()) {
                if (c.worldZ > lap * 1.05 && c.worldZ < lap * 1.9) {
                    passedFirstLine = true;
                    QVERIFY(!c.hasFinished); // crossing the line after lap 1 finishes nobody
                }
                if (c.hasFinished) {
                    QVERIFY(c.worldZ >= 2 * lap);
                }
            }
        }
        QVERIFY(passedFirstLine);
        int finished = 0;
        for (const NPCCar& c : e.getTraffic()) {
            finished += c.hasFinished ? 1 : 0;
        }
        QVERIFY(finished > 0);
    }
};

QTEST_GUILESS_MAIN(TstLaps)
#include "tst_laps.moc"
