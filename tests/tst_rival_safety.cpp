#include <QtTest>

#include <cmath>

#include "GameEngine.h"
#include "RivalAI.h"
#include "Tuning.h"

// Rival contact safety: how often does a rival car hit the player in scripted, seeded races?
//
// Each run: setSeed(s), setDifficulty(d), resetPlayer(), adasEnabled=false, then 7200 fixed ticks (S5: 1800).
// Seeds 1..10 x difficulties 0..2 = 30 runs per script. Contacts are the ticks where the player's crashCount rises.
// The culprit is the pre-tick rival with the smallest normalised overlap; each contact is then classified:
//   longitudinal (|relZ0| >= halfLen-30): rival's fault if it was behind and faster, otherwise player's fault;
//   lateral: rival's fault if it was moving toward the player (lane change or knock-back), shared if the player
//   was also steering into it (|steer0| > 0.1), otherwise player's fault.
// Shared counts as rival fault in S1, S2, S4, S5 but not in S3 (the weave script steers on purpose).
//
// Scripts: S1 hold lane 0.25 at full throttle. S2 as S1 but brake 1 s every 6 s. S3 weave the target lane
// 0.25,0.75,0.25,-0.25,-0.75,-0.25 every 3 s. S4 lane 0.25, throttle only below 120 km/h, counts rival passes
// (rival relZ from below -300 to above +300). S5 grid start, full throttle, no steering, first 15 s.
//
// Pass thresholds (APEX_RIVAL_SAFETY_REPORT=1 prints the table and skips the asserts):
//   S1, S4, S5: 0 rival-fault contacts; S2: at most 1; S3: at most 5 (baseline 27, the weaving player cuts across on purpose); S4: at least 10 rival passes in total.
//
// Baseline (APEX_RIVAL_SAFETY_REPORT=1, 30 runs per script; rows are per difficulty, 10 seeds each):
//   script            diff    runs   rival   player   shared   passes
//   S1 hold lane      0         10       2       69        2       22
//   S1 hold lane      1         10       3       33       11        8
//   S1 hold lane      2         10       1       40        6       70
//   S1 hold lane      all       30       6      142       19      100
//   S2 brake 1s/6s    0         10       0       10        0       20
//   S2 brake 1s/6s    1         10       7        7        0       40
//   S2 brake 1s/6s    2         10      10       10        0       70
//   S2 brake 1s/6s    all       30      17       27        0      130
//   S3 weave lanes    0         10      15       39        9       22
//   S3 weave lanes    1         10       4       37        1       21
//   S3 weave lanes    2         10       8       27       25       73
//   S3 weave lanes    all       30      27      103       35      116
//   S4 slow player    0         10       0        0        0       20
//   S4 slow player    1         10       0        0        0       40
//   S4 slow player    2         10       0        0        0       70
//   S4 slow player    all       30       0        0        0      130
//   S5 grid 15s       0         10       0       14        0       13
//   S5 grid 15s       1         10       0       34        0       10
//   S5 grid 15s       2         10       5       25        0       65
//   S5 grid 15s       all       30       5       73        0       88
//
//   Result: real asserts fail at baseline: S1 25 (rival + shared), S2 17, S3 27, S4 0 contacts and 130 passes (pass), S5 5.

