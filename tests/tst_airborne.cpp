#include <QtTest>

#include "GameEngine.h"
#include "Tuning.h"

// Crest jumps: the car leaves the road over a sharp crest at speed, flies a bounded arc, lands, and is hurt only by a hard
// landing. Slow cars never take off. The state is part of the determinism hash.
class TstAirborne : public QObject {
    Q_OBJECT

    static GameEngine* make(TrackTheme theme, qreal startZ) {
        auto* e = new GameEngine;
        e->setTrackTheme(theme);
        e->setSeed(7);
        e->resetPlayer();
        e->getTrafficMutable().clear();
        PlayerCar& p = e->getPlayerMutable();
        p.adasEnabled = false;
        p.worldZ = startZ;
        p.startActive = false;
        p.raceGo = true;
        return e;
    }
    struct Flight {
        int takeoffs = 0, landings = 0, hardLandings = 0;
        qreal maxHeight = 0, maxVy = 0, longestAir = 0, minOffset = 0, maxOffset = 0;
    };
    // Drives a whole lap with the speed pinned, collecting what the car did.
    static Flight lap(TrackTheme theme, qreal kmh, qreal startZ = 4000.0) {
        QScopedPointer<GameEngine> e(make(theme, startZ));
        Flight f;
        e->setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::Takeoff) ++f.takeoffs;
            if (ev.type == EngineEvent::Landing) {
                ++f.landings;
                if (ev.b) ++f.hardLandings;
            }
        });
        const qreal endZ = e->getTrack().trackLength() - 3000.0;
        for (int i = 0; i < 120 * 400 && e->getPlayer().worldZ < endZ; ++i) {
            PlayerCar& p = e->getPlayerMutable();
            p.speed = kmh; // pinned, so the test is about the road, not the engine
            p.health = 100;
            e->update(GameEngine::kSimDt);
            const PlayerCar& q = e->getPlayer();
            f.maxHeight = qMax(f.maxHeight, q.airHeight);
            f.maxVy = qMax(f.maxVy, q.airVy);
            f.longestAir = qMax(f.longestAir, q.airTime);
            f.minOffset = qMin(f.minOffset, q.verticalOffset);
            f.maxOffset = qMax(f.maxOffset, q.verticalOffset);
        }
        return f;
    }

