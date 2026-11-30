#ifndef TUNING_H
#define TUNING_H

// Named gameplay constants (plan E2). Every value is documented in its unit.
// Cars, engines, tracks, rivals and economy now live in data/*.json. These physics constants are still mirrored in
// the `TUNING` block of web/index.html until the web physics is shared (plan E9): change both.
namespace tuning {

// --- Road speed: how fast a car's km/h turns into movement along the track ---
// world units per second = (km/h / 3.6) * kWorldUnitsPerMps + kLowSpeedFlowBoost * min(1, km/h / kLowSpeedBlendKmh)
constexpr double kWorldUnitsPerMps = 62.0;   // world units per (metre per second)
constexpr double kLowSpeedFlowBoost = 240.0; // world units per second added so slow cars still visibly move
constexpr double kLowSpeedBlendKmh = 22.0;   // km/h at which the low-speed boost is fully applied (linear ramp below it)

// --- Acceleration ---
constexpr double kSlipstreamAccelKmhPerS = 22.0;   // extra player acceleration, km/h per second, while drafting
constexpr double kRivalRecoverAccelKmhPerS = 22.0; // rival acceleration back to its cruise speed, km/h per second

// --- Collision footprints (world space, so contact never depends on the camera or pixel size) ---
// Airborne hills (plan: hill physics). Gravity is an arcade value: real gravity in these world units (62 per metre) would
// throw the car 400 m high, because elevation and distance share units and the hills are steep.
constexpr double kAirGravity = 6000.0;      // world units per second squared, about 10 g of real scale
constexpr double kAirMinKmh = 110.0;        // slower than this the car stays on the road over any crest
constexpr double kAirMaxHeight = 450.0;     // world units above the road, a hard cap
constexpr double kAirMaxRiseSpeed = 1100.0; // world units per second, upwards, relative to the road
constexpr double kHardLandingVy = 2600.0;   // landing faster than this hurts the car
constexpr double kCarLengthUnits = 280.0;    // about 4.5 m at 62 world units per metre
constexpr double kTruckLengthUnits = 740.0;  // semi truck, about 12 m
constexpr double kCarHalfWidthLane = 0.0825; // half the width of a car, in lane units (road runs -1..+1)
constexpr double kTruckHalfWidthLane = 0.1025;

// --- Slipstream (plan D4): a cone behind a car ahead ---
constexpr double kSlipstreamConeUnits = 1860.0;   // gap under about 30 m (62 world units per metre)
constexpr double kSlipstreamMinGapUnits = 60.0;   // closer than this is contact, not drafting
constexpr double kSlipstreamHalfWidthLane = 0.35; // lateral window, in lane units
constexpr double kSlipstreamMinKmh = 75.0;        // no drafting below this speed
constexpr double kSlipstreamMax = 1.0;            // cap on the strength (multiplies kSlipstreamAccelKmhPerS)
constexpr double kSlipstreamRampUpS = 0.8;        // seconds to reach full strength
constexpr double kSlipstreamRampDownS = 1.2;      // seconds to fade out

// --- Drifting (plan D5) ---
constexpr double kDriftMinSlipRad = 0.12; // slip angle that counts as a drift
constexpr double kDriftMinKmh = 60.0;
constexpr double kDriftEndGapS = 0.7;      // a drift that stops this long is banked
constexpr double kDriftChainWindowS = 2.0; // another drift within this time continues the chain
constexpr double kDriftMaxChain = 4;       // chain multiplier is 1 + 0.5 * chain, up to 3x

// --- Damage model (plan D10): each part runs from 0 (new) to 1 (destroyed) ---
constexpr double kEnginePowerLoss = 0.30;    // acceleration lost at engine damage 1
constexpr double kEngineTopSpeedLoss = 0.25; // top speed lost at engine damage 1
constexpr double kAeroDragLoss = 0.60;       // extra drag at front and rear damage 1
constexpr double kSteeringPull = 0.10;       // sideways drift at steering damage 1 (lane units per second at 125 km/h)
constexpr double kSidePull = 0.15;           // pull towards the more damaged side
constexpr double kEngineSmokeDamage = 0.45;  // engine damage above which the car smokes

// --- Penalties (plan D11) ---
constexpr double kTrackLimitSeconds = 1.0;   // all wheels off the road for this long earns a warning
constexpr int kWarningsPerPenalty = 3;       // warnings that turn into a time penalty
constexpr double kPenaltySeconds = 5.0;      // added to the finish time
constexpr double kBlameMinClosingKmh = 40.0; // hitting a car from behind faster than this is "at fault"

// --- Race start sequence (plan G6) ---
constexpr double kStartLightIntervalS = 0.8; // one more red light every 0.8 s
constexpr int kStartLights = 5;
constexpr double kStartHoldMinS = 0.2; // random hold after the last light, drawn from the engine RNG
constexpr double kStartHoldMaxS = 1.0;

// --- Steering (plan K8): the nose turns first, then the car goes where it points. Mirrored in web/js/physics.js. ---
// Speed sensitivity (plan K9): the first number of each pair applies up to kSteerSlowKmh, the second from kSteerFastKmh
// up, blended in between.
constexpr double kSteerSlowKmh = 60.0;
constexpr double kSteerFastKmh = 220.0;
constexpr double kYawSlowRad = 0.17;            // heading away from the road direction at full lock, slow ...
constexpr double kYawFastRad = 0.10;            // ... and fast
constexpr double kYawTurnInSlowPerS = 16.0;     // how quickly the nose follows the wheel, slow ...
constexpr double kYawTurnInFastPerS = 12.0;     // ... and fast
constexpr double kYawStraightenSlowPerS = 32.0; // how quickly it straightens when the wheel comes back, slow ...
constexpr double kYawStraightenFastPerS = 40.0; // ... and fast (the tyres pull straight harder at speed)
constexpr double kCalmFromKmh = 120.0;          // above this the sideways rate eases off ...
constexpr double kCalmToKmh = 250.0;            // ... until, here,
constexpr double kCalmAmount = 0.18;            // it is this fraction lower
// Grip (plan K10). The road is 2400 units to each side and 150 km/h covers about 2800 a second, so a fast sideways rate
// reads as sliding: it is kept low, the camera turns further than the heading, and corners push less.
constexpr double kLateralRise = 1.35;           // sideways rate = rise * v / (v + 40) ...
constexpr double kLateralMax = 1.05;            // ... up to this many lane units a second at full lock
constexpr double kCurvePush = 0.26;             // outward push in a corner with no steering ...
constexpr double kCurvePushAssist = 0.10;       // ... and with the driving assist on
constexpr double kViewYawGain = 2.0;            // the camera turns this far for each radian of heading (display only)
constexpr double kViewYawPerS = 30.0;           // it follows at once, so the turn is seen before the movement (display only)
constexpr double kRollingKmh = 45.0;        // below this the sideways movement fades to nothing with the speed
constexpr double kGripSlipDamping = 4.5;    // how quickly a slide dies once the handbrake is released

// --- Effects ---
constexpr double kGravityParticles = 420.0; // downward acceleration of sparks and debris, world units per second squared

// --- Timing ---
constexpr double kMaxFrameDt = 0.05; // longest frame time, in seconds, that UI animation will use (stalls are clamped)

// A value that goes from `slow` to `fast` with speed (see kSteerSlowKmh and kSteerFastKmh).
inline double steerBySpeed(double kmh, double slow, double fast) {
    const double t = (kmh - kSteerSlowKmh) / (kSteerFastKmh - kSteerSlowKmh);
    return slow + (fast - slow) * (t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t));
}

} // namespace tuning

#endif // TUNING_H
