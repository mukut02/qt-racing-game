#include <QtTest>

#include "GameEngine.h"

// Rivals must treat the player as a car on the road. Before this fix they only looked at other rivals, so a rival behind a
// slower player (every climb slows the player) drove straight into its back, again and again: it looked like the player
// crashing by itself on hills.
class TstPlayerAwareness : public QObject {
    Q_OBJECT

    // One rival 2500 units behind the player in the same lane, faster than the player. Returns the collisions in 25 s.
    static int hitsFromBehind(qreal playerSpeed, qreal rivalSpeed, int seed) {
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setSeed(seed);
        e.resetPlayer();
        e.getPlayerMutable().adasEnabled = false;
        QVector<NPCCar>& cars = e.getTrafficMutable();
        NPCCar keep = cars.isEmpty() ? NPCCar() : cars[0];
        cars.clear();
        keep.racerName = "RIVAL";
        keep.worldZ = 20000.0 - 2500.0;
        keep.x = keep.targetX = 0.25;
        keep.speed = rivalSpeed;
        keep.maxSpeed = rivalSpeed;
        keep.isCrashing = false;
        keep.isOncoming = false;
        keep.hasFinished = false;
        cars.append(keep);
        PlayerCar& p = e.getPlayerMutable();
        p.worldZ = 20000.0;
        p.x = 0.25;
        p.startActive = false;
        p.raceGo = true;
        int hits = 0;
        e.setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::Collision) ++hits;
        });
        for (int i = 0; i < 120 * 25; ++i) {
            e.getPlayerMutable().speed = playerSpeed; // the player is held at a crawl, as on a steep climb
            e.update(GameEngine::kSimDt);
        }
        return hits;
    }

private slots:
    void aFastRivalDoesNotRamASlowPlayer() {
        for (int seed = 1; seed <= 6; ++seed) {
            QCOMPARE(hitsFromBehind(70.0, 150.0, seed), 0);
        }
    }

    void aRivalBehindAPlayerStandingStillDoesNotRamIt() {
        QCOMPARE(hitsFromBehind(0.0, 140.0, 9), 0);
    }

    void theLeadCarCanBeThePlayer() {
        // a rival right behind the player slows to the player's speed instead of keeping its own
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setSeed(3);
        e.resetPlayer();
        QVector<NPCCar>& cars = e.getTrafficMutable();
        NPCCar r = cars.isEmpty() ? NPCCar() : cars[0];
        cars.clear();
        r.racerName = "RIVAL";
        r.worldZ = 20000.0 - 900.0;
        r.x = r.targetX = 0.25;
        r.speed = r.maxSpeed = 170.0;
        r.hasFinished = false;
        cars.append(r);
        PlayerCar& p = e.getPlayerMutable();
        p.worldZ = 20000.0;
        p.x = 0.25;
        p.startActive = false;
        p.raceGo = true;
        int hits = 0;
        e.setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::Collision) ++hits;
        });
        qreal slowest = 999.0;
        for (int i = 0; i < 120 * 6; ++i) {
            e.getPlayerMutable().speed = 80.0;
            e.update(GameEngine::kSimDt);
            slowest = qMin(slowest, e.getTraffic()[0].speed);
        }
        QCOMPARE(hits, 0);               // no contact
        QVERIFY2(slowest < 140.0, qPrintable(QString::number(slowest))); // it slowed down (or went round) instead of holding 170
    }
};

QTEST_MAIN(TstPlayerAwareness)
#include "tst_player_awareness.moc"
