#ifndef RIVALAI_H
#define RIVALAI_H

#include <QtGlobal>

class Track;

// Pure helpers for rival driving (plan D1, D2). The state machine itself lives in GameEngine so it can use the
// seeded engine RNG; these functions hold the maths so they can be tested on their own.
enum RivalState {
    RIVAL_CRUISE = 0,
    RIVAL_FOLLOW,
    RIVAL_OVERTAKE,
    RIVAL_DEFEND,
    RIVAL_BRAKE_FOR_CORNER,
    RIVAL_RECOVER
};

namespace rivalai {

// Speed (km/h) a car can carry through the sharpest bend in the next `lookSegments` segments.
// `skill` (about 0.85 to 1.15) scales how hard the driver is willing to corner. A straight returns `topSpeed`.
qreal cornerTargetSpeed(const Track& track, qreal worldZ, int lookSegments, qreal topSpeed, qreal skill);

// Sharpest absolute curvature in the next `lookSegments` segments.
qreal maxCurveAhead(const Track& track, qreal worldZ, int lookSegments);

// Bounded rubber-banding: how much to scale a rival's top speed (about 0.93 to 1.07) given the gap to the player.
// `gap` = rival.worldZ - player.worldZ (positive when the rival is ahead). `previous` is last tick's factor, for smoothing.
// Off (returns 1) in the last 10% of the race, on the hardest difficulty, and in multiplayer.
qreal rubberBandFactor(qreal gap, qreal raceProgress, int difficulty, bool multiplayer, qreal previous, qreal dt);

} // namespace rivalai

#endif // RIVALAI_H
