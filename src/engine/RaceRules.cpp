#include "RaceRules.h"
#include "GameEngine.h"
#include "Championship.h"
#include "TyreFuel.h"

#include <QtMath>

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
    bool rivalsFinishAhead() const override { return true; }
    // One period per lap, so the field lasts the whole of a lap race.
    void onStart(GameEngine& e) override {
        m_period = kPeriodSeconds * e.lapCount();
        m_timer = m_period;
    }
    void onTick(GameEngine& e, qreal dt) override {
        const PlayerCar& p = e.getPlayer();
        if (p.raceFinished || p.startActive || !p.raceGo || p.raceTime <= 0.0) {
            return;
        }
        if (e.rivalCount() == 0) { // everyone else is out
            e.requestFinish();
            return;
        }
        m_timer -= dt;
        if (m_timer > 0.0) {
            return;
        }
        m_timer = m_period;
        if (p.currentPosition >= p.totalRacers) { // the player is last
            e.requestFinish();
        } else {
            e.eliminateLastRival();
        }
    }

private:
    qreal m_period = kPeriodSeconds;
    qreal m_timer = kPeriodSeconds;
};

// Score as much drift as you can in the time limit. No rivals. The score is the drift points the engine banks
// (angle x speed x time x chain, see updateDrift) plus the drift still in progress when the clock runs out.
class DriftRules : public RaceRules {
public:
    static constexpr qreal kSeconds = 90.0;
    RaceMode mode() const override { return RaceMode::Drift; }
    QString name() const override { return QStringLiteral("DRIFT"); }
    QString summary() const override { return QStringLiteral("No rivals. Score drift points in 90 seconds"); }
    bool supportsLaps() const override { return false; }
    void onStart(GameEngine& e) override {
        e.removeRivals();
        m_banked = 0;
    }
    void onEvent(GameEngine&, const EngineEvent& ev) override {
        if (ev.type == EngineEvent::DriftBanked) {
            m_banked += ev.a;
        }
    }
    void onTick(GameEngine& e, qreal) override {
        if (!e.getPlayer().raceFinished && e.getPlayer().raceTime >= kSeconds) {
            e.requestFinish();
        }
    }
    int modeScore(const GameEngine& e) const override { return m_banked + qRound(e.getPlayer().driftScore); }

private:
    int m_banked = 0;
};

// A longer race: four extra rivals (the roster caps the field) and a fixed clock, with tyre wear, fuel and pit stops
// (plan D8). The race ends on the clock, not at the line: the road keeps looping and the field is ranked by distance.
class EnduranceRules : public RaceRules {
public:
    static constexpr qreal kSeconds = tyrefuel::kEnduranceClockSeconds;
    RaceMode mode() const override { return RaceMode::Endurance; }
    QString name() const override { return QStringLiteral("ENDURANCE"); }
    QString summary() const override { return QStringLiteral("Four extra rivals. Tyres, fuel and pit stops"); }
    int extraRivals() const override { return 4; }
    bool endsAtFinishLine() const override { return false; }
    bool supportsLaps() const override { return false; }
    bool usesTyresAndFuel() const override { return true; }
    void onTick(GameEngine& e, qreal) override {
        if (!e.getPlayer().raceFinished && e.getPlayer().raceTime >= kSeconds) {
            e.requestFinish();
        }
    }
};

// Four rounds on four tracks, scored with the points table. The engine keeps the saved standings (Championship.h).
class ChampionshipRules : public RaceRules {
public:
    RaceMode mode() const override { return RaceMode::Championship; }
    QString name() const override { return QStringLiteral("CHAMPIONSHIP"); }
    QString summary() const override { return QStringLiteral("Four rounds, points for the top ten"); }
};

} // namespace

qreal lapRewardMultiplier(int laps) {
    // TODO(human): decide what a longer race pays. 1.0 means every lap count pays the same as one lap.
    Q_UNUSED(laps);
    return 1.0;
}

qreal RaceRules::rewardMultiplier() const {
    return qMin(1.0, economy().modeMultipliers[static_cast<int>(mode())]);
}

bool RaceRules::isFinished(const GameEngine& e) const {
    return e.getPlayer().raceFinished;
}

int RaceRules::scoreFor(const GameEngine&, int position) const {
    return ChampionshipSeries::pointsForPosition(position);
}

QVector<RaceStandingEntry> RaceRules::resultsTable(const GameEngine& e) const {
    return e.getRaceStandings();
}

std::unique_ptr<RaceRules> RaceRules::make(RaceMode mode) {
    switch (mode) {
        case RaceMode::TimeTrial: return std::make_unique<TimeTrialRules>();
        case RaceMode::Elimination: return std::make_unique<EliminationRules>();
        case RaceMode::Drift: return std::make_unique<DriftRules>();
        case RaceMode::Endurance: return std::make_unique<EnduranceRules>();
        case RaceMode::Championship: return std::make_unique<ChampionshipRules>();
        case RaceMode::Classic: break;
    }
    return std::make_unique<ClassicRules>();
}
