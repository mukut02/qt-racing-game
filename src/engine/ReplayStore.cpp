#include "ReplayStore.h"

#include <QDir>
#include <QFileInfo>
#include <algorithm>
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

// One file per track, mode, difficulty, car and lap count. The seed and the weather are not part of the key: the best run on a
// track is the best run.
QString fileFor(const ReplaySetup& s) {
    // One-lap runs keep the old name, so bests saved before laps existed still count.
    const QString laps = s.laps > 1 ? QString("_l%1").arg(s.laps) : QString();
    return QString("%1/best_t%2_m%3_d%4_c%5%6.apxr").arg(directory()).arg(s.theme).arg(s.mode).arg(s.difficulty).arg(s.car).arg(laps);
}

std::optional<Replay> loadBest(const ReplaySetup& setup) {
    QFile f(fileFor(setup));
    if (!f.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    Replay r;
    if (!Replay::fromBytes(f.readAll(), r) || !r.isValid()) {
        return std::nullopt; // damaged files count as "no best"
    }
    return r;
}

QVector<StoredReplay> listAll() {
    QVector<StoredReplay> out;
    const QDir dir(directory());
    for (const QFileInfo& fi : dir.entryInfoList({"*.apxr"}, QDir::Files)) {
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly) || f.size() > 8 * 1024 * 1024) {
            continue;
        }
        Replay r;
        if (!Replay::fromBytes(f.readAll(), r) || !r.isValid()) {
            continue;
        }
        out.append({fi.absoluteFilePath(), r});
    }
    std::sort(out.begin(), out.end(), [](const StoredReplay& a, const StoredReplay& b) { return a.replay.finishTime < b.replay.finishTime; });
    return out;
}

bool saveIfBest(const Replay& r, double* previousBest) {
    if (previousBest) {
        *previousBest = 0.0;
    }
    if (!r.isValid() || r.finishTime <= 0.0) {
        return false;
    }
    const std::optional<Replay> old = loadBest(r.setup);
    if (old) {
        if (previousBest) {
            *previousBest = old->finishTime;
        }
        if (r.finishTime >= old->finishTime) {
            return false;
        }
    }
    QSaveFile out(fileFor(r.setup)); // writes to a temporary file and renames, so a crash cannot leave half a replay
    if (!out.open(QIODevice::WriteOnly)) {
        return false;
    }
    out.write(r.toBytes());
    return out.commit();
}

} // namespace ReplayStore
