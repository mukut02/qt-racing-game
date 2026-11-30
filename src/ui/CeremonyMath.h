#ifndef CEREMONYMATH_H
#define CEREMONYMATH_H

#include "GameData.h"
#include "FixedStepper.h"
#include <QtGlobal>
#include <QtMath>

// Race-flow ceremony maths (plan G6). Presentation only: nothing here reads or writes the simulation, so the camera
// offsets and the time scale never change a replay or a state hash. No Qt GUI, so the tests link the simulation only.
namespace ceremony {

// Camera offsets from the chase camera. xOffsetNorm is in road widths, zOffset in world units (negative = behind the
// car), heightOffset in world units above the chase height.
struct Rig {
    qreal xOffsetNorm = 0.0;
    qreal zOffset = 0.0;
    qreal heightOffset = 0.0;
};

inline qreal clamp01(qreal t) { return qBound(0.0, t, 1.0); }

inline qreal smoothstep01(qreal t) {
    t = clamp01(t);
    return t * t * (3.0 - 2.0 * t);
}

inline qreal easeInOutCubic(qreal t) {
    t = clamp01(t);
    return t < 0.5 ? 4.0 * t * t * t : 1.0 - qPow(-2.0 * t + 2.0, 3.0) / 2.0;
}

// The crane down from behind the grid. t is seconds since the fly-by started, T its length (see flybySeconds).
// At t = 0 the camera is high and behind and to the side; at t = T it is in the normal chase position.
inline Rig flybyRig(qreal t, qreal T, const FeelData::Ceremony& c) {
    const qreal u = easeInOutCubic(T > 0.0 ? t / T : 1.0);
    Rig r;
    r.zOffset = -c.flybyStartBehind * (1.0 - u);
    r.heightOffset = c.flybyStartHeight * (1.0 - u);
    r.xOffsetNorm = c.flybyStartSide * (1.0 - u);
    return r;
}

// Orbit after the finish. tau is seconds since the finish crossing. The camera swings from side to side around the
// car, rising and pulling back, with the amount eased in over orbitRampSeconds so there is no jump at the handover.
inline Rig orbitRig(qreal tau, const FeelData::Ceremony& c) {
    const qreal ramp = smoothstep01(tau / qMax(1e-6, c.orbitRampSeconds));
    Rig r;
    r.xOffsetNorm = c.orbitSide * ramp * qSin(2.0 * M_PI * tau / qMax(1e-6, c.orbitPeriodSeconds));
    r.heightOffset = c.orbitHeight * ramp;
    r.zOffset = -c.orbitPullBack * ramp;
    return r;
}

// Presentation time scale. sinceFinish < 0 means the race has not finished: full speed. After the finish the scale
// holds at finishSlowScale, then eases back to 1.0 over finishSlowEaseSeconds.
inline qreal timeScale(qreal sinceFinish, const FeelData::Ceremony& c) {
    if (sinceFinish < 0.0) {
        return 1.0;
    }
    const qreal slow = c.finishSlowScale;
    if (sinceFinish < c.finishSlowHoldSeconds) {
        return slow;
    }
    const qreal into = sinceFinish - c.finishSlowHoldSeconds;
    if (c.finishSlowEaseSeconds <= 0.0 || into >= c.finishSlowEaseSeconds) {
        return 1.0;
    }
    return slow + (1.0 - slow) * smoothstep01(into / c.finishSlowEaseSeconds);
}

// The moment, in simulated race time, when the car crossed splitZ. The car moved from worldZ z0 to z1 during the step
// that started at t0 (linear within one step). Used for splits so the time is exact to the step, not to the frame.
inline qreal splitCrossTime(qreal z0, qreal z1, qreal t0, qreal splitZ) {
    if (z1 <= z0) {
        return t0;
    }
    return t0 + qBound(0.0, (splitZ - z0) / (z1 - z0), 1.0) * FixedStepper::kSimDt;
}

// Dip to black over the cut from the cockpit to the orbit camera: 0 outside half a window either side of cutAt, 1 on it.
inline qreal cutDip(qreal t, qreal cutAt, qreal half = 0.3) {
    return qMax(0.0, 1.0 - qAbs(t - cutAt) / half);
}

} // namespace ceremony

#endif // CEREMONYMATH_H
