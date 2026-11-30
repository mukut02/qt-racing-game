#include "RivalAI.h"

#include "GameData.h"
#include "Track.h"
#include <QtMath>

namespace rivalai {

qreal maxCurveAhead(const Track& track, qreal worldZ, int lookSegments) {
    const qreal segLen = track.getInfo().segmentLength;
    qreal worst = 0;
    for (int i = 1; i <= lookSegments; ++i) {
        worst = qMax(worst, qAbs(track.findSegment(worldZ + i * segLen).curve));
    }
    return worst;
}

qreal cornerTargetSpeed(const Track& track, qreal worldZ, int lookSegments, qreal topSpeed, qreal skill) {
    const qreal c = maxCurveAhead(track, worldZ, lookSegments);
    // v = k / (1 + 0.14 |curve|): about 202 km/h at curve 1, 162 at 3, 135 at 5 for an average driver.
    const qreal v = (230.0 * skill) / (1.0 + 0.14 * c);
    return qMin(topSpeed, qMax(95.0, v));
}

qreal paceTopSpeed(qreal ownTop, qreal playerTop, qreal behindLeader, int difficulty) {
    const DriverData::Pace& pace = driverData().pace;
    const qreal matched = playerTop * pace.topSpeedRatio[qBound(0, difficulty, 2)] - pace.spreadScale * behindLeader;
    return qMin(pace.cap, qMax(ownTop, matched));
}

qreal paceDrive(qreal ownDrive, qreal playerDrive, qreal speed, qreal topSpeed, int difficulty) {
    // The same fall-off with speed as the player's engine, so the field pulls like the car it is racing.
    const qreal falloff = qBound(0.38, 1.0 - speed / qMax(215.0, topSpeed + 18.0), 1.0);
    return qMax(ownDrive, playerDrive * falloff * driverData().pace.driveRatio[qBound(0, difficulty, 2)]);
}

qreal rubberBandFactor(qreal gap, qreal raceProgress, int difficulty, bool multiplayer, qreal previous, qreal dt) {
    qreal target = 1.0;
    if (!multiplayer && raceProgress < 0.90 && (gap > 300.0 || gap < -300.0)) {
        // Full strength from 2800 units apart; nothing within 300.
        const DriverData::Pace& pace = driverData().pace;
        const int d = qBound(0, difficulty, 2);
        const qreal over = qBound(0.0, (qAbs(gap) - 300.0) / 2500.0, 1.0);
        target = gap > 0 ? 1.0 - pace.easeOff[d] * over : 1.0 + pace.catchUp[d] * over;
    }
    // Smooth: move at most 3% per second towards the target so the change is never noticeable as a jump.
    const qreal step = 0.03 * dt;
    return previous + qBound(-step, target - previous, step);
}

} // namespace rivalai
