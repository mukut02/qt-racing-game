#include <QDir>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QtTest>

#include "FxRandom.h"
#include "GameWindow.h"
#include "RasterRenderer.h"

// Side windows: a car one lane over must slide across the side glass as it passes. The glass and the cars are drawn with
// RasterRenderer::renderSideWindowsAndAdjacentCars alone, so the mirrors and the blind-spot warning (drawn over the same
// glass) do not count. The cockpit offset is zero here: the player has no roll, pitch or vibration.
class TstSideWindow : public QObject {
    Q_OBJECT

    // The glass polygon in base 1280x720 units, scaled to w x h. The right glass is the left one mirrored about the centre.
    static QPainterPath glass(bool left, int w, int h) {
        const qreal sx = w / 1280.0, sy = h / 720.0;
        auto pt = [&](qreal bx, qreal by) {
            const qreal x = left ? bx : 1280.0 - bx;
            return QPointF(x * sx, by * sy);
        };
        QPainterPath path;
        path.moveTo(pt(0, 34));
        path.lineTo(pt(140, 34));
        path.lineTo(pt(185, 480));
        path.lineTo(pt(0, 465));
        path.closeSubpath();
        return path;
    }

    // One frame of the glass with at most one car: lat -0.5 on the left, +0.5 on the right, relZ ahead (+) or behind (-).
    static QImage frame(RasterRenderer& r, GameEngine& e, int w, int h, bool left, bool withCar, qreal relZ) {
        QVector<NPCCar>& traffic = e.getTrafficMutable();
        traffic.clear();
        if (withCar) {
            NPCCar n;
            n.type = VEHICLE_SEDAN_SILVER;
            n.speed = n.maxSpeed = 120.0;
            n.racerName = "R";
            n.worldZ = 20000.0 + relZ;
            n.x = n.targetX = 0.25 + (left ? -0.5 : 0.5); // the player is at x 0.25
            traffic.append(n);
        }
        seedFxRng(4242);
        QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
        img.fill(QColor(120, 140, 160));
        QPainter p(&img);
        r.renderSideWindowsAndAdjacentCars(p, e, w, h);
        p.end();
        return img;
    }

    struct Change {
        double fraction = 0; // changed share of the glass pixels
        double centroidX = 0; // mean x of the changed pixels (mirrored for the right glass, so both read the same way)
    };

    static Change measure(const QImage& base, const QImage& img, bool left, int w, int h) {
        const QPainterPath path = glass(left, w, h);
        const QRect box = path.boundingRect().toAlignedRect().intersected(QRect(0, 0, w, h));
        int inside = 0, changed = 0;
        double sumX = 0;
        for (int y = box.top(); y <= box.bottom(); ++y) {
            for (int x = box.left(); x <= box.right(); ++x) {
                if (!path.contains(QPointF(x + 0.5, y + 0.5))) continue;
                ++inside;
                const QRgb a = base.pixel(x, y), b = img.pixel(x, y);
                const int d = qMax(qAbs(qRed(a) - qRed(b)), qMax(qAbs(qGreen(a) - qGreen(b)), qAbs(qBlue(a) - qBlue(b))));
                if (d <= 24) continue;
                ++changed;
                sumX += left ? x : (w - x);
            }
        }
        Change c;
        c.fraction = inside ? double(changed) / inside : 0.0;
        c.centroidX = changed ? sumX / changed : 0.0;
        return c;
    }

private slots:
    void carSlidesAcrossSideGlass() {
        const int sizes[2][2] = {{1280, 720}, {1920, 1080}};
        const QList<int> relZs = {-900, -600, -300, -100, 0, 100, 300, 600, 1000};
        const QString shotDir = qEnvironmentVariable("APEX_SCREENSHOT_DIR");

        GameWindow win;
        win.skipOnboarding();
        win.resize(1280, 720);
        win.setShowMainMenu(false);
        GameEngine& e = win.getEngine();
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setTimeOfDay(TIME_DAY);
        e.setRaceMode(RaceMode::TimeTrial); // an empty road: the only traffic is the car placed here
        PlayerCar& p = e.getPlayerMutable();
        p.thirdPersonView = false;
        p.worldZ = 20000.0;
        p.x = 0.25;
        p.speed = 120.0;
        RasterRenderer r;

        for (const auto& sz : sizes) {
            const int w = sz[0], h = sz[1];
            const QString suffix = (w == 1280) ? QString() : QString("_%1x%2").arg(w).arg(h);
            for (bool left : {true, false}) {
                const char* side = left ? "left" : "right";
                const QImage base = frame(r, e, w, h, left, false, 0.0);
                QVector<Change> changes;
                for (int relZ : relZs) {
                    const QImage img = frame(r, e, w, h, left, true, relZ);
                    if (!shotDir.isEmpty())
                        img.save(QString("%1/side_window_%2_relZ_%3%4.png").arg(shotDir, side).arg(relZ).arg(suffix));
                    const Change c = measure(base, img, left, w, h);
                    changes.append(c);
                    const QString where = QString("%1 %2x%3 relZ %4: %5% changed, centroid %6")
                                              .arg(side).arg(w).arg(h).arg(relZ).arg(c.fraction * 100.0, 0, 'f', 2).arg(c.centroidX, 0, 'f', 1);
                    qInfo() << where.toUtf8().constData();
                    if (relZ >= -300 && relZ <= 1000) {
                        QVERIFY2(c.fraction >= 0.02, qPrintable(QString("too little visible: ") + where));
                    }
                    if (relZ == -900) {
                        QVERIFY2(c.fraction <= 0.001, qPrintable(QString("car behind the rear quarter is visible: ") + where));
                    }
                }
                // The car moves toward the front of the window as it draws level and pulls ahead.
                double previous = -1.0;
                for (int i = 0; i < relZs.size(); ++i) {
                    if (relZs[i] < -300 || relZs[i] > 1000) continue;
                    QVERIFY2(changes[i].centroidX > previous,
                             qPrintable(QString("%1 %2x%3: centroid does not advance at relZ %4 (%5 after %6)")
                                            .arg(side).arg(w).arg(h).arg(relZs[i]).arg(changes[i].centroidX).arg(previous)));
                    previous = changes[i].centroidX;
                }
            }
        }
    }
};

QTEST_MAIN(TstSideWindow)
#include "tst_side_window.moc"
