#include <QtTest>

#include "GameEngine.h"
#include "RivalAI.h"

class TstRivalAi : public QObject {
    Q_OBJECT

private slots:
    // ---------------- pure helpers
    void straightRoadAllowsTopSpeed() {
        Track t;
        t.buildTrack(THEME_RED_ROCK);
        // Find a straight stretch (no curve for the whole look-ahead window).
        for (qreal z = 0; z < t.trackLength() - 4000; z += 200) {
            if (rivalai::maxCurveAhead(t, z, 14) < 0.01) {
                QCOMPARE(rivalai::cornerTargetSpeed(t, z, 14, 190.0, 1.0), 190.0);
                return;
            }
        }
        QSKIP("no straight found on this track");
    }

    void sharpBendsLowerTheTargetAndSkillRaisesIt() {
        Track t;
        t.buildTrack(THEME_ALPINE_CLIMB);
        qreal sharpZ = 0, worst = 0;
        for (qreal z = 0; z < t.trackLength(); z += 200) {
            const qreal c = rivalai::maxCurveAhead(t, z, 14);
            if (c > worst) {
                worst = c;
                sharpZ = z;
            }
        }
        QVERIFY(worst > 2.0);
        const qreal avg = rivalai::cornerTargetSpeed(t, sharpZ, 14, 200.0, 1.0);
        QVERIFY(avg < 180.0 && avg >= 95.0);
        QVERIFY(rivalai::cornerTargetSpeed(t, sharpZ, 14, 200.0, 1.1) > avg);
        QVERIFY(rivalai::cornerTargetSpeed(t, sharpZ, 14, 200.0, 0.9) < avg);
    }

    void rubberBandingIsBoundedSmoothedAndSwitchesOff() {
        // Run the smoothing for 30 s so it reaches its target.
        auto settle = [](qreal gap, qreal progress, int diff, bool mp) {
            qreal f = 1.0;
            for (int i = 0; i < 3600; ++i) f = rivalai::rubberBandFactor(gap, progress, diff, mp, f, 1.0 / 120.0);
            return f;
        };
        QVERIFY(settle(5000, 0.3, 1, false) < 1.0 && settle(5000, 0.3, 1, false) >= 0.9299);
        const DriverData::Pace& pace = driverData().pace;
        QCOMPARE(settle(-5000, 0.3, 1, false), 1.0 + pace.catchUp[1]);
        QCOMPARE(settle(5000, 0.3, 1, false), 1.0 - pace.easeOff[1]);
        QVERIFY(settle(-5000, 0.3, 2, false) > settle(-5000, 0.3, 0, false)); // harder rivals chase harder
        QCOMPARE(settle(100, 0.3, 1, false), 1.0);   // close to the player: untouched
        QCOMPARE(settle(5000, 0.95, 1, false), 1.0); // last 10% of the race
        QCOMPARE(settle(5000, 0.3, 1, true), 1.0);   // multiplayer
        // never moves more than 3% per second
        const qreal one = rivalai::rubberBandFactor(5000, 0.3, 1, false, 1.0, 1.0);
        QVERIFY(qAbs(one - 1.0) <= 0.03 + 1e-9);
    }

    void paceFollowsThePlayersCarAndStaysCapped() {
        const DriverData::Pace& pace = driverData().pace;
        QCOMPARE(rivalai::paceTopSpeed(198.0, 180.0, 0.0, 0), 198.0); // slow car: the rival keeps its own numbers
        QVERIFY(rivalai::paceTopSpeed(198.0, 242.0, 0.0, 2) > 242.0);  // Pro leader out-runs the player's top speed
        QVERIFY(rivalai::paceTopSpeed(198.0, 242.0, 20.0, 2) < rivalai::paceTopSpeed(198.0, 242.0, 0.0, 2));
        QCOMPARE(rivalai::paceTopSpeed(198.0, 400.0, 0.0, 2), pace.cap);
        QCOMPARE(rivalai::paceDrive(48.0, 10.0, 100.0, 200.0, 1), 48.0);
        QVERIFY(rivalai::paceDrive(48.0, 190.0, 100.0, 200.0, 1) > 48.0);
    }

    // ---------------- behaviour in seeded races
    void rivalsStayLegalInManySeededRaces() {
        const DriverData& dd = driverData();
        int worstOffRoad = 0;
        for (quint32 seed = 1; seed <= 30; ++seed) {
            GameEngine e;
            e.setSeed(seed);
            e.setTrackTheme(static_cast<TrackTheme>(seed % 4));
            e.setDifficulty(static_cast<GameDifficulty>(seed % 3));
            e.resetPlayer();
            QVector<int> offRoadTicks;
            offRoadTicks.fill(0, e.getTraffic().size());
            e.setThrottle(true);
            for (int t = 0; t < 40000 && !e.getPlayer().raceFinished; ++t) {
                e.update(GameEngine::kSimDt);
                const QVector<NPCCar>& cars = e.getTraffic();
                for (int i = 0; i < cars.size(); ++i) {
                    // the pace cap, plus the nitro bonus a rival may burn on top (data/drivers.json, data/feel.json)
                    QVERIFY2(cars[i].speed <= dd.pace.cap * (1.0 + feel().nitro.topSpeedBonus) + 1e-6, qPrintable(QString("seed %1: %2 km/h").arg(seed).arg(cars[i].speed)));
                    QVERIFY(cars[i].speed >= 0.0);
                    if (qAbs(cars[i].x) > 1.05) offRoadTicks[i]++;
                }
            }
            for (int v : offRoadTicks) worstOffRoad = qMax(worstOffRoad, v);
        }
        QVERIFY2(worstOffRoad < 600, qPrintable(QString("a rival spent %1 ticks off the road").arg(worstOffRoad))); // under 5 s
    }

