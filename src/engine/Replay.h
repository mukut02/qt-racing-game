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
    qint32 startStyle = 0;     // StartStyle: standing, rolling or qualifying grid
    double qualifyingLap = 0;  // the player's qualifying lap in seconds (0 = none); places the player on the grid
    QByteArray upgrades;       // upgrade levels of every car, kUpgradePartCount bytes per car; empty = all stock
    qint32 laps = 1;           // laps the race ran
    bool operator==(const ReplaySetup& o) const {
        return laps == o.laps && startStyle == o.startStyle && qualifyingLap == o.qualifyingLap && upgrades == o.upgrades && seed == o.seed && theme == o.theme && timeOfDay == o.timeOfDay && difficulty == o.difficulty && mode == o.mode &&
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
    void rewind() { m_tick = 0; m_index = 0; m_current = InputFrame(); }
    quint32 tick() const { return m_tick; }
    bool atEnd() const { return m_tick >= m_replay.ticks; }

private:
    const Replay& m_replay;
    quint32 m_tick = 0;
    int m_index = 0;
    InputFrame m_current;
};

// Plays a recorded race back through the engine (plan D7): each simulation step feeds the recorded input and runs
// one fixed step, exactly as Replay::verify() does, so a full playback ends on the recorded hash. Speed is 0.25x to
// 4x of real time. The Replay must outlive the playback. Drawing and the viewer screen are not part of this.
class ReplayPlayback {
public:
    static constexpr qreal kMinSpeed = 0.25;
    static constexpr qreal kMaxSpeed = 4.0;

    explicit ReplayPlayback(const Replay& r) : m_replay(r), m_player(r) {}
    // Puts the engine into the recorded race at its start. Playback starts paused.
    void start(GameEngine& e);
    // Gives the engine back the garage (upgrade levels) it had before start(), so watching a replay changes nothing.
    void stop(GameEngine& e);
    void play() { m_playing = !finished(); }
    void pause() { m_playing = false; }
    bool playing() const { return m_playing; }
    void setSpeed(qreal speed) { m_speed = qBound(kMinSpeed, speed, kMaxSpeed); }
    qreal speed() const { return m_speed; }
    // Advances by `realDt` seconds of wall time: steps the engine at speed x kSimDt. Does nothing while paused.
    void advance(GameEngine& e, qreal realDt);
    bool finished() const { return m_player.atEnd(); }
    qreal progress() const { return m_replay.ticks ? qreal(m_player.tick()) / m_replay.ticks : 0.0; }
    qreal durationSeconds() const;
    // Moves to a fraction (0..1) of the race by re-simulating from the start. Keeps the play/pause state.
    void seek(GameEngine& e, qreal fraction);
    quint32 tick() const { return m_player.tick(); }

private:
    const Replay& m_replay;
    ReplayPlayer m_player;
    bool m_playing = false;
    qreal m_speed = 1.0;
    qreal m_owed = 0.0; // simulated seconds not yet stepped
    QByteArray m_savedUpgrades;
    bool m_hasSaved = false;
};

#endif // REPLAY_H
