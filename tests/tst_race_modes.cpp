#include <QTemporaryDir>
#include <QtTest>

#include "Championship.h"
#include "GameEngine.h"

// D6: Drift, Endurance and Championship go through the RaceRules interface. Every mode pays at most Classic, and the
// championship keeps a points table over four rounds that survives a save.
class TstRaceModes : public QObject {
    Q_OBJECT

    static void drive(GameEngine& e, qreal seconds, qreal speed) {
        const int ticks = int(seconds / GameEngine::kSimDt);
        for (int i = 0; i < ticks && !e.getPlayer().raceFinished; ++i) {
            PlayerCar& p = e.getPlayerMutable();
            p.speed = speed;
            p.startActive = false;
            p.raceGo = true;
            e.update(GameEngine::kSimDt);
        }
    }

private slots:
    void modesAndMultipliers() {
        QCOMPARE(kRaceModeCount, 6);
        for (int m = 0; m < kRaceModeCount; ++m) {
            const auto rules = RaceRules::make(static_cast<RaceMode>(m));
            QCOMPARE(int(rules->mode()), m);
            QVERIFY(rules->rewardMultiplier() >= 0.0 && rules->rewardMultiplier() <= 1.0);
            QVERIFY(!rules->name().isEmpty());
        }
        QCOMPARE(RaceRules::make(RaceMode::Championship)->scoreFor(GameEngine(), 1), 25);
        QCOMPARE(RaceRules::make(RaceMode::Championship)->scoreFor(GameEngine(), 11), 0);
    }

    void driftHasNoRivalsAndEndsAfterNinetySeconds() {
        GameEngine e;
        e.setSeed(4);
        e.setSelectedCar(0);
        e.setRaceMode(RaceMode::Drift);
        QCOMPARE(e.rivalCount(), 0);
        drive(e, 60.0, 90.0);
        QVERIFY(!e.getPlayer().raceFinished);
        drive(e, 31.0, 90.0);
        QVERIFY(e.getPlayer().raceFinished);
        QVERIFY(qAbs(e.getPlayer().finishTime - 90.0) < 0.5);
    }

    void driftScoreBanksThroughTheEngineEvent() {
        GameEngine e;
        e.setSeed(4);
        e.setRaceMode(RaceMode::Drift);
        // An in-progress drift of 30 points: once the car has been straight for the gap, the engine banks it.
        e.getPlayerMutable().driftScore = 30.0;
        QCOMPARE(e.rules().modeScore(e), 30);
        drive(e, 3.0, 100.0);
        QCOMPARE(e.getPlayer().driftScore, 0.0);
        QCOMPARE(e.rules().modeScore(e), 30);
        QCOMPARE(e.getPlayer().score, 30); // the same points also reach the score
    }

    void enduranceAddsRivalsCappedByTheRoster() {
        GameEngine e;
        e.setSeed(5);
        e.setDifficulty(DIFFICULTY_NORMAL);
        e.setRaceMode(RaceMode::Classic);
        const int classic = e.rivalCount();
        e.setRaceMode(RaceMode::Endurance);
        QCOMPARE(e.rivalCount(), classic + 4);
        e.setDifficulty(DIFFICULTY_PRO); // Pro already fields the whole roster
        QCOMPARE(e.rivalCount(), int(driverData().drivers.size()));
    }

    void enduranceEndsOnTheClock() {
        GameEngine e;
        e.setSeed(6);
        e.setSelectedCar(0);
        e.setRaceMode(RaceMode::Endurance);
        drive(e, 230.0, 150.0);
        QVERIFY(!e.getPlayer().raceFinished);
        drive(e, 11.0, 150.0);
        QVERIFY(e.getPlayer().raceFinished);
        // finishTime is race time plus any penalties (track limits are on at Normal)
        QVERIFY(qAbs(e.getPlayer().finishTime - e.getPlayer().penaltySeconds - 240.0) < 1.0);
    }

    void enduranceIgnoresTheLineAndRanksByDistance() {
        GameEngine e;
        e.setSeed(6);
        e.setSelectedCar(0);
        e.setRaceMode(RaceMode::Endurance);
        QVERIFY(!e.rules().endsAtFinishLine());
        e.getPlayerMutable().finishLineZ = 100.0; // the line is crossed almost at once; it must not end the race
        drive(e, 20.0, 150.0);
        QVERIFY(e.getPlayer().worldZ > 100.0 || e.playerDistanceZ() > 100.0);
        QVERIFY(!e.getPlayer().raceFinished);
        for (const RaceStandingEntry& s : e.getRaceStandings()) QVERIFY(!s.hasFinished);
        drive(e, 225.0, 150.0);
        QVERIFY(e.getPlayer().raceFinished);
        const auto table = e.getRaceStandings();
        QCOMPARE(table.size(), e.rivalCount() + 1);
        for (const RaceStandingEntry& s : table) QVERIFY(s.hasFinished);
        // the order follows the finish times, which follow the distance covered, so the standings are consistent
        for (int i = 1; i < table.size(); ++i) QVERIFY(table[i - 1].finishTime <= table[i].finishTime);
    }

