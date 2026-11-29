#include "ReplayStore.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

namespace ReplayStore {

QString directory() {
    const QString overridePath = qEnvironmentVariable("APEX_REPLAY_DIR");
    const QString base = overridePath.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/replays" : overridePath;
    QDir().mkpath(base);
    return base;
}

// One file per track, mode, difficulty and car. The seed and the weather are not part of the key: the best run on a
// track is the best run.
QString fileFor(const ReplaySetup& s) {
    return QString("%1/best_t%2_m%3_d%4_c%5.apxr").arg(directory()).arg(s.theme).arg(s.mode).arg(s.difficulty).arg(s.car);
}

std::optional<Replay> loadBest(const ReplaySetup& setup) {
    QFile f(fileFor(setup));
    if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
    Replay r;
    if (!Replay::fromBytes(f.readAll(), r) || !r.isValid()) return std::nullopt; // damaged files count as "no best"
    return r;
}

bool saveIfBest(const Replay& r, double* previousBest) {
    if (previousBest) *previousBest = 0.0;
    if (!r.isValid() || r.finishTime <= 0.0) return false;
    const std::optional<Replay> old = loadBest(r.setup);
    if (old) {
        if (previousBest) *previousBest = old->finishTime;
        if (r.finishTime >= old->finishTime) return false;
    }
    QSaveFile out(fileFor(r.setup)); // writes to a temporary file and renames, so a crash cannot leave half a replay
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(r.toBytes());
    return out.commit();
}

} // namespace ReplayStore
