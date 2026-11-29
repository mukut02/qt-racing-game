#ifndef REPLAY_H
#define REPLAY_H

#include <QByteArray>
#include <QString>
#include <QVector>

#include "InputFrame.h"

class GameEngine;

// A recorded race (plan D7): the setup, the seed and the changes in the player's input. The engine is deterministic, so
// feeding the same inputs into the same setup reproduces the race exactly. A 60 second race is a few KB.
struct ReplaySetup {
    quint32 seed = 0;
    qint32 theme = 0, timeOfDay = 0, difficulty = 1, mode = 0, weather = 0;
    qint32 car = 0, engine = 0;
    bool startSequence = true; // the race began with the five lights
    bool operator==(const ReplaySetup& o) const {
        return seed == o.seed && theme == o.theme && timeOfDay == o.timeOfDay && difficulty == o.difficulty && mode == o.mode &&
               weather == o.weather && car == o.car && engine == o.engine && startSequence == o.startSequence;
    }
};

struct ReplayInputChange {
    quint32 tick = 0;
    quint16 buttons = 0;
    qint8 steer = 0;
};

// Where the recorded car was, sampled every kGhostEvery ticks (10 per second): enough to draw a ghost without re-simulating.
struct GhostSample {
    float z = 0, x = 0;
};
constexpr int kGhostEvery = 12;

class Replay {
public:
    ReplaySetup setup;
    QVector<ReplayInputChange> changes; // sorted by tick; the input holds until the next change
    QVector<GhostSample> ghost;
    quint32 ticks = 0;     // simulation steps from the start to the end of the race
    quint64 finalHash = 0; // GameEngine::stateHash() after the last step
    double finishTime = 0; // seconds, penalties included
    qint32 position = 0;
    bool finished = false;

    bool isValid() const { return finished && ticks > 0; }
    QByteArray toBytes() const;
    static bool fromBytes(const QByteArray& data, Replay& out);

    // Puts `engine` into the recorded setup (track, mode, weather, car, seed) and starts the race.
    static void configure(GameEngine& engine, const ReplaySetup& setup);
    // Re-simulates the whole race on a fresh engine. True when it ends with the recorded state hash.
    bool verify() const;
    QString describe() const; // "63.41 s, P2"
};

// Hands out the recorded input tick by tick.
class ReplayPlayer {
public:
    explicit ReplayPlayer(const Replay& r) : m_replay(r) {}
    InputFrame next(); // the input for the next tick
    quint32 tick() const { return m_tick; }
    bool atEnd() const { return m_tick >= m_replay.ticks; }

private:
    const Replay& m_replay;
    quint32 m_tick = 0;
    int m_index = 0;
    InputFrame m_current;
};

#endif // REPLAY_H
