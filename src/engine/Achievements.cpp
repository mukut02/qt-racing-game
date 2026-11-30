#include "Achievements.h"

#include <QDateTime>
#include <QSettings>

#include "GameData.h"

// ---------------- Achievements
const QVector<AchievementDef>& achievementDefs() {
    static const QVector<AchievementDef> defs = [] {
        QVector<AchievementDef> v;
        for (const AchievementDefData& d : achievementData()) {
            v.append({d.id, d.name, d.description, d.stat, d.target});
        }
        return v;
    }();
    return defs;
}

int AchievementTracker::stat(const QString& name) const {
    return QSettings().value(key(name), 0).toInt();
}

bool AchievementTracker::isUnlocked(const QString& id) const {
    return QSettings().value(key("unlocked")).toStringList().contains(id);
}

QStringList AchievementTracker::unlockedIds() const {
    return QSettings().value(key("unlocked")).toStringList();
}

QVector<AchievementDef> AchievementTracker::record(const RaceOutcome& o, int profileRaces, int profileWins, int profilePodiums) {
    QSettings s;
    auto bump = [&](const QString& name) { s.setValue(key(name), s.value(key(name), 0).toInt() + 1); };
    if (o.crashes == 0) {
        bump("cleanRaces");
    }
    if (o.weather == WEATHER_RAIN) {
        bump("rainFinishes");
    }
    if (o.weather == WEATHER_FOG) {
        bump("fogFinishes");
    }
    if (o.mode == RaceMode::TimeTrial) {
        bump("timeTrialFinishes");
    }
    if (o.mode == RaceMode::Elimination && o.position == 1) {
        bump("eliminationWins");
    }
    if (o.difficulty == 2 && o.position == 1) {
        bump("proWins");
    }
    if (o.dailyMet) {
        bump("dailyCompleted");
    }

    auto value = [&](const QString& name) {
        if (name == "races") {
            return profileRaces;
        }
        if (name == "wins") {
            return profileWins;
        }
        if (name == "podiums") {
            return profilePodiums;
        }
        return s.value(key(name), 0).toInt();
    };
    QStringList unlocked = s.value(key("unlocked")).toStringList();
    QVector<AchievementDef> fresh;
    for (const AchievementDef& d : achievementDefs()) {
        if (unlocked.contains(d.id) || value(d.stat) < d.target) {
            continue;
        }
        unlocked.append(d.id);
        fresh.append(d);
    }
    if (!fresh.isEmpty()) {
        s.setValue(key("unlocked"), unlocked);
    }
    return fresh;
}

// ---------------- Daily challenge
namespace {
// FNV-1a over the bytes: a plain, well-known hash that the server and the web client can compute the same way.
quint32 fnv1a(const QByteArray& bytes) {
    quint32 h = 2166136261u;
    for (unsigned char c : bytes) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}
const char* kThemeNames[4] = {"Pacific Coast", "Alpine Climb", "Neon Metropolis", "Red Rock Canyon"};
} // namespace

DailyChallenge dailyChallengeFor(const QDate& date) {
    DailyChallenge c;
    c.date = date;
    c.seed = fnv1a(("apex-daily-" + date.toString(Qt::ISODate)).toUtf8());
    quint32 h = c.seed;
    auto take = [&h](quint32 n) { // take a few bits at a time, re-hashing when they run out
        const quint32 v = h % n;
        h = h / n ^ (h * 2654435761u);
        return v;
    };
    c.theme = static_cast<TrackTheme>(take(4));
    c.timeOfDay = static_cast<TimeOfDay>(take(3));
    const quint32 w = take(10); // mostly clear, some rain, some fog
    c.weather = w < 6 ? WEATHER_CLEAR : (w < 8 ? WEATHER_RAIN : WEATHER_FOG);
    c.mode = static_cast<RaceMode>(take(3));
    c.targetPosition = c.mode == RaceMode::TimeTrial ? 0 : (c.mode == RaceMode::Elimination ? 2 : 3);
    c.rewardCoins = 300;
    return c;
}

QString DailyChallenge::title() const {
    const char* weatherNames[3] = {"clear", "rain", "fog"};
    const char* todNames[3] = {"day", "sunset", "night"};
    return QString("%1 • %2 • %3 • %4").arg(QString::fromLatin1(kThemeNames[qBound(0, int(theme), 3)]), QString(RaceRules::make(mode)->name()).toLower(),
                                                        QString::fromLatin1(weatherNames[qBound(0, int(weather), 2)]), QString::fromLatin1(todNames[qBound(0, int(timeOfDay), 2)]));
}

QString DailyChallenge::goal() const {
    return targetPosition > 0 ? QString("Finish in the top %1").arg(targetPosition) : QStringLiteral("Finish without a crash");
}

bool dailyRewardClaimed(const QString& user, const QDate& date) {
    return QSettings().value(QString("daily/%1/claimed").arg(user.isEmpty() ? "Guest" : user)).toString() == date.toString(Qt::ISODate);
}

void markDailyRewardClaimed(const QString& user, const QDate& date) {
    QSettings().setValue(QString("daily/%1/claimed").arg(user.isEmpty() ? "Guest" : user), date.toString(Qt::ISODate));
}
