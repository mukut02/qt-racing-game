#include <QtTest>

#include "GameEngine.h"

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

private slots:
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
