#include <QtTest>

#include "GameEngine.h"
#include "Tuning.h"

// Rival pace and visibility. A scripted driver who uses nitro and steers round slower cars races a full lap in a slow,
// a quick and a very fast car on all three difficulties. Reported per cell: the player's average finishing position, the
// lead over the best rival at the flag (road units, positive = player ahead) and the contacts, split by whether the car
// that touched the player was ahead of it (the front view shows it) or level with or behind it (unseen).
// APEX_RIVAL_PACE_REPORT=1 prints the table and skips the asserts.

namespace {

constexpr int kSeeds = 4;
const int kPaceCars[3] = {0, 7, 12};
const qreal kLanes[4] = {-0.75, -0.25, 0.25, 0.75};

struct Cell {
    int runs = 0;
    int finished = 0;
    qreal position = 0;
    qreal lead = 0;
    int seen = 0;
    int unseen = 0;          // unseen contacts of any cause
    int unseenByRival = 0;   // ... of which the rival moved into the player (from behind, or sideways)
};

// Nearest car in `lane` between `from` and `to` road units from the player, or nullptr.
const NPCCar* carIn(const GameEngine& e, qreal lane, qreal from, qreal to) {
    const NPCCar* best = nullptr;
    qreal bestRel = 0;
    for (const NPCCar& n : e.getTraffic()) {
        const qreal rel = n.worldZ - e.getPlayer().worldZ;
        if (rel > from && rel < to && qAbs(n.x - lane) < 0.22 && (!best || rel < bestRel)) {
            best = &n;
            bestRel = rel;
        }
    }
    return best;
}

void runOne(int car, int diff, quint32 seed, Cell& c) {
    GameEngine e;
    e.setSeed(seed);
    e.setTrackTheme(static_cast<TrackTheme>(seed % 4));
    e.setDifficulty(static_cast<GameDifficulty>(diff));
    e.setSelectedCar(car);
    e.setSeed(seed);
    e.resetPlayer();
    e.getPlayerMutable().adasEnabled = false;

    int lane = 2;
    bool burning = false;
    for (int tick = 0; tick < 60000 && !e.getPlayer().raceFinished && !e.getPlayer().isWrecked; ++tick) {
        const PlayerCar pre = e.getPlayer();
        const QVector<NPCCar> preTraffic = e.getTraffic();

        // Pick a lane: stay unless a slower car is close ahead, then take the nearest free neighbour.
        const NPCCar* ahead = carIn(e, kLanes[lane], 0.0, 1600.0);
        if (ahead && ahead->speed < pre.speed + 5.0) {
            for (int step : {-1, 1, -2, 2}) {
                const int l = lane + step;
                if (l >= 0 && l < 4 && !carIn(e, kLanes[l], -350.0, 1600.0)) {
                    lane = l;
                    break;
                }
            }
        }
        ahead = carIn(e, pre.x, 0.0, 700.0);
        const bool brake = ahead && pre.speed > ahead->speed + 25.0;
        if (pre.nitroBar > 0.4) burning = true;
        if (pre.nitroBar <= 0.01) burning = false;

        const qreal err = kLanes[lane] - pre.x;
        e.setThrottle(!brake);
        e.setBrake(brake);
        e.setSteerLeft(err < -0.03);
        e.setSteerRight(err > 0.03);
        e.setNitro(burning && !brake);
        e.update(GameEngine::kSimDt);

        if (e.getPlayer().crashCount > pre.crashCount) {
            const NPCCar* culprit = nullptr;
            qreal best = 1e9;
            for (const NPCCar& n : preTraffic) {
                const qreal score = qAbs(n.worldZ - pre.worldZ) / tuning::kCarLengthUnits +
                                    qAbs(pre.x - n.x) / (2.0 * tuning::kCarHalfWidthLane);
                if (score < best) {
                    best = score;
                    culprit = &n;
                }
            }
            if (culprit) {
                const qreal rel = culprit->worldZ - pre.worldZ;
                if (rel > 0.0) {
                    ++c.seen;
                } else {
                    ++c.unseen;
                    const bool fromBehind = culprit->speed > pre.speed;
                    const bool sideways = qAbs(culprit->targetX - culprit->x) > 0.02 &&
                                          qAbs(culprit->targetX - pre.x) < qAbs(culprit->x - pre.x);
                    if (fromBehind || sideways) ++c.unseenByRival;
                }
            }
        }
    }

    qreal bestRival = -1e12;
    for (const NPCCar& n : e.getTraffic()) bestRival = qMax(bestRival, n.worldZ);
    ++c.runs;
    c.finished += e.getPlayer().raceFinished ? 1 : 0;
    c.position += e.getPlayer().currentPosition;
    c.lead += e.getPlayer().worldZ - bestRival;
}

} // namespace

class TstRivalPace : public QObject {
    Q_OBJECT

private slots:
    void rivalsKeepUpAndNeverStrikeUnseen() {
        const bool report = qgetenv("APEX_RIVAL_PACE_REPORT") == "1";
        QStringList failures;
        qInfo().noquote() << "car diff  finished  avgPos    avgLead  seen  unseen  unseenByRival";
        for (int car : kPaceCars) {
            for (int d = 0; d < 3; ++d) {
                Cell c;
                for (quint32 seed = 1; seed <= kSeeds; ++seed) runOne(car, d, seed, c);
                const qreal pos = c.position / c.runs, lead = c.lead / c.runs;
                qInfo().noquote() << QString("%1 %2 %3/%4 %5 %6 %7 %8 %9")
                                         .arg(car, 3).arg(d, 4).arg(c.finished, 8).arg(c.runs).arg(pos, 7, 'f', 1)
                                         .arg(lead, 10, 'f', 0).arg(c.seen, 5).arg(c.unseen, 7).arg(c.unseenByRival, 14);
                const QString cell = QString("car %1 diff %2").arg(car).arg(d);
                if (c.unseenByRival > 0) failures << cell + QString(": %1 rival strikes from out of view").arg(c.unseenByRival);
                // The best rival must stay in touch: not left more than about 3 seconds behind (Easy: 7) at the flag.
                const qreal allowed = (d == 0) ? 24000.0 : 10000.0;
                if (lead > allowed) failures << cell + QString(": player %1 units clear of the field").arg(lead, 0, 'f', 0);
            }
        }
        if (report) return;
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join("; ")));
    }
};

QTEST_GUILESS_MAIN(TstRivalPace)
#include "tst_rival_pace.moc"
