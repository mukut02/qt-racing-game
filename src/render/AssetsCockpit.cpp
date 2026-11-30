#include "RasterAssets.h"
#include "FxRandom.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QColor>
#include <QFont>
#include <QtMath>
#include <QRandomGenerator>

void RasterAssets::generateCockpitAssets() {
    const int W = 1280;
    const int H = 720;
    m_dashboard = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_dashboard.fill(Qt::transparent);

    QPainter p(&m_dashboard);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Windshield top tint gradient
    QLinearGradient topTint(0, 0, 0, 120);
    topTint.setColorAt(0.0, QColor(10, 18, 30, 170));
    topTint.setColorAt(0.6, QColor(10, 18, 30, 60));
    topTint.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.fillRect(0, 0, W, 120, topTint);

    // Left A-Pillar (slanted sports car pillar framing windshield and side window)
    QPolygon leftPillar;
    leftPillar << QPoint(140, 0) << QPoint(195, 0) << QPoint(270, 480) << QPoint(205, 560) << QPoint(155, 480);
    QLinearGradient leftPillarGrad(140, 0, 260, 480);
    leftPillarGrad.setColorAt(0.0, QColor(22, 24, 28));
    leftPillarGrad.setColorAt(0.5, QColor(36, 40, 48));
    leftPillarGrad.setColorAt(0.85, QColor(48, 54, 64));
    leftPillarGrad.setColorAt(1.0, QColor(18, 20, 24));
    p.setBrush(leftPillarGrad);
    p.setPen(QColor(10, 10, 12));
    p.drawPolygon(leftPillar);

    // Left Door Sill & Quarter Window Frame (forming spacious driver's side window)
    QPolygon leftDoorSill;
    leftDoorSill << QPoint(0, 465) << QPoint(185, 485) << QPoint(205, 560) << QPoint(0, 560);
    p.setBrush(QColor(24, 27, 32));
    p.drawPolygon(leftDoorSill);
    p.fillRect(0, 0, 150, 34, QColor(18, 20, 24));

    // Right A-Pillar (framing windshield and passenger side window)
    QPolygon rightPillar;
    rightPillar << QPoint(W - 195, 0) << QPoint(W - 140, 0) << QPoint(W - 155, 480) << QPoint(W - 205, 560) << QPoint(W - 270, 480);
    QLinearGradient rightPillarGrad(W - 140, 0, W - 260, 480);
    rightPillarGrad.setColorAt(0.0, QColor(22, 24, 28));
    rightPillarGrad.setColorAt(0.5, QColor(36, 40, 48));
    rightPillarGrad.setColorAt(0.85, QColor(48, 54, 64));
    rightPillarGrad.setColorAt(1.0, QColor(18, 20, 24));
    p.setBrush(rightPillarGrad);
    p.setPen(QColor(10, 10, 12));
    p.drawPolygon(rightPillar);

    // Right Door Sill & Quarter Window Frame
    QPolygon rightDoorSill;
    rightDoorSill << QPoint(W - 185, 485) << QPoint(W, 465) << QPoint(W, 560) << QPoint(W - 205, 560);
    p.setBrush(QColor(24, 27, 32));
    p.drawPolygon(rightDoorSill);
    p.fillRect(W - 150, 0, 150, 34, QColor(18, 20, 24));

    // Roof center liner
    QLinearGradient roofGrad(0, 0, 0, 45);
    roofGrad.setColorAt(0.0, QColor(15, 16, 18));
    roofGrad.setColorAt(1.0, QColor(26, 28, 33));
    p.fillRect(110, 0, W - 220, 42, roofGrad);

    // Dashboard main leather body
    // Sculpted Supercar Front Hood / Bonnet visible outside lower windshield (Liquid Gunmetal Metallic)
    {
        QPainterPath hoodPath;
        hoodPath.moveTo(235, 478);
        hoodPath.cubicTo(360, 442, 520, 434, 650, 436);
        hoodPath.cubicTo(780, 438, 920, 448, 1045, 476);
        hoodPath.lineTo(1065, 510);
        hoodPath.lineTo(220, 510);
        hoodPath.closeSubpath();

        QLinearGradient hoodGrad(640, 432, 640, 500);
        hoodGrad.setColorAt(0.0, QColor(74, 82, 94));
        hoodGrad.setColorAt(0.35, QColor(48, 54, 64));
        hoodGrad.setColorAt(0.75, QColor(28, 32, 38));
        hoodGrad.setColorAt(1.0, QColor(16, 18, 22));
        p.setBrush(hoodGrad);
        p.setPen(QPen(QColor(95, 105, 120), 1.5));
        p.drawPath(hoodPath);

        // Specular sky reflection across center power-bulge & twin aero hood creases
        p.setPen(QPen(QColor(185, 200, 220, 140), 2.0));
        p.drawLine(455, 444, 385, 474);
        p.drawLine(825, 446, 895, 474);
        p.setPen(QPen(QColor(14, 16, 20, 190), 1.5));
        p.drawLine(458, 445, 388, 475);
        p.drawLine(822, 447, 892, 475);

        // Twin recessed carbon-fiber hood heat-extractor vents
        p.setBrush(QColor(16, 18, 22));
        p.setPen(QPen(QColor(62, 68, 78), 1));
        QPolygon leftVent, rightVent;
        leftVent << QPoint(470, 448) << QPoint(535, 446) << QPoint(525, 458) << QPoint(458, 460);
        rightVent << QPoint(745, 446) << QPoint(810, 448) << QPoint(822, 460) << QPoint(755, 458);
        p.drawPolygon(leftVent);
        p.drawPolygon(rightVent);
    }

    const int dashY = 460;
    QPainterPath dashPath;
    dashPath.moveTo(0, dashY + 40);
    dashPath.cubicTo(120, dashY + 30, 200, dashY - 45, 420, dashY - 45);
    dashPath.cubicTo(560, dashY - 45, 620, dashY + 15, 750, dashY + 20);
    dashPath.cubicTo(850, dashY + 22, 1050, dashY + 25, W, dashY + 35);
    dashPath.lineTo(W, H);
    dashPath.lineTo(0, H);
    dashPath.closeSubpath();

    QLinearGradient dashGrad(0, dashY - 45, 0, H);
    dashGrad.setColorAt(0.0, QColor(32, 36, 42));
    dashGrad.setColorAt(0.2, QColor(24, 27, 32));
    dashGrad.setColorAt(0.5, QColor(16, 18, 22));
    dashGrad.setColorAt(1.0, QColor(10, 11, 14));
    p.setBrush(dashGrad);
    p.setPen(QColor(48, 52, 60));
    p.drawPath(dashPath);

    // Lower dashboard: two-tone leather band
    {
        QPainterPath lowerTrim;
        lowerTrim.moveTo(0, dashY + 94);
        lowerTrim.cubicTo(150, dashY + 84, 520, dashY + 74, 615, dashY + 78);
        lowerTrim.lineTo(970, dashY + 78);
        lowerTrim.cubicTo(1080, dashY + 78, 1180, dashY + 82, W, dashY + 90);
        lowerTrim.lineTo(W, H);
        lowerTrim.lineTo(0, H);
        lowerTrim.closeSubpath();

        QLinearGradient trimGrad(0, dashY + 74, 0, H);
        trimGrad.setColorAt(0.0, QColor(74, 52, 38));
        trimGrad.setColorAt(0.14, QColor(56, 39, 28));
        trimGrad.setColorAt(0.45, QColor(34, 24, 18));
        trimGrad.setColorAt(1.0, QColor(16, 12, 10));
        p.setBrush(trimGrad);
        p.setPen(QPen(QColor(150, 118, 84, 190), 1.5));
        p.drawPath(lowerTrim);

        // Brushed Satin Champagne-Titanium Trim Spear across dashboard
        QLinearGradient spearGrad(0, dashY + 74, W, dashY + 84);
        spearGrad.setColorAt(0.0, QColor(125, 120, 110));
        spearGrad.setColorAt(0.5, QColor(190, 182, 166));
        spearGrad.setColorAt(1.0, QColor(115, 110, 100));
        p.setPen(QPen(QBrush(spearGrad), 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(972, dashY + 78, W - 12, dashY + 86);
        p.drawLine(12, dashY + 92, 165, dashY + 84);
    }

    // Recessed Dark Forged-Carbon Instrument Binnacle Well
    {
        QPainterPath binnacleWell;
        binnacleWell.moveTo(155, dashY + 42);
        binnacleWell.cubicTo(205, dashY - 34, 395, dashY - 34, 540, dashY + 25);
        binnacleWell.lineTo(540, dashY + 195);
        binnacleWell.lineTo(155, dashY + 195);
        binnacleWell.closeSubpath();
        QLinearGradient wellGrad(350, dashY - 30, 350, dashY + 195);
        wellGrad.setColorAt(0.0, QColor(11, 12, 15));
        wellGrad.setColorAt(0.5, QColor(18, 20, 24));
        wellGrad.setColorAt(1.0, QColor(9, 10, 12));
        p.setBrush(wellGrad);
        p.setPen(QPen(QColor(68, 72, 82), 1.5));
        p.drawPath(binnacleWell);
    }

    p.setPen(QPen(QColor(225, 178, 98, 210), 2, Qt::DashLine));
    QPainterPath stitchPath;
    stitchPath.moveTo(160, dashY + 18);
    stitchPath.cubicTo(220, dashY - 38, 380, dashY - 38, 480, dashY - 30);
    p.drawPath(stitchPath);

    QRect centerConsoleRect(615, dashY + 30, 355, 225);
    QLinearGradient carbonGrad(centerConsoleRect.topLeft(), centerConsoleRect.bottomRight());
    carbonGrad.setColorAt(0.0, QColor(30, 32, 36));
    carbonGrad.setColorAt(0.5, QColor(20, 22, 25));
    carbonGrad.setColorAt(1.0, QColor(35, 38, 42));
    p.setBrush(carbonGrad);
    p.setPen(QPen(QColor(60, 65, 75), 2));
    p.drawRoundedRect(centerConsoleRect, 10, 10);

    QRect screenRect(630, dashY + 45, 325, 170);
    p.setBrush(QColor(12, 16, 22));
    p.setPen(QPen(QColor(42, 48, 58), 2));
    p.drawRoundedRect(screenRect, 6, 6);

    auto drawAirVent = [&](int vx, int vy, int vw, int vh) {
        p.setBrush(QColor(18, 20, 24));
        p.setPen(QPen(QColor(80, 85, 95), 2));
        p.drawRoundedRect(vx, vy, vw, vh, 4, 4);
        p.setPen(QColor(45, 50, 58));
        for (int i = vy + 6; i < vy + vh - 4; i += 6) {
            p.drawLine(vx + 4, i, vx + vw - 4, i);
        }
    };
    drawAirVent(160, dashY + 50, 70, 45);
    drawAirVent(550, dashY + 50, 55, 45);
    drawAirVent(980, dashY + 55, 75, 45);

    // Sculpted 3D Instrument Binnacle Cowl & Warm Champagne-Amber Ambient Interior Light Pipe
    {
        QPainterPath cowlRim;
        cowlRim.moveTo(152, dashY + 22);
        cowlRim.cubicTo(215, dashY - 42, 390, dashY - 42, 505, dashY - 26);
        p.setPen(QPen(QColor(115, 110, 102, 190), 3.5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(cowlRim);

        // Warm Champagne-Gold / Ice-Amber Ambient LED light pipe across passenger fascia
        p.setPen(QPen(QColor(245, 185, 85, 70), 5.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(982, dashY + 42, W - 18, dashY + 48);
        p.setPen(QPen(QColor(255, 228, 170, 215), 1.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(982, dashY + 42, W - 18, dashY + 48);

        // Brushed Titanium & Satin Amber "ENGINE START/STOP" Push Button on Console Left Bezel
        QPointF startBtn(576, dashY + 132);
        p.setBrush(QColor(32, 35, 40));
        p.setPen(QPen(QColor(175, 168, 155), 2));
        p.drawEllipse(startBtn, 18, 18);
        QRadialGradient btnGrad(startBtn.x() - 3, startBtn.y() - 4, 15);
        btnGrad.setColorAt(0.0, QColor(78, 82, 92));
        btnGrad.setColorAt(0.7, QColor(38, 40, 46));
        btnGrad.setColorAt(1.0, QColor(20, 22, 26));
        p.setBrush(btnGrad);
        p.setPen(QPen(QColor(235, 182, 88), 1.5));
        p.drawEllipse(startBtn, 13, 13);
        p.setFont(QFont("Arial", 4, QFont::Bold));
        p.setPen(QColor(255, 225, 160));
        p.drawText(QRectF(startBtn.x() - 13, startBtn.y() - 7, 26, 14), Qt::AlignCenter, "START\nENGINE");

        // Knurled Titanium "DRIVE MODE" Rotary Selector below Start Button
        QPointF modeDial(576, dashY + 182);
        p.setBrush(QColor(22, 24, 28));
        p.setPen(QPen(QColor(180, 172, 158, 210), 1.8));
        p.drawEllipse(modeDial, 15, 15);
        p.setBrush(QColor(54, 58, 66));
        p.drawEllipse(modeDial, 9, 9);
        p.setPen(QPen(QColor(245, 188, 80), 2));
        p.drawLine(modeDial, QPointF(modeDial.x() + 7, modeDial.y() - 7));
    }

    p.end();

    // Procedural leather micro-noise
    for (int y = dashY - 40; y < H; ++y) {
        QRgb* scanLine = (QRgb*)m_dashboard.scanLine(y);
        for (int x = 0; x < W; ++x) {
            QRgb pixel = scanLine[x];
            if (qAlpha(pixel) > 200) {
                int noise = (assetRng().generate() % 9) - 4;
                int r = qBound(0, qRed(pixel) + noise, 255);
                int g = qBound(0, qGreen(pixel) + noise, 255);
                int b = qBound(0, qBlue(pixel) + noise, 255);
                scanLine[x] = qRgba(r, g, b, qAlpha(pixel));
            }
        }
    }

    // Rearview mirror frame
    const int mw = 320;
    const int mh = 90;
    m_mirrorFrame = QImage(mw, mh, QImage::Format_ARGB32_Premultiplied);
    m_mirrorFrame.fill(Qt::transparent);
    QPainter mp(&m_mirrorFrame);
    mp.setRenderHint(QPainter::Antialiasing, true);

    mp.setBrush(QColor(25, 28, 32));
    mp.setPen(Qt::NoPen);
    mp.drawRect(mw / 2 - 10, 0, 20, 20);

    QLinearGradient mGrad(0, 15, 0, mh);
    mGrad.setColorAt(0.0, QColor(45, 50, 58));
    mGrad.setColorAt(0.5, QColor(25, 28, 32));
    mGrad.setColorAt(1.0, QColor(15, 16, 18));
    mp.setBrush(mGrad);
    mp.setPen(QPen(QColor(80, 85, 95), 2));
    mp.drawRoundedRect(6, 16, mw - 12, mh - 22, 16, 16);

    mp.setPen(QPen(QColor(10, 12, 14), 2));
    mp.drawRoundedRect(10, 20, mw - 20, mh - 30, 12, 12);
    mp.end();
}

void RasterAssets::generateSideMirrors() {
    const int mw = 140;
    const int mh = 95;

    // Left Exterior Side Mirror
    m_sideMirrorLeft = QImage(mw, mh, QImage::Format_ARGB32_Premultiplied);
    m_sideMirrorLeft.fill(Qt::transparent);
    {
        QPainter p(&m_sideMirrorLeft);
        p.setRenderHint(QPainter::Antialiasing, true);

        p.setBrush(QColor(25, 28, 32));
        p.setPen(QPen(QColor(15, 16, 18), 1));
        QPolygon stalk;
        stalk << QPoint(mw - 15, 55) << QPoint(mw, 58) << QPoint(mw, 75) << QPoint(mw - 25, 70);
        p.drawPolygon(stalk);

        QLinearGradient shellGrad(0, 0, mw, mh);
        shellGrad.setColorAt(0.0, QColor(55, 60, 70));
        shellGrad.setColorAt(0.5, QColor(28, 30, 35));
        shellGrad.setColorAt(1.0, QColor(15, 16, 18));
        p.setBrush(shellGrad);
        p.setPen(QPen(QColor(70, 75, 85), 2));
        p.drawRoundedRect(4, 8, mw - 24, mh - 16, 14, 14);

        p.setPen(QPen(QColor(10, 12, 15), 2));
        p.drawRoundedRect(8, 12, mw - 32, mh - 24, 10, 10);
    }

    // Right Exterior Side Mirror
    m_sideMirrorRight = QImage(mw, mh, QImage::Format_ARGB32_Premultiplied);
    m_sideMirrorRight.fill(Qt::transparent);
    {
        QPainter p(&m_sideMirrorRight);
        p.setRenderHint(QPainter::Antialiasing, true);

        p.setBrush(QColor(25, 28, 32));
        p.setPen(QPen(QColor(15, 16, 18), 1));
        QPolygon stalk;
        stalk << QPoint(0, 58) << QPoint(15, 55) << QPoint(25, 70) << QPoint(0, 75);
        p.drawPolygon(stalk);

        QLinearGradient shellGrad(mw, 0, 0, mh);
        shellGrad.setColorAt(0.0, QColor(55, 60, 70));
        shellGrad.setColorAt(0.5, QColor(28, 30, 35));
        shellGrad.setColorAt(1.0, QColor(15, 16, 18));
        p.setBrush(shellGrad);
        p.setPen(QPen(QColor(70, 75, 85), 2));
        p.drawRoundedRect(20, 8, mw - 24, mh - 16, 14, 14);

        p.setPen(QPen(QColor(10, 12, 15), 2));
        p.drawRoundedRect(24, 12, mw - 32, mh - 24, 10, 10);
    }
}

void RasterAssets::generateSideGlass() {
    const int W = 1280;
    const int H = 720;
    m_sideGlassOverlay = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_sideGlassOverlay.fill(Qt::transparent);

    QPainter p(&m_sideGlassOverlay);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Left quarter window glass (ultra-clear tempered automotive tint)
    QPolygon leftGlass;
    leftGlass << QPoint(0, 34) << QPoint(140, 34) << QPoint(185, 480) << QPoint(0, 465);
    p.setBrush(QColor(25, 45, 75, 20));
    p.setPen(Qt::NoPen);
    p.drawPolygon(leftGlass);

    QLinearGradient leftGlare(0, 90, 140, 320);
    leftGlare.setColorAt(0.0, QColor(255, 255, 255, 0));
    leftGlare.setColorAt(0.5, QColor(255, 255, 255, 22));
    leftGlare.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setBrush(leftGlare);
    QPolygon leftStreak;
    leftStreak << QPoint(20, 60) << QPoint(50, 60) << QPoint(115, 400) << QPoint(85, 400);
    p.drawPolygon(leftStreak);

    // Right quarter window glass
    QPolygon rightGlass;
    rightGlass << QPoint(W - 140, 34) << QPoint(W, 34) << QPoint(W, 465) << QPoint(W - 185, 480);
    p.setBrush(QColor(25, 45, 75, 20));
    p.drawPolygon(rightGlass);

    QLinearGradient rightGlare(W, 90, W - 140, 320);
    rightGlare.setColorAt(0.0, QColor(255, 255, 255, 0));
    rightGlare.setColorAt(0.5, QColor(255, 255, 255, 22));
    rightGlare.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setBrush(rightGlare);
    QPolygon rightStreak;
    rightStreak << QPoint(W - 50, 60) << QPoint(W - 20, 60) << QPoint(W - 85, 400) << QPoint(W - 115, 400);
    p.drawPolygon(rightStreak);

    p.end();
}

void RasterAssets::generateSidePOVs() {
    const int W = 1280;
    const int H = 720;

    // 1. LEFT SIDE POV (Looking 75 degrees out driver's side window)
    m_leftCockpitPOV = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_leftCockpitPOV.fill(Qt::transparent);
    {
        QPainter p(&m_leftCockpitPOV);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Driver door sill, armrest & interior panel (lowered for panoramic window view)
        QPolygon doorSill;
        doorSill << QPoint(0, 480) << QPoint(W * 0.72, 515) << QPoint(W * 0.88, 550) << QPoint(W, 580) << QPoint(W, H) << QPoint(0, H);
        QLinearGradient dGrad(0, 480, 0, H);
        dGrad.setColorAt(0.0, QColor(36, 40, 48));
        dGrad.setColorAt(0.3, QColor(26, 29, 35));
        dGrad.setColorAt(0.7, QColor(18, 20, 24));
        dGrad.setColorAt(1.0, QColor(10, 11, 14));
        p.setBrush(dGrad);
        p.setPen(QColor(50, 55, 65));
        p.drawPolygon(doorSill);

        // Red leather accent stitching along the door armrest
        p.setPen(QPen(QColor(225, 178, 98, 210), 2, Qt::DashLine));
        p.drawLine(10, 495, (int)(W * 0.70), 530);

        // Carbon fiber trim inlay
        QRect carbonTrim(60, 520, 360, 22);
        p.fillRect(carbonTrim, QColor(30, 33, 38));
        p.setPen(QColor(60, 65, 75));
        p.drawRect(carbonTrim);

        // Brushed metal interior door pull handle
        p.setBrush(QColor(165, 172, 185));
        p.setPen(QPen(QColor(60, 65, 75), 1));
        p.drawRoundedRect(W * 0.38, 518, 90, 24, 6, 6);

        // Power window switch cluster with illuminated cyan LEDs
        p.setBrush(QColor(18, 20, 24));
        p.drawRoundedRect(W * 0.54, 532, 95, 30, 4, 4);
        p.setBrush(QColor(0, 210, 255));
        p.setPen(Qt::NoPen);
        p.drawRect(W * 0.54 + 10, 540, 12, 14);
        p.drawRect(W * 0.54 + 30, 540, 12, 14);
        p.drawRect(W * 0.54 + 52, 540, 12, 14);
        p.drawRect(W * 0.54 + 72, 540, 12, 14);

        // Slim B-Pillar on the left edge (rear of the window)
        QLinearGradient bPillarGrad(0, 0, 55, 0);
        bPillarGrad.setColorAt(0.0, QColor(14, 16, 20));
        bPillarGrad.setColorAt(1.0, QColor(28, 32, 38));
        p.fillRect(0, 0, 55, 480, bPillarGrad);

        // Roof rail at top with sun visor contour
        QLinearGradient roofGrad(0, 0, 0, 32);
        roofGrad.setColorAt(0.0, QColor(12, 14, 16));
        roofGrad.setColorAt(1.0, QColor(26, 29, 34));
        p.fillRect(0, 0, W, 32, roofGrad);
        p.setBrush(QColor(32, 36, 44));
        p.drawRoundedRect(180, 6, 280, 20, 4, 4);

        // Forward A-Pillar (slender sports rake)
        QPolygon apillar;
        apillar << QPoint(W * 0.78, 0) << QPoint(W * 0.86, 0) << QPoint(W, 460) << QPoint(W * 0.90, 520);
        QLinearGradient aGrad(W * 0.78, 0, W, 460);
        aGrad.setColorAt(0.0, QColor(24, 27, 32));
        aGrad.setColorAt(0.6, QColor(36, 40, 48));
        aGrad.setColorAt(1.0, QColor(18, 20, 24));
        p.setBrush(aGrad);
        p.setPen(QColor(15, 17, 20));
        p.drawPolygon(apillar);

        // Left exterior side mirror clearly visible mounted outside the door
        p.drawImage(QRect(W * 0.65, 330, 160, 110), m_sideMirrorLeft);

        // Right side of view: Steering wheel rim & instrument cowl in perspective
        QPainterPath dashCowl;
        dashCowl.moveTo(W * 0.88, 440);
        dashCowl.cubicTo(W * 0.92, 380, W * 0.96, 380, W, 400);
        dashCowl.lineTo(W, H);
        dashCowl.lineTo(W * 0.88, H);
        dashCowl.closeSubpath();
        p.setBrush(QColor(22, 24, 28));
        p.setPen(QColor(45, 50, 60));
        p.drawPath(dashCowl);

        // Steering wheel rim arc visible on right edge
        p.setPen(QPen(QColor(35, 38, 44), 28));
        p.drawArc(W - 90, 400, 220, 220, 70 * 16, 140 * 16);
        p.setPen(QPen(QColor(238, 188, 78), 4));
        p.drawArc(W - 90, 400, 220, 220, 135 * 16, 12 * 16); // Center red stripe
    }

    // 2. RIGHT SIDE POV (Looking 75 degrees out passenger side window)
    m_rightCockpitPOV = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_rightCockpitPOV.fill(Qt::transparent);
    {
        QPainter p(&m_rightCockpitPOV);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Passenger door sill & lower interior (lowered for panoramic window view)
        QPolygon doorSill;
        doorSill << QPoint(0, 580) << QPoint(W * 0.12, 550) << QPoint(W * 0.28, 515) << QPoint(W, 480) << QPoint(W, H) << QPoint(0, H);
        QLinearGradient dGrad(0, 480, 0, H);
        dGrad.setColorAt(0.0, QColor(36, 40, 48));
        dGrad.setColorAt(0.3, QColor(26, 29, 35));
        dGrad.setColorAt(0.7, QColor(18, 20, 24));
        dGrad.setColorAt(1.0, QColor(10, 11, 14));
        p.setBrush(dGrad);
        p.setPen(QColor(50, 55, 65));
        p.drawPolygon(doorSill);

        // Red leather accent stitching along passenger door
        p.setPen(QPen(QColor(225, 178, 98, 210), 2, Qt::DashLine));
        p.drawLine((int)(W * 0.30), 530, W - 10, 495);

        // Passenger sports bucket seat on the left (ergonomic racing contour)
        QPainterPath seatPath;
        seatPath.moveTo(0, 650);
        seatPath.lineTo(190, 650);
        seatPath.cubicTo(210, 500, 180, 360, 150, 240);
        seatPath.cubicTo(140, 190, 60, 190, 0, 210);
        seatPath.closeSubpath();
        QLinearGradient seatGrad(0, 200, 200, 600);
        seatGrad.setColorAt(0.0, QColor(34, 37, 44));
        seatGrad.setColorAt(0.6, QColor(22, 24, 28));
        seatGrad.setColorAt(1.0, QColor(14, 15, 18));
        p.setBrush(seatGrad);
        p.setPen(QPen(QColor(55, 60, 70), 2));
        p.drawPath(seatPath);

        // Racing harness slot pass-throughs
        p.setBrush(QColor(12, 14, 16));
        p.setPen(QPen(QColor(210, 40, 40), 2));
        p.drawRoundedRect(35, 270, 75, 24, 6, 6);

        // Passenger A-pillar
        QPolygon apillar;
        apillar << QPoint(W * 0.14, 0) << QPoint(W * 0.22, 0) << QPoint(W * 0.10, 520) << QPoint(0, 460);
        QLinearGradient aGrad(W * 0.22, 0, 0, 460);
        aGrad.setColorAt(0.0, QColor(24, 27, 32));
        aGrad.setColorAt(0.6, QColor(36, 40, 48));
        aGrad.setColorAt(1.0, QColor(18, 20, 24));
        p.setBrush(aGrad);
        p.setPen(QColor(15, 17, 20));
        p.drawPolygon(apillar);

        // Slim B-pillar on right edge (rear of passenger window)
        QLinearGradient bPillarGrad(W - 55, 0, W, 0);
        bPillarGrad.setColorAt(0.0, QColor(28, 32, 38));
        bPillarGrad.setColorAt(1.0, QColor(14, 16, 20));
        p.fillRect(W - 55, 0, 55, 480, bPillarGrad);

        // Roof rail
        QLinearGradient roofGrad(0, 0, 0, 32);
        roofGrad.setColorAt(0.0, QColor(12, 14, 16));
        roofGrad.setColorAt(1.0, QColor(26, 29, 34));
        p.fillRect(0, 0, W, 32, roofGrad);
        p.setBrush(QColor(32, 36, 44));
        p.drawRoundedRect(W - 460, 6, 280, 20, 4, 4);

        // Right exterior mirror visible outside passenger window
        p.drawImage(QRect(W * 0.28, 330, 160, 110), m_sideMirrorRight);
    }
}

void RasterAssets::generateSteeringWheel() {
    const int S = 420;
    m_steeringWheel = QImage(S, S, QImage::Format_ARGB32_Premultiplied);
    m_steeringWheel.fill(Qt::transparent);

    QPainter p(&m_steeringWheel);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QPointF center(S / 2.0, S / 2.0);
    const qreal outerR = 195.0;
    const qreal innerR = 150.0;
    const qreal spokeW = 34.0;

    // Brushed Satin Champagne-Titanium Gearshift Paddles (- Downshift Left / + Upshift Right) behind spokes
    {
        QLinearGradient padGrad(0, center.y() - 95, 0, center.y() + 25);
        padGrad.setColorAt(0.0, QColor(195, 188, 172));
        padGrad.setColorAt(0.5, QColor(128, 122, 112));
        padGrad.setColorAt(1.0, QColor(68, 65, 60));
        p.setBrush(padGrad);
        p.setPen(QPen(QColor(225, 218, 202), 1.5));

        QPolygonF leftPaddle, rightPaddle;
        leftPaddle << QPointF(center.x() - 138, center.y() - 88)
                   << QPointF(center.x() - 112, center.y() - 98)
                   << QPointF(center.x() - 98, center.y() + 18)
                   << QPointF(center.x() - 132, center.y() + 8);
        rightPaddle << QPointF(center.x() + 138, center.y() - 88)
                    << QPointF(center.x() + 112, center.y() - 98)
                    << QPointF(center.x() + 98, center.y() + 18)
                    << QPointF(center.x() + 132, center.y() + 8);
        p.drawPolygon(leftPaddle);
        p.drawPolygon(rightPaddle);

        p.setFont(QFont("Arial", 13, QFont::Bold));
        p.setPen(QColor(245, 192, 85));
        p.drawText(QRectF(center.x() - 136, center.y() - 78, 28, 28), Qt::AlignCenter, "-");
        p.drawText(QRectF(center.x() + 108, center.y() - 78, 28, 28), Qt::AlignCenter, "+");
    }

    QPainterPath rimPath;
    rimPath.addEllipse(center, outerR, outerR);
    QPainterPath innerHole;
    innerHole.addEllipse(center, innerR, innerR);
    rimPath = rimPath.subtracted(innerHole);

    QRadialGradient rimGrad(center.x() - 40, center.y() - 60, outerR + 20);
    rimGrad.setColorAt(0.0, QColor(58, 62, 70));
    rimGrad.setColorAt(0.5, QColor(28, 30, 35));
    rimGrad.setColorAt(0.85, QColor(18, 20, 24));
    rimGrad.setColorAt(1.0, QColor(12, 13, 16));

    p.setBrush(rimGrad);
    p.setPen(QPen(QColor(15, 16, 18), 2));
    p.drawPath(rimPath);

    // Two-Tone Warm Espresso / Saddle-Tan Nappa Leather Side Grips (9 o'clock & 3 o'clock)
    {
        auto drawLeatherGripArc = [&](qreal startDeg, qreal spanDeg) {
            QPainterPath grip;
            grip.arcMoveTo(center.x() - outerR, center.y() - outerR, outerR * 2, outerR * 2, startDeg);
            grip.arcTo(center.x() - outerR, center.y() - outerR, outerR * 2, outerR * 2, startDeg, spanDeg);
            qreal endRad = qDegreesToRadians(startDeg + spanDeg);
            grip.lineTo(center.x() + innerR * qCos(endRad), center.y() - innerR * qSin(endRad));
            grip.arcTo(center.x() - innerR, center.y() - innerR, innerR * 2, innerR * 2, startDeg + spanDeg, -spanDeg);
            grip.closeSubpath();

            QRadialGradient leatherGrad(center.x() - 30, center.y() - 40, outerR);
            leatherGrad.setColorAt(0.0, QColor(96, 66, 46));
            leatherGrad.setColorAt(0.55, QColor(68, 46, 32));
            leatherGrad.setColorAt(0.88, QColor(44, 30, 22));
            leatherGrad.setColorAt(1.0, QColor(28, 19, 14));
            p.setBrush(leatherGrad);
            p.setPen(QPen(QColor(175, 145, 105, 160), 1.5));
            p.drawPath(grip);
        };
        drawLeatherGripArc(-46.0, 92.0); // Right grip (3 o'clock)
        drawLeatherGripArc(134.0, 92.0); // Left grip (9 o'clock)

        // Upper carbon-fiber rim gloss clearcoat highlight arc & 5-LED shift-light array
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(180, 192, 210, 85), 3.0, Qt::SolidLine, Qt::RoundCap));
        qreal midR = (outerR + innerR) * 0.5 + 8.0;
        p.drawArc(QRectF(center.x() - midR, center.y() - midR, midR * 2, midR * 2), 52 * 16, 76 * 16);

        // Recessed 5-LED shift-light array on top carbon rim
        for (int i = -2; i <= 2; ++i) {
            if (i == 0) {
                continue; // Leave 12-o'clock center for gold stripe
            }
            qreal ang = qDegreesToRadians(90.0 - i * 7.5);
            qreal lr = (outerR + innerR) * 0.5;
            QPointF lp(center.x() + lr * qCos(ang), center.y() - lr * qSin(ang));
            p.setBrush(qAbs(i) == 1 ? QColor(45, 225, 130) : QColor(245, 185, 55));
            p.setPen(QPen(QColor(20, 22, 26), 1));
            p.drawEllipse(lp, 3.5, 3.5);
        }
    }

    p.setPen(QColor(10, 12, 15, 140));
    for (int angleDeg = -50; angleDeg <= 50; angleDeg += 8) {
        qreal radL = qDegreesToRadians((qreal)(180 + angleDeg));
        qreal radR = qDegreesToRadians((qreal)angleDeg);
        for (qreal r = innerR + 8; r <= outerR - 8; r += 7) {
            p.drawPoint(QPointF(center.x() + r * qCos(radL), center.y() + r * qSin(radL)));
            p.drawPoint(QPointF(center.x() + r * qCos(radR), center.y() + r * qSin(radR)));
        }
    }

    QPainterPath redStripe;
    redStripe.arcMoveTo(center.x() - outerR, center.y() - outerR, outerR * 2, outerR * 2, 85);
    redStripe.arcTo(center.x() - outerR, center.y() - outerR, outerR * 2, outerR * 2, 85, 10);
    redStripe.lineTo(center.x() + innerR * qCos(qDegreesToRadians(95.0)), center.y() - innerR * qSin(qDegreesToRadians(95.0)));
    redStripe.arcTo(center.x() - innerR, center.y() - innerR, innerR * 2, innerR * 2, 95, -10);
    redStripe.closeSubpath();
    p.setBrush(QColor(238, 188, 78));
    p.setPen(Qt::NoPen);
    p.drawPath(redStripe);

    QLinearGradient spokeGrad(center.x() - 100, center.y(), center.x() + 100, center.y());
    spokeGrad.setColorAt(0.0, QColor(60, 65, 75));
    spokeGrad.setColorAt(0.5, QColor(90, 95, 108));
    spokeGrad.setColorAt(1.0, QColor(50, 54, 62));
    p.setBrush(spokeGrad);
    p.setPen(QPen(QColor(30, 32, 38), 2));

    QPolygonF leftSpoke;
    leftSpoke << QPointF(center.x() - innerR - 2, center.y() - spokeW / 2)
              << QPointF(center.x() - 50, center.y() - spokeW / 2 + 5)
              << QPointF(center.x() - 50, center.y() + spokeW / 2 - 5)
              << QPointF(center.x() - innerR - 2, center.y() + spokeW / 2);
    p.drawPolygon(leftSpoke);

    QPolygonF rightSpoke;
    rightSpoke << QPointF(center.x() + innerR + 2, center.y() - spokeW / 2)
               << QPointF(center.x() + 50, center.y() - spokeW / 2 + 5)
               << QPointF(center.x() + 50, center.y() + spokeW / 2 - 5)
               << QPointF(center.x() + innerR + 2, center.y() + spokeW / 2);
    p.drawPolygon(rightSpoke);

    QPolygonF bottomSpoke;
    bottomSpoke << QPointF(center.x() - spokeW / 2, center.y() + 50)
                << QPointF(center.x() - spokeW / 2 + 3, center.y() + innerR + 2)
                << QPointF(center.x() + spokeW / 2 - 3, center.y() + innerR + 2)
                << QPointF(center.x() + spokeW / 2, center.y() + 50);
    p.drawPolygon(bottomSpoke);

    QRadialGradient hubGrad(center.x() - 10, center.y() - 15, 65);
    hubGrad.setColorAt(0.0, QColor(45, 48, 55));
    hubGrad.setColorAt(0.8, QColor(22, 24, 28));
    hubGrad.setColorAt(1.0, QColor(12, 14, 16));
    p.setBrush(hubGrad);
    p.setPen(QPen(QColor(85, 90, 105), 3));
    p.drawEllipse(center, 58, 58);

    p.setBrush(QColor(210, 40, 40));
    p.setPen(QPen(QColor(240, 240, 245), 2));
    p.drawEllipse(center, 26, 26);
    QFont badgeFont("Arial", 12, QFont::Bold);
    p.setFont(badgeFont);
    p.setPen(Qt::white);
    // Spoke thumb-encoders, traction dials & hollowed bottom-spoke trim
    p.setBrush(QColor(18, 20, 24));
    p.setPen(QPen(QColor(185, 175, 150), 1.5));
    p.drawRoundedRect(QRectF(center.x() - 7, center.y() + 68, 14, 62), 4, 4); // Hollowed lower spoke slot

    // Left & right spoke rotary thumb dials + illuminated tactile buttons
    p.setBrush(QColor(28, 30, 36));
    p.setPen(QPen(QColor(215, 180, 110), 1.5));
    p.drawEllipse(QPointF(center.x() - 96, center.y()), 9, 9);
    p.drawEllipse(QPointF(center.x() + 96, center.y()), 9, 9);
    p.setBrush(QColor(240, 188, 78));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(center.x() - 122, center.y() - 5), 3.5, 3.5);
    p.setBrush(QColor(80, 215, 245));
    p.drawEllipse(QPointF(center.x() + 122, center.y() - 5), 3.5, 3.5);

    // Steering wheel centre hub with a gold bezel
    QRadialGradient luxHub(center.x() - 12, center.y() - 16, 62);
    luxHub.setColorAt(0.0, QColor(52, 55, 62));
    luxHub.setColorAt(0.75, QColor(24, 26, 30));
    luxHub.setColorAt(1.0, QColor(14, 15, 18));
    p.setBrush(luxHub);
    p.setPen(QPen(QColor(185, 168, 132), 2.5));
    p.drawEllipse(center, 58, 58);

    // Inner stitched leather ring on hub
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(220, 178, 98, 175), 1.5, Qt::DashLine));
    p.drawEllipse(center, 46, 46);

    // Center GT Medallion (Deep Obsidian Enamel + Satin Champagne-Gold Rim)
    QRadialGradient crestGrad(center.x() - 6, center.y() - 8, 28);
    crestGrad.setColorAt(0.0, QColor(42, 36, 28));
    crestGrad.setColorAt(0.7, QColor(20, 18, 16));
    crestGrad.setColorAt(1.0, QColor(10, 10, 12));
    p.setBrush(crestGrad);
    p.setPen(QPen(QColor(235, 192, 105), 2.2));
    p.drawEllipse(center, 27, 27);
    p.setFont(badgeFont);
    p.setPen(QColor(245, 210, 135));
    p.drawText(QRectF(center.x() - 25, center.y() - 25, 50, 50), Qt::AlignCenter, "GT");

    p.end();
}

void RasterAssets::generateRearCockpit() {
    const int W = 1280;
    const int H = 720;
    m_rearCockpitView = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_rearCockpitView.fill(Qt::transparent);

    QPainter p(&m_rearCockpitView);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPainterPath rearRoof;
    rearRoof.moveTo(0, 0);
    rearRoof.lineTo(W, 0);
    rearRoof.lineTo(W, 160);
    rearRoof.cubicTo(W - 220, 140, 220, 140, 0, 160);
    rearRoof.closeSubpath();

    QLinearGradient roofGrad(0, 0, 0, 160);
    roofGrad.setColorAt(0.0, QColor(15, 16, 20));
    roofGrad.setColorAt(1.0, QColor(25, 28, 35));
    p.fillPath(rearRoof, roofGrad);

    QPolygon leftC;
    leftC << QPoint(0, 160) << QPoint(200, 145) << QPoint(240, 520) << QPoint(0, 560);
    p.setBrush(QColor(22, 24, 28));
    p.setPen(QColor(10, 12, 14));
    p.drawPolygon(leftC);

    QPolygon rightC;
    rightC << QPoint(W, 160) << QPoint(W - 200, 145) << QPoint(W - 240, 520) << QPoint(W, 560);
    p.setBrush(QColor(22, 24, 28));
    p.setPen(QColor(10, 12, 14));
    p.drawPolygon(rightC);

    const int shelfY = 500;
    p.fillRect(0, shelfY, W, H - shelfY, QColor(18, 20, 24));

    p.setBrush(QColor(35, 38, 45));
    p.setPen(QColor(15, 16, 18));
    p.drawRoundedRect(W / 2 - 80, 142, 160, 20, 6, 6);

    auto drawHeadrest = [&](int hx, int hy) {
        QPainterPath hr;
        hr.moveTo(hx, hy + 120);
        hr.cubicTo(hx - 20, hy + 20, hx + 10, hy - 40, hx + 70, hy - 40);
        hr.cubicTo(hx + 130, hy - 40, hx + 160, hy + 20, hx + 140, hy + 120);
        hr.closeSubpath();
        QLinearGradient hGrad(hx, hy - 40, hx + 70, hy + 120);
        hGrad.setColorAt(0.0, QColor(42, 45, 52));
        hGrad.setColorAt(0.7, QColor(25, 27, 32));
        hGrad.setColorAt(1.0, QColor(15, 16, 20));
        p.fillPath(hr, hGrad);
        p.setPen(QPen(QColor(210, 40, 40), 2, Qt::DashLine));
        p.drawPath(hr);
    };

    drawHeadrest(300, 430);
    drawHeadrest(840, 430);

    p.end();
}

void RasterAssets::generateHeadlightBeam() {
    const int W = 800;
    const int H = 500;
    m_headlightBeam = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_headlightBeam.fill(Qt::transparent);

    QPainter p(&m_headlightBeam);
    p.setRenderHint(QPainter::Antialiasing, true);

    auto drawBeamCone = [&](int originX, int spreadX) {
        QPainterPath beam;
        beam.moveTo(originX, H);
        beam.lineTo(spreadX - 120, 0);
        beam.lineTo(spreadX + 120, 0);
        beam.closeSubpath();

        QLinearGradient bGrad(originX, H, spreadX, 0);
        bGrad.setColorAt(0.0, QColor(255, 255, 240, 160));
        bGrad.setColorAt(0.35, QColor(255, 255, 220, 110));
        bGrad.setColorAt(0.75, QColor(240, 245, 255, 45));
        bGrad.setColorAt(1.0, QColor(230, 240, 255, 0));
        p.fillPath(beam, bGrad);
    };

    drawBeamCone(W / 2 - 120, W / 2 - 60);
    drawBeamCone(W / 2 + 120, W / 2 + 60);

    p.end();
}

void RasterAssets::generateWiperAndGlare() {
    // 1. Wiper Blade Arm (Rotates across windshield)
    const int WW = 20;
    const int WH = 320;
    m_wiperBlade = QImage(WW, WH, QImage::Format_ARGB32_Premultiplied);
    m_wiperBlade.fill(Qt::transparent);
    {
        QPainter p(&m_wiperBlade);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Metal arm from the pivot (bottom of the image) to the joint
        p.setPen(QPen(QColor(18, 20, 24), 5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(WW / 2, WH - 10, WW / 2, 150);

        // Articulated joint
        p.setBrush(QColor(35, 38, 45));
        p.drawEllipse(WW / 2 - 6, 144, 12, 12);

        // Rubber squeegee blade: the long part that actually sweeps the glass
        p.setPen(QPen(QColor(12, 14, 16), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(WW / 2, 150, WW / 2, 10);
    }

    // 2. Anamorphic Sun Glare Streak (sweeps across windshield on curves)
    const int GW = 500;
    const int GH = 180;
    m_sunGlare = QImage(GW, GH, QImage::Format_ARGB32_Premultiplied);
    m_sunGlare.fill(Qt::transparent);
    {
        QPainter p(&m_sunGlare);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRadialGradient centerFlare(GW / 2.0, GH / 2.0, 75);
        centerFlare.setColorAt(0.0, QColor(255, 255, 240, 210));
        centerFlare.setColorAt(0.3, QColor(255, 230, 140, 110));
        centerFlare.setColorAt(0.7, QColor(255, 170, 70, 40));
        centerFlare.setColorAt(1.0, QColor(255, 140, 40, 0));
        p.setBrush(centerFlare);
        p.setPen(Qt::NoPen);
        p.drawEllipse(GW / 2 - 75, GH / 2 - 75, 150, 150);

        // Horizontal lens flare streak
        QLinearGradient streakGrad(0, GH / 2.0, GW, GH / 2.0);
        streakGrad.setColorAt(0.0, QColor(255, 220, 100, 0));
        streakGrad.setColorAt(0.5, QColor(255, 250, 220, 160));
        streakGrad.setColorAt(1.0, QColor(255, 220, 100, 0));
        p.fillRect(0, GH / 2 - 4, GW, 8, streakGrad);
    }
}
