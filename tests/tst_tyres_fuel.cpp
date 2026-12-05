#include <QtTest>

#include <memory>

#include "GameEngine.h"
#include "GameData.h"
#include "TyreFuel.h"

// Endurance tyres, fuel and pit stops (plan D8). The model is desktop-only and Endurance-only: every other mode must
// produce exactly the physics it did before it existed.
class TstTyresFuel : public QObject {
    Q_OBJECT

    // The physics-golden scenario, 1200 ticks in Classic, with tyres and fuel off. First captured before any D8 code
    // (plan D8 step 0); captured again on purpose when the steering changed (plans K8 to K10).
    static constexpr quint64 kPreD8Hash = 0x1932edaf97ab9f1fULL;
    static constexpr qreal kDt = GameEngine::kSimDt;

    // The same input script as tst_physics_golden.
    static void inputsAt(int t, bool& thr, bool& brk, bool& left, bool& right, bool& hand) {
        thr = t < 1000;
        brk = t >= 700 && t < 760;
        left = (t >= 200 && t < 280) || (t >= 600 && t < 640);
        right = (t >= 330 && t < 420);
        hand = t >= 900 && t < 960;
    }

    // Classic, set up as tst_physics_golden sets it up. Optionally pokes Endurance state into the car first.
    struct GoldenRun {
        quint64 hash = 0;
        QVector<qreal> speed, x, z;
    };
    static GoldenRun runGolden(bool poke) {
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setSeed(1);
        e.resetPlayer();
        e.getTrafficMutable().clear();
        PlayerCar& p = e.getPlayerMutable();
        p.adasEnabled = false;
        p.worldZ = 0.0;
        p.x = 0.0;
        p.speed = 0.0;
        if (poke) {
            p.tyreWear = 0.9;
            p.fuel = 0.0;
            p.tyreCompound = 2;
            p.pitStopTimer = 3.0;
        }
        GoldenRun r;
        for (int t = 0; t < 1200; ++t) {
            bool thr, brk, left, right, hand;
            inputsAt(t, thr, brk, left, right, hand);
            InputFrame f;
            f.set(InputFrame::Throttle, thr);
            f.set(InputFrame::Brake, brk);
            f.set(InputFrame::SteerLeft, left);
            f.set(InputFrame::SteerRight, right);
            f.set(InputFrame::Handbrake, hand);
            e.setInput(f);
            e.update(GameEngine::kSimDt);
            r.speed.append(e.getPlayer().speed);
            r.x.append(e.getPlayer().x);
            r.z.append(e.getPlayer().worldZ);
        }
        r.hash = e.stateHash();
        return r;
    }

    // A race under the Endurance rules, with traffic removed so the drive is only the car's own.
    static std::unique_ptr<GameEngine> enduranceEngine(quint32 seed) {
        auto e = std::make_unique<GameEngine>();
        e->setTrackTheme(THEME_SUNSET_COAST);
        e->setSeed(seed);
        e->setRaceMode(RaceMode::Endurance);
        e->getTrafficMutable().clear();
        e->getPlayerMutable().adasEnabled = false;
        return e;
    }

    // Throttle held, steering swinging left and right every two seconds.
    static void drive(GameEngine& e, int ticks) {
        for (int t = 0; t < ticks; ++t) {
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            f.set(InputFrame::SteerLeft, (t / 240) % 2 == 0);
            f.set(InputFrame::SteerRight, (t / 240) % 2 == 1);
            e.setInput(f);
            e.update(kDt);
        }
    }

private slots:
    void offByDefaultBitExact() {
        const GoldenRun plain = runGolden(false);
        // The pinned literal was recorded on x86-64 Linux; floating-point results differ across platforms (the CI compares
        // those separately). The same-machine comparison below holds everywhere.
#if defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
        QCOMPARE(plain.hash, kPreD8Hash);
#endif
        QVERIFY(!GameEngine().tyresFuelEnabled());

        // With Endurance state poked in, Classic must not notice: same hash and the same trace, tick for tick.
        const GoldenRun poked = runGolden(true);
        QCOMPARE(poked.hash, plain.hash);
        QVERIFY(poked.speed == plain.speed);
        QVERIFY(poked.x == plain.x);
        QVERIFY(poked.z == plain.z);
    }

    void onlyEnduranceTurnsTheModelOn() {
        const RaceMode modes[] = {RaceMode::Classic, RaceMode::TimeTrial, RaceMode::Elimination,
                                  RaceMode::Drift, RaceMode::Endurance, RaceMode::Championship};
        for (RaceMode m : modes) {
            GameEngine e;
            e.setTrackTheme(THEME_SUNSET_COAST);
            e.setRaceMode(m);
            QCOMPARE(e.tyresFuelEnabled(), m == RaceMode::Endurance);
        }
    }