    void championshipScoresARoundAndSavesIt() {
        QTemporaryDir dir;
        GameEngine e;
        e.setSeed(8);
        e.setSelectedCar(0);
        e.resetChampionship(); // the test database folder may hold an earlier season
        e.setRaceMode(RaceMode::Championship);
        QCOMPARE(e.rules().name(), QStringLiteral("CHAMPIONSHIP"));
        QCOMPARE(e.rules().rewardMultiplier(), 1.0);
        QCOMPARE(e.championship().round(), 0);
        e.requestFinish();
        e.update(GameEngine::kSimDt);
        QVERIFY(e.getPlayer().raceFinished);
        QCOMPARE(e.championship().round(), 1);
        const auto table = e.championship().table();
        QVERIFY(!table.isEmpty());
        int playerPoints = -1;
        for (const ChampionshipEntry& row : table)
            if (row.name == ChampionshipSeries::kPlayerName) playerPoints = row.points;
        QCOMPARE(playerPoints, ChampionshipSeries::pointsForPosition(e.getPlayer().currentPosition));
        e.resetChampionship();
        QCOMPARE(e.championship().round(), 0);
        QVERIFY(e.championship().table().isEmpty());
    }

    void seriesPointsWinsAndRounds() {
        QCOMPARE(ChampionshipSeries::pointsForPosition(1), 25);
        QCOMPARE(ChampionshipSeries::pointsForPosition(2), 18);
        QCOMPARE(ChampionshipSeries::pointsForPosition(10), 1);
        QCOMPARE(ChampionshipSeries::pointsForPosition(11), 0);
        QVERIFY(ChampionshipSeries::trackForRound(0) != ChampionshipSeries::trackForRound(1));
        QVERIFY(ChampionshipSeries::trackForRound(2) != ChampionshipSeries::trackForRound(3));

        auto entry = [](const char* name, int pos) {
            RaceStandingEntry s;
            s.name = QString::fromLatin1(name);
            s.position = pos;
            s.isPlayer = QString::fromLatin1(name) == "player";
            return s;
        };
        ChampionshipSeries s;
        s.recordRound({entry("Ada", 1), entry("player", 2), entry("Bo", 3)});
        QCOMPARE(s.round(), 1);
        auto t = s.table();
        QCOMPARE(int(t.size()), 3);
        QCOMPARE(t[0].name, QStringLiteral("Ada"));
        QCOMPARE(t[0].points, 25);
        QCOMPARE(t[0].wins, 1);
        QCOMPARE(t[1].name, QStringLiteral("YOU"));
        QCOMPARE(t[1].points, 18);
        QCOMPARE(t[2].points, 15);

        s.recordRound({entry("Bo", 1), entry("player", 2), entry("Ada", 3)});
        s.recordRound({entry("Bo", 1), entry("player", 2), entry("Ada", 3)});
        s.recordRound({entry("Bo", 1), entry("player", 2), entry("Ada", 3)});
        QVERIFY(s.complete());
        s.recordRound({entry("player", 1)}); // a fifth round is ignored
        QCOMPARE(s.round(), ChampionshipSeries::kRounds);
        t = s.table();
        QCOMPARE(t[0].name, QStringLiteral("Bo")); // 15 + 25 + 25 + 25 = 90 against YOU 18 + 18 + 18 + 18 = 72
        QCOMPARE(t[0].points, 90);
        QCOMPARE(t[0].wins, 3);
        QCOMPARE(t[0].rounds, 4);
    }

    void seriesSurvivesJsonAndDisk() {
        QTemporaryDir dir;
        RaceStandingEntry a;
        a.name = QStringLiteral("Ada");
        a.position = 1;
        ChampionshipSeries s;
        s.recordRound({a});
        ChampionshipSeries back;
        QVERIFY(ChampionshipSeries::fromJson(s.toJson(), back));
        QCOMPARE(back.round(), 1);
        QCOMPARE(back.table()[0].points, 25);

        const QString path = dir.filePath("season.json");
        QVERIFY(s.save(path));
        const ChampionshipSeries loaded = ChampionshipSeries::load(path);
        QCOMPARE(loaded.round(), 1);
        QCOMPARE(loaded.table()[0].name, QStringLiteral("Ada"));
        QCOMPARE(ChampionshipSeries::load(dir.filePath("missing.json")).round(), 0);

        ChampionshipSeries junk;
        QVERIFY(!ChampionshipSeries::fromJson("not json", junk));
        QVERIFY(!ChampionshipSeries::fromJson("{\"round\": 9, \"entries\": []}", junk));
    }
};

QTEST_MAIN(TstRaceModes)
#include "tst_race_modes.moc"
