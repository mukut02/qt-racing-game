#include "RasterAssets.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QColor>
#include <QFont>
#include <QtMath>
#include <QRandomGenerator>

void RasterAssets::generateBackdrops() {
    m_backdrops[(int)THEME_SUNSET_COAST * 10 + (int)TIME_SUNSET] = createBackdropSunset();
    m_backdrops[(int)THEME_SUNSET_COAST * 10 + (int)TIME_DAY] = createBackdropDay();
    m_backdrops[(int)THEME_SUNSET_COAST * 10 + (int)TIME_NIGHT] = createBackdropNight();

    m_backdrops[(int)THEME_ALPINE_CLIMB * 10 + (int)TIME_SUNSET] = createBackdropAlpine(TIME_SUNSET);
    m_backdrops[(int)THEME_ALPINE_CLIMB * 10 + (int)TIME_DAY] = createBackdropAlpine(TIME_DAY);
    m_backdrops[(int)THEME_ALPINE_CLIMB * 10 + (int)TIME_NIGHT] = createBackdropAlpine(TIME_NIGHT);

    m_backdrops[(int)THEME_NEON_METROPOLIS * 10 + (int)TIME_NIGHT] = createBackdropNeon();
    m_backdrops[(int)THEME_NEON_METROPOLIS * 10 + (int)TIME_SUNSET] = createBackdropNeon();
    m_backdrops[(int)THEME_NEON_METROPOLIS * 10 + (int)TIME_DAY] = createBackdropDay();

    m_backdrops[(int)THEME_RED_ROCK * 10 + (int)TIME_SUNSET] = createBackdropRedRock(TIME_SUNSET);
    m_backdrops[(int)THEME_RED_ROCK * 10 + (int)TIME_DAY] = createBackdropRedRock(TIME_DAY);
    m_backdrops[(int)THEME_RED_ROCK * 10 + (int)TIME_NIGHT] = createBackdropRedRock(TIME_NIGHT);
}

QImage RasterAssets::createBackdropSunset() {
    const int W = 1920;
    const int H = 500;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient sky(0, 0, 0, H);
    sky.setColorAt(0.0, QColor(25, 20, 55));
    sky.setColorAt(0.35, QColor(90, 35, 80));
    sky.setColorAt(0.65, QColor(215, 75, 45));
    sky.setColorAt(0.85, QColor(245, 155, 55));
    sky.setColorAt(1.0, QColor(255, 210, 110));
    p.fillRect(0, 0, W, H, sky);

    QRadialGradient sun(W * 0.45, H * 0.78, 180);
    sun.setColorAt(0.0, QColor(255, 255, 220, 255));
    sun.setColorAt(0.3, QColor(255, 210, 80, 210));
    sun.setColorAt(0.7, QColor(245, 100, 40, 120));
    sun.setColorAt(1.0, QColor(215, 60, 40, 0));
    p.setBrush(sun);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(W * 0.45, H * 0.78), 160, 160);

    p.fillRect(0, H * 0.82, W, H * 0.18, QColor(40, 45, 75));
    // Phong Specular Ocean Glint Column (Multi-lobe Blinn-Phong water reflection)
    QLinearGradient waterReflect(W * 0.45 - 220, 0, W * 0.45 + 220, 0);
    waterReflect.setColorAt(0.0, QColor(245, 120, 50, 0));
    waterReflect.setColorAt(0.32, QColor(255, 165, 75, 140));
    waterReflect.setColorAt(0.50, QColor(255, 248, 200, 235));
    waterReflect.setColorAt(0.68, QColor(255, 165, 75, 140));
    waterReflect.setColorAt(1.0, QColor(245, 120, 50, 0));
    p.fillRect(W * 0.45 - 220, H * 0.82, 440, H * 0.18, waterReflect);

    // Individual Phong specular wave crests on the ocean surface
    p.setPen(Qt::NoPen);
    for (int wy = (int)(H * 0.83); wy < H - 4; wy += 6) {
        qreal t = (wy - H * 0.82) / (H * 0.18);
        qreal span = 45.0 + t * 140.0 + 18.0 * qSin(wy * 0.7);
        QLinearGradient waveSpec(W * 0.45 - span, wy, W * 0.45 + span, wy);
        waveSpec.setColorAt(0.0, QColor(255, 200, 110, 0));
        waveSpec.setColorAt(0.5, QColor(255, 255, 235, 210));
        waveSpec.setColorAt(1.0, QColor(255, 200, 110, 0));
        p.fillRect(QRectF(W * 0.45 - span, wy, span * 2.0, 2.5), waveSpec);
    }

    // Gouraud-Shaded Coastal Headland Ridge with Sunset Rim Specular
    QPainterPath ridge;
    ridge.moveTo(0, H * 0.84);
    for (int x = 0; x <= W; x += 80) {
        qreal h = H * 0.72 + 25.0 * qSin(x * 0.008) + 15.0 * qCos(x * 0.02);
        ridge.lineTo(x, h);
    }
    ridge.lineTo(W, H);
    ridge.lineTo(0, H);
    ridge.closeSubpath();
    QLinearGradient ridgeGouraud(0, H * 0.68, 0, H);
    ridgeGouraud.setColorAt(0.0, QColor(115, 58, 72));
    ridgeGouraud.setColorAt(0.35, QColor(58, 32, 62));
    ridgeGouraud.setColorAt(1.0, QColor(22, 14, 34));
    p.fillPath(ridge, ridgeGouraud);

    p.end();
    return img;
}