private slots:
    void aFastCarTakesOffOverACrestAndLands() {
        const Flight f = lap(THEME_SUNSET_COAST, 185.0);
        QVERIFY2(f.takeoffs >= 3, qPrintable(QString("takeoffs %1").arg(f.takeoffs)));
        QCOMPARE(f.landings, f.takeoffs); // every flight ends with a landing
    }

    void aSlowCarNeverLeavesTheRoadOnAnyTrack() {
        for (int t = 0; t < 4; ++t) {
            const Flight f = lap(static_cast<TrackTheme>(t), 90.0);
            QCOMPARE(f.takeoffs, 0);
            QCOMPARE(f.maxHeight, 0.0);
        }
    }

    void flightsAreBoundedOnEveryTrackAtHighSpeed() {
        for (int t = 0; t < 4; ++t) {
            for (qreal kmh : {200.0, 250.0}) {
                const Flight f = lap(static_cast<TrackTheme>(t), kmh);
                QVERIFY2(f.maxHeight <= tuning::kAirMaxHeight + 1e-6, qPrintable(QString("theme %1 %2 km/h height %3").arg(t).arg(kmh).arg(f.maxHeight)));
                QVERIFY(f.maxVy <= tuning::kAirMaxRiseSpeed + 1e-6);
                QVERIFY2(f.longestAir <= 1.3, qPrintable(QString("theme %1 %2 km/h air %3 s").arg(t).arg(kmh).arg(f.longestAir)));
                QVERIFY(f.minOffset >= -4.5 - 1e-9 && f.maxOffset <= 14.0 + 1e-9); // the suspension stays in range
                QCOMPARE(f.landings, f.takeoffs);
            }
        }
    }

    // A landing from height 450 on flat road at -3000 units/s is a hard one; at -1500 it is not.
    void aHardLandingCostsHealthAndASoftOneDoesNot() {
        auto land = [](qreal vy, int* hard) {
            QScopedPointer<GameEngine> e(make(THEME_SUNSET_COAST, 600.0)); // the first segments are flat
            PlayerCar& p = e->getPlayerMutable();
            p.speed = 150.0;
            p.health = 100;
            p.airborne = true;
            p.airHeight = 1.0;
            p.airVy = vy;
            p.airTime = 0.3;
            p.roadVyKnown = false;
            int hardEvents = 0;
            e->setEventListener([&](const EngineEvent& ev) {
                if (ev.type == EngineEvent::Landing && ev.b) ++hardEvents;
            });
            for (int i = 0; i < 20 && e->getPlayer().airborne; ++i) {
                e->getPlayerMutable().speed = 150.0;
                e->update(GameEngine::kSimDt);
            }
            *hard = hardEvents;
            return e->getPlayer().health;
        };
        int hardA = 0, hardB = 0;
        const int hurt = land(-3000.0, &hardA);
        const int soft = land(-1500.0, &hardB);
        QCOMPARE(hardA, 1);
        QVERIFY2(hurt < 100 && hurt >= 100 - 15, qPrintable(QString::number(hurt)));
        QCOMPARE(hardB, 0);
        QCOMPARE(soft, 100);
    }

    void aHardLandingNeverWrecksTheCar() {
        QScopedPointer<GameEngine> e(make(THEME_SUNSET_COAST, 600.0));
        PlayerCar& p = e->getPlayerMutable();
        p.speed = 150.0;
        p.health = 5;
        p.airborne = true;
        p.airHeight = 1.0;
        p.airVy = -3700.0;
        p.roadVyKnown = false;
        for (int i = 0; i < 20 && e->getPlayer().airborne; ++i) {
            e->getPlayerMutable().speed = 150.0;
            e->update(GameEngine::kSimDt);
        }
        QVERIFY(e->getPlayer().health >= 1);
        QVERIFY(!e->getPlayer().isWrecked);
    }

    void aFlyingCarPassesOverTrafficButALandingOnOneIsAHit() {
        auto hits = [](qreal height) {
            QScopedPointer<GameEngine> e(make(THEME_SUNSET_COAST, 600.0));
            PlayerCar& p = e->getPlayerMutable();
            p.speed = 120.0;
            p.airborne = true;
            p.airHeight = height;
            p.airVy = 0.0;
            e->getTrafficMutable().resize(1);
            NPCCar& n = e->getTrafficMutable()[0];
            n.worldZ = p.worldZ + 10.0;
            n.x = n.targetX = p.x;
            n.speed = n.maxSpeed = 120.0;
            n.type = VEHICLE_SEDAN_SILVER;
            int count = 0;
            e->setEventListener([&](const EngineEvent& ev) {
                if (ev.type == EngineEvent::Collision) ++count;
            });
            e->getPlayerMutable().roadVyKnown = false;
            e->update(GameEngine::kSimDt);
            return count;
        };
        QCOMPARE(hits(200.0), 0); // high above the roof
        QCOMPARE(hits(0.5), 1);   // just above the road: a car is a car
    }

    // ---------------- step B: the consequences of leaving the ground
    static GameEngine* inTheAir(qreal height) {
        GameEngine* e = make(THEME_SUNSET_COAST, 600.0); // flat road
        PlayerCar& p = e->getPlayerMutable();
        p.speed = 150.0;
        p.airborne = true;
        p.airHeight = height;
        p.airVy = 0.0;
        p.airTime = 0.1;
        p.roadVyKnown = true;
        return e;
    }

    void thereIsNoTractionInTheAir() {
        QScopedPointer<GameEngine> e(inTheAir(400.0));
        const qreal before = e->getPlayer().speed;
        for (int i = 0; i < 12 && e->getPlayer().airborne; ++i) {
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            e->setInput(f);
            e->update(GameEngine::kSimDt);
        }
        QVERIFY2(e->getPlayer().speed <= before, qPrintable(QString("%1 -> %2").arg(before).arg(e->getPlayer().speed)));
        // and braking does nothing either: only drag acts
        QScopedPointer<GameEngine> b(inTheAir(400.0));
        QScopedPointer<GameEngine> c(inTheAir(400.0));
        for (int i = 0; i < 12 && b->getPlayer().airborne; ++i) {
            InputFrame f;
            f.set(InputFrame::Brake, true);
            b->setInput(f);
            b->update(GameEngine::kSimDt);
            c->update(GameEngine::kSimDt);
        }
        QVERIFY(qAbs(b->getPlayer().speed - c->getPlayer().speed) < 0.5);
    }

    void steeringIsMostlyGoneInTheAir() {
        auto sideways = [](bool air) {
            QScopedPointer<GameEngine> e(air ? inTheAir(400.0) : make(THEME_SUNSET_COAST, 600.0));
            e->getPlayerMutable().speed = 150.0;
            const qreal x0 = e->getPlayer().x;
            for (int i = 0; i < 12; ++i) {
                InputFrame f;
                f.set(InputFrame::SteerRight, true);
                e->setInput(f);
                e->getPlayerMutable().speed = 150.0;
                if (air) { // keep it in the air for the whole window
                    e->getPlayerMutable().airborne = true;
                    e->getPlayerMutable().airHeight = 400.0;
                    e->getPlayerMutable().airVy = 0.0;
                }
                e->update(GameEngine::kSimDt);
            }
            return e->getPlayer().x - x0;
        };
        const qreal ground = sideways(false), air = sideways(true);
        QVERIFY(ground > 0.0);
        QVERIFY2(air < ground * 0.5 && air > 0.0, qPrintable(QString("air %1 ground %2").arg(air).arg(ground)));
    }

    void theHashSeesTheAirborneState() {
        QScopedPointer<GameEngine> a(make(THEME_SUNSET_COAST, 600.0)), b(make(THEME_SUNSET_COAST, 600.0));
        QCOMPARE(a->stateHash(), b->stateHash());
        b->getPlayerMutable().airHeight = 12.0;
        QVERIFY(a->stateHash() != b->stateHash());
    }
};

QTEST_MAIN(TstAirborne)
#include "tst_airborne.moc"
