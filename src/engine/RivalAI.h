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

// Top speed (km/h) of a rival racing a player whose car tops out at `playerTop`: never below the rival's own
// `ownTop`, never above the pace cap. `behindLeader` is how far (km/h) its roster speed is below the fastest driver's.
qreal paceTopSpeed(qreal ownTop, qreal playerTop, qreal behindLeader, int difficulty);

// Drive (km/h per second) of a rival at `speed`: its own `ownDrive`, or a share of what the player's car has there.
qreal paceDrive(qreal ownDrive, qreal playerDrive, qreal speed, qreal topSpeed, int difficulty);

// Bounded rubber-banding: how much to scale a rival's top speed given the gap to the player (data/drivers.json "pace").
// `gap` = rival.worldZ - player.worldZ (positive when the rival is ahead). `previous` is last tick's factor, for smoothing.
// Fades back to 1 in the last 10% of the race and in multiplayer.
qreal rubberBandFactor(qreal gap, qreal raceProgress, int difficulty, bool multiplayer, qreal previous, qreal dt);

} // namespace rivalai

#endif // RIVALAI_H