    void gripCurveBounds() {
        const TyreFuelData& d = tyreFuel();
        for (int c = 0; c < d.compounds.size(); ++c) {
            const qreal grip = d.compounds[c].grip;
            QCOMPARE(tyrefuel::gripForWear(c, 0.0), grip);
            QVERIFY(qAbs(tyrefuel::gripForWear(c, 0.7) - 0.916 * grip) <= 1e-12);
            // The cliff formula gives 1 - 0.12 - 1.5 * 0.3^2 = 0.745 at full wear. (The plan's 0.781 does not follow from its
            // own formula; the formula and the data file are what the game uses.)
            QVERIFY(qAbs(tyrefuel::gripForWear(c, 1.0) - 0.745 * grip) <= 1e-12);
            QVERIFY(qAbs(tyrefuel::gripForWear(c, 2.0) - tyrefuel::gripForWear(c, 1.0)) <= 1e-15); // clamped
            qreal previous = 1e9;
            for (int i = 0; i <= 100; ++i) {
                const qreal g = tyrefuel::gripForWear(c, i / 100.0);
                QVERIFY2(g <= previous + 1e-15, qPrintable(QString("grip rose at compound %1, step %2").arg(c).arg(i)));
                previous = g;
            }
        }
    }

    void pitLaneSitsInsideTheLap() {
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        const PitLane& lane = e.getTrack().pitLane();
        const qreal lap = e.getTrack().trackLength();
        QCOMPARE(lane.entryZ, 0.30 * lap);
        QCOMPARE(lane.boxStartZ, lane.entryZ + 2400.0);
        QCOMPARE(lane.boxEndZ, lane.entryZ + 3600.0);
        QCOMPARE(lane.exitZ, lane.entryZ + 6000.0);
        QVERIFY(lane.exitZ < lap);
        QCOMPARE(lane.minX, 0.80);
        QCOMPARE(lane.limitKmh, 80.0);
    }

    void wearGrowsWithDrivingAndNeverFalls() {
        auto e = enduranceEngine(7);
        const PlayerCar& p = e->getPlayer();
        QCOMPARE(p.tyreWear, 0.0);
        qreal previous = 0.0;
        for (int t = 0; t < 7200; ++t) { // 60 s
            drive(*e, 1);
            QVERIFY2(p.tyreWear >= previous, qPrintable(QString("wear fell at tick %1").arg(t)));
            previous = p.tyreWear;
        }
        QVERIFY(p.tyreWear > 0.0);
        QVERIFY(p.tyreWear <= 1.0);
    }

    void softWearsFasterThanMediumAndHard() {
        qreal wear[3] = {0, 0, 0};
        for (int c = 0; c < 3; ++c) {
            auto e = enduranceEngine(8);
            e->getPlayerMutable().tyreCompound = c;
            drive(*e, 7200);
            wear[c] = e->getPlayer().tyreWear;
        }
        QVERIFY(wear[0] > wear[1]);
        QVERIFY(wear[1] > wear[2]);
        QVERIFY(wear[2] > 0.0);
    }

    void fuelBurnsOnlyOnThrottle() {
        auto e = enduranceEngine(9);
        PlayerCar& p = e->getPlayerMutable();
        int accelerating = 0;
        for (int t = 0; t < 600; ++t) { // 5 s of throttle
            drive(*e, 1);
            if (p.isAccelerating) ++accelerating;
        }
        QVERIFY(accelerating > 0);
        QVERIFY(qAbs(p.fuel - (100.0 - tyreFuel().fuelBurnPerThrottleSecond * accelerating * kDt)) <= 1e-9);
    }

