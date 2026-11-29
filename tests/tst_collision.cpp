#include <QtTest>

#include "GameEngine.h"
#include "Tuning.h"

// D3: contact is decided from world positions only, so it cannot depend on camera mode or pixel preset.
class TstCollision : public QObject {
    Q_OBJECT

    // A standing engine with one rival placed relative to the player. Returns the number of Collision events
    // after one step. `thirdPerson` and `pixelPreset` must not change the answer.
    static int collide(qreal dz, qreal dx, bool thirdPerson, int pixelPreset, qreal* severity = nullptr) {
        GameEngine e;
        e.setSeed(1);
        e.resetPlayer();
        e.setThirdPersonView(thirdPerson);
        e.setPixelSizePreset(pixelPreset);
        PlayerCar& p = e.getPlayerMutable();
        p.speed = 120.0;
        p.worldZ = 5000.0;
        p.x = 0.0;
        QVector<NPCCar>& cars = e.getTrafficMutable();
        cars.resize(1);
        NPCCar& n = cars[0];
        n.type = VEHICLE_SEDAN_SILVER;
        n.worldZ = p.worldZ + dz;
        n.x = dx;
        n.targetX = dx;
        n.speed = 60.0;
        n.maxSpeed = 60.0;
        int hits = 0;
        e.setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::Collision) {
                ++hits;
                if (severity) *severity = ev.value;
            }
        });
        e.update(GameEngine::kSimDt);
        return hits;
    }

    // ---------------- D3 response: separation along the shortest axis and momentum exchange
    struct Outcome {
        qreal playerSpeed, npcSpeed, dz, dx;
        int hits;
    };
    static Outcome crash(qreal dz, qreal dx, qreal playerSpeed, qreal npcSpeed, VehicleType type = VEHICLE_SEDAN_SILVER) {
        GameEngine e;
        e.setSeed(1);
        e.resetPlayer();
        PlayerCar& p = e.getPlayerMutable();
        p.speed = playerSpeed;
        p.worldZ = 5000.0;
        p.x = 0.0;
        e.getTrafficMutable().resize(1);
        NPCCar& n = e.getTrafficMutable()[0];
        n.type = type;
        n.worldZ = p.worldZ + dz;
        n.x = n.targetX = dx;
        n.speed = n.maxSpeed = npcSpeed;
        Outcome o{};
        e.setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::Collision) ++o.hits;
        });
        e.update(GameEngine::kSimDt);
        o.playerSpeed = e.getPlayer().speed;
        o.npcSpeed = e.getTraffic()[0].speed;
        o.dz = e.getTraffic()[0].worldZ - e.getPlayer().worldZ;
        o.dx = e.getTraffic()[0].x - e.getPlayer().x;
        return o;
    }

