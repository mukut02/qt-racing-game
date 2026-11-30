#ifndef RACERULES_H
#define RACERULES_H

#include <QString>
#include <QVector>
#include <memory>

#include "EngineEvents.h"

class GameEngine;
struct RaceStandingEntry;

// Race modes (plan D6). A RaceRules object decides how a race is set up, ticked, finished and paid. The engine owns one
// and calls it at fixed points, so a new mode is one class and no change to the physics.
enum class RaceMode { Classic = 0, TimeTrial = 1, Elimination = 2, Drift = 3, Endurance = 4, Championship = 5 };
constexpr int kRaceModeCount = 6;

class RaceRules {
public:
    virtual ~RaceRules() = default;
    virtual RaceMode mode() const = 0;
    virtual QString name() const = 0;
    virtual QString summary() const = 0; // one line for the menu
    // Coins are multiplied by this (data/economy.json "modeMultipliers"). Never above 1.0, so no mode can out-pay
    // Classic, which is what the server's reward ceiling assumes.
    virtual qreal rewardMultiplier() const;
    // Finishing in the top three promotes the player to the next difficulty (Classic only).
    virtual bool promotes() const { return false; }
    // Extra AI cars on top of the difficulty's rival count (Endurance). The roster caps the total.
    virtual int extraRivals() const { return 0; }
    // True when the rules end the race before the line and the cars still on track finish ahead of the player
    // (Elimination). Time-limited modes keep the normal projection.
    virtual bool rivalsFinishAhead() const { return false; }
    // False when only the rules (a clock) end the race: crossing the line then finishes nobody, and the field is ranked
    // by distance covered when the clock runs out (Endurance).
    virtual bool endsAtFinishLine() const { return true; }
    // False for modes a clock ends (Drift, Endurance): the lap setting does not apply to them.
    virtual bool supportsLaps() const { return true; }
    // Endurance tyres and fuel (plan D8). Off everywhere else: the disabled path adds no physics at all.
    virtual bool usesTyresAndFuel() const { return false; }
    // Score-based modes (Drift): the running score. Position-based modes return 0.
    virtual int modeScore(const GameEngine&) const { return 0; }

    virtual void onStart(GameEngine&) {}                       // the grid has just been built
    virtual void onTick(GameEngine&, qreal /*dt*/) {}          // once per simulation step
    virtual void onEvent(GameEngine&, const EngineEvent&) {}   // something happened (collision, overtake, ...)
    virtual bool isFinished(const GameEngine&) const;          // default: the player crossed the line
    virtual int scoreFor(const GameEngine&, int position) const; // championship-style points for a finishing position
    virtual QVector<RaceStandingEntry> resultsTable(const GameEngine&) const;

    static std::unique_ptr<RaceRules> make(RaceMode mode);
};

// How much a race of `laps` laps pays compared with a one-lap race. It multiplies the mode's reward multiplier.
qreal lapRewardMultiplier(int laps);

#endif // RACERULES_H