QImage RasterAssets::createBackdropDay() {
    const int W = 1920;
    const int H = 500;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient sky(0, 0, 0, H);
    sky.setColorAt(0.0, QColor(40, 120, 220));
    sky.setColorAt(0.55, QColor(110, 185, 250));
    sky.setColorAt(0.85, QColor(190, 225, 255));
    sky.setColorAt(1.0, QColor(230, 245, 255));
    p.fillRect(0, 0, W, H, sky);

    QRadialGradient sun(W * 0.7, H * 0.25, 130);
    sun.setColorAt(0.0, QColor(255, 255, 255, 255));
    sun.setColorAt(0.25, QColor(255, 245, 190, 220));
    sun.setColorAt(0.65, QColor(255, 220, 130, 90));
    sun.setColorAt(1.0, QColor(255, 200, 100, 0));
    p.setBrush(sun);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(W * 0.7, H * 0.25), 130, 130);

    auto drawCloud = [&](int cx, int cy, int cw) {
        // Volumetric Gouraud-shaded cumulus clouds (sunlit top crown, shadowed base)
        QLinearGradient cGrad(cx, cy - 22, cx, cy + 40);
        cGrad.setColorAt(0.0, QColor(255, 255, 255, 240));
        cGrad.setColorAt(0.65, QColor(235, 242, 252, 215));
        cGrad.setColorAt(1.0, QColor(185, 202, 225, 185));
        p.setBrush(cGrad);
        p.drawEllipse(cx, cy, cw, 40);
        p.drawEllipse(cx + 25, cy - 18, cw - 30, 48);
        p.drawEllipse(cx + 55, cy - 8, cw - 40, 42);
    };
    drawCloud(150, 90, 140);
    drawCloud(550, 130, 180);
    drawCloud(1050, 80, 160);
    drawCloud(1520, 120, 150);

    // Gouraud-interpolated rolling hills with directional sun slope shading
    QPainterPath hills;
    hills.moveTo(0, H * 0.85);
    for (int x = 0; x <= W; x += 100) {
        qreal h = H * 0.75 + 30.0 * qSin(x * 0.005) + 18.0 * qCos(x * 0.015);
        hills.lineTo(x, h);
    }
    hills.lineTo(W, H);
    hills.lineTo(0, H);
    hills.closeSubpath();
    QLinearGradient hillGouraud(W * 0.7, H * 0.68, W * 0.3, H);
    hillGouraud.setColorAt(0.0, QColor(118, 185, 96));
    hillGouraud.setColorAt(0.45, QColor(74, 142, 78));
    hillGouraud.setColorAt(1.0, QColor(42, 92, 54));
    p.fillPath(hills, hillGouraud);

    p.end();
    return img;
}

