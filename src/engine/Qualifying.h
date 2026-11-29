#ifndef QUALIFYING_H
#define QUALIFYING_H

// Qualifying (plan D12): AI drivers get one simulated lap from their skill plus seeded noise. Pure functions, so the
// same seed and roster always give the same grid.

#include <QVector>
#include <QtGlobal>

namespace qualifying {

constexpr qreal kReferenceLapSeconds = 75.0; // the lap a driver of skill 1.0 sets
constexpr qreal kSkillSpreadSeconds = 4.0;   // the slowest skill (0.0) is this much slower
constexpr qreal kNoiseSeconds = 0.4;         // +- noise on each simulated lap

// 0..1 from the driver's top speed (against the roster's range) and consistency.
qreal driverSkill(qreal baseSpeed, qreal consistency, qreal minSpeed, qreal maxSpeed);

// Simulated single-lap time in seconds. Deterministic for (seed, driverIndex).
qreal simulatedLapSeconds(qreal skill, quint32 seed, int driverIndex);

// Indices sorted fastest first. Equal times keep the lower index first.
QVector<int> gridOrder(const QVector<qreal>& lapSeconds);

// How many of the laps are quicker than `lap`.
int fasterCount(const QVector<qreal>& lapSeconds, qreal lap);

} // namespace qualifying

#endif // QUALIFYING_H
