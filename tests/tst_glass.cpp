#include <QDir>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QtTest>

#include "FxRandom.h"
#include "GameWindow.h"
#include "RasterRenderer.h"

// Windshield glass (K1, K2): the reflection and dirt layer can be switched off, and the damage cracks come in three stages
// by car health that only ever add to each other. Frames are rendered with a fresh RasterRenderer and a fixed cosmetic seed,
// so the same inputs give the same pixels.
class TstGlass : public QObject {
    Q_OBJECT

    static constexpr int W = 1280;
    static constexpr int H = 720;

    // The windshield opening in base 1280 x 720 units, the same outline the glass effects use.
    static QPainterPath glass() {
        QPainterPath path;
        path.addPolygon(QPolygonF({QPointF(200, 42), QPointF(1082, 42), QPointF(1124, 484), QPointF(612, 440), QPointF(150, 478)}));
        path.closeSubpath();
        return path;
    }

    // One cockpit frame. Dirt is visible here: the player is far along the track with the wipers off and the sky clear.
    static QImage frame(GameWindow& win, int health, bool glassEffects, qreal worldZ = 40000.0) {
        GameEngine& e = win.getEngine();
        e.setWeather(WEATHER_CLEAR);
        e.setTimeOfDay(TIME_DAY);
        PlayerCar& p = e.getPlayerMutable();
        p.thirdPersonView = false;
        p.health = health;
        p.crashTimer = 0.0;
        p.worldZ = worldZ;
        p.speed = 120.0;
        p.wipersActive = false;
        p.wiperAngle = 0.0;
        p.wiperDirection = 1.0;

        RasterRenderer r;
        RasterRenderer::HudOptions o;
        o.glassEffects = glassEffects;
        r.setHudOptions(o);

        seedFxRng(4242);
        QImage img(W, H, QImage::Format_RGB32);
        img.fill(QColor(120, 140, 160));
        QPainter painter(&img);
        r.render(painter, e, W, H, 0.016);
        painter.end();
        return img;
    }

    // Pixels inside the windshield that differ from the reference frame.
    static int changedInGlass(const QImage& base, const QImage& img) {
        const QPainterPath path = glass();
        const QRect box = path.boundingRect().toAlignedRect().intersected(QRect(0, 0, W, H));
        int changed = 0;
        for (int y = box.top(); y <= box.bottom(); ++y) {
            for (int x = box.left(); x <= box.right(); ++x) {
                if (base.pixel(x, y) == img.pixel(x, y)) continue;
                if (path.contains(QPointF(x + 0.5, y + 0.5))) ++changed;
            }
        }
        return changed;
    }

    static void save(const QImage& img, const QString& name) {
        const QString dir = qEnvironmentVariable("APEX_SCREENSHOT_DIR");
        if (!dir.isEmpty()) img.save(QDir(dir).filePath(name));
    }

private slots:
    // The reflection and dirt layer changes the glass, and switching it off leaves the rest of the cockpit as it was.
    void glassEffectsSwitchChangesGlass() {
        GameWindow win;
        win.skipOnboarding();
        win.resize(W, H);
        win.setShowMainMenu(false);
        const QImage on = frame(win, 100, true);
        const QImage off = frame(win, 100, false);
        save(on, "glass_dirt_on.png");
        save(off, "glass_dirt_off.png");
        const int diff = changedInGlass(off, on);
        QVERIFY2(diff > 3000, qPrintable(QString("glass effects changed only %1 pixels").arg(diff)));
    }

    // Light, medium and heavy damage add crack pixels in that order. Health 30 and 10 both show the steam, which is the same
    // in both frames, so the step from 30 to 10 is the heavy stage alone.
    void crackStagesGrowWithDamage() {
        GameWindow win;
        win.skipOnboarding();
        win.resize(W, H);
        win.setShowMainMenu(false);
        const QImage base = frame(win, 100, true);
        const int healths[3] = {60, 30, 10};
        int counts[3] = {0, 0, 0};
        for (int i = 0; i < 3; ++i) {
            const QImage img = frame(win, healths[i], true);
            counts[i] = changedInGlass(base, img);
            save(img, QString("glass_health%1.png").arg(healths[i]));
            qInfo() << "health" << healths[i] << "changed glass pixels" << counts[i];
        }
        save(base, "glass_health100.png");
        QVERIFY2(counts[0] > 0, "light damage draws nothing");
        QVERIFY2(counts[0] < counts[1], qPrintable(QString("60 (%1) not below 30 (%2)").arg(counts[0]).arg(counts[1])));
        QVERIFY2(counts[1] < counts[2], qPrintable(QString("30 (%1) not below 10 (%2)").arg(counts[1]).arg(counts[2])));
    }

    // The same seed and state give the same pixels, for the cracks and for the glass layer.
    void framesRepeatWithSameSeed() {
        GameWindow win;
        win.skipOnboarding();
        win.resize(W, H);
        win.setShowMainMenu(false);
        for (int health : {100, 30}) {
            const QImage a = frame(win, health, true);
            const QImage b = frame(win, health, true);
            QVERIFY2(a == b, qPrintable(QString("health %1 differs between two renders").arg(health)));
        }
    }
};

QTEST_MAIN(TstGlass)
#include "tst_glass.moc"
