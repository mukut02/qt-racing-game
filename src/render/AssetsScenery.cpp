#include "RasterAssets.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QColor>
#include <QFont>
#include <QtMath>
#include <QRandomGenerator>

void RasterAssets::generateSceneryAssets() {
    // Palm Tree (3D Cylindrical Gouraud Trunk + Phong Waxy Specular Fronds)
    {
        const int W = 160;
        const int H = 280;
        QImage palm(W, H, QImage::Format_ARGB32_Premultiplied);
        palm.fill(Qt::transparent);
        QPainter p(&palm);
        p.setRenderHint(QPainter::Antialiasing, true);

        QPainterPath trunk;
        trunk.moveTo(W / 2 - 9, H);
        trunk.cubicTo(W / 2 + 15, H * 0.6, W / 2 - 20, H * 0.3, W / 2 - 10, H * 0.2);
        trunk.lineTo(W / 2 + 6, H * 0.2);
        trunk.cubicTo(W / 2 - 4, H * 0.3, W / 2 + 27, H * 0.6, W / 2 + 12, H);
        trunk.closeSubpath();

        // Cylindrical Gouraud bark illumination + Phong rim highlight
        QLinearGradient trunkGrad(W / 2 - 18, 0, W / 2 + 20, 0);
        trunkGrad.setColorAt(0.0, QColor(145, 102, 68));
        trunkGrad.setColorAt(0.32, QColor(118, 80, 54));
        trunkGrad.setColorAt(0.70, QColor(78, 52, 34));
        trunkGrad.setColorAt(1.0, QColor(46, 30, 20));
        p.fillPath(trunk, trunkGrad);

        p.setPen(Qt::NoPen);
        auto drawFrond = [&](qreal angleDeg, qreal len) {
            p.save();
            p.translate(W / 2 - 2, H * 0.2);
            p.rotate(angleDeg);
            QPainterPath f;
            f.moveTo(0, 0);
            f.cubicTo(len * 0.4, -20, len * 0.7, -14, len, 8);
            f.cubicTo(len * 0.7, 12, len * 0.4, 7, 0, 0);

            // Gouraud leaf gradient + Phong waxy cuticle specular sheen
            QLinearGradient frondGrad(0, -18, len, 12);
            frondGrad.setColorAt(0.0, QColor(115, 205, 85));
            frondGrad.setColorAt(0.28, QColor(62, 152, 60));
            frondGrad.setColorAt(0.70, QColor(32, 102, 42));
            frondGrad.setColorAt(1.0, QColor(18, 64, 26));
            p.setBrush(frondGrad);
            p.drawPath(f);

            // Phong specular midrib highlight along frond spine
            p.setPen(QPen(QColor(195, 245, 155, 165), 1.4));
            p.drawLine(QPointF(4, -2), QPointF(len * 0.72, -6));
            p.setPen(Qt::NoPen);
            p.restore();
        };
        drawFrond(-130, 95);
        drawFrond(-95, 110);
        drawFrond(-60, 105);
        drawFrond(-20, 115);
        drawFrond(20, 100);
        drawFrond(60, 85);
        drawFrond(160, 75);

        p.end();
        m_scenery[SCENERY_PALM_TREE] = palm;
    }

    // Pine Tree (3D Conical Gouraud-Shaded Tiers + Phong Needle Specular Rim)
    {
        const int W = 160;
        const int H = 280;
        QImage pine(W, H, QImage::Format_ARGB32_Premultiplied);
        pine.fill(Qt::transparent);
        QPainter p(&pine);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Cylindrical Gouraud-shaded timber trunk
        QLinearGradient trkGrad(W / 2 - 9, 0, W / 2 + 9, 0);
        trkGrad.setColorAt(0.0, QColor(108, 74, 48));
        trkGrad.setColorAt(0.45, QColor(76, 52, 34));
        trkGrad.setColorAt(1.0, QColor(38, 25, 16));
        p.fillRect(W / 2 - 9, H * 0.74, 18, H * 0.26, trkGrad);

        auto drawTier = [&](int y, int tw, int th, const QColor& col) {
            // Left sunlit conical facet (Gouraud + Phong specular needle sheen)
            QPolygon leftFacet;
            leftFacet << QPoint(W / 2, y) << QPoint(W / 2 + 4, y + th) << QPoint(W / 2 - tw / 2, y + th);
            QLinearGradient lg(W / 2 - tw / 2, y + th * 0.3, W / 2 + 4, y + th);
            lg.setColorAt(0.0, col.lighter(165));
            lg.setColorAt(0.45, col.lighter(125));
            lg.setColorAt(1.0, col);
            p.setBrush(lg);
            p.setPen(Qt::NoPen);
            p.drawPolygon(leftFacet);

            // Right shadowed conical facet (Gouraud diffuse-to-ambient interpolation)
            QPolygon rightFacet;
            rightFacet << QPoint(W / 2, y) << QPoint(W / 2 + tw / 2, y + th) << QPoint(W / 2 + 4, y + th);
            QLinearGradient rg(W / 2, y, W / 2 + tw / 2, y + th);
            rg.setColorAt(0.0, col);
            rg.setColorAt(1.0, col.darker(165));
            p.setBrush(rg);
            p.drawPolygon(rightFacet);

            // Phong specular sun-edge highlight on left conical slope
            p.setPen(QPen(col.lighter(210), 1.4));
            p.drawLine(W / 2, y, W / 2 - tw / 2, y + th);
            p.setPen(Qt::NoPen);
        };
        drawTier(H * 0.60, 144, 96, QColor(24, 68, 36));
        drawTier(H * 0.40, 118, 86, QColor(30, 80, 44));
        drawTier(H * 0.21, 88, 76, QColor(36, 92, 50));
        drawTier(H * 0.04, 58, 66, QColor(44, 106, 58));

        p.end();
        m_scenery[SCENERY_PINE_TREE] = pine;
    }

    // Streetlight (Phong Metallic Cylindrical Pole + Volumetric Luminaire Bloom)
    {
        const int W = 120;
        const int H = 280;
        QImage light(W, H, QImage::Format_ARGB32_Premultiplied);
        light.fill(Qt::transparent);
        QPainter p(&light);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Cylindrical Phong-shaded galvanized steel pole (ambient + diffuse + cos^32 specular core)
        QLinearGradient polePhong(W * 0.2 - 4, 0, W * 0.2 + 4, 0);
        polePhong.setColorAt(0.0, QColor(75, 82, 95));
        polePhong.setColorAt(0.35, QColor(225, 235, 248)); // Sharp Phong specular ridge
        polePhong.setColorAt(0.65, QColor(130, 140, 155));
        polePhong.setColorAt(1.0, QColor(52, 58, 68));
        p.setPen(QPen(QBrush(polePhong), 6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(W * 0.2, H, W * 0.2, H * 0.15);

        QPainterPath arm;
        arm.moveTo(W * 0.2, H * 0.15);
        arm.cubicTo(W * 0.2, H * 0.05, W * 0.6, H * 0.05, W * 0.8, H * 0.12);
        p.setBrush(Qt::NoBrush);
        p.drawPath(arm);

        // Phong radial luminaire bloom
        QRadialGradient lampBloom(W * 0.83, H * 0.16, 32);
        lampBloom.setColorAt(0.0, QColor(255, 250, 210, 200));
        lampBloom.setColorAt(0.45, QColor(255, 220, 120, 95));
        lampBloom.setColorAt(1.0, QColor(255, 190, 80, 0));
        p.setBrush(lampBloom);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(W * 0.83, H * 0.16), 32, 24);

        p.setBrush(QColor(40, 45, 55));
        p.drawRoundedRect(W * 0.7, H * 0.11, 30, 10, 3, 3);
        p.setBrush(QColor(255, 250, 215));
        p.drawEllipse(W * 0.75, H * 0.14, 16, 8);

        p.end();
        m_scenery[SCENERY_STREETLIGHT] = light;
    }

    // Cactus (3D Cylindrical Gouraud + Phong Ribbed Desert Saguaro)
    {
        const int W = 140;
        const int H = 240;
        QImage cactus(W, H, QImage::Format_ARGB32_Premultiplied);
        cactus.fill(Qt::transparent);
        QPainter p(&cactus);
        p.setRenderHint(QPainter::Antialiasing, true);

        auto drawCactusCyl = [&](int x, int y, int w, int h, int rad) {
            QLinearGradient cg(x, y, x + w, y);
            cg.setColorAt(0.0, QColor(98, 175, 82));    // Sunlit rim
            cg.setColorAt(0.28, QColor(135, 210, 105)); // Phong waxy specular ridge
            cg.setColorAt(0.55, QColor(52, 122, 58));   // Gouraud diffuse core
            cg.setColorAt(1.0, QColor(22, 64, 28));     // Shadowed side
            p.setBrush(cg);
            p.setPen(QPen(QColor(20, 58, 25), 1.5));
            p.drawRoundedRect(x, y, w, h, rad, rad);
        };
        drawCactusCyl(20, 100, W / 2 - 20, 22, 8);
        drawCactusCyl(20, 60, 22, 60, 10);
        drawCactusCyl(W / 2, 90, W / 2 - 20, 22, 8);
        drawCactusCyl(W - 42, 40, 22, 70, 10);
        drawCactusCyl(W / 2 - 14, 20, 28, H - 20, 12);

        p.end();
        m_scenery[SCENERY_CACTUS] = cactus;
    }

    // Canyon Boulder (Multi-Facet 3D Gouraud Rock Mesh + Phong Mineral Specular Glints)
    {
        const int W = 180;
        const int H = 140;
        QImage rock(W, H, QImage::Format_ARGB32_Premultiplied);
        rock.fill(Qt::transparent);
        QPainter p(&rock);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Top-Left Sunlit Facet (High N.L + Phong Specular Glint)
        QPolygon topLit;
        topLit << QPoint(10, H - 40) << QPoint(45, 25) << QPoint(110, 15) << QPoint(92, 68);
        QLinearGradient gTop(35, 18, 95, 70);
        gTop.setColorAt(0.0, QColor(238, 142, 92)); // Phong specular mineral glint
        gTop.setColorAt(0.45, QColor(195, 96, 62));
        gTop.setColorAt(1.0, QColor(148, 64, 40));
        p.setBrush(gTop);
        p.setPen(Qt::NoPen);
        p.drawPolygon(topLit);

        // Lower-Left Mid-Tone Facet (Gouraud Diffuse Interpolation)
        QPolygon leftMid;
        leftMid << QPoint(20, H) << QPoint(10, H - 40) << QPoint(92, 68) << QPoint(98, H);
        QLinearGradient gLeft(15, 70, 95, H);
        gLeft.setColorAt(0.0, QColor(162, 74, 48));
        gLeft.setColorAt(1.0, QColor(96, 38, 24));
        p.setBrush(gLeft);
        p.drawPolygon(leftMid);

        // Right Shadowed Facet (Gouraud Ambient + Indirect Desert Bounce)
        QPolygon rightShad;
        rightShad << QPoint(110, 15) << QPoint(165, 45) << QPoint(175, H - 20)
                  << QPoint(160, H) << QPoint(98, H) << QPoint(92, 68);
        QLinearGradient gRight(95, 30, 170, H);
        gRight.setColorAt(0.0, QColor(125, 52, 34));
        gRight.setColorAt(0.65, QColor(78, 30, 20));
        gRight.setColorAt(1.0, QColor(48, 18, 12));
        p.setBrush(gRight);
        p.drawPolygon(rightShad);

        // Sharp Phong Specular Ridge Crease along facet intersections
        p.setPen(QPen(QColor(255, 185, 130, 165), 2.0));
        p.drawLine(45, 25, 92, 68);
        p.drawLine(110, 15, 92, 68);

        p.end();
        m_scenery[SCENERY_BOULDER] = rock;
    }

    // High-Elevation Structural Highway Billboards
    {
        // 1. BILLBOARD 1: Super-Tall Dual Lattice Steel Truss Tower (Apex Velocity GT)
        const int W1 = 360;
        const int H1 = 1100;
        QImage board1(W1, H1, QImage::Format_ARGB32_Premultiplied);
        board1.fill(Qt::transparent);
        QPainter p1(&board1);
        p1.setRenderHint(QPainter::Antialiasing, true);

        // Concrete foundation pier at ground level
        p1.setBrush(QColor(135, 140, 148));
        p1.setPen(QColor(75, 80, 88));
        p1.drawRoundedRect(QRectF(W1 * 0.20, H1 - 28, W1 * 0.60, 28), 5, 5);

        // Dual heavy structural steel I-beam columns extending from under display (Y=185) to base (H1-28)
        int col1X = W1 * 0.30;
        int col2X = W1 * 0.70;
        p1.setPen(QPen(QColor(105, 112, 124), 12));
        p1.drawLine(col1X, 185, col1X, H1 - 28);
        p1.drawLine(col2X, 185, col2X, H1 - 28);

        // Steel column metallic highlights
        p1.setPen(QPen(QColor(170, 180, 195), 3));
        p1.drawLine(col1X - 4, 185, col1X - 4, H1 - 28);
        p1.drawLine(col2X - 4, 185, col2X - 4, H1 - 28);

        // Cross-lattice steel truss X-bracing between columns (high-altitude tower structure)
        p1.setPen(QPen(QColor(88, 94, 105), 3.5));
        for (int ty = 195; ty < H1 - 45; ty += 48) {
            p1.drawLine(col1X, ty, col2X, ty + 48);
            p1.drawLine(col2X, ty, col1X, ty + 48);
            p1.drawLine(col1X, ty, col2X, ty); // Horizontal cross strut
        }

        // Maintenance technician ladder on column 1
        p1.setPen(QPen(QColor(185, 192, 202), 1.8));
        for (int ly = 200; ly < H1 - 28; ly += 15) {
            p1.drawLine(col1X - 18, ly, col1X - 5, ly);
        }
        p1.drawLine(col1X - 18, 190, col1X - 18, H1 - 28);

        // Service catwalk platform directly beneath display
        p1.setBrush(QColor(52, 56, 65));
        p1.setPen(QPen(QColor(145, 150, 160), 2));
        p1.drawRect(14, 178, W1 - 28, 14);
        // Catwalk safety handrails
        p1.setPen(QPen(QColor(245, 205, 45), 2.2));
        p1.drawLine(14, 164, W1 - 14, 164);
        for (int rx = 20; rx < W1 - 18; rx += 30) {
            p1.drawLine(rx, 164, rx, 178);
        }

        // 4 Overhead gooseneck spotlight fixtures illuminating sign
        p1.setPen(QPen(QColor(92, 98, 108), 3.5));
        for (int lx = 48; lx <= W1 - 48; lx += 88) {
            p1.drawLine(lx, 26, lx, 8);
            p1.drawLine(lx, 8, lx + 16, 15);
            p1.setBrush(QColor(255, 248, 185));
            p1.drawEllipse(lx + 10, 13, 14, 9);
        }

        // High-Altitude Billboard Display Sign Face (Y = 24 to 175)
        p1.setBrush(QColor(14, 18, 26));
        p1.setPen(QPen(QColor(42, 48, 58), 5));
        p1.drawRoundedRect(12, 24, W1 - 24, 150, 6, 6);

        // LED digital screen background with subtle phosphor scanlines
        p1.setBrush(QColor(18, 22, 32));
        p1.setPen(Qt::NoPen);
        p1.drawRect(16, 28, W1 - 32, 142);
        p1.setPen(QColor(25, 32, 46, 120));
        for (int sy = 30; sy < 168; sy += 4) {
            p1.drawLine(16, sy, W1 - 16, sy);
        }

        // Glowing gold & cyan neon perimeter border
        p1.setPen(QPen(QColor(255, 205, 35), 3));
        p1.setBrush(Qt::NoBrush);
        p1.drawRoundedRect(16, 28, W1 - 32, 142, 4, 4);

        // High-impact neon advert & telemetry typography
        QFont hf1("Arial", 14, QFont::Black);
        p1.setFont(hf1);
        p1.setPen(QColor(255, 220, 50));
        p1.drawText(QRect(16, 34, W1 - 32, 28), Qt::AlignCenter, "★ APEX VELOCITY GT ★");

        QFont mf1("Arial", 11, QFont::Bold);
        p1.setFont(mf1);
        p1.setPen(QColor(0, 245, 255));
        p1.drawText(QRect(16, 64, W1 - 32, 24), Qt::AlignCenter, "HYPERDRIVE HIGHWAY");

        // Electronic Speed Radar Advisory Display Box
        p1.setBrush(QColor(25, 12, 12));
        p1.setPen(QPen(QColor(255, 60, 60), 1.5));
        p1.drawRoundedRect(36, 92, W1 - 72, 38, 4, 4);

        QFont rf1("Arial", 11, QFont::Black);
        p1.setFont(rf1);
        p1.setPen(QColor(255, 50, 50));
        p1.drawText(QRect(40, 94, W1 - 80, 20), Qt::AlignCenter, "SPEED RADAR: 295 KM/H");

        QFont sub1("Arial", 8, QFont::Bold);
        p1.setFont(sub1);
        p1.setPen(QColor(255, 220, 80));
        p1.drawText(QRect(40, 112, W1 - 80, 16), Qt::AlignCenter, "PHOTO ENFORCED • NEXT EXIT 2 MI");

        // Hazard chevron bottom trim
        for (int ch = 18; ch < W1 - 25; ch += 24) {
            p1.fillRect(ch, 160, 12, 8, QColor(255, 210, 40));
            p1.fillRect(ch + 12, 160, 12, 8, QColor(25, 25, 25));
        }

        p1.end();
        m_scenery[SCENERY_BILLBOARD_1] = board1;

        // 2. BILLBOARD 2: Super-Tall Monopole Pylon with Cantilever Outriggers (Turbo Charged)
        const int W2 = 360;
        const int H2 = 1150;
        QImage board2(W2, H2, QImage::Format_ARGB32_Premultiplied);
        board2.fill(Qt::transparent);
        QPainter p2(&board2);
        p2.setRenderHint(QPainter::Antialiasing, true);

        // Concrete base
        p2.setBrush(QColor(135, 140, 148));
        p2.setPen(QColor(75, 80, 88));
        p2.drawRoundedRect(QRectF(W2 * 0.30, H2 - 30, W2 * 0.40, 30), 5, 5);

        // Massive center cylindrical steel column with realistic lighting gradient
        QLinearGradient poleGrad2(W2 * 0.40, 0, W2 * 0.60, 0);
        poleGrad2.setColorAt(0.0, QColor(68, 74, 84));
        poleGrad2.setColorAt(0.35, QColor(165, 175, 192));
        poleGrad2.setColorAt(0.75, QColor(108, 116, 128));
        poleGrad2.setColorAt(1.0, QColor(54, 58, 68));
        p2.setBrush(poleGrad2);
        p2.setPen(Qt::NoPen);
        p2.drawRect(QRectF(W2 * 0.42, 185, W2 * 0.16, H2 - 215));

        // Diagonal cantilever support outriggers (multi-tiered towering pylon)
        p2.setPen(QPen(QColor(105, 114, 126), 9));
        p2.drawLine(W2 * 0.50, 260, W2 * 0.18, 185);
        p2.drawLine(W2 * 0.50, 260, W2 * 0.82, 185);
        p2.drawLine(W2 * 0.50, 380, W2 * 0.22, 185);
        p2.drawLine(W2 * 0.50, 380, W2 * 0.78, 185);
        p2.drawLine(W2 * 0.50, 520, W2 * 0.28, 185);
        p2.drawLine(W2 * 0.50, 520, W2 * 0.72, 185);
        p2.drawLine(W2 * 0.50, 680, W2 * 0.34, 185);
        p2.drawLine(W2 * 0.50, 680, W2 * 0.66, 185);

        // Catwalk & safety railings
        p2.setBrush(QColor(52, 56, 65));
        p2.setPen(QPen(QColor(145, 150, 160), 2));
        p2.drawRect(14, 178, W2 - 28, 14);
        p2.setPen(QPen(QColor(255, 65, 65), 2.2));
        p2.drawLine(14, 164, W2 - 14, 164);
        for (int rx = 20; rx < W2 - 18; rx += 30) {
            p2.drawLine(rx, 164, rx, 178);
        }

        // Overhead Floodlights
        p2.setPen(QPen(QColor(92, 98, 108), 3.5));
        for (int lx = 48; lx <= W2 - 48; lx += 88) {
            p2.drawLine(lx, 26, lx, 8);
            p2.drawLine(lx, 8, lx + 16, 15);
            p2.setBrush(QColor(255, 248, 185));
            p2.drawEllipse(lx + 10, 13, 14, 9);
        }

        // Display Sign Face (Turbo Charged / 250 KM/H)
        p2.setBrush(QColor(16, 14, 22));
        p2.setPen(QPen(QColor(230, 42, 42), 5));
        p2.drawRoundedRect(12, 24, W2 - 24, 150, 6, 6);

        // Crimson digital grid
        p2.setBrush(QColor(24, 16, 26));
        p2.setPen(Qt::NoPen);
        p2.drawRect(16, 28, W2 - 32, 142);
        p2.setPen(QColor(48, 24, 40, 120));
        for (int sy = 30; sy < 168; sy += 4) {
            p2.drawLine(16, sy, W2 - 16, sy);
        }

        // Glowing red neon frame
        p2.setPen(QPen(QColor(255, 50, 50), 3));
        p2.setBrush(Qt::NoBrush);
        p2.drawRoundedRect(16, 28, W2 - 32, 142, 4, 4);

        QFont hf2("Arial", 14, QFont::Black);
        p2.setFont(hf2);
        p2.setPen(QColor(255, 60, 60));
        p2.drawText(QRect(16, 34, W2 - 32, 28), Qt::AlignCenter, "TURBO CHARGED NITRO");

        QFont mf2("Arial", 11, QFont::Bold);
        p2.setFont(mf2);
        p2.setPen(QColor(255, 220, 60));
        p2.drawText(QRect(16, 64, W2 - 32, 24), Qt::AlignCenter, "COASTAL SUPER EXPRESSWAY");

        // Glowing Blue/Cyan Speed Warning Box
        p2.setBrush(QColor(10, 20, 36));
        p2.setPen(QPen(QColor(0, 240, 255), 1.5));
        p2.drawRoundedRect(36, 92, W2 - 72, 38, 4, 4);

        QFont rf2("Arial", 11, QFont::Black);
        p2.setFont(rf2);
        p2.setPen(QColor(0, 240, 255));
        p2.drawText(QRect(40, 94, W2 - 80, 20), Qt::AlignCenter, "MAX VELOCITY: 300 KM/H");

        QFont sub2("Arial", 8, QFont::Bold);
        p2.setFont(sub2);
        p2.setPen(QColor(220, 235, 255));
        p2.drawText(QRect(40, 112, W2 - 80, 16), Qt::AlignCenter, "RADAR ENFORCED • SPEEDWAY 99");

        // Bottom LED marquee dots
        for (int mx = 24; mx < W2 - 20; mx += 16) {
            p2.setBrush(QColor(255, 70, 70));
            p2.setPen(Qt::NoPen);
            p2.drawEllipse(mx, 162, 5, 5);
        }

        p2.end();
        m_scenery[SCENERY_BILLBOARD_2] = board2;

        // 3. SCENERY_HOARDING_NEON: Wide Panoramic Highway Advertising Hoarding
        const int W3 = 460;
        const int H3 = 1000;
        QImage hoard(W3, H3, QImage::Format_ARGB32_Premultiplied);
        hoard.fill(Qt::transparent);
        QPainter p3(&hoard);
        p3.setRenderHint(QPainter::Antialiasing, true);

        // Concrete footings
        p3.setBrush(QColor(135, 140, 148));
        p3.setPen(QColor(75, 80, 88));
        p3.drawRoundedRect(QRectF(W3 * 0.15, H3 - 26, W3 * 0.22, 26), 4, 4);
        p3.drawRoundedRect(QRectF(W3 * 0.63, H3 - 26, W3 * 0.22, 26), 4, 4);

        // Dual heavy structural steel A-frame columns
        int hcol1 = W3 * 0.26;
        int hcol2 = W3 * 0.74;
        p3.setPen(QPen(QColor(100, 108, 120), 12));
        p3.drawLine(hcol1, 180, hcol1, H3 - 26);
        p3.drawLine(hcol2, 180, hcol2, H3 - 26);

        // Cross-lattice steel trussing
        p3.setPen(QPen(QColor(84, 90, 102), 3));
        for (int hy = 195; hy < H3 - 40; hy += 46) {
            p3.drawLine(hcol1, hy, hcol2, hy + 46);
            p3.drawLine(hcol2, hy, hcol1, hy + 46);
            p3.drawLine(hcol1, hy, hcol2, hy);
        }

        // Catwalk
        p3.setBrush(QColor(50, 54, 62));
        p3.setPen(QPen(QColor(140, 145, 155), 2));
        p3.drawRect(12, 174, W3 - 24, 14);
        p3.setPen(QPen(QColor(255, 215, 45), 2));
        p3.drawLine(12, 160, W3 - 12, 160);
        for (int hx = 20; hx < W3 - 16; hx += 28) {
            p3.drawLine(hx, 160, hx, 174);
        }

        // 5 Overhead Spotlights
        p3.setPen(QPen(QColor(90, 95, 105), 3));
        for (int slx = 45; slx <= W3 - 45; slx += 92) {
            p3.drawLine(slx, 24, slx, 8);
            p3.drawLine(slx, 8, slx + 14, 14);
            p3.setBrush(QColor(255, 245, 180));
            p3.drawEllipse(slx + 8, 11, 12, 8);
        }

        // Wide Hoarding Sign Face (Y = 22 to 172)
        p3.setBrush(QColor(14, 16, 22));
        p3.setPen(QPen(QColor(40, 45, 55), 5));
        p3.drawRoundedRect(10, 22, W3 - 20, 150, 6, 6);

        // Dark cyber advert screen
        p3.setBrush(QColor(16, 20, 30));
        p3.setPen(Qt::NoPen);
        p3.drawRect(14, 26, W3 - 28, 142);

        // Glowing cyan & magenta neon frame
        p3.setPen(QPen(QColor(0, 240, 255), 3));
        p3.setBrush(Qt::NoBrush);
        p3.drawRoundedRect(14, 26, W3 - 28, 142, 4, 4);

        // Dynamic commercial advert typography
        QFont hf3("Arial", 15, QFont::Black);
        p3.setFont(hf3);
        p3.setPen(QColor(255, 215, 50));
        p3.drawText(QRect(14, 32, W3 - 28, 28), Qt::AlignCenter, "NITRO RACING RADIALS");

        QFont mf3("Arial", 11, QFont::Bold);
        p3.setFont(mf3);
        p3.setPen(QColor(255, 75, 180));
        p3.drawText(QRect(14, 62, W3 - 28, 24), Qt::AlignCenter, "ULTIMATE 300+ KM/H ROAD GRIP");

        // Commercial sponsor banner box
        p3.setBrush(QColor(20, 32, 50));
        p3.setPen(QPen(QColor(0, 220, 245), 1.5));
        p3.drawRoundedRect(28, 90, W3 - 56, 40, 4, 4);

        QFont bf3("Arial", 11, QFont::Black);
        p3.setFont(bf3);
        p3.setPen(QColor(0, 245, 255));
        p3.drawText(QRect(32, 93, W3 - 64, 20), Qt::AlignCenter, "CASTROL EDGE • APEX MOTORSPORT");

        QFont sub3("Arial", 8, QFont::DemiBold);
        p3.setFont(sub3);
        p3.setPen(QColor(255, 225, 100));
        p3.drawText(QRect(32, 112, W3 - 64, 16), Qt::AlignCenter, "OFFICIAL TRACK PARTNER • NEXT PIT 5 KM");

        // Bottom hazard bar
        for (int hz = 16; hz < W3 - 20; hz += 22) {
            p3.fillRect(hz, 158, 11, 8, QColor(0, 240, 255));
            p3.fillRect(hz + 11, 158, 11, 8, QColor(25, 25, 30));
        }

        p3.end();
        m_scenery[SCENERY_HOARDING_NEON] = hoard;

        // 4. SCENERY_UTILITY_POLE: Roadside Timber Utility/Telegraph Pole with Wires
        const int W4 = 160;
        const int H4 = 580;
        QImage pole(W4, H4, QImage::Format_ARGB32_Premultiplied);
        pole.fill(Qt::transparent);
        QPainter p4(&pole);
        p4.setRenderHint(QPainter::Antialiasing, true);

        // Ground anchor base
        p4.setBrush(QColor(70, 62, 52));
        p4.setPen(QColor(42, 38, 32));
        p4.drawRect(W4 / 2 - 8, H4 - 20, 16, 20);

        // Main Weathered Timber Pole
        QLinearGradient woodGrad(W4 / 2 - 7, 0, W4 / 2 + 7, 0);
        woodGrad.setColorAt(0.0, QColor(62, 54, 45));
        woodGrad.setColorAt(0.4, QColor(108, 96, 80));
        woodGrad.setColorAt(0.8, QColor(82, 72, 60));
        woodGrad.setColorAt(1.0, QColor(48, 42, 35));
        p4.setBrush(woodGrad);
        p4.setPen(Qt::NoPen);
        p4.drawRect(QRectF(W4 / 2 - 7, 30, 14, H4 - 50));

        // Woodgrain lines
        p4.setPen(QPen(QColor(40, 34, 28, 100), 1));
        p4.drawLine(W4 / 2 - 3, 30, W4 / 2 - 3, H4 - 20);
        p4.drawLine(W4 / 2 + 2, 30, W4 / 2 + 2, H4 - 20);

        // Steel climb steps on side of pole
        p4.setPen(QPen(QColor(150, 155, 165), 2));
        for (int py = 180; py < H4 - 60; py += 32) {
            if ((py / 32) % 2 == 0) {
                p4.drawLine(W4 / 2 + 7, py, W4 / 2 + 18, py);
                p4.drawLine(W4 / 2 + 18, py, W4 / 2 + 18, py - 6);
            } else {
                p4.drawLine(W4 / 2 - 7, py, W4 / 2 - 18, py);
                p4.drawLine(W4 / 2 - 18, py, W4 / 2 - 18, py - 6);
            }
        }

        // Upper Heavy Wooden Crossarm (Y = 65)
        p4.setBrush(QColor(78, 68, 56));
        p4.setPen(QPen(QColor(46, 40, 32), 1.5));
        p4.drawRect(18, 62, W4 - 36, 12);
        // Diagonal steel angle braces supporting upper crossarm
        p4.setPen(QPen(QColor(115, 122, 132), 2.5));
        p4.drawLine(35, 74, W4 / 2, 102);
        p4.drawLine(W4 - 35, 74, W4 / 2, 102);

        // Lower Secondary Crossarm (Y = 115)
        p4.setBrush(QColor(78, 68, 56));
        p4.setPen(QPen(QColor(46, 40, 32), 1.5));
        p4.drawRect(28, 112, W4 - 56, 10);
        // Braces
        p4.drawLine(45, 122, W4 / 2, 142);
        p4.drawLine(W4 - 45, 122, W4 / 2, 142);

        // Ceramic/Glass High-Voltage Insulators (Greenish glass & porcelain white)
        auto drawInsulator = [&](int ix, int iy) {
            p4.setBrush(QColor(180, 225, 210));
            p4.setPen(QPen(QColor(60, 95, 80), 1));
            p4.drawRoundedRect(ix - 5, iy - 14, 10, 14, 3, 3);
            p4.setBrush(QColor(235, 245, 240));
            p4.drawEllipse(ix - 3, iy - 16, 6, 5);
        };
        drawInsulator(26, 62);
        drawInsulator(58, 62);
        drawInsulator(W4 - 58, 62);
        drawInsulator(W4 - 26, 62);
        drawInsulator(38, 112);
        drawInsulator(W4 - 38, 112);

        // Cylindrical Electrical Distribution Transformer Can (Y = 138 to 195)
        p4.setBrush(QColor(120, 126, 136));
        p4.setPen(QPen(QColor(65, 70, 78), 2));
        p4.drawRoundedRect(W4 / 2 + 10, 138, 28, 56, 4, 4);
        // Transformer top cap & bushings
        p4.setBrush(QColor(155, 162, 172));
        p4.drawRect(W4 / 2 + 12, 134, 24, 5);
        p4.setBrush(QColor(200, 100, 60)); // Red bushing
        p4.drawRect(W4 / 2 + 18, 126, 6, 8);
        p4.drawRect(W4 / 2 + 28, 126, 6, 8);
        // Danger high voltage yellow label
        p4.setBrush(QColor(245, 205, 35));
        p4.setPen(Qt::NoPen);
        p4.drawRect(W4 / 2 + 16, 162, 16, 10);

        // Diagonal Galvanized Steel Guy Wire to ground
        p4.setPen(QPen(QColor(160, 168, 178), 2));
        p4.drawLine(W4 / 2 - 6, 115, 8, H4 - 10);
        // Yellow plastic guy wire guard at bottom
        p4.setPen(QPen(QColor(255, 220, 30), 5));
        p4.drawLine(18, H4 - 80, 8, H4 - 10);

        // Sagging Power & Telecom Wires extending to sides
        p4.setPen(QPen(QColor(32, 35, 42, 180), 1.8));
        // High voltage top wires
        p4.drawLine(0, 52, 26, 48);
        p4.drawLine(26, 48, 58, 48);
        p4.drawLine(W4 - 58, 48, W4 - 26, 48);
        p4.drawLine(W4 - 26, 48, W4, 52);
        // Secondary distribution wires
        p4.drawLine(0, 104, 38, 98);
        p4.drawLine(W4 - 38, 98, W4, 104);
        // Thick black fiber optic bundle at Y = 215
        p4.setPen(QPen(QColor(20, 22, 25), 3));
        p4.drawLine(0, 218, W4 / 2, 215);
        p4.drawLine(W4 / 2, 215, W4, 218);

        p4.end();
        m_scenery[SCENERY_UTILITY_POLE] = pole;
    }

    // Guardrail post
    {
        const int W = 50;
        const int H = 90;
        QImage rail(W, H, QImage::Format_ARGB32_Premultiplied);
        rail.fill(Qt::transparent);
        QPainter p(&rail);
        p.setRenderHint(QPainter::Antialiasing, true);

        p.fillRect(W / 2 - 4, 30, 8, H - 30, QColor(100, 105, 115));
        QLinearGradient gGrad(0, 20, 0, 45);
        gGrad.setColorAt(0.0, QColor(210, 215, 225));
        gGrad.setColorAt(0.5, QColor(140, 145, 155));
        gGrad.setColorAt(1.0, QColor(180, 185, 195));
        p.fillRect(0, 20, W, 25, gGrad);

        p.end();
        m_scenery[SCENERY_GUARDRAIL] = rail;
    }

    // Highway Gantry (Overhead Sign Bridge spanning across lanes)
    {
        const int W = 560;
        const int H = 200;
        QImage gantry(W, H, QImage::Format_ARGB32_Premultiplied);
        gantry.fill(Qt::transparent);
        QPainter p(&gantry);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Steel Pylons (Left & Right)
        auto drawPylon = [&](int px) {
            p.fillRect(px, 35, 14, H - 35, QColor(95, 105, 120));
            p.fillRect(px + 2, 35, 3, H - 35, QColor(160, 175, 195)); // Highlight
            // Truss cross bracing
            p.setPen(QPen(QColor(70, 80, 95), 2));
            for (int y = 45; y < H - 15; y += 22) {
                p.drawLine(px, y, px + 14, y + 20);
                p.drawLine(px + 14, y, px, y + 20);
            }
            // Heavy concrete foundation footing
            p.fillRect(px - 4, H - 18, 22, 18, QColor(130, 135, 145));
            p.fillRect(px - 2, H - 16, 18, 4, QColor(170, 175, 185));
        };
        drawPylon(28);
        drawPylon(W - 42);

        // Overhead Double Steel Crossbeam Truss
        QLinearGradient trussGrad(0, 25, 0, 60);
        trussGrad.setColorAt(0.0, QColor(135, 145, 160));
        trussGrad.setColorAt(0.5, QColor(90, 100, 115));
        trussGrad.setColorAt(1.0, QColor(65, 75, 90));
        p.fillRect(20, 30, W - 40, 26, trussGrad);
        p.setPen(QPen(QColor(180, 195, 215), 2));
        p.drawLine(20, 30, W - 20, 30);
        p.drawLine(20, 56, W - 20, 56);

        // Catwalk & Safety Railing on Top
        p.setPen(QPen(QColor(110, 120, 135), 2));
        p.drawLine(20, 18, W - 20, 18);
        for (int rx = 35; rx < W - 30; rx += 28) {
            p.drawLine(rx, 18, rx, 30);
        }

        // Truss Zigzag Bracing
        p.setPen(QPen(QColor(60, 70, 82), 2));
        for (int bx = 28; bx < W - 45; bx += 32) {
            p.drawLine(bx, 30, bx + 16, 56);
            p.drawLine(bx + 16, 56, bx + 32, 30);
        }

        // Green Highway Overhead Sign 1 (Left / Fast Lanes)
        {
            int sx = 65, sy = 60, sw = 210, sh = 82;
            p.fillRect(sx, sy, sw, sh, QColor(14, 118, 56));
            p.setPen(QPen(QColor(245, 245, 250), 3));
            p.drawRect(sx + 3, sy + 3, sw - 6, sh - 6);

            // Exit tab
            p.fillRect(sx + 6, sy - 14, 72, 16, QColor(14, 118, 56));
            p.setPen(QPen(QColor(245, 245, 250), 2));
            p.drawRect(sx + 6, sy - 14, 72, 16);
            QFont tabF("Arial", 8, QFont::Bold);
            p.setFont(tabF);
            p.setPen(Qt::white);
            p.drawText(QRect(sx + 6, sy - 14, 72, 16), Qt::AlignCenter, "EXIT 28A");

            QFont titleF("Arial", 11, QFont::Bold);
            p.setFont(titleF);
            p.drawText(QRect(sx + 8, sy + 8, sw - 16, 24), Qt::AlignCenter, "WEST 101 EXPRESS");
            QFont subF("Arial", 9, QFont::DemiBold);
            p.setFont(subF);
            p.drawText(QRect(sx + 8, sy + 32, sw - 16, 20), Qt::AlignCenter, "OCEAN SHORE PKWY");
            QFont arrowF("Arial", 12, QFont::Bold);
            p.setFont(arrowF);
            p.drawText(QRect(sx + 8, sy + 52, sw - 16, 24), Qt::AlignCenter, "⬆  THRU TRAFFIC  ⬆");
        }

        // Green Highway Overhead Sign 2 (Right / Exit Lanes)
        {
            int sx = 295, sy = 60, sw = 175, sh = 82;
            p.fillRect(sx, sy, sw, sh, QColor(14, 118, 56));
            p.setPen(QPen(QColor(245, 245, 250), 3));
            p.drawRect(sx + 3, sy + 3, sw - 6, sh - 6);

            // Exit tab
            p.fillRect(sx + 6, sy - 14, 72, 16, QColor(14, 118, 56));
            p.setPen(QPen(QColor(245, 245, 250), 2));
            p.drawRect(sx + 6, sy - 14, 72, 16);
            QFont tabF("Arial", 8, QFont::Bold);
            p.setFont(tabF);
            p.setPen(Qt::white);
            p.drawText(QRect(sx + 6, sy - 14, 72, 16), Qt::AlignCenter, "EXIT 28B");

            QFont titleF("Arial", 10, QFont::Bold);
            p.setFont(titleF);
            p.drawText(QRect(sx + 6, sy + 8, sw - 12, 22), Qt::AlignCenter, "MARINA & BAY");
            QFont subF("Arial", 8, QFont::DemiBold);
            p.setFont(subF);
            p.drawText(QRect(sx + 6, sy + 30, sw - 12, 20), Qt::AlignCenter, "HARBOR BLVD");
            QFont arrowF("Arial", 12, QFont::Bold);
            p.setFont(arrowF);
            p.setPen(QColor(255, 230, 80));
            p.drawText(QRect(sx + 6, sy + 52, sw - 12, 24), Qt::AlignCenter, "EXIT ONLY ↗");
        }

        // Amber LED Speed / Travel Time Matrix
        {
            int sx = 485, sy = 64, sw = 45, sh = 74;
            p.fillRect(sx, sy, sw, sh, QColor(15, 18, 24));
            p.setPen(QPen(QColor(45, 55, 70), 2));
            p.drawRect(sx, sy, sw, sh);
            QFont ledF("Arial", 8, QFont::Bold);
            p.setFont(ledF);
            p.setPen(QColor(255, 180, 20));
            p.drawText(QRect(sx + 2, sy + 6, sw - 4, 18), Qt::AlignCenter, "LIMIT");
            QFont numF("Arial", 14, QFont::Bold);
            p.setFont(numF);
            p.setPen(QColor(255, 220, 60));
            p.drawText(QRect(sx + 2, sy + 24, sw - 4, 26), Qt::AlignCenter, "120");
            QFont kmhF("Arial", 7, QFont::Normal);
            p.setFont(kmhF);
            p.setPen(QColor(255, 180, 20));
            p.drawText(QRect(sx + 2, sy + 50, sw - 4, 18), Qt::AlignCenter, "KM/H");
        }

        p.end();
        m_scenery[SCENERY_HIGHWAY_GANTRY] = gantry;
    }

    // Wind Turbine (Modern Aerodynamic Turbine with Rotor Blades)
    {
        const int W = 220;
        const int H = 340;
        QImage turbine(W, H, QImage::Format_ARGB32_Premultiplied);
        turbine.fill(Qt::transparent);
        QPainter p(&turbine);
        p.setRenderHint(QPainter::Antialiasing, true);

        int hubX = W / 2;
        int hubY = 120;

        // Tapered Steel Tubular Tower
        QPolygon tower;
        tower << QPoint(hubX - 6, hubY + 6) << QPoint(hubX + 6, hubY + 6)
              << QPoint(hubX + 16, H) << QPoint(hubX - 16, H);
        QLinearGradient towerGrad(hubX - 16, 0, hubX + 16, 0);
        towerGrad.setColorAt(0.0, QColor(190, 195, 205));
        towerGrad.setColorAt(0.4, QColor(245, 248, 252));
        towerGrad.setColorAt(1.0, QColor(165, 172, 182));
        p.setBrush(towerGrad);
        p.setPen(Qt::NoPen);
        p.drawPolygon(tower);

        // Concrete Foundation Pad
        p.fillRect(hubX - 22, H - 10, 44, 10, QColor(120, 125, 135));

        // Nacelle (Generator Housing)
        QLinearGradient nacGrad(hubX - 18, hubY - 12, hubX + 22, hubY + 8);
        nacGrad.setColorAt(0.0, QColor(250, 252, 255));
        nacGrad.setColorAt(1.0, QColor(175, 182, 192));
        p.setBrush(nacGrad);
        p.drawRoundedRect(hubX - 20, hubY - 10, 42, 18, 6, 6);

        // Aviation Red Strobe Beacon on Nacelle
        p.setBrush(QColor(255, 30, 30));
        p.drawEllipse(hubX - 2, hubY - 14, 4, 4);

        // Rotor Blades (3 blades at 120 degrees apart)
        auto drawBlade = [&](qreal angleDeg) {
            p.save();
            p.translate(hubX, hubY);
            p.rotate(angleDeg);

            QPainterPath blade;
            blade.moveTo(-2, 0);
            blade.cubicTo(-6, -30, -5, -75, -2, -105);
            blade.lineTo(0, -108);
            blade.lineTo(2, -105);
            blade.cubicTo(5, -75, 6, -30, 2, 0);
            blade.closeSubpath();

            QLinearGradient bGrad(-6, 0, 6, 0);
            bGrad.setColorAt(0.0, QColor(230, 235, 242));
            bGrad.setColorAt(0.5, QColor(255, 255, 255));
            bGrad.setColorAt(1.0, QColor(195, 202, 212));
            p.setBrush(bGrad);
            p.setPen(Qt::NoPen);
            p.drawPath(blade);

            // Red safety tip stripe
            p.fillRect(-2, -108, 4, 14, QColor(220, 35, 35));

            p.restore();
        };

        drawBlade(0);   // Blade 1: pointing up
        drawBlade(120); // Blade 2: pointing down-right
        drawBlade(240); // Blade 3: pointing down-left

        // Central Rotor Spinner Dome
        QRadialGradient hubGrad(hubX - 2, hubY - 2, 10);
        hubGrad.setColorAt(0.0, QColor(255, 255, 255));
        hubGrad.setColorAt(1.0, QColor(160, 168, 178));
        p.setBrush(hubGrad);
        p.drawEllipse(hubX - 8, hubY - 8, 16, 16);

        p.end();
        m_scenery[SCENERY_WIND_TURBINE] = turbine;
    }

    // Canyon Rock Arch (3D Multi-Faceted Gouraud Sandstone Archway + Phong Mineral Specular Ridge)
    {
        const int W = 320;
        const int H = 240;
        QImage arch(W, H, QImage::Format_ARGB32_Premultiplied);
        arch.fill(Qt::transparent);
        QPainter p(&arch);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Natural Sandstone Arch Formation
        QPainterPath rockBody;
        rockBody.moveTo(10, H);
        rockBody.lineTo(20, H * 0.45);
        rockBody.cubicTo(35, H * 0.15, 80, 15, W * 0.5, 12);
        rockBody.cubicTo(W * 0.78, 15, W - 35, H * 0.18, W - 15, H * 0.5);
        rockBody.lineTo(W - 5, H);
        rockBody.lineTo(W - 75, H);
        rockBody.cubicTo(W - 85, H * 0.65, W - 110, H * 0.38, W * 0.5, H * 0.36);
        rockBody.cubicTo(110, H * 0.38, 85, H * 0.65, 75, H);
        rockBody.closeSubpath();

        // 3D Gouraud diffuse gradient across sandstone arch volume
        QLinearGradient rGrad(35, 8, 275, H);
        rGrad.setColorAt(0.0, QColor(242, 148, 92));
        rGrad.setColorAt(0.28, QColor(202, 102, 56));
        rGrad.setColorAt(0.62, QColor(142, 56, 30));
        rGrad.setColorAt(1.0, QColor(68, 22, 12));
        p.setBrush(rGrad);
        p.setPen(QPen(QColor(52, 16, 10), 2));
        p.drawPath(rockBody);

        // 3D Recessed Underside Vault Shadow (Ambient Occlusion inside the arch soffit)
        p.save();
        p.setClipPath(rockBody);
        QPainterPath innerVault;
        innerVault.moveTo(64, H);
        innerVault.cubicTo(76, H * 0.58, 104, H * 0.32, W * 0.5, H * 0.30);
        innerVault.cubicTo(W - 104, H * 0.32, W - 76, H * 0.58, W - 64, H);
        innerVault.lineTo(W - 75, H);
        innerVault.cubicTo(W - 85, H * 0.65, W - 110, H * 0.38, W * 0.5, H * 0.36);
        innerVault.cubicTo(110, H * 0.38, 85, H * 0.65, 75, H);
        innerVault.closeSubpath();
        p.setBrush(QColor(34, 10, 6, 200));
        p.setPen(Qt::NoPen);
        p.drawPath(innerVault);

        // 3D Phong Specular Mineral Hotspot on Upper Sunlit Arch Crown
        QRadialGradient archPhong(W * 0.36, 26, 95);
        archPhong.setColorAt(0.0, QColor(255, 220, 170, 165));
        archPhong.setColorAt(0.45, QColor(255, 175, 110, 75));
        archPhong.setColorAt(1.0, QColor(255, 150, 90, 0));
        p.setBrush(archPhong);
        p.drawEllipse(QPointF(W * 0.36, 26), 95, 32);
        p.restore();

        // Sedimentary 3D Rock Facet Striations & Phong Ridge Creases
        p.setPen(QPen(QColor(255, 185, 125, 175), 2.5));
        p.drawLine(40, H * 0.32, W - 55, H * 0.34);
        p.setPen(QPen(QColor(95, 32, 16, 195), 3));
        p.drawLine(26, H * 0.48, 85, H * 0.52);
        p.drawLine(W - 85, H * 0.52, W - 22, H * 0.49);
        p.setPen(QPen(QColor(255, 205, 145, 155), 2.2));
        p.drawLine(68, H * 0.20, W - 78, H * 0.22);

        p.end();
        m_scenery[SCENERY_ROCK_ARCH] = arch;
    }
}
