#include <QtTest>

#include "GameEngine.h"

class TstStandings : public QObject {
    Q_OBJECT

    static GameEngine* makeRace() {
        auto* e = new GameEngine;
        e->setSeed(11);
        e->resetPlayer();
        return e;
    }

private slots:
    void positionsAreUniqueAndSortedByProgress() {
        QScopedPointer<GameEngine> e(makeRace());
        const QVector<RaceStandingEntry> s = e->getRaceStandings();
        QVERIFY(s.size() >= 2);
        for (int i = 0; i < s.size(); ++i) QCOMPARE(s[i].position, i + 1);
        for (int i = 1; i < s.size(); ++i) QVERIFY(s[i - 1].progressZ >= s[i].progressZ);
    }

    void exactlyOneEntryIsThePlayer() {
        QScopedPointer<GameEngine> e(makeRace());
        int players = 0;
        for (const RaceStandingEntry& r : e->getRaceStandings()) players += r.isPlayer ? 1 : 0;
        QCOMPARE(players, 1);
    }

    void movingTheLeaderBackReordersTheTable() {
        QScopedPointer<GameEngine> e(makeRace());
        const QString leader = e->getRaceStandings().first().name;
        QVector<NPCCar>& cars = e->getTrafficMutable();
        for (NPCCar& n : cars) {
            if (n.racerName == leader) n.worldZ = -1000.0;
        }
        QVERIFY(e->getRaceStandings().first().name != leader);
        QCOMPARE(e->getRaceStandings().last().name, leader);
    }

    void tiesAreStableAndRepeatable() {
        QScopedPointer<GameEngine> e(makeRace());
        QVector<NPCCar>& cars = e->getTrafficMutable();
        for (NPCCar& n : cars) n.worldZ = 5000.0; // everybody tied on the road...
        e->getPlayerMutable().worldZ = 5000.0;    // ...including the player
        const QVector<RaceStandingEntry> first = e->getRaceStandings();
        const QVector<RaceStandingEntry> second = e->getRaceStandings();
        QCOMPARE(first.size(), second.size());
        for (int i = 0; i < first.size(); ++i) QCOMPARE(first[i].name, second[i].name);
        QVERIFY(first.first().isPlayer); // ties keep insertion order: the player is listed first
    }

    void finishersRankAheadOfThoseStillRacing() {
        QScopedPointer<GameEngine> e(makeRace());
        NPCCar& last = e->getTrafficMutable().last();
        last.hasFinished = true;
        last.finishTime = 99.0;
        last.worldZ = 0.0;
        QCOMPARE(e->getRaceStandings().first().name, last.racerName);
    }

    void finishersAreOrderedByFinishTime() {
        QScopedPointer<GameEngine> e(makeRace());
        QVector<NPCCar>& cars = e->getTrafficMutable();
        cars[0].hasFinished = true;
        cars[0].finishTime = 80.0;
        cars[1].hasFinished = true;
        cars[1].finishTime = 70.0;
        const QVector<RaceStandingEntry> s = e->getRaceStandings();
        QCOMPARE(s[0].name, cars[1].racerName);
        QCOMPARE(s[1].name, cars[0].racerName);
    }

    void thePlayersHudPositionMatchesTheStandings() {
        QScopedPointer<GameEngine> e(makeRace());
        e->setThrottle(true);
        for (int i = 0; i < 600; ++i) {
            e->update(GameEngine::kSimDt);
            if (i % 60 != 59) continue;
            int tablePos = -1;
            for (const RaceStandingEntry& r : e->getRaceStandings()) {
                if (r.isPlayer) tablePos = r.position;
            }
            QCOMPARE(e->getPlayer().currentPosition, tablePos);
        }
    }
};

QTEST_MAIN(TstStandings)
#include "tst_standings.moc"
