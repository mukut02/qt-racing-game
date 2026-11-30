#include <QtTest>

#include "GameEngine.h"
#include "Qualifying.h"
#include "RaceSetup.h"

// D12: simulated qualifying times, the grid they set, the rolling start and the race setup data model.
class TstQualifying : public QObject {
    Q_OBJECT

private slots:
    void simulatedLapsAreDeterministicAndFollowSkill() {
        QCOMPARE(qualifying::simulatedLapSeconds(0.7, 11, 3), qualifying::simulatedLapSeconds(0.7, 11, 3));
        QVERIFY(qualifying::simulatedLapSeconds(0.7, 11, 3) != qualifying::simulatedLapSeconds(0.7, 12, 3));
        for (int i = 0; i < 50; ++i) {
            const qreal fast = qualifying::simulatedLapSeconds(1.0, 5, i);
            const qreal slow = qualifying::simulatedLapSeconds(0.0, 5, i);
            QVERIFY(qAbs(fast - qualifying::kReferenceLapSeconds) <= qualifying::kNoiseSeconds + 1e-9);
            QVERIFY(qAbs(slow - (qualifying::kReferenceLapSeconds + qualifying::kSkillSpreadSeconds)) <= qualifying::kNoiseSeconds + 1e-9);
            QVERIFY(slow > fast + 2.0);
        }
        QCOMPARE(qualifying::driverSkill(300.0, 1.0, 168.0, 200.0), 1.0);
        QCOMPARE(qualifying::driverSkill(100.0, 0.0, 168.0, 200.0), 0.0);
    }

    void gridOrderIsFastestFirstAndStableOnTies() {
        const QVector<qreal> laps = {80.0, 78.5, 78.5, 81.0};
        const QVector<int> order = qualifying::gridOrder(laps);
        QCOMPARE(order, (QVector<int>{1, 2, 0, 3}));
        QCOMPARE(qualifying::fasterCount(laps, 79.0), 2);
        QCOMPARE(qualifying::fasterCount(laps, 82.0), 4);
    }

    void standingStartKeepsTheRosterOrder() {
        GameEngine e;
        e.setSeed(21);
        e.setStartStyle(StartStyle::Standing);
        e.resetPlayer();
        const DriverData& dd = driverData();
        QCOMPARE(int(e.getTraffic().size()), dd.difficulties[1].rivalCount);
        for (int i = 0; i < e.getTraffic().size(); ++i) QCOMPARE(e.getTraffic()[i].racerName, dd.drivers[i].name);
    }

    void qualifyingSetsTheGridFromSimulatedLaps() {
        GameEngine e;
        e.setSeed(22);
        e.setStartStyle(StartStyle::Qualifying);
        e.setQualifyingLap(0.0); // no player lap: the player keeps the middle of the grid
        e.resetPlayer();
        const DriverData& dd = driverData();
        const int n = dd.difficulties[1].rivalCount;
        QVector<qreal> laps;
        for (int i = 0; i < n; ++i) {
            const DriverSpec& d = dd.drivers[i];
            laps.append(qualifying::simulatedLapSeconds(qualifying::driverSkill(d.baseSpeed, d.consistency, dd.minSpeed, dd.maxSpeed), 22, i));
        }
        const QVector<int> order = qualifying::gridOrder(laps);
        QCOMPARE(int(e.getTraffic().size()), n);
        for (int k = 0; k < n; ++k) QCOMPARE(e.getTraffic()[k].racerName, dd.drivers[order[k]].name);
        QCOMPARE(e.getPlayer().currentPosition, (n + 1) / 2 + 1);
    }

    void playerQualifyingLapPlacesThePlayer() {
        GameEngine e;
        e.setSeed(23);
        e.setStartStyle(StartStyle::Qualifying);
        e.setQualifyingLap(60.0); // quicker than every simulated driver
        e.resetPlayer();
        QCOMPARE(e.getPlayer().currentPosition, 1);
        e.setQualifyingLap(95.0); // slower than every simulated driver
        e.resetPlayer();
        QCOMPARE(e.getPlayer().currentPosition, int(e.getTraffic().size()) + 1);
        QCOMPARE(e.getPlayer().totalRacers, int(e.getTraffic().size()) + 1);
    }

    void rollingStartLocksThenGoesGreenWithoutPenalty() {
        GameEngine e;
        e.setSeed(24);
        e.setStartStyle(StartStyle::Rolling);
        bool green = false;
        int lights = 0;
        e.setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::GreenFlag) green = true;
            if (ev.type == EngineEvent::StartLight) ++lights;
        });
        e.beginStartSequence();
        QVERIFY(e.getPlayer().startActive);
        QVERIFY(e.isRecording()); // rolling races are recorded too (the setup carries the start style)
        e.setThrottle(true); // a throttle press during the pace lap is not a false start
        const int ticks = int((GameEngine::kPaceLapSeconds - 1.0) / GameEngine::kSimDt);
        for (int i = 0; i < ticks; ++i) e.update(GameEngine::kSimDt);
        QVERIFY(!e.getPlayer().raceGo);
        for (int i = 0; i < int(3.0 / GameEngine::kSimDt); ++i) e.update(GameEngine::kSimDt);
        QVERIFY(e.getPlayer().raceGo);
        QVERIFY(!e.getPlayer().startActive);
        QVERIFY(green);
        QCOMPARE(lights, 0);
        QCOMPARE(e.getPlayer().penaltySeconds, 0.0);
        e.setEventListener(nullptr);
    }

    void everyStartStyleIsRecorded() {
        GameEngine e;
        e.setSeed(25);
        e.setStartStyle(StartStyle::Standing);
        e.beginStartSequence();
        QVERIFY(e.isRecording());
        e.setStartStyle(StartStyle::Qualifying);
        e.beginStartSequence();
        QVERIFY(e.isRecording());
        QCOMPARE(e.lastReplay().setup.startStyle, qint32(StartStyle::Qualifying));
    }

    void raceSetupRoundTripsAndRejectsBadValues() {
        GameEngine e;
        e.setSeed(26);
        RaceSetup s;
        s.mode = RaceMode::Elimination;
        s.start = StartStyle::Qualifying;
        s.timeOfDay = TIME_NIGHT;
        s.weather = WEATHER_RAIN;
        QVERIFY(s.isValid());
        e.applyRaceSetup(s);
        QVERIFY(e.raceSetup() == s);
        QCOMPARE(e.getTimeOfDay(), TIME_NIGHT);
        QCOMPARE(e.weather(), WEATHER_RAIN);

        RaceSetup bad = s;
        bad.mode = static_cast<RaceMode>(kRaceModeCount);
        QVERIFY(!bad.isValid());
        e.applyRaceSetup(bad); // ignored
        QVERIFY(e.raceSetup() == s);
    }
};

QTEST_MAIN(TstQualifying)
#include "tst_qualifying.moc"