    void everyRivalFinishesTheRaceOnItsOwn() {
        for (int diff = 0; diff < 3; ++diff) {
            GameEngine e;
            e.setSeed(100 + diff);
            e.setDifficulty(static_cast<GameDifficulty>(diff));
            e.resetPlayer();
            e.getPlayerMutable().worldZ = 20.0; // the race has started, but the player sits still
            e.setBrake(true);
            bool allDone = false;
            for (int t = 0; t < 120000 && !allDone; ++t) {
                e.update(GameEngine::kSimDt);
                allDone = true;
                for (const NPCCar& n : e.getTraffic()) allDone = allDone && n.hasFinished;
            }
            QVERIFY2(allDone, qPrintable(QString("difficulty %1: not every rival finished").arg(diff)));
        }
    }

    void aggressiveDriverDefendsAgainstACarClosingFromBehind() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        QVector<NPCCar>& cars = e.getTrafficMutable();
        cars.resize(1);
        NPCCar& rival = cars[0];
        PlayerCar& p = e.getPlayerMutable();
        p.worldZ = 5000.0;
        p.speed = 180.0;
        p.x = 0.25; // lane 2
        e.setThrottle(true);
        rival.worldZ = 5750.0; // 750 units ahead: defending needs room to move over safely
        rival.x = rival.targetX = -0.25;
        rival.assignedLane = 1;
        rival.speed = rival.maxSpeed = 160.0;
        rival.aggression = 0.95;
        rival.laneChangeTimer = 5.0;
        bool defended = false;
        for (int t = 0; t < 30 && !defended; ++t) {
            e.update(GameEngine::kSimDt);
            defended = (e.getTraffic()[0].aiState == RIVAL_DEFEND);
        }
        QVERIFY(defended);
        QCOMPARE(e.getTraffic()[0].assignedLane, 2); // moved into the player's lane
    }

    void defendsAtMostOncePerStraight() {
        GameEngine e;
        e.setSeed(3);
        e.resetPlayer();
        QVector<NPCCar>& cars = e.getTrafficMutable();
        cars.resize(1);
        NPCCar& rival = cars[0];
        PlayerCar& p = e.getPlayerMutable();
        p.worldZ = 5000.0;
        p.speed = 170.0;
        p.x = 0.25;
        e.setThrottle(true);
        rival.worldZ = 5750.0;
        rival.x = rival.targetX = -0.25;
        rival.assignedLane = 1;
        rival.speed = rival.maxSpeed = 150.0; // closing 20 km/h
        rival.aggression = 1.0;
        rival.laneChangeTimer = 5.0;
        int moves = 0, lastLane = 1;
        for (int t = 0; t < 360; ++t) {
            // keep the player glued behind the rival, jumping between lanes to provoke a second defence
            e.getPlayerMutable().worldZ = e.getTraffic()[0].worldZ - 750.0;
            e.getPlayerMutable().x = (t > 180) ? -0.25 : 0.25;
            e.update(GameEngine::kSimDt);
            const int lane = e.getTraffic()[0].assignedLane;
            if (lane != lastLane) {
                ++moves;
                lastLane = lane;
            }
        }
        QVERIFY2(moves <= 1, qPrintable(QString::number(moves)));
    }

    void inconsistentDriversMakeMoreMistakesThanConsistentOnes() {
        auto mistakes = [](qreal consistency) {
            int count = 0;
            for (quint32 seed = 1; seed <= 12; ++seed) {
                GameEngine e;
                e.setSeed(seed);
                e.setTrackTheme(THEME_ALPINE_CLIMB);
                e.resetPlayer();
                for (NPCCar& n : e.getTrafficMutable()) n.consistency = consistency;
                e.setThrottle(true);
                bool wasRecover = false;
                for (int t = 0; t < 12000; ++t) {
                    e.update(GameEngine::kSimDt);
                    for (const NPCCar& n : e.getTraffic()) {
                        const bool r = (n.aiState == RIVAL_RECOVER);
                        if (r && !wasRecover) ++count;
                        wasRecover = r;
                    }
                }
            }
            return count;
        };
        QVERIFY(mistakes(0.3) > mistakes(1.0));
    }
};

QTEST_GUILESS_MAIN(TstRivalAi)
#include "tst_rival_ai.moc"
