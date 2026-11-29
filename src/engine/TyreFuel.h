#ifndef TYREFUEL_H
#define TYREFUEL_H

// Endurance tyre wear, grip, fuel and the pit stop maths (plan D8). Pure functions over data/tyres.json, so the
// numbers can be tested without an engine. Only the Endurance race uses them (see RaceRules::usesTyresAndFuel).

#include <QString>
#include <QtGlobal>

namespace tyrefuel {

// The Endurance race clock. Fuel for a stop is sized to what the rest of this clock needs.
constexpr qreal kEnduranceClockSeconds = 240.0;

// Grip multiplier for a compound (index into data/tyres.json compounds: 0 soft, 1 medium, 2 hard) at a wear level 0..1.
// Falls off linearly, then steeper past the cliff start. Never increases with wear.
qreal gripForWear(int compound, qreal wear);

// Wear added per second: the compound's wear rate times a sum of the driving terms (rolling, cornering, slip,
// braking, handbrake, off-road). Speed in km/h; steer and slip may be signed (absolute values are used).
qreal wearPerSecond(int compound, qreal speedKmh, qreal steer, qreal slip, bool braking, bool handbrake, bool offroad);

// Fuel to put in at a stop: enough for the rest of the clock with a margin, never past the tank.
qreal fuelToAdd(qreal fuel, qreal raceTime);

// Seconds the stop takes: a fixed part plus a part per unit of fuel.
qreal pitStopSeconds(qreal fuelAdded);

// The HUD line (plan D8): "TYRE M 63%  FUEL 41", or "PIT 3.2 S" while the car is held in a stop. pitStopLeft is the
// seconds left in the stop (0 when none). hudWarn is true when the line should be drawn in the warning colour.
QString hudLine(int compound, qreal wear, qreal fuel, qreal pitStopLeft);
bool hudWarn(qreal wear, qreal fuel, qreal pitStopLeft);

// Acceleration factor for the fuel load: a full tank is slightly heavier than an empty one.
qreal fuelMassFactor(qreal fuel);

} // namespace tyrefuel

#endif // TYREFUEL_H
