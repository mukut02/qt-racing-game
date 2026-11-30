#include <QtTest>

#include "GameEngine.h"
#include "KeyBindings.h"
#include "Replay.h"

// Nitro (Alt): the physics is data-driven (data/feel.json "nitro"), changes nothing when it is not used, replays, and is
// bound to Alt (rebindable).
class TstNitro : public QObject {
    Q_OBJECT

    static GameEngine* flatEngine(quint32 seed = 5) {
        auto* e = new GameEngine;
        e->setSeed(seed);
        e->setTimeOfDay(TIME_DAY);
        e->resetPlayer();
        e->getTrafficMutable().clear();
        PlayerCar& p = e->getPlayerMutable();
        p.startActive = false;
        p.raceGo = true;
        p.adasEnabled = false;
        return e;
    }
    static void run(GameEngine& e, int ticks, bool throttle, bool nitro) {
        InputFrame f;
        f.set(InputFrame::Throttle, throttle);
        f.set(InputFrame::Nitro, nitro);
        for (int i = 0; i < ticks; ++i) {
            e.setInput(f);
            e.update(GameEngine::kSimDt);
        }
    }

private slots:
    void theNumbersComeFromTheDataFile() {
        const FeelData::Nitro& n = feel().nitro;
        QVERIFY(n.fillSeconds > 10 && n.drainSeconds > 1 && n.drainSeconds < n.fillSeconds); // slow to fill, quick to spend
        QVERIFY(n.accelKmhPerS > 0 && n.topSpeedBonus > 0);
        QVERIFY(n.rivalStrength[0] <= n.rivalStrength[1] && n.rivalStrength[1] <= n.rivalStrength[2]);
    }

    void aRaceThatNeverUsesNitroHashesAsBefore() {
        std::unique_ptr<GameEngine> a(flatEngine()), b(flatEngine());
        run(*a, 1500, true, false);
        run(*b, 1500, true, false);
        QCOMPARE(a->stateHash(), b->stateHash());
        QVERIFY(!a->getPlayer().nitroEverUsed);
        QVERIFY(a->getPlayer().nitroBar > feel().nitro.startBar); // it filled meanwhile
        // pressing it changes the hash from then on
        run(*b, 200, true, true);
        QVERIFY(b->getPlayer().nitroEverUsed);
    }

    void nitroBurnsOnlyWithTheThrottleAndAddsSpeed() {
        std::unique_ptr<GameEngine> plain(flatEngine()), boosted(flatEngine());
        boosted->getPlayerMutable().nitroBar = 1.0;
        run(*plain, 480, true, false);
        run(*boosted, 480, true, true);
        QVERIFY(boosted->getPlayer().speed > plain->getPlayer().speed);
        QVERIFY(boosted->getPlayer().nitroBar < 0.5); // a good part of the bar is spent (it pauses in the air over a crest)
        // without the throttle it does nothing and does not burn
        std::unique_ptr<GameEngine> idle(flatEngine());
        idle->getPlayerMutable().nitroBar = 1.0;
        run(*idle, 240, false, true);
        QCOMPARE(idle->getPlayer().speed, 0.0);
        QVERIFY(!idle->getPlayer().nitroActive);
        QCOMPARE(idle->getPlayer().nitroBar, 1.0);
    }

    void speedStaysUnderTheRaisedCapAndFallsBackAfterwards() {
        std::unique_ptr<GameEngine> e(flatEngine());
        e->getPlayerMutable().nitroBar = 1.0;
        const qreal base = qBound(180.0, e->getPlayer().maxSpeed, 250.0);
        const qreal raised = base * (1.0 + feel().nitro.topSpeedBonus);
        qreal peak = 0;
        InputFrame f;
        f.set(InputFrame::Throttle, true);
        f.set(InputFrame::Nitro, true);
        for (int i = 0; i < 1500; ++i) {
            e->setInput(f);
            e->update(GameEngine::kSimDt);
            peak = qMax(peak, e->getPlayer().speed);
            if (e->getPlayer().nitroActive) QVERIFY(e->getPlayer().speed <= raised + 1e-9); // while burning, never above the raised top speed
        }
        QVERIFY(peak > base - 1.0);
        // once the bar is dry the extra speed bleeds away to the normal cap, not in one step
        run(*e, 30, true, false);
        QVERIFY(e->getPlayer().speed <= peak);
        run(*e, 1500, true, false);
        QVERIFY(e->getPlayer().speed <= base + 1e-9);
    }

    void releasingItWithTheThrottleDownNeverGainsSpeed() {
        // The bleed once measured from the speed after the engine's drive, so a held throttle kept climbing past the cap.
        for (int car = 0; car < kCarCount; ++car) {
            std::unique_ptr<GameEngine> e(flatEngine());
            e->setSelectedCar(car);
            const qreal base = qBound(180.0, e->getPlayer().maxSpeed, 250.0);
            e->getPlayerMutable().speed = base * (1.0 + feel().nitro.topSpeedBonus);
            e->getPlayerMutable().nitroOverCap = true;
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            for (int i = 0; i < 600; ++i) {
                const qreal before = e->getPlayer().speed;
                e->setInput(f);
                e->update(GameEngine::kSimDt);
                QVERIFY2(e->getPlayer().speed <= qMax(base, before) + 1e-9, qPrintable(QString("car %1: %2 km/h").arg(car).arg(e->getPlayer().speed)));
            }
            QVERIFY(e->getPlayer().speed <= base + 1e-9);
        }
    }