private slots:
    void rearEndSeparatesTheCarsAndSharesSpeed() {
        const Outcome o = crash(150.0, 0.0, 160.0, 60.0);
        QCOMPARE(o.hits, 1);
        QVERIFY2(o.dz > 0.5 * (tuning::kCarLengthUnits + tuning::kCarLengthUnits), qPrintable(QString::number(o.dz))); // no longer overlapping along the road
        QVERIFY(o.playerSpeed < 160.0 && o.playerSpeed > 60.0); // slowed, but not stopped dead
        QVERIFY(o.npcSpeed > 60.0);                             // shoved forward
        QVERIFY(o.npcSpeed >= o.playerSpeed);                   // they part: the car in front is not slower than the one behind
    }

    void rearEndConservesMomentum() {
        const Outcome o = crash(150.0, 0.0, 160.0, 60.0); // equal masses (sedan 1.0)
        QVERIFY2(qAbs((o.playerSpeed + o.npcSpeed) - (160.0 + 60.0)) < 1.0, qPrintable(QString::number(o.playerSpeed + o.npcSpeed)));
    }

    void aHeavierCarTakesMoreSpeedFromTheStrikerThanALightOne() {
        const Outcome truck = crash(300.0, 0.0, 160.0, 60.0, VEHICLE_TRUCK_SEMI);
        const Outcome compact = crash(150.0, 0.0, 160.0, 60.0, VEHICLE_COMPACT_BLUE);
        QCOMPARE(truck.hits, 1);
        QCOMPARE(compact.hits, 1);
        QVERIFY2(truck.playerSpeed < compact.playerSpeed, qPrintable(QString("truck %1 compact %2").arg(truck.playerSpeed).arg(compact.playerSpeed)));
    }

    void beingHitFromBehindSpeedsUpTheVictim() {
        // the rival is behind the player and faster
        const Outcome o = crash(-150.0, 0.0, 60.0, 160.0);
        QCOMPARE(o.hits, 1);
        QVERIFY(o.playerSpeed > 60.0); // pushed forward
        QVERIFY(o.npcSpeed < 160.0);   // the striker slows
    }

    void aSideswipePushesTheCarsApartAcrossTheRoad() {
        const Outcome o = crash(-20.0, 0.10, 120.0, 100.0); // alongside, overlapping by a little in width
        QCOMPARE(o.hits, 1);
        QVERIFY2(qAbs(o.dx) >= 2.0 * tuning::kCarHalfWidthLane, qPrintable(QString::number(o.dx))); // lane gap is closed no more
        QVERIFY(o.dx > 0.10);                                                                       // pushed further the way it was already offset
    }

    void carsNotTouchingAreUntouched() {
        const Outcome o = crash(900.0, 0.0, 160.0, 60.0);
        QCOMPARE(o.hits, 0);
        QVERIFY(o.playerSpeed > 150.0);
    }

    // ---------------- D3 detection
    void overlappingCarsCollide() {
        QCOMPARE(collide(150.0, 0.05, false, 0), 1);
        QCOMPARE(collide(-100.0, 0.0, false, 0), 1); // side by side counts too
    }

    void separatedCarsDoNot_data() {
        QTest::addColumn<qreal>("dz");
        QTest::addColumn<qreal>("dx");
        QTest::newRow("far ahead") << 1200.0 << 0.0;
        QTest::newRow("just beyond the bumper") << 400.0 << 0.0;
        QTest::newRow("next lane") << 100.0 << 0.5;
        QTest::newRow("just outside the width") << 100.0 << 0.2;
        QTest::newRow("far behind") << -900.0 << 0.0;
    }
    void separatedCarsDoNot() {
        QFETCH(qreal, dz);
        QFETCH(qreal, dx);
        QCOMPARE(collide(dz, dx, false, 0), 0);
    }

    void resultDoesNotDependOnCameraOrPixelSize() {
        const qreal cases[][2] = {{150.0, 0.05}, {400.0, 0.0}, {100.0, 0.2}, {-100.0, 0.0}, {800.0, 0.0}};
        for (const auto& c : cases) {
            const int reference = collide(c[0], c[1], false, 0);
            for (bool third : {false, true}) {
                for (int preset = 0; preset < 5; ++preset) {
                    QCOMPARE(collide(c[0], c[1], third, preset), reference);
                }
            }
        }
    }

    void severityGrowsWithClosingSpeed() {
        qreal slow = 0, fast = 0;
        auto run = [](qreal playerSpeed, qreal* sev) {
            GameEngine e;
            e.setSeed(1);
            e.resetPlayer();
            PlayerCar& p = e.getPlayerMutable();
            p.speed = playerSpeed;
            p.worldZ = 5000.0;
            p.x = 0.0;
            e.getTrafficMutable().resize(1);
            NPCCar& n = e.getTrafficMutable()[0];
            n.worldZ = p.worldZ + 150.0;
            n.x = 0.0;
            n.speed = 60.0;
            n.maxSpeed = 60.0;
            e.setEventListener([&](const EngineEvent& ev) {
                if (ev.type == EngineEvent::Collision) *sev = ev.value;
            });
            e.update(GameEngine::kSimDt);
        };
        run(75.0, &slow);
        run(190.0, &fast);
        QVERIFY(fast > slow);
    }
};

QTEST_GUILESS_MAIN(TstCollision)
#include "tst_collision.moc"
