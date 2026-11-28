#include <QtTest>

#include "GameEngine.h"
#include "Tuning.h"

class TstPenalties : public QObject {
    Q_OBJECT

    static GameEngine* make(GameDifficulty d = DIFFICULTY_NORMAL) {
        auto* e = new GameEngine;
        e->setSeed(8);
        e->setDifficulty(d);
        e->resetPlayer();
        e->getTrafficMutable().clear();
        e->getPlayerMutable().worldZ = 6000.0;
        e->getPlayerMutable().speed = 100.0;
        return e;
    }
    // Holds the car off the road for `seconds`, then back on it for a moment.
    static void excursion(GameEngine& e, qreal seconds) {
        for (int i = 0; i < int(seconds * 120); ++i) {
            e.getPlayerMutable().x = 1.2;
            e.getPlayerMutable().speed = 100.0;
            e.update(GameEngine::kSimDt);
        }
        for (int i = 0; i < 30; ++i) {
            e.getPlayerMutable().x = 0.0;
            e.update(GameEngine::kSimDt);
        }
    }

private slots:
    void aShortExcursionIsFine() {
        QScopedPointer<GameEngine> e(make());
        excursion(*e, 0.6);
        QCOMPARE(e->getPlayer().trackLimitWarnings, 0);
    }
    void oneLongExcursionIsOneWarning() {
        QScopedPointer<GameEngine> e(make());
        excursion(*e, 3.0); // a long stay is still a single warning
        QCOMPARE(e->getPlayer().trackLimitWarnings, 1);
        QCOMPARE(e->getPlayer().penaltySeconds, 0.0);
    }
    void threeWarningsMakeAFiveSecondPenalty() {
        QScopedPointer<GameEngine> e(make());
        int penalties = 0;
        e->setEventListener([&](const EngineEvent& ev) { if (ev.type == EngineEvent::Penalty) ++penalties; });
        for (int i = 0; i < 3; ++i) excursion(*e, 1.3);
        QCOMPARE(e->getPlayer().penaltySeconds, tuning::kPenaltySeconds);
        QCOMPARE(penalties, 1);
        for (int i = 0; i < 3; ++i) excursion(*e, 1.3);
        QCOMPARE(e->getPlayer().penaltySeconds, 2 * tuning::kPenaltySeconds);
    }
    void aFalseStartAddsFiveSeconds() {
        QScopedPointer<GameEngine> e(make());
        e->registerFalseStart();
        QCOMPARE(e->getPlayer().penaltySeconds, 5.0);
    }
    void hittingASlowerCarFromBehindIsAtFault() {
        QScopedPointer<GameEngine> e(make());
        auto rearEnd = [&]() {
            PlayerCar& p = e->getPlayerMutable();
            p.speed = 170.0;
            p.x = 0.0;
            p.collisionCooldown = 0;
            e->getTrafficMutable().resize(1);
            NPCCar& n = e->getTrafficMutable()[0];
            n.worldZ = p.worldZ + 150.0;
            n.x = n.targetX = 0.0;
            n.speed = n.maxSpeed = 60.0;
            e->update(GameEngine::kSimDt);
        };
        rearEnd();
        QCOMPARE(e->getPlayer().blameWarnings, 1); // first time: a warning
        QCOMPARE(e->getPlayer().penaltySeconds, 0.0);
        rearEnd();
        QCOMPARE(e->getPlayer().penaltySeconds, 5.0); // second time: +5 s
    }
    void aSideScrapeIsNotBlamed() {
        QScopedPointer<GameEngine> e(make());
        PlayerCar& p = e->getPlayerMutable();
        p.speed = 170.0;
        p.x = 0.14;
        e->getTrafficMutable().resize(1);
        NPCCar& n = e->getTrafficMutable()[0];
        n.worldZ = p.worldZ + 20.0;
        n.x = n.targetX = 0.0;
        n.speed = n.maxSpeed = 60.0;
        e->update(GameEngine::kSimDt);
        QCOMPARE(e->getPlayer().blameWarnings, 0);
    }
    void penaltiesAreOffInRookie() {
        QScopedPointer<GameEngine> e(make(DIFFICULTY_EASY));
        excursion(*e, 3.0);
        excursion(*e, 3.0);
        excursion(*e, 3.0);
        e->registerFalseStart();
        QCOMPARE(e->getPlayer().penaltySeconds, 0.0);
        QCOMPARE(e->getPlayer().trackLimitWarnings, 0);
    }
    void penaltiesCountAgainstTheFinishTime() {
        auto finishTimeWith = [](bool penalised) {
            QScopedPointer<GameEngine> e(make());
            if (penalised) e->registerFalseStart();
            e->getPlayerMutable().worldZ = e->getPlayer().finishLineZ - 50.0;
            e->setThrottle(true);
            for (int i = 0; i < 600 && !e->getPlayer().raceFinished; ++i) e->update(GameEngine::kSimDt);
            return e->getPlayer().finishTime;
        };
        QVERIFY(qAbs((finishTimeWith(true) - finishTimeWith(false)) - 5.0) < 0.05);
    }
    void resetClearsPenalties() {
        QScopedPointer<GameEngine> e(make());
        e->registerFalseStart();
        e->resetPlayer();
        QCOMPARE(e->getPlayer().penaltySeconds, 0.0);
    }
};

QTEST_GUILESS_MAIN(TstPenalties)
#include "tst_penalties.moc"
