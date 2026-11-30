#ifndef MUSICMATH_H
#define MUSICMATH_H

#include <algorithm>

// Music context and ducking (plan AU5). Pure maths, no Qt, so a test can check it without an audio device.
namespace musicmath {

constexpr int kMenuTrack = 4;          // the calm menu loop; tracks 0 to 3 are the radio the player picks in a race
constexpr double kMenuVolumeScale = 0.7;
constexpr double kDuckedGain = 0.35;   // music level while an announcement is on screen
constexpr double kAttackSeconds = 0.12; // time to fall to the ducked level
constexpr double kReleaseSeconds = 0.60; // time to come back

// The track that plays: the radio selection in a race, the menu loop everywhere else.
inline int trackFor(bool raceLive, int radioTrack) {
    return raceLive ? std::clamp(radioTrack, 0, 3) : kMenuTrack;
}

inline double volumeFor(bool raceLive, double radioVolume) {
    return raceLive ? radioVolume : radioVolume * kMenuVolumeScale;
}

// Moves the ducking gain one step towards its target (1.0 normal, kDuckedGain ducked). Linear ramps, so the fall and
// the recovery take exactly kAttackSeconds and kReleaseSeconds from end to end.
inline double stepDuck(double current, bool duck, double dt) {
    const double span = 1.0 - kDuckedGain;
    if (duck) {
        return std::max(kDuckedGain, current - span * dt / kAttackSeconds);
    }
    return std::min(1.0, current + span * dt / kReleaseSeconds);
}

} // namespace musicmath

#endif
