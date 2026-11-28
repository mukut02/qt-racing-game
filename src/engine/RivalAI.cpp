#include "RivalAI.h"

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

qreal rubberBandFactor(qreal gap, qreal raceProgress, int difficulty, bool multiplayer, qreal previous, qreal dt) {
    qreal target = 1.0;
    const bool enabled = !multiplayer && difficulty < 2 && raceProgress < 0.90;
    if (enabled) {
        // Far ahead of the player: ease off up to 7%. Far behind: push up to 7%. Nothing within 300 units.
        const qreal over = qBound(-1.0, (gap > 0 ? gap - 300.0 : gap + 300.0) / 2500.0, 1.0);
        const qreal signedOver = (gap > 300.0 || gap < -300.0) ? over : 0.0;
        target = 1.0 - 0.07 * signedOver;
    }
    // Smooth: move at most 3% per second towards the target so the change is never noticeable as a jump.
    const qreal step = 0.03 * dt;
    return previous + qBound(-step, target - previous, step);
}

} // namespace rivalai
