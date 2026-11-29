#include "RaceRules.h"
#include "GameEngine.h"

namespace {

// Today's race: a full grid, first across the line wins.
class ClassicRules : public RaceRules {
public:
    RaceMode mode() const override { return RaceMode::Classic; }
    QString name() const override { return QStringLiteral("CLASSIC"); }
    QString summary() const override { return QStringLiteral("Race the full grid to the line"); }
    bool promotes() const override { return true; }
};

// You against the clock: no rivals, the same road. (The ghost of your best run arrives with plan D7.)
class TimeTrialRules : public RaceRules {
public:
    RaceMode mode() const override { return RaceMode::TimeTrial; }
    QString name() const override { return QStringLiteral("TIME TRIAL"); }
    QString summary() const override { return QStringLiteral("No rivals. Beat the clock"); }
    void onStart(GameEngine& e) override { e.removeRivals(); }
};

// The car in last place is out every 20 seconds. Be out of last place when the clock runs down.
class EliminationRules : public RaceRules {
public:
    static constexpr qreal kPeriodSeconds = 20.0;
    RaceMode mode() const override { return RaceMode::Elimination; }
    QString name() const override { return QStringLiteral("ELIMINATION"); }
    QString summary() const override { return QStringLiteral("Last place is out every 20 seconds"); }
    bool promotes() const override { return true; }
    void onStart(GameEngine&) override { m_timer = kPeriodSeconds; }
    void onTick(GameEngine& e, qreal dt) override {
        const PlayerCar& p = e.getPlayer();
        if (p.raceFinished || p.startActive || !p.raceGo || p.raceTime <= 0.0) return;
        if (e.rivalCount() == 0) { // everyone else is out
            e.requestFinish();
            return;
        }
        m_timer -= dt;
        if (m_timer > 0.0) return;
        m_timer = kPeriodSeconds;
        if (p.currentPosition >= p.totalRacers) { // the player is last
            e.requestFinish();
        } else {
            e.eliminateLastRival();
        }
    }

private:
    qreal m_timer = kPeriodSeconds;
};

} // namespace

qreal RaceRules::rewardMultiplier() const {
    return qMin(1.0, economy().modeMultipliers[static_cast<int>(mode())]);
}

bool RaceRules::isFinished(const GameEngine& e) const {
    return e.getPlayer().raceFinished;
}

int RaceRules::scoreFor(const GameEngine&, int position) const {
    static const int points[10] = {25, 18, 15, 12, 10, 8, 6, 4, 2, 1};
    return (position >= 1 && position <= 10) ? points[position - 1] : 0;
}

QVector<RaceStandingEntry> RaceRules::resultsTable(const GameEngine& e) const {
    return e.getRaceStandings();
}

std::unique_ptr<RaceRules> RaceRules::make(RaceMode mode) {
    switch (mode) {
        case RaceMode::TimeTrial: return std::make_unique<TimeTrialRules>();
        case RaceMode::Elimination: return std::make_unique<EliminationRules>();
        case RaceMode::Classic: break;
    }
    return std::make_unique<ClassicRules>();
}