namespace {

enum Script { S1_HOLD = 0, S2_BRAKE, S3_WEAVE, S4_SLOW, S5_GRID, kScriptCount };
const char* const kScriptNames[kScriptCount] = {"S1 hold lane", "S2 brake 1s/6s", "S3 weave lanes", "S4 slow player", "S5 grid 15s"};

constexpr int kSeeds = 10;
constexpr int kDiffs = 3;
constexpr int kRunTicks = 7200;
constexpr int kGridTicks = 1800;
constexpr qreal kPassBand = 300.0;
const qreal kWeave[6] = {0.25, 0.75, 0.25, -0.25, -0.75, -0.25};

struct RunResult {
    int runs = 0;
    int rivalFault = 0;
    int playerFault = 0;
    int shared = 0;
    int passes = 0;
};

// Wrap a road-distance difference into the half-open range of the loop.
qreal wrapRel(qreal rel, qreal total) {
    if (rel < -total / 2) rel += total;
    if (rel > total / 2) rel -= total;
    return rel;
}

qreal targetLane(int script, int tick) {
    if (script == S3_WEAVE) return kWeave[static_cast<int>(tick * GameEngine::kSimDt / 3.0) % 6];
    return 0.25;
}

// Classify one contact. Returns through r (rivalFault / playerFault / shared).
void classifyContact(const PlayerCar& p, const NPCCar& n, qreal relZ, qreal halfLen, RunResult& r) {
    if (qAbs(relZ) >= halfLen - 30.0) {
        if (relZ < 0 && n.speed > p.speed) ++r.rivalFault; // rival rear-ends a slower player
        else ++r.playerFault;
        return;
    }
    const qreal towardPlayer = p.x - n.x; // > 0: the player is to the right of the rival
    const bool laneMove = qAbs(n.targetX - n.x) > 0.02 && qAbs(n.targetX - p.x) < qAbs(n.x - p.x);
    const bool knockedToward = (n.aiState == RIVAL_RECOVER || n.isCrashing) && n.lateralVelocity * towardPlayer > 0;
    const bool rivalMoving = laneMove || knockedToward;
    const bool playerSteeringIn = qAbs(p.steerAngle) > 0.1 && p.steerAngle * (n.x - p.x) > 0;
    if (rivalMoving && playerSteeringIn) ++r.shared;
    else if (rivalMoving) ++r.rivalFault;
    else ++r.playerFault;
}

RunResult runOne(int script, quint32 seed, int diff) {
    GameEngine e;
    e.setSeed(seed);
    e.setDifficulty(static_cast<GameDifficulty>(diff));
    e.resetPlayer();
    e.getPlayerMutable().adasEnabled = false;

    const qreal total = e.getTrack().trackLength();
    const int ticks = (script == S5_GRID) ? kGridTicks : kRunTicks;

    // Per rival: last outer band it was seen in (-1 behind, +1 ahead, 0 between), for pass counting.
    QVector<int> side(e.getTraffic().size(), 0);
    for (int i = 0; i < side.size(); ++i) {
        const qreal rel = wrapRel(e.getTraffic()[i].worldZ - e.getPlayer().worldZ, total);
        side[i] = rel < -kPassBand ? -1 : (rel > kPassBand ? 1 : 0);
    }

    RunResult r;
    r.runs = 1;
    for (int tick = 0; tick < ticks; ++tick) {
        const PlayerCar pre = e.getPlayer();
        const QVector<NPCCar> preTraffic = e.getTraffic();

        // Controller
        const qreal t = tick * GameEngine::kSimDt;
        bool throttle = true, brake = false, left = false, right = false;
        if (script != S5_GRID) {
            const qreal err = targetLane(script, tick) - pre.x;
            right = err > 0.03;
            left = err < -0.03;
        }
        if (script == S2_BRAKE && std::fmod(t, 6.0) < 1.0) {
            throttle = false;
            brake = true;
        }
        if (script == S4_SLOW && pre.speed >= 120.0) throttle = false;
        if (script == S5_GRID) throttle = true;
        e.setThrottle(throttle);
        e.setBrake(brake);
        e.setSteerLeft(left);
        e.setSteerRight(right);

        e.update(GameEngine::kSimDt);

        // Contact: crashCount rose during this tick. Culprit from the pre-tick snapshot.
        if (e.getPlayer().crashCount > pre.crashCount) {
            int culprit = -1;
            qreal best = 1e9;
            for (int i = 0; i < preTraffic.size(); ++i) {
                const NPCCar& n = preTraffic[i];
                const bool truck = n.type == VEHICLE_TRUCK_SEMI;
                const qreal hl = 0.5 * (tuning::kCarLengthUnits + (truck ? tuning::kTruckLengthUnits : tuning::kCarLengthUnits));
                const qreal hw = tuning::kCarHalfWidthLane + (truck ? tuning::kTruckHalfWidthLane : tuning::kCarHalfWidthLane);
                const qreal relZ = wrapRel(n.worldZ - pre.worldZ, total);
                const qreal score = qAbs(relZ) / hl + qAbs(pre.x - n.x) / hw;
                if (score < best) {
                    best = score;
                    culprit = i;
                }
            }
            if (culprit >= 0) {
                const NPCCar& n = preTraffic[culprit];
                const bool truck = n.type == VEHICLE_TRUCK_SEMI;
                const qreal hl = 0.5 * (tuning::kCarLengthUnits + (truck ? tuning::kTruckLengthUnits : tuning::kCarLengthUnits));
                classifyContact(pre, n, wrapRel(n.worldZ - pre.worldZ, total), hl, r);
            } else {
                ++r.playerFault;
            }
        }

        // Passes: a rival that was behind the player and is now ahead of it.
        for (int i = 0; i < side.size() && i < e.getTraffic().size(); ++i) {
            const qreal rel = wrapRel(e.getTraffic()[i].worldZ - e.getPlayer().worldZ, total);
            const int now = rel < -kPassBand ? -1 : (rel > kPassBand ? 1 : 0);
            if (now != 0) {
                if (side[i] == -1 && now == 1) ++r.passes;
                side[i] = now;
            }
        }
    }
    return r;
}

void addTo(RunResult& a, const RunResult& b) {
    a.runs += b.runs;
    a.rivalFault += b.rivalFault;
    a.playerFault += b.playerFault;
    a.shared += b.shared;
    a.passes += b.passes;
}

}  // namespace