QImage RasterAssets::createBackdropNight() {
    const int W = 1920;
    const int H = 500;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient sky(0, 0, 0, H);
    sky.setColorAt(0.0, QColor(4, 6, 14));
    sky.setColorAt(0.65, QColor(10, 16, 28));
    sky.setColorAt(1.0, QColor(20, 28, 48));
    p.fillRect(0, 0, W, H, sky);

    p.setPen(Qt::white);
    for (int i = 0; i < 220; ++i) {
        int sx = (i * 127 + 43) % W;
        int sy = (i * 89 + 17) % (int)(H * 0.72);
        int brightness = (i % 3 == 0) ? 255 : ((i % 3 == 1) ? 180 : 120);
        p.setPen(QColor(brightness, brightness, brightness));
        p.drawPoint(sx, sy);
    }

    // Phong Lunar Halo & Crescent Moon
    QRadialGradient moonGlow(W * 0.35 + 25, H * 0.22 + 25, 95);
    moonGlow.setColorAt(0.0, QColor(220, 235, 255, 95));
    moonGlow.setColorAt(0.5, QColor(140, 175, 230, 35));
    moonGlow.setColorAt(1.0, QColor(20, 35, 70, 0));
    p.setBrush(moonGlow);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(W * 0.35 + 25, H * 0.22 + 25), 95, 95);

    p.setBrush(QColor(245, 245, 230));
    p.drawEllipse(W * 0.35, H * 0.22, 50, 50);
    p.setBrush(QColor(7, 11, 21));
    p.drawEllipse(W * 0.35 + 14, H * 0.22 - 4, 46, 46);

    QPainterPath ridge;
    ridge.moveTo(0, H * 0.82);
    for (int x = 0; x <= W; x += 90) {
        qreal h = H * 0.74 + 20.0 * qSin(x * 0.007);
        ridge.lineTo(x, h);
    }
    ridge.lineTo(W, H);
    ridge.lineTo(0, H);
    ridge.closeSubpath();
    QLinearGradient nightRidgeGrad(0, H * 0.72, 0, H);
    nightRidgeGrad.setColorAt(0.0, QColor(26, 38, 62));
    nightRidgeGrad.setColorAt(0.4, QColor(14, 20, 34));
    nightRidgeGrad.setColorAt(1.0, QColor(6, 9, 16));
    p.fillPath(ridge, nightRidgeGrad);

    p.end();
    return img;
}

