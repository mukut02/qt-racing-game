#include <QtTest>

#include "CaptionMath.h"

using namespace captions;

// Sound-cue captions (plan G15): which cue gives which caption, edges, cooldowns and the reduced-motion fade. Pure.
class TstCaptions : public QObject {
    Q_OBJECT
    static Inputs racing() {
        Inputs in;
        in.racing = true;
        return in;
    }
    static int count(const Tracker& t, Cue c) {
        int n = 0;
        for (const Caption& x : t.visible()) n += x.cue == c;
        return n;
    }
private slots:
    void everyCueHasAnIconAndShortText() {
        for (int i = 0; i <= int(Cue::GearShift); ++i) {
            const Cue c = static_cast<Cue>(i);
            QVERIFY(!iconFor(c).isEmpty());
            QVERIFY(!textFor(c).isEmpty());
            QVERIFY(textFor(c).size() <= 20);
        }
    }

    void rivalSideComesFromTheOffset() {
        Cue c;
        QVERIFY(nearestRivalCue({{-0.5, 50}}, &c));
        QCOMPARE(c, Cue::RivalLeft);
        QVERIFY(nearestRivalCue({{0.5, -50}}, &c));
        QCOMPARE(c, Cue::RivalRight);
        QVERIFY(nearestRivalCue({{0.0, 80}}, &c));
        QCOMPARE(c, Cue::RivalAhead);
        QVERIFY(nearestRivalCue({{0.05, -80}}, &c));
        QCOMPARE(c, Cue::RivalBehind);
    }

    void farOrWideRivalsAreIgnoredAndTheNearestWins() {
        Cue c;
        QVERIFY(!nearestRivalCue({{0.3, kNearRivalDz + 1}, {kNearRivalDx + 0.1, 10}}, &c));
        QVERIFY(!nearestRivalCue({}, &c));
        QVERIFY(nearestRivalCue({{0.6, 200}, {-0.6, 40}}, &c));
        QCOMPARE(c, Cue::RivalLeft);
    }

    void hornKerbAndShiftFireOnTheEdgeOnly() {
        Tracker t;
        Inputs in = racing();
        t.update(0.016, in);
        QVERIFY(t.visible().isEmpty());
        in.horn = true;
        in.kerb = true;
        in.gear = 2;
        t.update(0.016, in);
        QCOMPARE(count(t, Cue::Horn), 1);
        QCOMPARE(count(t, Cue::Kerb), 1);
        QCOMPARE(count(t, Cue::GearShift), 1);
        t.update(0.016, in); // held: nothing new, still one line each
        QCOMPARE(t.visible().size(), 3);
    }

    void squealHasHysteresis() {
        Tracker t;
        Inputs in = racing();
        in.slip = 0.3; // below the on level
        t.update(0.016, in);
        QCOMPARE(count(t, Cue::Squeal), 0);
        in.slip = 0.5;
        t.update(0.016, in);
        QCOMPARE(count(t, Cue::Squeal), 1);
        t.update(2.0, in); // the line times out while the slip lasts and is not re-armed by staying high
        QCOMPARE(count(t, Cue::Squeal), 0);
        in.slip = 0.25; // between off and on: still counts as squealing, no new edge
        t.update(0.016, in);
        QCOMPARE(count(t, Cue::Squeal), 0);
    }

    void aCrashShowsAndRefreshesRatherThanStacking() {
        Tracker t;
        t.trigger(Cue::Crash);
        QCOMPARE(count(t, Cue::Crash), 1);
        t.update(1.0, racing());
        t.trigger(Cue::Crash); // inside the cooldown: ignored
        QCOMPARE(t.visible().size(), 1);
        t.update(0.5, racing());
        t.trigger(Cue::Crash);
        QCOMPARE(t.visible().size(), 1);
        QVERIFY(t.visible().first().age < 0.1);
    }

    void captionsExpireAndOnlyTheNewestThreeStay() {
        Tracker t;
        t.trigger(Cue::Horn);
        t.trigger(Cue::Crash);
        t.trigger(Cue::Kerb);
        t.trigger(Cue::Squeal);
        QCOMPARE(t.visible().size(), kMaxVisible);
        QCOMPARE(count(t, Cue::Horn), 0);
        t.update(kHoldSeconds + 0.1, racing());
        QVERIFY(t.visible().isEmpty());
    }

    void rivalCaptionFiresWhenItAppearsOrChangesSide() {
        Tracker t;
        Inputs in = racing();
        in.rivals = {{-0.5, 20}};
        t.update(0.016, in);
        QCOMPARE(count(t, Cue::RivalLeft), 1);
        in.rivals = {{0.5, 20}};
        t.update(0.016, in);
        QCOMPARE(count(t, Cue::RivalRight), 1);
    }

    void leavingTheRaceClearsEverything() {
        Tracker t;
        t.trigger(Cue::Crash);
        t.update(0.016, Inputs()); // racing = false
        QVERIFY(t.visible().isEmpty());
    }

    void reducedMotionHasNoFade() {
        Caption c;
        c.age = kHoldSeconds - 0.1;
        QCOMPARE(Tracker::alpha(c, true), 1.0);
        QVERIFY(Tracker::alpha(c, false) < 0.5);
        c.age = 0.2;
        QCOMPARE(Tracker::alpha(c, false), 1.0);
    }
};

QTEST_GUILESS_MAIN(TstCaptions)
#include "tst_captions.moc"
