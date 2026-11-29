#include <QSettings>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "Achievements.h"
#include "GameEngine.h"

// D15: achievements unlock once and only once, the daily challenge is the same for everyone on a date, and the daily
// reward is paid once per day per player.
class TstAchievements : public QObject {
    Q_OBJECT

    static bool has(const QVector<AchievementDef>& v, const QString& id) {
        for (const AchievementDef& d : v) if (d.id == id) return true;
        return false;
    }

private slots:
    void initTestCase() {
        static QTemporaryDir dir; // progress written by these tests never reaches the user's settings
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, dir.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    }
    void init() { QSettings().clear(); }

    void definitionsLoadFromTheDataFile() {
        const auto& defs = achievementDefs();
        QVERIFY(defs.size() >= 10);
        QSet<QString> ids;
        for (const AchievementDef& d : defs) {
            QVERIFY2(!ids.contains(d.id), qPrintable(d.id));
            ids.insert(d.id);
            QVERIFY(!d.name.isEmpty() && !d.description.isEmpty() && d.target >= 1);
        }
    }

    void theFirstRaceUnlocksOnGridAndOnlyOnce() {
        AchievementTracker t("Alex");
        RaceOutcome o;
        o.position = 6;
        o.crashes = 3;
        QVERIFY(has(t.record(o, 1, 0, 0), "first_race"));
        QVERIFY(t.isUnlocked("first_race"));
        QVERIFY(!has(t.record(o, 2, 0, 0), "first_race")); // not announced a second time
        QCOMPARE(t.unlockedIds().count("first_race"), 1);
    }

    void severalCanUnlockAtOnce() {
        AchievementTracker t("Alex");
        RaceOutcome o;
        o.position = 1;
        o.crashes = 0;
        const auto fresh = t.record(o, 10, 10, 10); // profile totals already high
        QVERIFY(has(fresh, "first_win"));
        QVERIFY(has(fresh, "ten_wins"));
        QVERIFY(has(fresh, "ten_races"));
        QVERIFY(has(fresh, "podium_five"));
        QVERIFY(has(fresh, "clean_finish"));
    }

    void conditionCountersAdvanceOnlyForTheirRaces() {
        AchievementTracker t("Sam");
        RaceOutcome rain;
        rain.weather = WEATHER_RAIN;
        rain.crashes = 2;
        QVERIFY(has(t.record(rain, 1, 0, 0), "rain_finisher"));
        QCOMPARE(t.stat("rainFinishes"), 1);
        QCOMPARE(t.stat("cleanRaces"), 0); // two crashes
        QCOMPARE(t.stat("fogFinishes"), 0);
        RaceOutcome tt;
        tt.mode = RaceMode::TimeTrial;
        QVERIFY(has(t.record(tt, 2, 0, 0), "time_trialist"));
        RaceOutcome elim;
        elim.mode = RaceMode::Elimination;
        elim.position = 2;
        QVERIFY(!has(t.record(elim, 3, 0, 0), "survivor")); // only a win counts
        elim.position = 1;
        QVERIFY(has(t.record(elim, 4, 1, 1), "survivor"));
        RaceOutcome pro;
        pro.difficulty = 2;
        pro.position = 1;
        QVERIFY(has(t.record(pro, 5, 2, 2), "pro_win"));
    }

    void playersKeepSeparateProgress() {
        AchievementTracker a("Ann"), b("Ben");
        RaceOutcome o;
        a.record(o, 1, 0, 0);
        QVERIFY(a.isUnlocked("first_race"));
        QVERIFY(!b.isUnlocked("first_race"));
        QCOMPARE(b.stat("cleanRaces"), 0);
    }

    // ---------------- the daily challenge
    void theSameDateGivesTheSameChallenge() {
        const QDate d(2026, 11, 29);
        const DailyChallenge a = dailyChallengeFor(d), b = dailyChallengeFor(d);
        QCOMPARE(a.seed, b.seed);
        QCOMPARE(int(a.theme), int(b.theme));
        QCOMPARE(int(a.mode), int(b.mode));
        QCOMPARE(int(a.weather), int(b.weather));
        QCOMPARE(a.targetPosition, b.targetPosition);
        QVERIFY(dailyChallengeFor(d.addDays(1)).seed != a.seed);
    }

    void aMonthOfChallengesVaries() {
        QSet<int> themes, modes, weathers, tods;
        QSet<quint32> seeds;
        for (int i = 0; i < 60; ++i) {
            const DailyChallenge c = dailyChallengeFor(QDate(2026, 1, 1).addDays(i));
            themes.insert(c.theme);
            modes.insert(int(c.mode));
            weathers.insert(c.weather);
            tods.insert(c.timeOfDay);
            seeds.insert(c.seed);
            QVERIFY(c.theme >= 0 && c.theme <= 3);
            QVERIFY(int(c.mode) >= 0 && int(c.mode) < kRaceModeCount);
            QVERIFY(c.rewardCoins > 0 && c.rewardCoins <= 300);
            QVERIFY(!c.title().isEmpty() && !c.goal().isEmpty());
        }
        QCOMPARE(themes.size(), 4);
        QCOMPARE(modes.size(), 3);
        QCOMPARE(weathers.size(), 3);
        QCOMPARE(tods.size(), 3);
        QCOMPARE(seeds.size(), 60);
    }

    void successDependsOnTheTarget() {
        DailyChallenge c;
        c.targetPosition = 3;
        QVERIFY(c.met(3, 5));
        QVERIFY(!c.met(4, 0));
        c.targetPosition = 0; // Time Trial: no crash
        QVERIFY(c.met(1, 0));
        QVERIFY(!c.met(1, 1));
    }

    void theRewardIsPaidOncePerDayPerPlayer() {
        const QDate d(2026, 11, 29);
        QVERIFY(!dailyRewardClaimed("Ann", d));
        markDailyRewardClaimed("Ann", d);
        QVERIFY(dailyRewardClaimed("Ann", d));
        QVERIFY(!dailyRewardClaimed("Ben", d));          // another player
        QVERIFY(!dailyRewardClaimed("Ann", d.addDays(1))); // the next day is a new reward
    }

    void aFinishedRaceInTheEnginePaysTheDailyOnceAndUnlocks() {
        GameEngine e;
        e.setSeed(5);
        e.setRaceMode(RaceMode::TimeTrial); // the finish can be forced with no rivals in the way
        DailyChallenge c = dailyChallengeFor(QDate(2026, 3, 3));
        c.mode = RaceMode::TimeTrial;
        c.targetPosition = 0;
        e.setDaily(c);
        const int coinsBefore = e.getProfile().coins;
        e.requestFinish();
        e.update(GameEngine::kSimDt);
        QVERIFY(e.getPlayer().raceFinished);
        QCOMPARE(e.lastDailyBonus(), c.rewardCoins);
        QVERIFY(e.getProfile().coins >= coinsBefore + c.rewardCoins);
        QVERIFY(has(e.lastUnlocked(), "first_race"));
        QVERIFY(has(e.lastUnlocked(), "daily_done"));
        // a second finish the same day pays nothing more
        e.resetPlayer();
        e.requestFinish();
        e.update(GameEngine::kSimDt);
        QCOMPARE(e.lastDailyBonus(), 0);
    }
};

QTEST_MAIN(TstAchievements)
#include "tst_achievements.moc"
