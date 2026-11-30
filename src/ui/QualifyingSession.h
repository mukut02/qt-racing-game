#ifndef QUALIFYINGSESSION_H
#define QUALIFYINGSESSION_H

#include <QPainter>
#include <QVector>

#include "GameEngine.h"

// The player's timed qualifying lap (plan D12). When the start style is Qualifying, starting a race first runs a solo
// lap: no rivals, the five lights, the same road. The lap time sets the grid slot against the field's simulated laps;
// then the player starts the race from that slot, or drives the lap again. The lap pays nothing and is not saved.
class QualifyingSession {
public:
    enum class State { Off, Lap, Done };
    enum class Action { None, StartRace, Retry, Cancel };

    State state() const { return m_state; }
    bool active() const { return m_state != State::Off; }
    qreal lapSeconds() const { return m_lap; }
    int gridSlot() const { return m_slot; }           // 1 = pole
    int fieldSize() const { return m_field.size() + 1; } // rivals plus the player
    qreal poleSeconds() const;                        // the quickest of the field's laps, or the player's own when faster
    qreal gapToPole() const { return qMax(0.0, m_lap - poleSeconds()); }

    // Switches the engine to a solo time-trial lap. The caller then runs the start sequence.
    void begin(GameEngine& e);
    // Watches the lap: when the player crosses the line, the lap time and grid slot are known.
    void update(GameEngine& e);
    // Done -> the race: the engine gets the Qualifying style and the lap, in its own mode. The caller runs the start sequence.
    bool confirm(GameEngine& e);
    // Done -> another lap. The caller runs the start sequence.
    void retry(GameEngine& e);
    // Leaves without racing: the engine returns to its own mode and start style.
    void cancel(GameEngine& e);
    Action handleKey(int key) const;
    void paint(QPainter& p, const QRect& area, const GameEngine& e) const;

    static int slotFor(const QVector<qreal>& field, qreal lap); // 1-based grid slot

private:
    void restoreMode(GameEngine& e);

    State m_state = State::Off;
    RaceMode m_mode = RaceMode::Classic;
    QVector<qreal> m_field; // the rivals' simulated laps
    quint32 m_seed = 0;
    int m_laps = 1; // the lap choice, put back after the one-lap qualifying run
    qreal m_lap = 0.0;
    int m_slot = 1;
};

#endif // QUALIFYINGSESSION_H