class TstRivalSafety : public QObject {
    Q_OBJECT

private slots:
    void contactsAcrossScriptedRaces() {
        const bool report = qgetenv("APEX_RIVAL_SAFETY_REPORT") == "1";

        RunResult perScript[kScriptCount] = {};
        RunResult perCell[kScriptCount][kDiffs] = {};
        for (int s = 0; s < kScriptCount; ++s) {
            for (int d = 0; d < kDiffs; ++d) {
                for (quint32 seed = 1; seed <= kSeeds; ++seed) {
                    const RunResult r = runOne(s, seed, d);
                    addTo(perCell[s][d], r);
                    addTo(perScript[s], r);
                }
            }
        }

        qInfo().noquote() << "rival safety table (runs = seeds x difficulties; contacts are per run totals)";
        qInfo().noquote() << QString("%1  %2  %3  %4  %5  %6  %7")
                                 .arg("script", -16).arg("diff", -5).arg("runs", 5).arg("rival", 6).arg("player", 7).arg("shared", 7).arg("passes", 7);
        for (int s = 0; s < kScriptCount; ++s) {
            for (int d = 0; d < kDiffs; ++d) {
                const RunResult& c = perCell[s][d];
                qInfo().noquote() << QString("%1  %2  %3  %4  %5  %6  %7")
                                         .arg(kScriptNames[s], -16).arg(d, -5).arg(c.runs, 5).arg(c.rivalFault, 6).arg(c.playerFault, 7).arg(c.shared, 7).arg(c.passes, 7);
            }
            const RunResult& t = perScript[s];
            qInfo().noquote() << QString("%1  %2  %3  %4  %5  %6  %7")
                                     .arg(kScriptNames[s], -16).arg("all", -5).arg(t.runs, 5).arg(t.rivalFault, 6).arg(t.playerFault, 7).arg(t.shared, 7).arg(t.passes, 7);
        }

        if (report) return;

        // Shared contacts count against the rival except in S3, where the player steers on purpose.
        auto rivalEffective = [](int s, const RunResult& r) { return s == S3_WEAVE ? r.rivalFault : r.rivalFault + r.shared; };

        // Collect every threshold failure first, so one run reports all of them.
        QStringList failures;
        const int s1 = rivalEffective(S1_HOLD, perScript[S1_HOLD]);
        if (s1 != 0) failures << QString("S1: %1 rival-fault contacts (want 0)").arg(s1);
        const int s2 = rivalEffective(S2_BRAKE, perScript[S2_BRAKE]);
        if (s2 > 1) failures << QString("S2: %1 rival-fault contacts (want <= 1)").arg(s2);
        const int s3 = rivalEffective(S3_WEAVE, perScript[S3_WEAVE]);
        if (s3 > 5) failures << QString("S3: %1 rival-fault contacts (want <= 5)").arg(s3);
        const int s4 = rivalEffective(S4_SLOW, perScript[S4_SLOW]);
        if (s4 != 0) failures << QString("S4: %1 rival-fault contacts (want 0)").arg(s4);
        if (perScript[S4_SLOW].passes < 10) failures << QString("S4: only %1 rival passes (want >= 10)").arg(perScript[S4_SLOW].passes);
        const int s5 = rivalEffective(S5_GRID, perScript[S5_GRID]);
        if (s5 != 0) failures << QString("S5: %1 rival-fault contacts (want 0)").arg(s5);

        QVERIFY2(failures.isEmpty(), qPrintable(failures.join("; ")));
    }
};

QTEST_GUILESS_MAIN(TstRivalSafety)
#include "tst_rival_safety.moc"
