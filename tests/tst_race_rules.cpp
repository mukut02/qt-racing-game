#include <QtTest>

#include "GameEngine.h"

// D6: the race-mode rules. Classic is unchanged, Time Trial has no rivals, Elimination removes last place on a timer,
// and no mode pays more than Classic.
class TstRaceRules : public QObject {
    Q_OBJECT

    static void run(GameEngine& e, qreal seconds, qreal playerZ, qreal speed) {
        PlayerCar& p = e.getPlayerMutable();
        p.worldZ = playerZ;
        p.startActive = false;
        p.raceGo = true;
        const int ticks = int(seconds / GameEngine::kSimDt);
        for (int i = 0; i < ticks && !e.getPlayer().raceFinished; ++i) {
            e.getPlayerMutable().speed = speed;
            e.update(GameEngine::kSimDt);
        }
    }

private slots:
    void classicIsTheDefaultAndKeepsItsRivals() {
        GameEngine e;
        e.setSeed(3);
        QVERIFY(e.raceMode() == RaceMode::Classic);
        QVERIFY(e.rivalCount() >= 5);
        QCOMPARE(e.rules().rewardMultiplier(), 1.0);
    }

    void timeTrialHasNoRivalsEvenAfterTheDifficultyChanges() {
        GameEngine e;
        e.setSeed(3);
        e.setRaceMode(RaceMode::TimeTrial);
        QCOMPARE(e.rivalCount(), 0);
        QCOMPARE(e.getPlayer().totalRacers, 1);
        QCOMPARE(e.getPlayer().currentPosition, 1);
        e.setDifficulty(DIFFICULTY_PRO); // respawns the grid; the rules thin it out again
        QCOMPARE(e.rivalCount(), 0);
        e.setRaceMode(RaceMode::Classic);
        QVERIFY(e.rivalCount() >= 5); // and back
    }

    void eliminationRemovesLastPlaceEveryTwentySeconds() {
        GameEngine e;
        e.setSeed(3);
        e.setRaceMode(RaceMode::Elimination);
        const int start = e.rivalCount();
        QVERIFY(start >= 5);
        run(e, 19.0, 120000.0, 150.0); // well ahead of the pack
        QCOMPARE(e.rivalCount(), start);
        run(e, 2.5, 120000.0, 150.0); // past the first 20 s mark
        QCOMPARE(e.rivalCount(), start - 1);
        QVERIFY(!e.getPlayer().raceFinished);
    }

    void playerInLastPlaceIsEliminatedAndTheRaceEnds() {
        GameEngine e;
        e.setSeed(3);
        e.setRaceMode(RaceMode::Elimination);
        QVector<NPCCar>& cars = e.getTrafficMutable();
        for (int i = 0; i < cars.size(); ++i) { // every rival well ahead of the parked player
            cars[i].worldZ = 20000.0 + i * 500.0;
            cars[i].speed = cars[i].maxSpeed = 0.0;
        }
        PlayerCar& p = e.getPlayerMutable();
        p.worldZ = 1000.0;
        for (int i = 0; i < 120 * 22 && !e.getPlayer().raceFinished; ++i) {
            e.getPlayerMutable().startActive = false;
            e.getPlayerMutable().raceGo = true;
            e.getPlayerMutable().speed = 0.0;
            e.update(GameEngine::kSimDt);
        }
        QVERIFY(e.getPlayer().raceFinished);
        QCOMPARE(e.getPlayer().currentPosition, e.getPlayer().totalRacers); // eliminated: last
    }

    void lastPlayerStandingWins() {
        GameEngine e;
        e.setSeed(3);
        e.setRaceMode(RaceMode::Elimination);
        QVector<NPCCar>& cars = e.getTrafficMutable();
        for (int i = 0; i < cars.size(); ++i) { // the whole pack parked behind the player
            cars[i].worldZ = 1000.0 + i * 100.0;
            cars[i].speed = cars[i].maxSpeed = 0.0;
            cars[i].accelRate = 0.0;
        }
        e.getPlayerMutable().accelRate = 0.0; // rivals borrow the player's drive (rivalai::paceDrive)
        e.getPlayerMutable().worldZ = 5000.0;
        for (int i = 0; i < 120 * 20 * 14 && !e.getPlayer().raceFinished; ++i) {
            for (NPCCar& n : e.getTrafficMutable()) n.speed = 0.0;
            e.getPlayerMutable().startActive = false;
            e.getPlayerMutable().raceGo = true;
            e.getPlayerMutable().speed = 0.0;
            e.update(GameEngine::kSimDt);
        }
        QCOMPARE(e.rivalCount(), 0);
        QVERIFY(e.getPlayer().raceFinished);
        QCOMPARE(e.getPlayer().currentPosition, 1);
    }

    void noModePaysMoreThanClassic() {
        for (int m = 0; m < kRaceModeCount; ++m) {
            const auto rules = RaceRules::make(static_cast<RaceMode>(m));
            QVERIFY2(rules->rewardMultiplier() <= 1.0, qPrintable(rules->name()));
            QVERIFY(rules->rewardMultiplier() >= 0.0);
            for (int pos = 1; pos <= 16; ++pos) {
                for (int diff = 0; diff < 3; ++diff) {
                    const int classic = computeCoinReward(pos, diff, false, 0, 1.0).total;
                    const int mode = computeCoinReward(pos, diff, false, 0, rules->rewardMultiplier()).total;
                    QVERIFY2(mode <= classic, qPrintable(QString("%1 P%2 d%3: %4 > %5").arg(rules->name()).arg(pos).arg(diff).arg(mode).arg(classic)));
                }
            }
        }
        // a data file asking for more than 1.0 is clamped, not trusted
        QCOMPARE(computeCoinReward(1, 0, false, 0, 5.0).total, computeCoinReward(1, 0, false, 0, 1.0).total);
    }

    void onlyClassicAndEliminationPromote() {
        QVERIFY(RaceRules::make(RaceMode::Classic)->promotes());
        QVERIFY(RaceRules::make(RaceMode::Elimination)->promotes());
        QVERIFY(!RaceRules::make(RaceMode::TimeTrial)->promotes());
        GameEngine e;
        e.setSeed(3);
        e.setRaceMode(RaceMode::TimeTrial);
        e.setDifficulty(DIFFICULTY_EASY);
        e.getPlayerMutable().raceFinished = true;
        e.getPlayerMutable().currentPosition = 1;
        e.resetPlayer();
        QVERIFY(e.getDifficulty() == DIFFICULTY_EASY); // an empty road must not unlock the harder tier
    }

    void scoreTableIsThePointsLadder() {
        GameEngine e;
        const auto rules = RaceRules::make(RaceMode::Classic);
        QCOMPARE(rules->scoreFor(e, 1), 25);
        QCOMPARE(rules->scoreFor(e, 2), 18);
        QCOMPARE(rules->scoreFor(e, 10), 1);
        QCOMPARE(rules->scoreFor(e, 11), 0);
    }
};

QTEST_MAIN(TstRaceRules)
#include "tst_race_rules.moc"
