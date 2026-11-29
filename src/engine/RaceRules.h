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
enum class RaceMode { Classic = 0, TimeTrial = 1, Elimination = 2 };
constexpr int kRaceModeCount = 3;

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

    virtual void onStart(GameEngine&) {}                       // the grid has just been built
    virtual void onTick(GameEngine&, qreal /*dt*/) {}          // once per simulation step
    virtual void onEvent(GameEngine&, const EngineEvent&) {}   // something happened (collision, overtake, ...)
    virtual bool isFinished(const GameEngine&) const;          // default: the player crossed the line
    virtual int scoreFor(const GameEngine&, int position) const; // championship-style points for a finishing position
    virtual QVector<RaceStandingEntry> resultsTable(const GameEngine&) const;

    static std::unique_ptr<RaceRules> make(RaceMode mode);
};

#endif // RACERULES_H
