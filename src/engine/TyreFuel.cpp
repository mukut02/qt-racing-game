#include "TyreFuel.h"

#include "GameData.h"

#include <QChar>
#include <QString>
#include <QtMath>

namespace tyrefuel {

qreal gripForWear(int compound, qreal wear) {
    const TyreFuelData& d = tyreFuel();
    const qreal w = qBound(0.0, wear, 1.0);
    const qreal cliff = (w > d.gripCliffStart) ? d.gripCliffK * (w - d.gripCliffStart) * (w - d.gripCliffStart) : 0.0;
    const qreal base = d.compounds[qBound(0, compound, d.compounds.size() - 1)].grip;
    return base * (1.0 - d.gripLinearLoss * w - cliff);
}

qreal wearPerSecond(int compound, qreal speedKmh, qreal steer, qreal slip, bool braking, bool handbrake, bool offroad) {
    const TyreFuelData& d = tyreFuel();
    const qreal v = speedKmh / 200.0;
    const qreal rate = d.compounds[qBound(0, compound, d.compounds.size() - 1)].wearRate;
    const qreal terms = d.wearRolling * v + d.wearCornering * qAbs(steer) * v + d.wearSlip * (qAbs(slip) / 0.9) * (speedKmh / 150.0) +
                        ((braking && speedKmh > 5.0) ? d.wearBraking * v : 0.0) + (handbrake ? d.wearHandbrake * v : 0.0) +
                        (offroad ? d.wearOffroad : 0.0);
    return rate * terms;
}

qreal fuelToAdd(qreal fuel, qreal raceTime) {
    const TyreFuelData& d = tyreFuel();
    const qreal needed = d.fuelBurnPerThrottleSecond * qMax(0.0, kEnduranceClockSeconds - raceTime) * d.pitFuelMargin;
    return qMax(0.0, qMin(d.fuelTank - fuel, needed));
}

qreal pitStopSeconds(qreal fuelAdded) {
    const TyreFuelData& d = tyreFuel();
    return d.pitBaseSeconds + d.pitSecondsPerFuelUnit * fuelAdded;
}

QString hudLine(int compound, qreal wear, qreal fuel, qreal pitStopLeft) {
    if (pitStopLeft > 0.0) {
        return QString("PIT %1 S").arg(pitStopLeft, 0, 'f', 1);
    }
    static const char kLetters[] = "SMH";
    const char letter = kLetters[qBound(0, compound, 2)];
    return QString("TYRE %1 %2%  FUEL %3").arg(QChar(letter)).arg(qRound(100.0 * (1.0 - wear))).arg(qRound(fuel));
}

bool hudWarn(qreal wear, qreal fuel, qreal pitStopLeft) {
    return pitStopLeft <= 0.0 && (wear > 0.7 || fuel < 10.0);
}

qreal fuelMassFactor(qreal fuel) {
    const TyreFuelData& d = tyreFuel();
    return 1.0 / (1.0 + d.fuelMassFraction * fuel / d.fuelTank);
}

} // namespace tyrefuel
