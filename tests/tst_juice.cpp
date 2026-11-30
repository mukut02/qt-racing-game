#include <QtTest>

#include "GameData.h"
#include "JuiceMath.h"

// Game-feel maths (plan G7): the FOV curve, the kerb band, the classifier and the banner queue. Pure, no window.
class TstJuice : public QObject {
    Q_OBJECT
private slots:
    void tickerRowsSlideAndFade() {
        const FeelData::Juice& j = feel().juice;
        const auto start = juice::tickerAnim(0.0, false, j);
        QCOMPARE(start.alpha, 0.0);
        QCOMPARE(start.slidePx, j.tickerSlidePx);
        const auto mid = juice::tickerAnim(j.tickerInSeconds, false, j);
        QCOMPARE(mid.alpha, 1.0);
        QCOMPARE(mid.slidePx, 0.0);
        const auto hold = juice::tickerAnim(j.tickerSeconds / 2, false, j);
        QCOMPARE(hold.alpha, 1.0);
        const auto fading = juice::tickerAnim(j.tickerSeconds - j.tickerOutSeconds / 2, false, j);
        QVERIFY(fading.alpha > 0.4 && fading.alpha < 0.6);
        const auto calm = juice::tickerAnim(0.0, true, j); // reduced motion: no slide, no fade
        QCOMPARE(calm.alpha, 1.0);
        QCOMPARE(calm.slidePx, 0.0);
    }

