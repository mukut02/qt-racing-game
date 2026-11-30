#ifndef REPLAYSTORE_H
#define REPLAYSTORE_H

#include <QString>
#include <optional>
#include <QVector>

#include "Replay.h"

// Keeps the best run for each track, mode, difficulty and car on this computer (plan D7). A saved run is a replay file,
// so it can be re-simulated, shown as a ghost, or checked by the server later.
namespace ReplayStore {

// APEX_REPLAY_DIR overrides the folder (tests); otherwise <app data>/replays.
QString directory();
QString fileFor(const ReplaySetup& setup);

// Saves `r` when it is a finished race and faster than the stored best (or there is none). `previousBest` receives the
// time it beat, or 0 when there was no earlier run. True when `r` is now the best.
bool saveIfBest(const Replay& r, double* previousBest = nullptr);
std::optional<Replay> loadBest(const ReplaySetup& setup);

// Every valid saved run in the folder, fastest first. Damaged files are skipped.
struct StoredReplay {
    QString path;
    Replay replay;
};
QVector<StoredReplay> listAll();

} // namespace ReplayStore

#endif // REPLAYSTORE_H
