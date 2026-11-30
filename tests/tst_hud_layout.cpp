#include <QDir>
#include <QImage>
#include <QtTest>

#include "GameEngine.h"
#include "RasterAssets.h"
#include "RasterRenderer.h"

// G8: the HUD's layout on both cameras at 1280x720 and 1920x1080: nothing the HUD draws may sit in the road corridor
// straight ahead of the car, and the top bar reads position first. With APEX_SHOT_DIR the pictures are saved.
class TstHudLayout : public QObject {
    Q_OBJECT

    static QImage frame(GameEngine& e, int w, int h, bool hideHud, bool thirdPerson, RasterRenderer::HudOptions ho = {}) {
        e.getPlayerMutable().thirdPersonView = thirdPerson;
        ho.hideHud = hideHud;
        ho.broadcastPanels = thirdPerson; // the app's default for each camera
        RasterRenderer r;
        r.setHudOptions(ho);
        QImage img(w, h, QImage::Format_RGB32);
        QPainter p(&img);
        r.render(p, e, w, h, 0.016);
        p.end();
        return img;
    }

    static GameEngine* racingEngine() {
        auto* e = new GameEngine;
        e->setSeed(9);
        e->setTimeOfDay(TIME_DAY);
        e->setDifficulty(DIFFICULTY_EASY);
        e->setStartStyle(StartStyle::Standing);
        e->resetPlayer();
        PlayerCar& p = e->getPlayerMutable();
        p.startActive = false;
        p.raceGo = true;
        p.speed = 150;
        for (int i = 0; i < 600; ++i) {
            p.speed = 150;
            e->setThrottle(true);
            e->update(GameEngine::kSimDt);
        }
        return e;
    }

private slots:
    void initTestCase() { RasterAssets::instance().initialize(); }

    void theHudNeverCoversTheRoadCorridor() {
        const QString shots = qEnvironmentVariable("APEX_SHOT_DIR");
        std::unique_ptr<GameEngine> e(racingEngine());
        for (QSize size : {QSize(1280, 720), QSize(1920, 1080)}) {
            for (bool chase : {true, false}) {
                const QImage with = frame(*e, size.width(), size.height(), false, chase);
                const QImage without = frame(*e, size.width(), size.height(), true, chase);
                const QString name = QString("hud_%1_%2x%3").arg(chase ? "chase" : "cockpit").arg(size.width()).arg(size.height());
                if (!shots.isEmpty()) {
                    QDir().mkpath(shots);
                    with.save(shots + "/" + name + ".png");
                }
                // The corridor: the middle fifth of the width, from just under the top bar's band to the car.
                const int x0 = size.width() * 2 / 5, x1 = size.width() * 3 / 5;
                const int y0 = size.height() * 22 / 100, y1 = size.height() * 56 / 100;
                int differing = 0;
                for (int y = y0; y < y1; ++y)
                    for (int x = x0; x < x1; ++x)
                        if (with.pixel(x, y) != without.pixel(x, y)) ++differing;
                QVERIFY2(differing == 0, qPrintable(QString("%1: %2 HUD pixels in the road corridor").arg(name).arg(differing)));
            }
        }
    }

    void theTopBarLeadsWithThePosition() {
        // The position box is the leftmost thing in the bar and carries the biggest text: it is drawn at the bar's left
        // edge, and its box is not empty.
        std::unique_ptr<GameEngine> e(racingEngine());
        const QImage with = frame(*e, 1280, 720, false, true);
        const QImage without = frame(*e, 1280, 720, true, true);
        int diffLeft = 0, diffAfterPos = 0;
        for (int y = 4; y < 46; ++y) {
            for (int x = 14; x < 96; ++x)
                if (with.pixel(x, y) != without.pixel(x, y)) ++diffLeft;
        }
        for (int y = 4; y < 46; ++y) {
            for (int x = 280; x < 380; ++x)
                if (with.pixel(x, y) != without.pixel(x, y)) ++diffAfterPos;
        }
        QVERIFY(diffLeft > 1000);     // the position box
        QVERIFY(diffAfterPos > 200);  // the speed readout after progress
    }

    void anOvertakeFlashesThePositionBoxGreen() {
        std::unique_ptr<GameEngine> e(racingEngine());
        RasterRenderer::HudOptions ho;
        const QImage calm = frame(*e, 1280, 720, false, true, ho);
        ho.overtakePulse = 1.0;
        ho.overtakeGained = 2;
        const QImage flash = frame(*e, 1280, 720, false, true, ho);
        int green = 0, calmGreen = 0;
        for (int y = 4; y < 46; ++y)
            for (int x = 14; x < 96; ++x) {
                const QColor f = QColor::fromRgb(flash.pixel(x, y)), c = QColor::fromRgb(calm.pixel(x, y));
                if (f.green() > 150 && f.red() < 110 && f.blue() < 140) ++green;
                if (c.green() > 150 && c.red() < 110 && c.blue() < 140) ++calmGreen;
            }
        QVERIFY(green > calmGreen + 100);
    }

    void theDriftMeterAppearsOnlyWhileFadedIn() {
        std::unique_ptr<GameEngine> e(racingEngine());
        e->getPlayerMutable().driftScore = 420;
        e->getPlayerMutable().driftChain = 2;
        RasterRenderer::HudOptions ho;
        const QImage none = frame(*e, 1280, 720, false, true, ho);
        ho.driftMeterAlpha = 1.0;
        const QImage meter = frame(*e, 1280, 720, false, true, ho);
        int differing = 0;
        for (int y = 312; y < 350; ++y)
            for (int x = 1280 - 222; x < 1280 - 14; ++x)
                if (none.pixel(x, y) != meter.pixel(x, y)) ++differing;
        QVERIFY(differing > 800);
        // and the meter is clear of the road corridor
        for (int y = 312; y < 350; ++y)
            for (int x = 1280 * 2 / 5; x < 1280 * 3 / 5; ++x) QCOMPARE(none.pixel(x, y), meter.pixel(x, y));
    }

    void driftSmokeIsDrawnOnlyInASlide() {
        std::unique_ptr<GameEngine> e(racingEngine());
        const QImage straight = frame(*e, 1280, 720, true, true);
        e->getPlayerMutable().slipAngle = 0.5;
        e->getPlayerMutable().speed = 150;
        const QImage slide = frame(*e, 1280, 720, true, true);
        int differing = 0;
        for (int y = 440; y < 720; ++y)
            for (int x = 300; x < 980; ++x)
                if (straight.pixel(x, y) != slide.pixel(x, y)) ++differing;
        QVERIFY(differing > 500);
        // Reduced motion draws no smoke: the same slide with it on differs from the one without only by the smoke.
        RasterRenderer::HudOptions calm;
        calm.reducedMotion = true;
        const QImage noSmoke = frame(*e, 1280, 720, true, true, calm);
        int smokePixels = 0;
        for (int y = 440; y < 720; ++y)
            for (int x = 300; x < 980; ++x)
                if (noSmoke.pixel(x, y) != slide.pixel(x, y)) ++smokePixels;
        QVERIFY(smokePixels > 300); // the full-motion slide has the smoke that the calm one lacks
    }
};

QTEST_MAIN(TstHudLayout)
#include "tst_hud_layout.moc"