    void bannerQueueExposesRowAges() {
        juice::BannerQueue q(feel().juice);
        q.push("NEAR MISS +50", 2, 2.0);
        q.tick(0.5);
        const auto rows = q.tickerRows();
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].text, QStringLiteral("NEAR MISS +50"));
        QVERIFY(qAbs(rows[0].age - 0.5) < 1e-9);
    }

    void overtakeChimeRisesAndLiftsForDoublePasses() {
        const FeelData::Juice& j = feel().juice;
        const QVector<qreal> one = juice::overtakeNotes(1, j), two = juice::overtakeNotes(2, j);
        QCOMPARE(one.size(), 3);
        QVERIFY(one[0] < one[1] && one[1] < one[2]); // rising
        QVERIFY(two[0] > one[0]);                    // a bigger pass sounds higher
        QCOMPARE(juice::overtakeNotes(99, j)[0], juice::overtakeNotes(4, j)[0]); // capped
        QCOMPARE(juice::overtakePulse(-1.0, j), 0.0);
        QVERIFY(juice::overtakePulse(0.0, j) > 0.99);
        QCOMPARE(juice::overtakePulse(j.overtakePulseSeconds + 0.1, j), 0.0);
    }

    void driftSoundAndSmokeFollowTheSlide() {
        const FeelData::Juice& j = feel().juice;
        QCOMPARE(juice::driftSquealLevel(0.05, 150, j), 0.0);              // a tiny slip is silent
        QVERIFY(juice::driftSquealLevel(0.4, 150, j) > 0.4);               // a real drift sings
        QCOMPARE(juice::driftSquealLevel(0.9, 150, j), 1.0);               // capped at full
        QCOMPARE(juice::driftSquealLevel(0.4, 20, j), 0.0);                // too slow: a spin, not a drift
        QVERIFY(juice::driftSquealLevel(-0.4, 150, j) == juice::driftSquealLevel(0.4, 150, j)); // either direction
        QVERIFY(juice::driftSmokeAlpha(0.9, 150, j) <= j.driftSmokeMaxAlpha + 1e-9);
        QVERIFY(juice::driftSmokeAlpha(0.4, 150, j) > 0.0);
    }

    void fovIsNormalBelowStartAndCapped() {
        const FeelData::Juice& j = feel().juice;
        QCOMPARE(juice::fovFactor(0.0, false, -1.0, j), 1.0);
        QCOMPARE(juice::fovFactor(j.fovSpeedStartKmh, false, -1.0, j), 1.0);
        QCOMPARE(juice::fovFactor(100.0, false, -1.0, j), 1.0); // below 180 km/h nothing widens
        QVERIFY(juice::fovFactor(400.0, true, 0.0, j) <= 1.0 + j.fovMax + 1e-12);
    }

    void fovWidensMonotonicallyWithSpeed() {
        const FeelData::Juice& j = feel().juice;
        qreal last = juice::fovFactor(0.0, false, -1.0, j);
        for (int kmh = 0; kmh <= 320; kmh += 5) {
            const qreal f = juice::fovFactor(kmh, false, -1.0, j);
            QVERIFY(f >= last - 1e-12);
            last = f;
        }
        QVERIFY(juice::fovFactor(300.0, false, -1.0, j) > juice::fovFactor(200.0, false, -1.0, j));
        QVERIFY(qAbs(juice::fovFactor(300.0, false, -1.0, j) - (1.0 + j.fovSpeedMax)) < 1e-9);
    }

    void boostAddsAKickAndPulseFadesToZero() {
        const FeelData::Juice& j = feel().juice;
        QVERIFY(juice::fovFactor(100.0, true, -1.0, j) > juice::fovFactor(100.0, false, -1.0, j));
        const qreal start = juice::fovFactor(100.0, false, 0.0, j);
        QVERIFY(start > 1.0);
        QCOMPARE(juice::fovFactor(100.0, false, j.fovPulseSeconds, j), 1.0);
        QCOMPARE(juice::fovFactor(100.0, false, 0.5, j), 1.0);
        QVERIFY(juice::fovFactor(100.0, false, 0.1, j) > juice::fovFactor(100.0, false, 0.2, j));
    }

    void kerbBandIsTheRumbleStrip() {
        QVERIFY(!juice::kerbContact(0.5));
        QVERIFY(!juice::kerbContact(0.88));
        QVERIFY(juice::kerbContact(0.95));
        QVERIFY(juice::kerbContact(-0.95));
        QVERIFY(juice::kerbContact(1.04));
        QVERIFY(!juice::kerbContact(1.2));
    }

    void classifySpotChecks() {
        QCOMPARE(juice::classify("TOTAL WRECK! PRESS [R] TO TOW & REPAIR"), 5);
        QCOMPARE(juice::classify("FINISH LINE! YOU FINISHED P1 / 8"), 5);
        QCOMPARE(juice::classify("TRACK LIMITS WARNING 1/3"), 4);
        QCOMPARE(juice::classify("PIT LANE SPEEDING: +5 S PENALTY"), 4);
        QCOMPARE(juice::classify("FUEL EMPTY"), 4);
        QCOMPARE(juice::classify("GREEN LIGHT - RACE STARTED"), 3);
        QCOMPARE(juice::classify("CRASH IMPACT! -12% HEALTH (2 HITS)"), 3);
        QCOMPARE(juice::classify("OVERTAKE! ADVANCED TO P3 / 8 (+1000 PTS)"), 3);
        QCOMPARE(juice::classify("NEAR MISS! +180 PTS (x2)"), 2);
        QCOMPARE(juice::classify("CHECKPOINT ARCH: SECTOR 2 - Bend"), 2);
        QCOMPARE(juice::classify("RADIO Ana: hello"), 2);
        QCOMPARE(juice::classify("MODE: Classic"), 1);
        QCOMPARE(juice::classify("DIFFICULTY: Rookie"), 1);
        QCOMPARE(juice::classify("SOMETHING NOBODY LISTED"), 2);
    }

    void oneCentreBannerAtATime() {
        juice::BannerQueue q;
        q.push("CRASH IMPACT! -5% HEALTH (1 HITS)", 3, 2.2);
        QCOMPARE(q.centreText(), QStringLiteral("CRASH IMPACT! -5% HEALTH (1 HITS)"));
        q.push("HARD LANDING! -9% HEALTH", 3, 2.0); // equal priority, too early: waits
        QCOMPARE(q.centreText(), QStringLiteral("CRASH IMPACT! -5% HEALTH (1 HITS)"));
        QVERIFY(q.hasPending());
        QCOMPARE(q.tickerCount(), 0);
    }

    void equalPriorityWaitsForMinimumTime() {
        const FeelData::Juice& j = feel().juice;
        juice::BannerQueue q;
        q.push("OVERTAKE! ADVANCED TO P3 / 8 (+1000 PTS)", 3, 2.4);
        q.tick(j.bannerMinSeconds - 0.2);
        q.push("CRASH IMPACT! -5% HEALTH (1 HITS)", 3, 2.2);
        QCOMPARE(q.centreText(), QStringLiteral("OVERTAKE! ADVANCED TO P3 / 8 (+1000 PTS)"));
        q.tick(0.3); // now past bannerMinSeconds: the waiting banner takes over
        QCOMPARE(q.centreText(), QStringLiteral("CRASH IMPACT! -5% HEALTH (1 HITS)"));
        QCOMPARE(q.tickerCount(), 1); // the one it replaced keeps a row in the ticker
    }

    void higherPriorityReplacesAfterMinimumTime() {
        const FeelData::Juice& j = feel().juice;
        juice::BannerQueue q;
        q.push("OVERTAKE! ADVANCED TO P3 / 8 (+1000 PTS)", 3, 2.4);
        q.push("TOTAL WRECK! PRESS [R] TO TOW & REPAIR", 5, 999.0); // higher, but the first one is still too young
        QCOMPARE(q.centreText(), QStringLiteral("OVERTAKE! ADVANCED TO P3 / 8 (+1000 PTS)"));
        q.tick(j.bannerMinSeconds);
        QCOMPARE(q.centreText(), QStringLiteral("TOTAL WRECK! PRESS [R] TO TOW & REPAIR"));
        q.tick(500.0); // a priority 5 text is not capped
        QCOMPARE(q.centreText(), QStringLiteral("TOTAL WRECK! PRESS [R] TO TOW & REPAIR"));
    }

    void lowerPriorityGoesToTheTicker() {
        juice::BannerQueue q;
        q.push("TYRES WORN: PIT FOR NEW ONES", 4, 2.0);
        q.push("FINAL SECTOR", 3, 2.0);
        QCOMPARE(q.centreText(), QStringLiteral("TYRES WORN: PIT FOR NEW ONES"));
        QCOMPARE(q.ticker(), QStringList{QStringLiteral("FINAL SECTOR")});
    }

    void tickerKeepsNewestThreeAndExpires() {
        const FeelData::Juice& j = feel().juice;
        juice::BannerQueue q;
        q.push("NEAR MISS! +180 PTS (x1)", 2, 1.8);
        q.push("RADIO A: one", 2, 3.5);
        q.push("PIT STOP: 2.0 S", 2, 2.0);
        q.push("ON-SPOT FIELD REPAIR COMPLETE", 2, 2.4);
        QCOMPARE(q.tickerCount(), j.tickerRows);
        QCOMPARE(q.ticker().first(), QStringLiteral("ON-SPOT FIELD REPAIR COMPLETE")); // newest on top
        QVERIFY(!q.ticker().contains(QStringLiteral("NEAR MISS! +180 PTS (x1)")));    // the oldest fell off
        q.push("PIT STOP: 2.0 S", 2, 2.0); // same text again: no duplicate row
        QCOMPARE(q.tickerCount(), j.tickerRows);
        q.tick(j.tickerSeconds + 0.01);
        QCOMPARE(q.tickerCount(), 0);
        QVERIFY(!q.hasCentre());
    }

    void sameCentreTextRefreshesInsteadOfDuplicating() {
        juice::BannerQueue q;
        q.push("GREEN LIGHT - RACE STARTED", 3, 2.0);
        q.tick(1.0);
        q.push("GREEN LIGHT - RACE STARTED", 3, 2.0);
        QCOMPARE(q.centreAge(), 0.0);
        QCOMPARE(q.tickerCount(), 0);
        QVERIFY(!q.hasPending());
    }

    void centreExpiresThenPendingTakesOver() {
        juice::BannerQueue q;
        q.push("FINAL SECTOR", 3, 1.0);
        q.push("HARD LANDING! -9% HEALTH", 3, 2.0);
        QVERIFY(q.hasPending());
        q.tick(1.0); // the first banner's engine timer ran out: the pending one shows at once
        QCOMPARE(q.centreText(), QStringLiteral("HARD LANDING! -9% HEALTH"));
    }

    void bannerTtlIsCappedExceptFinish() {
        const FeelData::Juice& j = feel().juice;
        juice::BannerQueue q;
        q.push("CRASH IMPACT! -5% HEALTH (1 HITS)", 3, 999.0);
        q.tick(j.bannerMaxSeconds - 0.05);
        QVERIFY(q.hasCentre());
        q.tick(0.1);
        QVERIFY(!q.hasCentre()); // capped at bannerMaxSeconds although the engine would keep it
        q.push("FINISH LINE! YOU FINISHED P1 / 8", 5, 999.0);
        q.tick(j.bannerMaxSeconds * 3.0);
        QVERIFY(q.hasCentre());
    }
};

QTEST_GUILESS_MAIN(TstJuice)
#include "tst_juice.moc"