QImage RasterAssets::createBackdropAlpine(TimeOfDay tod) {
    const int W = 1920;
    const int H = 500;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor skyTop, skyMid, skyBot, peakCol, snowCol;
    if (tod == TIME_NIGHT) {
        skyTop = QColor(6, 10, 22);
        skyMid = QColor(14, 22, 38);
        skyBot = QColor(25, 36, 56);
        peakCol = QColor(28, 38, 56);
        snowCol = QColor(135, 160, 195);
    } else if (tod == TIME_SUNSET) {
        skyTop = QColor(45, 35, 75);
        skyMid = QColor(160, 65, 80);
        skyBot = QColor(235, 140, 85);
        peakCol = QColor(115, 58, 76);
        snowCol = QColor(255, 195, 175);
    } else {
        skyTop = QColor(35, 75, 130);
        skyMid = QColor(95, 150, 205);
        skyBot = QColor(185, 215, 235);
        peakCol = QColor(85, 115, 148);
        snowCol = QColor(248, 252, 255);
    }

    QLinearGradient sky(0, 0, 0, H);
    sky.setColorAt(0.0, skyTop);
    sky.setColorAt(0.6, skyMid);
    sky.setColorAt(1.0, skyBot);
    p.fillRect(0, 0, W, H, sky);

    if (tod == TIME_NIGHT) {
        p.setPen(Qt::white);
        for (int i = 0; i < 160; ++i) {
            p.drawPoint((i * 137) % W, (i * 83) % (int)(H * 0.6));
        }
    }

    // Gouraud-Shaded Multi-Facet Alpine Massif
    QPolygonF snowPeaks;
    snowPeaks << QPointF(0, H * 0.75);
    snowPeaks << QPointF(180, H * 0.42) << QPointF(400, H * 0.7)
              << QPointF(750, H * 0.38) << QPointF(1100, H * 0.72)
              << QPointF(1450, H * 0.40) << QPointF(1800, H * 0.68)
              << QPointF(W, H * 0.72) << QPointF(W, H) << QPointF(0, H);
    QLinearGradient peakGouraud(0, H * 0.38, 0, H);
    peakGouraud.setColorAt(0.0, peakCol.lighter(135));
    peakGouraud.setColorAt(0.45, peakCol);
    peakGouraud.setColorAt(1.0, peakCol.darker(155));
    p.setBrush(peakGouraud);
    p.setPen(Qt::NoPen);
    p.drawPolygon(snowPeaks);

    // Dual-Facet Gouraud + Phong Specular Glacier Snow Caps
    auto drawSnowCap = [&](qreal px, qreal py) {
        // Sunlit left facet (Gouraud + Phong ice glint)
        QPolygonF capLit;
        capLit << QPointF(px, py) << QPointF(px + 6, py + 62) << QPointF(px - 52, py + 58);
        QLinearGradient litG(px - 25, py, px, py + 62);
        litG.setColorAt(0.0, QColor(255, 255, 255));
        litG.setColorAt(0.5, snowCol.lighter(115));
        litG.setColorAt(1.0, snowCol);
        p.setBrush(litG);
        p.drawPolygon(capLit);

        // Shadowed right facet (Gouraud ambient-diffuse transition)
        QPolygonF capShad;
        capShad << QPointF(px, py) << QPointF(px + 54, py + 58) << QPointF(px + 6, py + 62);
        QLinearGradient shadG(px, py, px + 50, py + 60);
        shadG.setColorAt(0.0, snowCol);
        shadG.setColorAt(1.0, snowCol.darker(145));
        p.setBrush(shadG);
        p.drawPolygon(capShad);
    };
    drawSnowCap(180, H * 0.42);
    drawSnowCap(750, H * 0.38);
    drawSnowCap(1450, H * 0.40);

    p.end();
    return img;
}

QImage RasterAssets::createBackdropNeon() {
    const int W = 1920;
    const int H = 500;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient sky(0, 0, 0, H);
    sky.setColorAt(0.0, QColor(8, 8, 16));
    sky.setColorAt(0.5, QColor(16, 12, 28));
    sky.setColorAt(0.85, QColor(36, 18, 52));
    sky.setColorAt(1.0, QColor(50, 22, 65));
    p.fillRect(0, 0, W, H, sky);

    for (int x = 0; x < W; x += 45) {
        int bWidth = 35 + (x * 17) % 30;
        int bHeight = 120 + (x * 37) % 220;
        int by = H - bHeight - 40;

        // 3D Beveled Skyscraper Facade with Gouraud Vertical Illumination & Phong Glass Specular Sheen
        QLinearGradient bldgGouraud(x, by, x + bWidth, by + bHeight);
        bldgGouraud.setColorAt(0.0, QColor(28, 34, 54));
        bldgGouraud.setColorAt(0.35, QColor(18, 22, 36));
        bldgGouraud.setColorAt(1.0, QColor(8, 10, 18));
        p.fillRect(x, by, bWidth, bHeight + 40, bldgGouraud);

        // Phong specular glass curtain-wall reflection strip on left bevel
        QLinearGradient specGlass(x, by, x, by + bHeight);
        specGlass.setColorAt(0.0, QColor(0, 230, 255, 95));
        specGlass.setColorAt(0.5, QColor(255, 60, 180, 45));
        specGlass.setColorAt(1.0, QColor(0, 0, 0, 0));
        p.fillRect(x + 2, by + 2, 4, bHeight, specGlass);

        if ((x / 45) % 3 == 0) {
            p.setPen(QColor(0, 220, 255, 180));
            p.drawLine(x, by, x + bWidth, by);
            p.drawLine(x + bWidth / 2, by, x + bWidth / 2, by - 25);
        } else if ((x / 45) % 3 == 1) {
            p.setPen(QColor(255, 40, 160, 180));
            p.drawLine(x, by, x + bWidth, by);
        }

        p.setPen(Qt::NoPen);
        for (int wy = by + 15; wy < H - 50; wy += 14) {
            for (int wx = x + 6; wx < x + bWidth - 6; wx += 8) {
                if ((wx * 13 + wy * 7) % 4 == 0) {
                    QColor winColor = ((wx + wy) % 5 == 0) ? QColor(0, 240, 255, 200) : QColor(255, 210, 120, 160);
                    p.fillRect(wx, wy, 4, 6, winColor);
                }
            }
        }
    }

    QLinearGradient haze(0, H - 100, 0, H);
    haze.setColorAt(0.0, QColor(255, 30, 150, 0));
    haze.setColorAt(1.0, QColor(255, 30, 150, 70));
    p.fillRect(0, H - 100, W, 100, haze);

    p.end();
    return img;
}

