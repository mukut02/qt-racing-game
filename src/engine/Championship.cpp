#include "Championship.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

#include "GameEngine.h"

TrackTheme ChampionshipSeries::trackForRound(int round) {
    static const TrackTheme calendar[kRounds] = {THEME_SUNSET_COAST, THEME_ALPINE_CLIMB, THEME_NEON_METROPOLIS, THEME_RED_ROCK};
    return calendar[qBound(0, round, kRounds - 1)];
}

int ChampionshipSeries::pointsForPosition(int position) {
    static const int points[10] = {25, 18, 15, 12, 10, 8, 6, 4, 2, 1};
    return (position >= 1 && position <= 10) ? points[position - 1] : 0;
}

void ChampionshipSeries::recordRound(const QVector<RaceStandingEntry>& standings) {
    if (complete()) {
        return;
    }
    for (const RaceStandingEntry& s : standings) {
        const QString name = s.isPlayer ? QString::fromLatin1(kPlayerName) : s.name;
        auto it = std::find_if(m_entries.begin(), m_entries.end(), [&](const ChampionshipEntry& e) { return e.name == name; });
        if (it == m_entries.end()) {
            m_entries.append(ChampionshipEntry{name, 0, 0, 0});
            it = m_entries.end() - 1;
        }
        it->points += pointsForPosition(s.position);
        it->rounds += 1;
        if (s.position == 1) {
            it->wins += 1;
        }
    }
    ++m_round;
}

QVector<ChampionshipEntry> ChampionshipSeries::table() const {
    QVector<ChampionshipEntry> sorted = m_entries;
    std::stable_sort(sorted.begin(), sorted.end(), [](const ChampionshipEntry& a, const ChampionshipEntry& b) {
        if (a.points != b.points) {
            return a.points > b.points;
        }
        if (a.wins != b.wins) {
            return a.wins > b.wins;
        }
        return a.name < b.name;
    });
    return sorted;
}

void ChampionshipSeries::reset() {
    m_round = 0;
    m_entries.clear();
}

QByteArray ChampionshipSeries::toJson() const {
    QJsonArray entries;
    for (const ChampionshipEntry& e : m_entries) {
        QJsonObject o;
        o["name"] = e.name;
        o["points"] = e.points;
        o["wins"] = e.wins;
        o["rounds"] = e.rounds;
        entries.append(o);
    }
    QJsonObject root;
    root["round"] = m_round;
    root["entries"] = entries;
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool ChampionshipSeries::fromJson(const QByteArray& json, ChampionshipSeries& out) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject root = doc.object();
    const int round = root["round"].toInt(-1);
    if (round < 0 || round > kRounds) {
        return false;
    }
    ChampionshipSeries s;
    s.m_round = round;
    for (const QJsonValue v : root["entries"].toArray()) {
        const QJsonObject o = v.toObject();
        if (o["name"].toString().isEmpty()) {
            return false;
        }
        s.m_entries.append(ChampionshipEntry{o["name"].toString(), o["points"].toInt(), o["wins"].toInt(), o["rounds"].toInt()});
    }
    out = s;
    return true;
}

bool ChampionshipSeries::save(const QString& path) const {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return f.write(toJson()) == toJson().size();
}

ChampionshipSeries ChampionshipSeries::load(const QString& path) {
    QFile f(path);
    ChampionshipSeries s;
    if (f.open(QIODevice::ReadOnly)) {
        fromJson(f.readAll(), s);
    }
    return s;
}
