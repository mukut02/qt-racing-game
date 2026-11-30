#include "Qualifying.h"

#include <algorithm>
#include <numeric>

namespace qualifying {

qreal driverSkill(qreal baseSpeed, qreal consistency, qreal minSpeed, qreal maxSpeed) {
    const qreal range = qMax(1e-6, maxSpeed - minSpeed);
    const qreal speedPart = qBound(0.0, (baseSpeed - minSpeed) / range, 1.0);
    return qBound(0.0, 0.5 * speedPart + 0.5 * qBound(0.0, consistency, 1.0), 1.0);
}

qreal simulatedLapSeconds(qreal skill, quint32 seed, int driverIndex) {
    // A small integer hash of (seed, index): no generator state, so the value depends only on its inputs.
    quint32 h = seed * 2654435761u ^ (quint32(driverIndex + 1) * 2246822519u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    h *= 3266489917u;
    h ^= h >> 16;
    const qreal u = (h & 0xFFFFu) / 65535.0; // 0..1
    const qreal noise = (u - 0.5) * 2.0 * kNoiseSeconds;
    return kReferenceLapSeconds + (1.0 - qBound(0.0, skill, 1.0)) * kSkillSpreadSeconds + noise;
}

QVector<int> gridOrder(const QVector<qreal>& lapSeconds) {
    QVector<int> order(lapSeconds.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return lapSeconds[a] < lapSeconds[b]; });
    return order;
}

int fasterCount(const QVector<qreal>& lapSeconds, qreal lap) {
    int n = 0;
    for (qreal t : lapSeconds) {
        if (t < lap) {
            ++n;
        }
    }
    return n;
}

} // namespace qualifying
