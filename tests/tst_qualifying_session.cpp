#include <QtTest>

#include "GameEngine.h"
#include "QualifyingSession.h"
#include <QDir>
#include <QImage>

// D12: the player's timed qualifying lap: a solo lap, the grid slot it earns, and the race built from that slot.
class TstQualifyingSession : public QObject {
    Q_OBJECT

    // Drives the lap to the line (the line is moved close so the test is short) and lets the session watch it.
    static void driveLap(GameEngine& e, QualifyingSession& s, qreal lineZ, qreal speedKmh) {
        e.getPlayerMutable().finishLineZ = lineZ;
        for (int i = 0; i < 120 * 60 && s.state() == QualifyingSession::State::Lap; ++i) {
            PlayerCar& p = e.getPlayerMutable();
            if (!p.startActive) p.speed = speedKmh; // after the lights: a steady pace
            e.setThrottle(true);
            e.update(GameEngine::kSimDt);
            s.update(e);
        }
    }

private slots:
    void slotIsOneBasedAndCountsFasterLaps() {
        const QVector<qreal> field = {78.0, 79.0, 80.0};
        QCOMPARE(QualifyingSession::slotFor(field, 77.0), 1);
        QCOMPARE(QualifyingSession::slotFor(field, 79.5), 3);
        QCOMPARE(QualifyingSession::slotFor(field, 90.0), 4);
    }

    void lapSetsTheGridAndTheRaceUsesTheSameField() {
        GameEngine e;
        e.setSeed(40);
        e.setRaceMode(RaceMode::Classic);
        e.setStartStyle(StartStyle::Qualifying);
        e.setSeed(41);
        e.resetPlayer();
        const quint32 seed = e.seed();
        const int rivals = e.rivalCount();
        QVERIFY(rivals > 0);
        const int coinsBefore = e.getProfile().coins;

        QualifyingSession s;
        s.begin(e);
        QCOMPARE(s.state(), QualifyingSession::State::Lap);
        QCOMPARE(e.raceMode(), RaceMode::TimeTrial); // solo lap
        QCOMPARE(e.rivalCount(), 0);
        e.beginStartSequence();
        QCOMPARE(e.seed(), seed); // the lights start did not re-roll the field
        driveLap(e, s, 600.0, 120.0);
        QCOMPARE(s.state(), QualifyingSession::State::Done);
        QVERIFY(s.lapSeconds() > 0.0);
        QVERIFY(s.gridSlot() >= 1 && s.gridSlot() <= rivals + 1);
        QCOMPARE(e.getProfile().coins, coinsBefore); // the lap paid nothing

        const int slot = s.gridSlot();
        const qreal lap = s.lapSeconds();
        QVERIFY(s.confirm(e));
        QCOMPARE(s.state(), QualifyingSession::State::Off);
        QCOMPARE(e.raceMode(), RaceMode::Classic);
        QCOMPARE(e.startStyle(), StartStyle::Qualifying);
        QCOMPARE(e.qualifyingLap(), lap);
        e.beginStartSequence();
        QCOMPARE(e.seed(), seed);
        QCOMPARE(e.rivalCount(), rivals);
        QCOMPARE(e.getPlayer().currentPosition, slot); // the race starts from the earned slot
        QVERIFY(e.isRecording());                      // and it is recorded, lap included
        QCOMPARE(e.lastReplay().setup.qualifyingLap, lap);
    }

    void aFasterLapEarnsAnEarlierSlot() {
        int slotSlow = 0, slotFast = 0;
        for (int pass = 0; pass < 2; ++pass) {
            GameEngine e;
            e.setSeed(42);
            e.setStartStyle(StartStyle::Qualifying);
            e.resetPlayer();
            QualifyingSession s;
            s.begin(e);
            e.beginStartSequence();
            driveLap(e, s, pass == 0 ? 3000.0 : 600.0, pass == 0 ? 40.0 : 200.0);
            QCOMPARE(s.state(), QualifyingSession::State::Done);
            (pass == 0 ? slotSlow : slotFast) = s.gridSlot();
        }
        QVERIFY(slotFast <= slotSlow);
    }

    void retryDrivesAgainAndCancelRestoresTheMenuChoice() {
        GameEngine e;
        e.setSeed(43);
        e.setRaceMode(RaceMode::Elimination);
        e.setStartStyle(StartStyle::Qualifying);
        QualifyingSession s;
        s.begin(e);
        e.beginStartSequence();
        driveLap(e, s, 500.0, 150.0);
        QCOMPARE(s.state(), QualifyingSession::State::Done);
        s.retry(e);
        QCOMPARE(s.state(), QualifyingSession::State::Lap);
        QCOMPARE(e.raceMode(), RaceMode::TimeTrial);
        s.cancel(e);
        QCOMPARE(s.state(), QualifyingSession::State::Off);
        QCOMPARE(e.raceMode(), RaceMode::Elimination); // the mode the player chose, not the lap's
        QCOMPARE(e.startStyle(), StartStyle::Qualifying);
        QCOMPARE(e.qualifyingLap(), 0.0);
    }

    // The lap pill and the result card draw without crashing; with APEX_SHOT_DIR the pictures are saved for a look.
    void paintsTheLapAndTheCard() {
        GameEngine e;
        e.setSeed(45);
        e.setStartStyle(StartStyle::Qualifying);
        e.resetPlayer();
        QualifyingSession s;
        QImage img(1280, 720, QImage::Format_RGB32);
        img.fill(QColor(40, 60, 90));
        s.begin(e);
        e.beginStartSequence();
        {
            QPainter p(&img);
            s.paint(p, img.rect(), e);
        }
        const QImage lap = img;
        driveLap(e, s, 500.0, 150.0);
        img.fill(QColor(40, 60, 90));
        {
            QPainter p(&img);
            s.paint(p, img.rect(), e);
        }
        QVERIFY(img != lap);
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            lap.save(shots + "/qualifying_lap.png");
            img.save(shots + "/qualifying_card.png");
        }
    }

    void resultCardKeys() {
        GameEngine e;
        e.setSeed(44);
        e.setStartStyle(StartStyle::Qualifying);
        QualifyingSession s;
        QCOMPARE(s.handleKey(Qt::Key_Return), QualifyingSession::Action::None); // not on the card yet
        s.begin(e);
        e.beginStartSequence();
        driveLap(e, s, 500.0, 150.0);
        QCOMPARE(s.handleKey(Qt::Key_Return), QualifyingSession::Action::StartRace);
        QCOMPARE(s.handleKey(Qt::Key_R), QualifyingSession::Action::Retry);
        QCOMPARE(s.handleKey(Qt::Key_Escape), QualifyingSession::Action::Cancel);
        QCOMPARE(s.handleKey(Qt::Key_X), QualifyingSession::Action::None);
    }
};

QTEST_MAIN(TstQualifyingSession)
#include "tst_qualifying_session.moc"
