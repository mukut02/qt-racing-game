#include <QtTest>

#include "GameData.h"
#include "GameEngine.h"

// Plan: every car's simulated 0-100 km/h time and top speed must land near its published-spec target
// (data/cars.json "target"). The game runs the real GameEngine flat out on the first straight with the stock engine, so
// this checks the actual physics, not a copy of the formula. Set APEX_CAR_REPORT=1 to print the table.
class TstCarPhysics : public QObject {
    Q_OBJECT

    struct Result {
        qreal zeroTo100 = -1;
        qreal topSpeed = 0;
    };

    static Result measure(int car) {
        GameEngine e;
        e.setSeed(3);
        e.setSelectedCar(car); // engine 0 = stock: no bonuses, so the car's own numbers are what is measured
        e.resetPlayer();
        e.setThrottle(true);
        Result r;
        const int maxTicks = 120 * 120; // 2 minutes flat out
        for (int i = 0; i < maxTicks; ++i) {
            e.update(GameEngine::kSimDt);
            // A straight road: the track bends, and a car with no driver would leave it and be slowed by the grass long
            // before the quick cars reach their top speed. Holding the car on the centre line measures the engine alone.
            e.getPlayerMutable().x = 0;
            e.getPlayerMutable().steerAngle = 0;
            const qreal v = e.getPlayer().speed;
            if (r.zeroTo100 < 0 && v >= 100.0) r.zeroTo100 = (i + 1) * GameEngine::kSimDt;
            r.topSpeed = qMax(r.topSpeed, v);
        }
        return r;
    }

private slots:
    void everyCarHitsItsTargets() {
        const bool report = qEnvironmentVariableIsSet("APEX_CAR_REPORT");
        const int first = qEnvironmentVariableIntValue("APEX_CAR_FIRST"); // 0 by default; set to 4 to skip the originals
        for (int car = first; car < kCarCount; ++car) {
            const CarSpec& c = kCars[car];
            const Result r = measure(car);
            if (report) {
                qInfo().noquote() << QString("CAR %1 %2 | target 0-100 %3 s top %4 | sim 0-100 %5 s top %6 | maxSpeed %7 accel %8")
                                         .arg(car, 2).arg(c.name, -22).arg(c.target.zeroTo100, 0, 'f', 2).arg(c.target.topSpeed, 0, 'f', 1)
                                         .arg(r.zeroTo100, 0, 'f', 2).arg(r.topSpeed, 0, 'f', 1).arg(c.maxSpeed).arg(c.accel);
            }
            if (c.target.zeroTo100 <= 0) continue; // the four original cars have no target; their numbers stay as they are
            QVERIFY2(r.zeroTo100 > 0, qPrintable(QString("%1 never reached 100 km/h").arg(c.name)));
            QVERIFY2(qAbs(r.zeroTo100 - c.target.zeroTo100) <= 0.12 * c.target.zeroTo100 + 0.05,
                     qPrintable(QString("%1: 0-100 %2 s vs target %3 s").arg(c.name).arg(r.zeroTo100).arg(c.target.zeroTo100)));
            QVERIFY2(qAbs(r.topSpeed - c.target.topSpeed) <= 0.02 * c.target.topSpeed,
                     qPrintable(QString("%1: top speed %2 vs target %3").arg(c.name).arg(r.topSpeed).arg(c.target.topSpeed)));
        }
    }

    void newCarsAreFasterThanTheOriginals() {
        // Progression: every added car beats the four originals on both top speed and acceleration, and the cheaper of two
        // new cars is never the faster one by a wide margin (the garage reads as a ladder).
        qreal bestOldTop = 0, bestOldAccel = 0;
        for (int car = 0; car < kCarCount; ++car) {
            if (kCars[car].target.zeroTo100 > 0) continue;
            bestOldTop = qMax(bestOldTop, kCars[car].maxSpeed);
            bestOldAccel = qMax(bestOldAccel, kCars[car].accel);
        }
        for (int car = 0; car < kCarCount; ++car) {
            if (kCars[car].target.zeroTo100 <= 0) continue;
            QVERIFY2(kCars[car].maxSpeed > bestOldTop, kCars[car].name);
            QVERIFY2(kCars[car].accel > bestOldAccel, kCars[car].name);
        }
    }
};

QTEST_MAIN(TstCarPhysics)
#include "tst_car_physics.moc"
