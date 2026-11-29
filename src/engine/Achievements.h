#ifndef ACHIEVEMENTS_H
#define ACHIEVEMENTS_H

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include "GameTypes.h"
#include "RaceRules.h"

// Achievements and the daily challenge (plan D15). The definitions are data (data/achievements.json). Progress is kept
// per player name in QSettings on this computer; anything that pays out is also checked against the server where an
// account is online.

struct AchievementDef {
    QString id, name, description, stat;
    int target = 1;
};
const QVector<AchievementDef>& achievementDefs();

// What one finished race adds up to.
struct RaceOutcome {
    int position = 1;
    int crashes = 0;
    RaceMode mode = RaceMode::Classic;
    Weather weather = WEATHER_CLEAR;
    int difficulty = 1; // 0 easy, 1 normal, 2 pro
    bool dailyMet = false;
};

class AchievementTracker {
public:
    explicit AchievementTracker(const QString& user) : m_user(user.isEmpty() ? QStringLiteral("Guest") : user) {}
    int stat(const QString& name) const;
    bool isUnlocked(const QString& id) const;
    QStringList unlockedIds() const;
    // Adds a finished race to the counters and returns the achievements it unlocked. The profile's own totals are passed in.
    QVector<AchievementDef> record(const RaceOutcome& o, int profileRaces, int profileWins, int profilePodiums);

private:
    QString key(const QString& name) const { return QStringLiteral("achievements/%1/%2").arg(m_user, name); }
    QString m_user;
};

// The daily challenge: the same for everybody on a given UTC date. The seed is a hash of the date, and everything else
// (track, conditions, mode, target) comes from the seed, so the server can work out the same challenge.
struct DailyChallenge {
    QDate date;
    quint32 seed = 0;
    TrackTheme theme = THEME_SUNSET_COAST;
    TimeOfDay timeOfDay = TIME_DAY;
    Weather weather = WEATHER_CLEAR;
    RaceMode mode = RaceMode::Classic;
    int targetPosition = 3; // finish this high; 0 means "finish without a crash" (Time Trial)
    int rewardCoins = 300;

    QString title() const;
    QString goal() const;
    bool met(int position, int crashes) const { return targetPosition > 0 ? position <= targetPosition : crashes == 0; }
};
DailyChallenge dailyChallengeFor(const QDate& utcDate);
inline DailyChallenge todaysChallenge() { return dailyChallengeFor(QDateTime::currentDateTimeUtc().date()); }

// One reward per day per player.
bool dailyRewardClaimed(const QString& user, const QDate& date);
void markDailyRewardClaimed(const QString& user, const QDate& date);

#endif // ACHIEVEMENTS_H