    void emptyTankMeansNoEngine() {
        auto e = enduranceEngine(10);
        PlayerCar& p = e->getPlayerMutable();
        p.fuel = 0.0;
        int fuelEmptyEvents = 0;
        e->setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::FuelEmpty) ++fuelEmptyEvents;
        });
        for (int t = 0; t < 600; ++t) {
            drive(*e, 1);
            QVERIFY(!p.isAccelerating);
            QCOMPARE(p.speed, 0.0);
        }
        QCOMPARE(fuelEmptyEvents, 1); // announced once
        QCOMPARE(p.fuel, 0.0);
    }

    void fuelWeightIsOnePercentPerSixPercentOfTank() {
        QVERIFY(qAbs(tyrefuel::fuelMassFactor(100.0) - 1.0 / 1.06) <= 1e-12);
        QCOMPARE(tyrefuel::fuelMassFactor(0.0), 1.0);
    }

    void pitLaneSpeedingCostsOneFiveSecondPenalty() {
        auto e = enduranceEngine(11);
        PlayerCar& p = e->getPlayerMutable();
        const PitLane& lane = e->getTrack().pitLane();
        p.worldZ = lane.entryZ - 50.0;
        p.x = 0.9;
        p.speed = 120.0;
        int penalties = 0;
        int reason = -1;
        bool pitEntered = false;
        e->setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::Penalty) {
                ++penalties;
                reason = ev.b;
            }
            if (ev.type == EngineEvent::PitEntry) pitEntered = true;
        });
        for (int t = 0; t < 600; ++t) {
            e->setInput(InputFrame());
            e->update(kDt);
            if (p.inPitLane) QVERIFY(p.x >= lane.minX - 1e-12);
        }
        QVERIFY(pitEntered);
        QCOMPARE(penalties, 1);
        QCOMPARE(reason, 3);
        QCOMPARE(p.penaltySeconds, 5.0);
    }

    void pitStopTimingAndCompound() {
        const int steerCases[] = {0, 1, 2}; // 0 steer left (soft), 1 straight (medium), 2 steer right (hard)
        const int expectCompound[] = {0, 1, 2};
        for (int k = 0; k < 3; ++k) {
            auto e = enduranceEngine(12);
            PlayerCar& p = e->getPlayerMutable();
            const PitLane& lane = e->getTrack().pitLane();
            p.inPitLane = true;
            p.worldZ = lane.boxStartZ + 200.0;
            p.x = 0.9;
            p.speed = 0.0;
            p.raceTime = 100.0;
            p.fuel = 40.0;
            p.tyreWear = 0.5;

            int startTick = -1, doneTick = -1, starts = 0, tick = 0;
            qreal fuelAdded = -1.0;
            qreal stopZ = 0.0;
            e->setEventListener([&](const EngineEvent& ev) {
                if (ev.type == EngineEvent::PitStopStart) {
                    ++starts;
                    startTick = tick;
                    fuelAdded = ev.b;
                    stopZ = p.worldZ;
                }
                if (ev.type == EngineEvent::PitStopDone) doneTick = tick;
            });
            // Brake held the whole time, steering held for the compound choice. 2000 ticks: well past the stop.
            for (tick = 0; tick < 2000; ++tick) {
                InputFrame f;
                f.set(InputFrame::Brake, true);
                f.set(InputFrame::SteerLeft, steerCases[k] == 0);
                f.set(InputFrame::SteerRight, steerCases[k] == 2);
                e->setInput(f);
                e->update(kDt);
                if (p.pitStopTimer > 0.0) {
                    QCOMPARE(p.speed, 0.0);
                    QCOMPARE(p.worldZ, stopZ);
                }
            }
            QCOMPARE(starts, 1); // one stop per visit, even with the brake still held afterwards
            QVERIFY(doneTick > startTick);
            QVERIFY2(qAbs((doneTick - startTick) * kDt - 4.9) <= kDt + 1e-9, qPrintable(QString("stop took %1 ticks").arg(doneTick - startTick)));
            QCOMPARE(fuelAdded, 60.0); // min(tank - 40, 0.55 * (240 - 100) * 1.1) = 60
            QCOMPARE(p.fuel, 100.0);
            QCOMPARE(p.tyreWear, 0.0);
            QCOMPARE(p.tyreCompound, expectCompound[k]);
        }
    }

    void hudLineAndWarning() {
        QCOMPARE(tyrefuel::hudLine(1, 0.37, 41.0, 0.0), QStringLiteral("TYRE M 63%  FUEL 41"));
        QCOMPARE(tyrefuel::hudLine(0, 0.0, 100.0, 0.0), QStringLiteral("TYRE S 100%  FUEL 100"));
        QCOMPARE(tyrefuel::hudLine(2, 0.2, 5.0, 3.24), QStringLiteral("PIT 3.2 S"));
        QVERIFY(tyrefuel::hudWarn(0.75, 50.0, 0.0));
        QVERIFY(tyrefuel::hudWarn(0.2, 5.0, 0.0));
        QVERIFY(!tyrefuel::hudWarn(0.2, 50.0, 0.0));
        QVERIFY(!tyrefuel::hudWarn(0.9, 50.0, 2.0)); // a stop in progress is not a warning
    }

    void hashIsGatedToEndurance() {
        auto e = enduranceEngine(13);
        const quint64 before = e->stateHash();
        e->getPlayerMutable().tyreWear = 0.5;
        QVERIFY(e->stateHash() != before);

        GameEngine classic;
        classic.setTrackTheme(THEME_SUNSET_COAST);
        const quint64 classicBefore = classic.stateHash();
        classic.getPlayerMutable().tyreWear = 0.5;
        classic.getPlayerMutable().fuel = 3.0;
        QCOMPARE(classic.stateHash(), classicBefore);
    }

    void enduranceIsDeterministic() {
        auto a = enduranceEngine(14);
        auto b = enduranceEngine(14);
        drive(*a, 3000);
        drive(*b, 3000);
        QCOMPARE(a->stateHash(), b->stateHash());
        QVERIFY(a->getPlayer().tyreWear > 0.0);
    }
};

QTEST_GUILESS_MAIN(TstTyresFuel)
#include "tst_tyres_fuel.moc"