QImage RasterAssets::createBackdropRedRock(TimeOfDay tod) {
    const int W = 1920;
    const int H = 500;
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor skyTop, skyMid, skyBot, rockTop, rockBot;
    if (tod == TIME_NIGHT) {
        skyTop = QColor(8, 8, 18);
        skyMid = QColor(18, 14, 28);
        skyBot = QColor(35, 20, 36);
        rockTop = QColor(48, 22, 18);
        rockBot = QColor(22, 10, 8);
    } else if (tod == TIME_DAY) {
        skyTop = QColor(30, 95, 185);
        skyMid = QColor(105, 170, 235);
        skyBot = QColor(200, 220, 245);
        rockTop = QColor(180, 80, 50);
        rockBot = QColor(110, 45, 30);
    } else {
        skyTop = QColor(30, 25, 45);
        skyMid = QColor(115, 65, 50);
        skyBot = QColor(240, 165, 80);
        rockTop = QColor(140, 55, 35);
        rockBot = QColor(65, 25, 18);
    }

    QLinearGradient sky(0, 0, 0, H);
    sky.setColorAt(0.0, skyTop);
    sky.setColorAt(0.5, skyMid);
    sky.setColorAt(1.0, skyBot);
    p.fillRect(0, 0, W, H, sky);

    if (tod == TIME_NIGHT) {
        p.setPen(Qt::white);
        for (int i = 0; i < 180; ++i) {
            p.drawPoint((i * 113) % W, (i * 71) % (int)(H * 0.65));
        }
    }

    QPainterPath canyon;
    canyon.moveTo(0, H * 0.75);
    canyon.lineTo(120, H * 0.75);
    canyon.lineTo(160, H * 0.45);
    canyon.lineTo(440, H * 0.45);
    canyon.lineTo(480, H * 0.72);
    canyon.lineTo(700, H * 0.72);
    canyon.lineTo(740, H * 0.40);
    canyon.lineTo(1050, H * 0.40);
    canyon.lineTo(1090, H * 0.70);
    canyon.lineTo(1350, H * 0.70);
    canyon.lineTo(1390, H * 0.48);
    canyon.lineTo(1700, H * 0.48);
    canyon.lineTo(1750, H * 0.75);
    canyon.lineTo(W, H * 0.75);
    canyon.lineTo(W, H);
    canyon.lineTo(0, H);
    canyon.closeSubpath();

    QLinearGradient rockGrad(0, H * 0.4, 0, H);
    rockGrad.setColorAt(0.0, rockTop);
    rockGrad.setColorAt(1.0, rockBot);
    p.fillPath(canyon, rockGrad);

    p.end();
    return img;
}