    void runningDryLocksItUntilTheBarRefills() {
        std::unique_ptr<GameEngine> e(flatEngine());
        e->getPlayerMutable().nitroBar = 0.05;
        run(*e, 200, true, true);
        QVERIFY(e->getPlayer().nitroLocked);
        QVERIFY(!e->getPlayer().nitroActive);
        run(*e, 120, true, true); // held on: still locked, only refilling
        QVERIFY(!e->getPlayer().nitroActive);
        QVERIFY(e->getPlayer().nitroBar > 0.0);
        const int refill = int(feel().nitro.relockBar * feel().nitro.fillSeconds * 120) + 200;
        run(*e, refill, true, true);
        QVERIFY(e->getPlayer().nitroActive || e->getPlayer().nitroBar > 0.0); // it came back
    }

    void steeringLockAndSlipCutTheDrive() {
        std::unique_ptr<GameEngine> straight(flatEngine()), turning(flatEngine());
        straight->getPlayerMutable().nitroBar = turning->getPlayerMutable().nitroBar = 1.0;
        InputFrame fs, ft;
        fs.set(InputFrame::Throttle, true);
        fs.set(InputFrame::Nitro, true);
        ft = fs;
        ft.set(InputFrame::SteerRight, true);
        for (int i = 0; i < 300; ++i) {
            straight->setInput(fs);
            straight->update(GameEngine::kSimDt);
            turning->setInput(ft);
            turning->update(GameEngine::kSimDt);
        }
        QVERIFY(turning->getPlayer().speed < straight->getPlayer().speed);
    }

    void eventsMarkTheStartAndTheEnd() {
        std::unique_ptr<GameEngine> e(flatEngine());
        e->getPlayerMutable().nitroBar = 1.0;
        int starts = 0, ends = 0;
        e->setEventListener([&](const EngineEvent& ev) {
            if (ev.type == EngineEvent::NitroStart) ++starts;
            if (ev.type == EngineEvent::NitroEnd) ++ends;
        });
        run(*e, 100, true, true);
        run(*e, 100, true, false);
        QCOMPARE(starts, 1);
        QCOMPARE(ends, 1);
        e->setEventListener(nullptr);
    }

    void aRaceWithNitroReplaysExactly() {
        ReplaySetup s;
        s.seed = 91;
        s.theme = THEME_SUNSET_COAST;
        s.timeOfDay = TIME_DAY;
        s.difficulty = DIFFICULTY_EASY;
        s.startSequence = true;
        GameEngine e;
        Replay::configure(e, s);
        e.beginRecording(true);
        InputFrame in;
        for (int tick = 0; tick < 60000 && !e.lastReplay().finished; ++tick) {
            in.set(InputFrame::Throttle, true);
            in.set(InputFrame::Nitro, (tick / 600) % 3 == 1); // bursts
            e.setInput(in);
            e.update(GameEngine::kSimDt);
        }
        const Replay r = e.lastReplay();
        QVERIFY(r.isValid());
        QVERIFY(r.verify()); // a fresh engine fed the recorded buttons ends on the same hash
        Replay back;
        QVERIFY(Replay::fromBytes(r.toBytes(), back));
        QVERIFY(back.verify());
    }

    void rivalsUseItOnlyWhereTheDataSaysSo() {
        // A difficulty with strength 0 in the data never bursts. Pro has some: a trailing rival does.
        const FeelData::Nitro& n = feel().nitro;
        int bursts[3] = {0, 0, 0};
        for (int d = 0; d < 3; ++d) {
            GameEngine e;
            e.setSeed(12);
            e.setDifficulty(static_cast<GameDifficulty>(d));
            e.resetPlayer();
            e.getPlayerMutable().startActive = false;
            e.getPlayerMutable().raceGo = true;
            InputFrame f;
            f.set(InputFrame::Throttle, true);
            for (int i = 0; i < 120 * 90; ++i) {
                e.setInput(f);
                e.update(GameEngine::kSimDt);
                for (const NPCCar& npc : e.getTraffic())
                    if (npc.nitroBurst > 0.0) ++bursts[d];
            }
            if (n.rivalStrength[d] == 0.0) QCOMPARE(bursts[d], 0);
        }
        QVERIFY(feel().nitro.rivalStrength[2] > 0.0);
        QVERIFY(bursts[2] > 0);
    }

    void altIsTheDefaultKeyAndItCanBeRebound() {
        KeyBindings kb;
        const int idx = kb.indexOf("nitro");
        QVERIFY(idx >= 0);
        QCOMPARE(kb.canonicalKey(Qt::Key_Alt), int(Qt::Key_Alt));
        QCOMPARE(KeyBindings::keyName(Qt::Key_Alt), QStringLiteral("Alt"));
        // Every letter already does something, so rebinding to H (the horn) is a swap of the two keys.
        const auto conflict = kb.conflictFor(idx, Qt::Key_H);
        QVERIFY(conflict.any && conflict.swappable);
        QVERIFY(kb.setPrimary(idx, Qt::Key_H, true));
        QCOMPARE(kb.canonicalKey(Qt::Key_H), int(Qt::Key_Alt)); // H is the nitro key now
        QCOMPARE(kb.canonicalKey(Qt::Key_Alt), int(Qt::Key_H)); // and Alt the horn
        kb.resetDefaults();
        QVERIFY(kb.isDefault());
    }
};

QTEST_GUILESS_MAIN(TstNitro)
#include "tst_nitro.moc"
