#ifndef TUNING_H
#define TUNING_H

// Named gameplay constants (plan E2). Every value is documented in its unit.
// Until the shared data files land (E8), a change here must also be made in web/index.html (`TUNING`)
// and, for economy values, server/apex_relay_server.py.
namespace tuning {

// --- Road speed: how fast a car's km/h turns into movement along the track ---
// world units per second = (km/h / 3.6) * kWorldUnitsPerMps + kLowSpeedFlowBoost * min(1, km/h / kLowSpeedBlendKmh)
constexpr double kWorldUnitsPerMps = 62.0;   // world units per (metre per second)
constexpr double kLowSpeedFlowBoost = 240.0; // world units per second added so slow cars still visibly move
constexpr double kLowSpeedBlendKmh = 22.0;   // km/h at which the low-speed boost is fully applied (linear ramp below it)

// --- Acceleration ---
constexpr double kSlipstreamAccelKmhPerS = 22.0;   // extra player acceleration, km/h per second, while drafting
constexpr double kRivalRecoverAccelKmhPerS = 22.0; // rival acceleration back to its cruise speed, km/h per second

// --- Effects ---
constexpr double kGravityParticles = 420.0; // downward acceleration of sparks and debris, world units per second squared

// --- Timing ---
constexpr double kMaxFrameDt = 0.05; // longest frame time, in seconds, that UI animation will use (stalls are clamped)

} // namespace tuning

#endif // TUNING_H
