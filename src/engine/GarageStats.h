#ifndef GARAGESTATS_H
#define GARAGESTATS_H

// The garage's stat bars and turntable maths (plan D13). Pure functions of the data tables, so the numbers shown in the
// garage are the numbers the car will race with: tst_garage_stats checks them against the engine.

#include <QtGlobal>
#include <QtMath>

#include "GameData.h"

namespace garage {

struct CarStats {
    qreal topSpeed = 0;   // km/h; the aero upgrade scales it
    qreal accel = 0;      // acceleration rating; the engine upgrade scales it
    qreal handling = 0;   // cornering grip multiplier; the tyre upgrade scales it
    qreal braking = 0;    // braking rate; the brake upgrade scales it
};

// The same arithmetic as GameEngine::applyCarAndEngineSpecs, for any car, engine and upgrade levels.
inline CarStats statsFor(int car, int engine, const CarUpgrades& up, qreal stockBrakeRate) {
    car = qBound(0, car, kCarCount - 1);
    engine = qBound(0, engine, kEngineCount - 1);
    const CarSpec& c = kCars[car];
    const EngineSpec& e = kEngines[engine];
    CarStats s;
    s.topSpeed = (c.maxSpeed + e.topSpeedBonus) * upgradeMultiplier(car, UpgradeAero, up.levels[UpgradeAero]);
    s.accel = (c.accel + e.accelBonus) * upgradeMultiplier(car, UpgradeEngine, up.levels[UpgradeEngine]);
    s.handling = c.grip * e.gripMod * upgradeMultiplier(car, UpgradeTyres, up.levels[UpgradeTyres]);
    s.braking = stockBrakeRate * upgradeMultiplier(car, UpgradeBrakes, up.levels[UpgradeBrakes]);
    return s;
}

// The car rows (Garage, multiplayer lobby) show `shown` of the kCarCount cars at a time. This is the display position of
// the first one shown: the previewed car sits one place in from the left, clamped to the ends of the list.
inline int carWindowFirst(int previewCarIdx, int shown) {
    int pos = 0;
    for (int i = 0; i < kCarCount; ++i) {
        if (kCarDisplayOrder[i] == previewCarIdx) pos = i;
    }
    return qBound(0, pos - 1, qMax(0, kCarCount - shown));
}

// What one more level of `part` would do: the stats with the next level in place (same stats when maxed out).
inline CarStats statsAfterNext(int car, int engine, const CarUpgrades& up, int part, qreal stockBrakeRate) {
    CarUpgrades n = up;
    if (part >= 0 && part < kUpgradePartCount && n.levels[part] < kUpgradeLevels) ++n.levels[part];
    return statsFor(car, engine, n, stockBrakeRate);
}

// A turntable drawn from the car's side sprite and its end (rear or front) sprite: as the car turns, the side view
// narrows by |cos| while the end view widens by |sin|, and the two cross-fade. angle 0 is the side (nose to the left),
// 90 the rear, 180 the other side, 270 the front.
struct TurntableView {
    qreal sideScale = 1.0;  // horizontal scale of the side sprite, 0..1
    qreal endScale = 0.0;   // horizontal scale of the end sprite, 0..1
    qreal sideAlpha = 1.0;
    qreal endAlpha = 0.0;
    bool sideFacingLeft = true;
    bool endIsRear = true;
};
inline TurntableView turntable(qreal angleDegrees) {
    const qreal a = qDegreesToRadians(angleDegrees);
    const qreal c = qCos(a), s = qSin(a);
    TurntableView v;
    v.sideScale = qAbs(c);
    v.endScale = qAbs(s);
    v.sideAlpha = c * c;
    v.endAlpha = s * s;
    v.sideFacingLeft = c >= 0.0;
    v.endIsRear = s >= 0.0;
    return v;
}

} // namespace garage

#endif // GARAGESTATS_H
