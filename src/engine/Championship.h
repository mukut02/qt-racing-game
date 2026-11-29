#ifndef CHAMPIONSHIP_H
#define CHAMPIONSHIP_H

// Championship (plan D6): four rounds, one track each, scored with the points table (25-18-15-12-10-8-6-4-2-1).
// Standings are kept by name ("YOU" for the player) and saved as JSON next to the player database.

#include <QByteArray>
#include <QString>
#include <QVector>

#include "GameTypes.h"

struct RaceStandingEntry;

struct ChampionshipEntry {
    QString name;
    int points = 0;
    int wins = 0;
    int rounds = 0; // rounds scored
};

class ChampionshipSeries {
public:
    static constexpr int kRounds = 4;
    static constexpr const char* kPlayerName = "YOU";

    static TrackTheme trackForRound(int round);
    static int pointsForPosition(int position); // 25 for first ... 1 for tenth, 0 below that

    int round() const { return m_round; } // index of the next round to race
    bool complete() const { return m_round >= kRounds; }
    TrackTheme nextTrack() const { return trackForRound(m_round); }

    // Scores one finished round (standings as GameEngine::getRaceStandings() returns them) and moves to the next round.
    // Does nothing once the season is complete.
    void recordRound(const QVector<RaceStandingEntry>& standings);
    QVector<ChampionshipEntry> table() const; // most points first, then wins, then name
    void reset();

    QByteArray toJson() const;
    static bool fromJson(const QByteArray& json, ChampionshipSeries& out);
    bool save(const QString& path) const;
    // A missing or unreadable file gives a fresh season.
    static ChampionshipSeries load(const QString& path);

private:
    int m_round = 0;
    QVector<ChampionshipEntry> m_entries;
};

#endif // CHAMPIONSHIP_H
