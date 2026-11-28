#include <QtTest>

#include "EngineEvents.h"
#include "GameEngine.h"

// E7: the simulation links only Qt Core/Sql/Network (no Gui) and a whole race can run with an AI at the wheel.
// The test executable itself is GUI-less (QTEST_GUILESS_MAIN), which proves apex_sim needs no display.
class TstSimHeadless : public QObject {
    Q_OBJECT

private slots:
    void anAiDrivenRaceReachesTheFinishAndEmitsEvents() {
        GameEngine e;
        e.setSeed(2026);
        e.setDifficulty(DIFFICULTY_EASY);
        e.resetPlayer();

        QMap<int, int> counts;
        int finishPosition = 0;
        e.setEventListener([&](const EngineEvent& ev) {
            counts[ev.type]++;
            if (ev.type == EngineEvent::Finish) finishPosition = ev.a;
        });

        bool finished = false;
        for (int t = 0; t < 200000 && !finished; ++t) {
            const PlayerCar& p = e.getPlayer();
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            // Steer toward the clearest lane the radar picked, brake when something is close ahead.
            const qreal delta = p.adasBestLaneX - p.x;
            f.set(InputFrame::SteerLeft, delta < -0.12);
            f.set(InputFrame::SteerRight, delta > 0.12);
            f.set(InputFrame::Brake, p.adasRadarDistM < 8.0 && p.speed > 90.0);
            e.setInput(f);
            e.update(GameEngine::kSimDt);
            finished = e.getPlayer().raceFinished;
        }
        QVERIFY2(finished, "the AI never crossed the finish line");
        QCOMPARE(counts[EngineEvent::Finish], 1);
        QCOMPARE(finishPosition, e.getPlayer().currentPosition);
        QVERIFY(finishPosition >= 1 && finishPosition <= e.getPlayer().totalRacers);
        QVERIFY(counts[EngineEvent::GearChange] > 0);
        QVERIFY(counts[EngineEvent::SectorComplete] > 0);
    }

    void eventsAreDeterministicForASeed() {
        auto run = [](quint32 seed) {
            GameEngine e;
            e.setSeed(seed);
            e.resetPlayer();
            QByteArray log;
            e.setEventListener([&](const EngineEvent& ev) { log += QByteArray::number(ev.type) + ':' + QByteArray::number(ev.a) + ';'; });
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            e.setInput(f);
            for (int t = 0; t < 12000; ++t) e.update(GameEngine::kSimDt);
            return log;
        };
        QCOMPARE(run(9), run(9));
    }
};

QTEST_GUILESS_MAIN(TstSimHeadless)
#include "tst_sim_headless.moc"
