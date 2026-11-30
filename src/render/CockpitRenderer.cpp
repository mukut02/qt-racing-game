#include "RasterRenderer.h"
#include "FrameProfiler.h"
#include "FxRandom.h"
#include "GameData.h"
#include "NetworkManager.h"
#include <QtMath>
#include <QPainterPath>
#include <QPolygonF>
#include <QRandomGenerator>

struct RenderableSprite {
    qreal camZ = 0;
    qreal screenX = 0;
    qreal screenY = 0;
    qreal scale = 0;
    QImage sprite;
    int width = 0;
    int height = 0;
    qreal rotation = 0;
    bool drawSkidSmoke = false;
    qreal anchorYRatio = 1.0;
    qreal clipY = 99999.0;
    qreal opacity = 1.0;
    bool isCar = false;
    bool showRear = true;
    bool isBraking = false;
    QString racerTag;
    int racerPos = 0;
    int racerId = 0;
    bool isRemotePlayer = false;
};

void RasterRenderer::renderSidewaysPOV(QPainter& p, const GameEngine& engine, int w, int h, bool lookLeft) {
    const PlayerCar& player = engine.getRenderPlayer();
    const QVector<NPCCar>& traffic = engine.getRenderTraffic();
    int totalTrackLen = engine.getTrack().trackLength();

    // 1. Panoramic Sky & Horizon Backdrop
    const QImage& bg = RasterAssets::instance().getBackdrop(engine.getCurrentTheme(), engine.getTimeOfDay());
    int bgW = bg.width();
    int bgOffset = (int)(m_cameraHeading * 420.0 + (lookLeft ? -w * 0.55 : w * 0.55)) % bgW;
    p.drawImage(QRect(-bgOffset, 0, bgW, h * 0.65), bg);
    p.drawImage(QRect(-bgOffset + bgW, 0, bgW, h * 0.65), bg);
    if (bgOffset > 0) {
        p.drawImage(QRect(-bgOffset - bgW, 0, bgW, h * 0.65), bg);
    }

    // 2. Ground and asphalt scrolling sideways.
    int dir = lookLeft ? -1 : 1;
    QLinearGradient aspGrad(0, 250, 0, h);
    aspGrad.setColorAt(0.0, QColor(54, 58, 65));
    aspGrad.setColorAt(0.35, QColor(42, 45, 52));
    aspGrad.setColorAt(1.0, QColor(28, 30, 35));
    p.fillRect(0, 250, w, h - 250, aspGrad);

    // High-speed sideways motion lines & lane dashes
    int scrollX = (int)(player.worldZ * 8.0 * dir) % 180;
    for (int lx = -180 + scrollX; lx < w + 180; lx += 180) {
        p.fillRect(lx, 385, 110, 6, QColor(240, 240, 245, 140));    // Lane dividing dash
        p.fillRect(lx + 45, 425, 80, 4, QColor(240, 240, 245, 85)); // Asphalt speed line
    }
    // Solid highway edge line
    p.fillRect(0, 320, w, 8, QColor(245, 245, 250, 190));

    // Roadside Guardrail
    QLinearGradient railGrad(0, 288, 0, 315);
    railGrad.setColorAt(0.0, QColor(215, 220, 230));
    railGrad.setColorAt(0.5, QColor(140, 145, 155));
    railGrad.setColorAt(1.0, QColor(185, 190, 200));
    p.fillRect(0, 288, w, 27, railGrad);
    p.setPen(QColor(80, 85, 95));
    p.drawLine(0, 288, w, 288);
    p.drawLine(0, 315, w, 315);

    // Repeating vertical posts
    int postSpacing = 85;
    int postScroll = (int)(player.worldZ * 4.2 * dir) % postSpacing;
    for (int px = -postSpacing + postScroll; px < w + postSpacing; px += postSpacing) {
        p.fillRect(px, 305, 8, 38, QColor(100, 105, 115));
    }

    // 1. Towering Elevated Highway Hoardings & Neon Billboards passing by
    int hoardSpacing = 680;
    int hoardScroll = (int)(player.worldZ * 2.6 * dir) % hoardSpacing;
    for (int hx = -hoardSpacing + hoardScroll; hx < w + hoardSpacing; hx += hoardSpacing) {
        int boardIndex = (int)((player.worldZ * 2.6 * dir - hx) / hoardSpacing);
        SceneryType btype = (qAbs(boardIndex) % 2 == 0) ? SCENERY_HOARDING_NEON : SCENERY_BILLBOARD_1;
        const QImage& bImg = RasterAssets::instance().getScenery(btype);
        int bw = qRound(bImg.width() * 0.72);
        int bh = qRound(bImg.height() * 0.72);
        p.drawImage(QRect(hx, 320 - bh, bw, bh), bImg);
    }

    // 2. Roadside Scenery (Trees / Streetlights passing by sideways)
    int scenSpacing = 440;
    int scenScroll = (int)(player.worldZ * 3.4 * dir) % scenSpacing;
    for (int sx = -scenSpacing + scenScroll; sx < w + scenSpacing; sx += scenSpacing) {
        SceneryType stype = (engine.getCurrentTheme() == THEME_SUNSET_COAST) ? SCENERY_PALM_TREE : SCENERY_STREETLIGHT;
        const QImage& treeImg = RasterAssets::instance().getScenery(stype);
        p.drawImage(QRect(sx, 120, treeImg.width() * 0.9, treeImg.height() * 0.9), treeImg);
    }

    // 3. Roadside Utility / Telegraph Poles with Overhead Catenary Wires
    int poleSpacing = 280;
    int poleScroll = (int)(player.worldZ * 4.2 * dir) % poleSpacing;
    int prevPoleX = -9999;
    int prevPoleY = 0;
    for (int px = -poleSpacing + poleScroll; px < w + poleSpacing; px += poleSpacing) {
        const QImage& poleImg = RasterAssets::instance().getScenery(SCENERY_UTILITY_POLE);
        int pw = qRound(poleImg.width() * 0.75);
        int ph = qRound(poleImg.height() * 0.75);
        int py = 325 - ph;
        p.drawImage(QRect(px - pw / 2, py, pw, ph), poleImg);

        // Sagging overhead power lines between adjacent utility poles
        if (prevPoleX != -9999) {
            p.setPen(QPen(QColor(22, 26, 32, 175), 1.8));
            QPainterPath wirePath1;
            wirePath1.moveTo(prevPoleX, prevPoleY + 45);
            wirePath1.quadTo((prevPoleX + px) / 2, prevPoleY + 68, px, py + 45);
            p.drawPath(wirePath1);

            QPainterPath wirePath2;
            wirePath2.moveTo(prevPoleX, prevPoleY + 85);
            wirePath2.quadTo((prevPoleX + px) / 2, prevPoleY + 104, px, py + 85);
            p.drawPath(wirePath2);
        }
        prevPoleX = px;
        prevPoleY = py;
    }

    // 3. Adjacent NPC Cars Passing / Cruising Alongside
    for (const NPCCar& npc : traffic) {
        qreal relZ = npc.worldZ - player.worldZ;
        if (relZ < -totalTrackLen / 2) {
            relZ += totalTrackLen;
        }
        if (relZ > totalTrackLen / 2) {
            relZ -= totalTrackLen;
        }

        qreal lateralDist = npc.x - player.x;
        bool inTargetLane = lookLeft ? (lateralDist < -0.15) : (lateralDist > 0.15);

        if (inTargetLane && qAbs(relZ) < 180) {
            // Center of the panoramic window opening
            int winCenterX = lookLeft ? qRound(w * 0.45) : qRound(w * 0.58);

            // Longitudinal position: car ahead moves towards front A-pillar, car behind moves towards rear B-pillar
            int carX = lookLeft ? qRound(winCenterX + relZ * 3.8) : qRound(winCenterX - relZ * 3.8);
            int carY = qRound(355 + player.pitchG * 50.0);

            // Distance scaling (adjacent lane vs two lanes over)
            qreal distFactor = (qAbs(lateralDist) < 0.6) ? 1.05 : 0.82;
            int carW = qRound(380 * distFactor);
            int carH = qRound(160 * distFactor);

            // Orientation logic:
            // When looking left:
            //   Same-direction cars travel forward -> facing right on screen (facingLeft = false)
            //   Oncoming cars travel opposite -> facing left on screen (facingLeft = true)
            // When looking right:
            //   Same-direction cars travel forward -> facing left on screen (facingLeft = true)
            //   Oncoming cars travel opposite -> facing right on screen (facingLeft = false)
            bool spriteFacingLeft = lookLeft ? npc.isOncoming : !npc.isOncoming;
            const QImage& sideSprite = RasterAssets::instance().getVehicleSide(npc.type, spriteFacingLeft);

            // Soft contact drop shadow
            p.setBrush(QColor(8, 10, 14, 190));
            p.setPen(Qt::NoPen);
            p.drawEllipse(carX - carW / 2 + 10, carY + carH / 2 - 14, carW - 20, 24);

            // Side profile of the NPC car.
            QRect carRect(carX - carW / 2, carY - carH / 2, carW, carH);
            p.drawImage(carRect, sideSprite);

            // Volumetric glowing brake light if braking!
            if (npc.isBraking) {
                int brakeX = spriteFacingLeft ? carX + carW / 2 - 15 : carX - carW / 2 + 15;
                int brakeY = carY + 8;
                QRadialGradient bGlow(brakeX, brakeY, 65);
                bGlow.setColorAt(0.0, QColor(255, 30, 30, 200));
                bGlow.setColorAt(0.4, QColor(255, 30, 30, 90));
                bGlow.setColorAt(1.0, QColor(255, 30, 30, 0));
                p.setBrush(bGlow);
                p.drawEllipse(brakeX - 45, brakeY - 35, 90, 70);
            }

            // Flashing amber turn signal repeater if signaling
            if ((npc.turnLeft || npc.turnRight) && npc.blinkerFlash) {
                int blinkX = spriteFacingLeft ? carX - carW / 4 : carX + carW / 4;
                int blinkY = carY + 6;
                QRadialGradient tGlow(blinkX, blinkY, 40);
                tGlow.setColorAt(0.0, QColor(255, 180, 20, 220));
                tGlow.setColorAt(0.5, QColor(255, 180, 20, 90));
                tGlow.setColorAt(1.0, QColor(255, 180, 20, 0));
                p.setBrush(tGlow);
                p.drawEllipse(blinkX - 25, blinkY - 20, 50, 40);
            }
        }
    }

    // 4. Interior Cockpit Frame Overlay (Frames the Window Naturally)
    if (lookLeft) {
        p.drawImage(QRect(0, 0, w, h), RasterAssets::instance().getLeftCockpitPOV());
    } else {
        p.drawImage(QRect(0, 0, w, h), RasterAssets::instance().getRightCockpitPOV());
    }

    // 5. Real-Time Exterior Side Mirror on Door Frame
    const int mw = 145;
    const int mh = 90;
    int mx = lookLeft ? qRound(w * 0.65 + 8) : qRound(w * 0.28 + 8);
    int my = 338;
    {
        QImage mirBuffer(mw, mh, QImage::Format_ARGB32_Premultiplied);
        mirBuffer.fill(QColor(14, 18, 26));
        QPainter mp(&mirBuffer);
        mp.setRenderHint(QPainter::Antialiasing, true);
        const QImage& bgImg = RasterAssets::instance().getBackdrop(engine.getCurrentTheme(), engine.getTimeOfDay());
        mp.drawImage(QRect(0, 0, mw, mh * 0.6), bgImg);
        qreal mirAngle = lookLeft ? -engine.getTrack().getInfo().roadWidth * 0.45 : engine.getTrack().getInfo().roadWidth * 0.45;
        renderRoad(mp, engine, mw, mh, true, mirAngle);
        renderSceneryAndCars(mp, engine, mw, mh, true, mirAngle);
        mp.fillRect(0, 0, mw, mh, QColor(20, 50, 90, 40));
        mp.end();

        QPainterPath mirClip;
        mirClip.addRoundedRect(mx, my, mw - 25, mh - 18, 8, 8);
        p.save();
        p.setClipPath(mirClip);
        p.drawImage(mx, my, mirBuffer);
        p.restore();
    }

    // 6. Tempered Automotive Glass Refraction Sheen
    p.save();
    QLinearGradient winSheen(200, 35, 550, 460);
    winSheen.setColorAt(0.0, QColor(255, 255, 255, 0));
    winSheen.setColorAt(0.45, QColor(240, 248, 255, 18));
    winSheen.setColorAt(0.55, QColor(240, 248, 255, 26));
    winSheen.setColorAt(0.70, QColor(255, 255, 255, 0));
    p.setBrush(winSheen);
    p.setPen(Qt::NoPen);
    p.drawRect(lookLeft ? 60 : 240, 35, (int)(w * 0.65), 440);
    p.restore();

    // 7. Small speed readout in the bottom corner
    int hudX = lookLeft ? w - 240 : 30;
    int hudY = h - 120;
    p.setBrush(QColor(12, 14, 18, 210));
    p.setPen(QPen(QColor(0, 210, 255, 180), 1));
    p.drawRoundedRect(hudX, hudY, 210, 85, 8, 8);

    p.setFont(QFont("Arial", 9, QFont::Bold));
    p.setPen(QColor(0, 220, 255));
    p.drawText(hudX + 12, hudY + 22, lookLeft ? "SIDE POV: LEFT [Q]" : "SIDE POV: RIGHT [E]");

    p.setFont(QFont("Arial", 20, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(hudX + 12, hudY + 54, QString::number(shownSpeed(player.speed)));
    p.setFont(QFont("Arial", 10, QFont::Bold));
    p.setPen(QColor(180, 185, 195));
    p.drawText(hudX + 75, hudY + 54, speedUnit());

    p.setPen(QColor(255, 210, 30));
    p.drawText(hudX + 130, hudY + 54, QString("GEAR %1").arg(player.gear));

    // Mini RPM Bar
    p.fillRect(hudX + 12, hudY + 66, 186, 6, QColor(25, 28, 35));
    qreal rpmRatio = qBound(0.0, (player.rpm - 900.0) / 7100.0, 1.0);
    p.fillRect(hudX + 12, hudY + 66, qRound(186 * rpmRatio), 6, QColor(0, 230, 255));
}

void RasterRenderer::renderDynamicGlassReflections(QPainter& p, const GameEngine& engine, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();

    // 1. Sun glare sweeping across the view on curves.
    if (engine.getTimeOfDay() != TIME_NIGHT) {
        const QImage& glare = RasterAssets::instance().getSunGlare();
        int glareX = qRound(w * 0.45 + player.sunGlareX);
        int glareY = qRound(h * 0.18 + player.pitchG * 40.0);

        p.save();
        p.setOpacity(0.65);
        p.drawImage(glareX - glare.width() / 2, glareY - glare.height() / 2, glare);
        p.restore();
    }

    // 2. Translucent Ambient Scenery Reflection rolling down windshield
    int scrollY = (int)player.glassReflectionOffset % 180;
    QLinearGradient glassReflect(0, 120 + scrollY, 0, 320 + scrollY);
    glassReflect.setColorAt(0.0, QColor(255, 255, 255, 0));
    glassReflect.setColorAt(0.5, QColor(230, 240, 255, 18));
    glassReflect.setColorAt(1.0, QColor(255, 255, 255, 0));

    QPolygonF glassZone;
    glassZone << QPointF(200, 130) << QPointF(w - 200, 130) << QPointF(w - 270, 460) << QPointF(270, 460);
    p.setBrush(glassReflect);
    p.setPen(Qt::NoPen);
    p.drawPolygon(glassZone);

    if (!m_hud.glassEffects) {
        return;
    }

    // 3. Glass layers (K1). The windshield opening in base 1280 x 720 units, the same outline the glass effects use.
    const qreal gsx = w / 1280.0, gsy = h / 720.0;
    QPainterPath glass;
    glass.addPolygon(QPolygonF({QPointF(200 * gsx, 42 * gsy), QPointF(1082 * gsx, 42 * gsy), QPointF(1124 * gsx, 484 * gsy),
                                QPointF(612 * gsx, 440 * gsy), QPointF(150 * gsx, 478 * gsy)}));
    glass.closeSubpath();

    // The reflection (dash band mirrored onto the lower glass, sky shimmer on the upper glass, and a warm cabin glow at
    // night) and the dirt sprite are built once per window size. Only their opacity changes from frame to frame.
    if (m_glassLayerSize != QSize(w, h) || m_glassReflection.isNull()) {
        m_glassLayerSize = QSize(w, h);
        m_glassReflection = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        m_glassReflection.fill(Qt::transparent);
        {
            QPainter g(&m_glassReflection);
            g.setRenderHint(QPainter::Antialiasing, true);
            g.setClipPath(glass);
            // the dash top, mirrored: a soft dark band that is strongest where the glass meets the dash
            QLinearGradient dash(0, 300 * gsy, 0, 448 * gsy);
            dash.setColorAt(0.0, QColor(18, 24, 34, 0));
            dash.setColorAt(0.7, QColor(18, 24, 34, 42));
            dash.setColorAt(1.0, QColor(14, 18, 26, 76));
            g.fillRect(QRectF(0, 300 * gsy, w, 150 * gsy), dash);
            // sky shimmer on the upper glass
            QLinearGradient sky(0, 42 * gsy, 0, 300 * gsy);
            sky.setColorAt(0.0, QColor(190, 215, 255, 34));
            sky.setColorAt(0.45, QColor(210, 230, 255, 10));
            sky.setColorAt(1.0, QColor(210, 230, 255, 0));
            g.fillRect(QRectF(0, 42 * gsy, w, 258 * gsy), sky);
            // warm cabin light glow low on the glass (shown at full strength only at night)
            QRadialGradient cabin(QPointF(w * 0.5, 470 * gsy), w * 0.36);
            cabin.setColorAt(0.0, QColor(255, 196, 120, 40));
            cabin.setColorAt(1.0, QColor(255, 196, 120, 0));
            g.fillRect(QRectF(0, 300 * gsy, w, 180 * gsy), cabin);
            g.end();
        }
        m_glassDirtScaled = RasterAssets::instance().getGlassDirt().scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    // Dirt level. The cap grows along the track (worldZ, wrapping every 60 000 units) between 0.1 and 0.6. The glass gets
    // dirtier with the distance driven, is wiped clean when a wiper pass finishes (the blade turns back at the bottom),
    // and rain washes it down. Deterministic: it depends only on the simulation state and the frame time.
    const bool night = engine.getTimeOfDay() == TIME_NIGHT;
    const bool rainy = engine.weather() == WEATHER_RAIN;
    const bool foggy = engine.weather() == WEATHER_FOG;
    const qreal dirtCap = (rainy ? 0.12 : 0.1) + std::fmod(qMax(0.0, player.worldZ), 60000.0) / 60000.0 * (rainy ? 0.1 : 0.5);
    if (!m_dirtInit) {
        m_dirt = dirtCap;
        m_dirtPrevZ = player.worldZ;
        m_prevWiperDir = player.wiperDirection;
        m_dirtInit = true;
    }
    const qreal travelled = qMax(0.0, player.worldZ - m_dirtPrevZ);
    m_dirtPrevZ = player.worldZ;
    if (player.wipersActive && player.wiperDirection > 0 && m_prevWiperDir < 0) {
        m_dirt = 0.0; // a wiper pass: clean
    }
    m_prevWiperDir = player.wiperDirection;
    m_dirt = qMin(dirtCap, m_dirt + travelled / 60000.0 * 0.5);
    if (rainy) {
        m_dirt *= std::exp(-m_frameDt * 0.6); // rain washes the glass down
    }
    m_dirt = qBound(0.0, m_dirt, 0.6);

    // Reflection strength: strong at night (the cabin light is on), faint by day, weaker in rain and fog.
    qreal reflectionOpacity = night ? 1.0 : 0.5;
    if (rainy || foggy) {
        reflectionOpacity *= 0.5;
    }

    p.save();
    p.setClipPath(glass);
    p.setOpacity(reflectionOpacity);
    p.drawImage(0, 0, m_glassReflection);
    p.setOpacity(qMin(0.55, m_dirt * 0.9));
    p.drawImage(0, 0, m_glassDirtScaled);
    p.restore();
}

void RasterRenderer::renderAnimatedWipers(QPainter& p, const GameEngine& engine, int w, int h, int dashX, int dashY) {
    const PlayerCar& player = engine.getRenderPlayer();
    const QImage& wiper = RasterAssets::instance().getWiperBlade();

    // Both arms pivot on the lower edge of the windshield (the dash top, measured on the 1280 x 720 dash image: about
    // y = 438 at x = 600 and y = 462 at x = 930) and rest pointing left along it. Positions and size scale with the
    // window, because the dash image does. They sweep up by wiperAngle (0 to 72 degrees).
    const qreal sx = w / 1280.0, sy = h / 720.0;
    struct Arm { qreal x, y, restDeg; };
    static const Arm arms[2] = {{600.0, 438.0, -90.0}, {930.0, 462.0, -86.0}};
    for (const Arm& a : arms) {
        p.save();
        p.translate(dashX + a.x * sx, dashY + a.y * sy);
        p.scale(sx, sx);
        p.rotate(a.restDeg + player.wiperAngle);
        p.drawImage(-wiper.width() / 2, -wiper.height() + 10, wiper);
        p.restore();
    }
}

void RasterRenderer::renderWindshieldHolographicHUD(QPainter& p, const GameEngine& engine, int w, int h, int dashX, int dashY) {
    const PlayerCar& player = engine.getRenderPlayer();

    // Head-up readout in the lower centre of the glass, just above the dash line: it no longer sits on top of the road in
    // the left lane, the rival labels or the steering wheel. It moves with the window size.
    int hudX = dashX + qRound(640.0 * w / 1280.0);
    int hudY = dashY + qRound(385.0 * h / 720.0);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setOpacity(0.88);

    // 1. Corner brackets around the readout
    p.setPen(QPen(QColor(0, 240, 255, 120), 1.5));
    p.drawLine(hudX - 85, hudY - 26, hudX - 95, hudY - 26);
    p.drawLine(hudX - 95, hudY - 26, hudX - 95, hudY + 38);
    p.drawLine(hudX - 95, hudY + 38, hudX - 85, hudY + 38);

    p.drawLine(hudX + 85, hudY - 26, hudX + 95, hudY - 26);
    p.drawLine(hudX + 95, hudY - 26, hudX + 95, hudY + 38);
    p.drawLine(hudX + 95, hudY + 38, hudX + 85, hudY + 38);

    // 2. Large Glowing Digital Speed Readout
    QFont spdFont("Arial", 22, QFont::Bold);
    p.setFont(spdFont);
    p.setPen(QColor(0, 240, 255));
    p.drawText(QRect(hudX - 90, hudY - 22, 110, 32), Qt::AlignRight | Qt::AlignVCenter, QString("%1").arg(shownSpeed(player.speed)));

    QFont unitFont("Arial", 8, QFont::Bold);
    p.setFont(unitFont);
    p.setPen(QColor(0, 200, 230, 180));
    p.drawText(QRect(hudX + 26, hudY - 8, 45, 16), Qt::AlignLeft, speedUnit());

    // 3. Glowing Race Gear Badge
    QString gearStr;
    QColor gearCol = QColor(0, 240, 255);
    if (player.gear == -1) {
        gearStr = "R";
        gearCol = QColor(255, 50, 50);
    } else if (player.gear == 0) {
        gearStr = "N";
        gearCol = QColor(255, 200, 40);
    } else {
        gearStr = QString("D%1").arg(player.gear);
    }

    QRect gearBox(hudX + 24, hudY - 24, 32, 18);
    p.setBrush(QColor(gearCol.red(), gearCol.green(), gearCol.blue(), 35));
    p.setPen(QPen(gearCol, 1));
    p.drawRoundedRect(gearBox, 3, 3);
    QFont gf("Arial", 8, QFont::Bold);
    p.setFont(gf);
    p.setPen(gearCol);
    p.drawText(gearBox, Qt::AlignCenter, gearStr);

    // 4. Multi-Stage LED Shift Lights Tachometer (12 discrete glowing blocks)
    qreal rpmRatio = qBound(0.0, (player.rpm - 800) / 7200.0, 1.0);
    int totalLed = 12;
    int ledW = 10;
    int ledH = 4;
    int ledGap = 2;
    int startLedX = hudX - 70;
    int ledY = hudY + 16;

    int litLeds = qRound(rpmRatio * totalLed);
    for (int i = 0; i < totalLed; ++i) {
        QRect ledRect(startLedX + i * (ledW + ledGap), ledY, ledW, ledH);
        if (i < litLeds) {
            QColor ledCol = (i < 6) ? goodColor() : ((i < 9) ? warnColor() : badColor());
            if (rpmRatio > 0.94 && (m_hud.reducedMotion || (int)(m_rainAnimTime * 20) % 2 == 0)) { // reduced: solid, never strobing
                ledCol = QColor(255, 255, 255); // Flashing white shift warning!
            }
            p.fillRect(ledRect, ledCol);
        } else {
            p.fillRect(ledRect, QColor(0, 60, 80, 80));
        }
    }

    // 5. Turbo boost indicator.
    p.setPen(QColor(0, 180, 220, 150));
    QFont bf("Arial", 6, QFont::Bold);
    p.setFont(bf);
    p.drawText(startLedX, ledY + 14, QString("BOOST  %1 BAR").arg(QString::number(player.boostBar * 1.6, 'f', 1)));

    p.restore();
}

void RasterRenderer::renderNightHeadlights(QPainter& p, const GameEngine& engine, int w, int h) {
    Q_UNUSED(engine);
    const QImage& beam = RasterAssets::instance().getHeadlightBeam();
    QRect beamRect(w / 2 - 380, h / 2 + 10, 760, h / 2 - 10);
    p.drawImage(beamRect, beam);
}

// A strip of the backdrop for a mirror. scale is source pixels per mirror pixel, so the sky keeps its proportions (it is never
// squeezed or stretched). The strip wraps at the image edge by drawing a second piece. startX is a source column in any range.
static void drawSkyStrip(QPainter& p, const QImage& bg, qreal dx, qreal dy, qreal dw, qreal dh, qreal startX, qreal scale) {
    const qreal bgW = bg.width();
    if (bgW <= 0.0 || scale <= 0.0 || dw <= 0.0) {
        return;
    }
    const qreal q = startX / bgW;
    qreal sx = (q - qFloor(q)) * bgW;
    qreal x = 0.0;
    while (x < dw) {
        const qreal take = qMin((bgW - sx) / scale, dw - x); // mirror pixels until the source wraps
        p.drawImage(QRectF(dx + x, dy, take, dh), bg, QRectF(sx, 0, take * scale, bg.height()));
        x += take;
        sx = 0.0;
    }
}

void RasterRenderer::renderRearviewMirror(QPainter& p, const GameEngine& engine, int w, int /*h*/, bool updateContent) {
    APEX_PROFILE(Mirrors);
    const int mw = 320;
    const int mh = 90;
    int mx = (w - mw) / 2;
    int my = 18;

    // Windshield Header Mounting Stalk
    p.fillRect(w / 2 - 12, 0, 24, 22, QColor(20, 22, 26));
    p.fillRect(w / 2 - 7, 18, 14, 10, QColor(48, 52, 60)); // Ball joint pivot

    if (m_rearMirrorBuffer.size() != QSize(mw, mh)) {
        m_rearMirrorBuffer = QImage(mw, mh, QImage::Format_ARGB32_Premultiplied);
        updateContent = true;
    }

    if (updateContent) {
        m_rearMirrorBuffer.fill(QColor(12, 16, 24));

        QPainter mp(&m_rearMirrorBuffer);
        mp.setRenderHint(QPainter::Antialiasing, true);
        mp.setRenderHint(QPainter::SmoothPixmapTransform, true);

        // 1. Reflected Sky and Horizon Behind
        const QImage& bg = RasterAssets::instance().getBackdrop(engine.getCurrentTheme(), engine.getTimeOfDay());
        int bgW = bg.width();
        int bgH = bg.height();
        drawSkyStrip(mp, bg, 0, 0, mw, mh * 0.52, -m_cameraHeading * 280.0 + bgW * 0.5, bgH / (mh * 0.52));

        // 2. Real-time Rear Road & Receding/Approaching Traffic
        renderRoad(mp, engine, mw, mh, true, 0);
        renderSceneryAndCars(mp, engine, mw, mh, true, 0);

        // 3. Interior frame reflections.
        // Rear headliner arch
        mp.setPen(Qt::NoPen);
        QPainterPath headliner;
        headliner.moveTo(0, 0);
        headliner.lineTo(mw, 0);
        headliner.lineTo(mw, 10);
        headliner.quadTo(mw / 2, 16, 0, 10);
        headliner.closeSubpath();
        mp.fillPath(headliner, QColor(16, 18, 22));

        // Left & Right Rear C-pillars (framing the rear glass)
        QPolygonF leftPillar;
        leftPillar << QPointF(0, 0) << QPointF(24, 0) << QPointF(0, mh * 0.7);
        mp.setBrush(QColor(18, 20, 25));
        mp.drawPolygon(leftPillar);

        QPolygonF rightPillar;
        rightPillar << QPointF(mw, 0) << QPointF(mw - 24, 0) << QPointF(mw, mh * 0.7);
        mp.drawPolygon(rightPillar);

        // Twin Sports Bucket Seat Headrests silhouetted in bottom corners
        mp.setBrush(QColor(22, 25, 30));
        mp.setPen(QPen(QColor(36, 40, 48), 1));
        mp.drawRoundedRect(QRectF(14, mh - 26, 46, 26), 8, 8);
        mp.drawRoundedRect(QRectF(mw - 60, mh - 26, 46, 26), 8, 8);

        // Rear window heating defroster lines (3 subtle horizontal grid wires)
        mp.setPen(QColor(215, 95, 35, 30));
        mp.drawLine(0, (int)(mh * 0.35), mw, (int)(mh * 0.35));
        mp.drawLine(0, (int)(mh * 0.50), mw, (int)(mh * 0.50));
        mp.drawLine(0, (int)(mh * 0.65), mw, (int)(mh * 0.65));

        // 4. Electrochromic Auto-Dimming Glass Coating
        TimeOfDay tod = engine.getTimeOfDay();
        QColor dimCol = (tod == TIME_NIGHT) ? QColor(8, 42, 32, 75) : ((tod == TIME_SUNSET) ? QColor(38, 18, 48, 40) : QColor(14, 55, 110, 35));
        mp.fillRect(0, 0, mw, mh, dimCol);

        // 5. Diagonal High-Gloss Glass Sheen
        QLinearGradient sheen(0, 0, mw, mh);
        sheen.setColorAt(0.0, QColor(255, 255, 255, 65));
        sheen.setColorAt(0.25, QColor(255, 255, 255, 20));
        sheen.setColorAt(0.55, QColor(255, 255, 255, 0));
        sheen.setColorAt(0.85, QColor(255, 255, 255, 15));
        mp.fillRect(0, 0, mw, mh, sheen);
        mp.end();
    }

    // Clip the mirror to its beveled shape.
    QPainterPath mirrorClip;
    mirrorClip.addRoundedRect(mx + 6, my + 6, mw - 12, mh - 12, 14, 14);
    // Speed feel (off with reduced motion): a faint second copy slid a few pixels gives a mild motion blur, and a soft vignette
    // darkens the corners of the glass. Both grow with speed up to 250 km/h. Drawn per frame from the existing buffer.
    const qreal speedF = m_hud.reducedMotion ? 0.0 : qBound(0.0, engine.getRenderPlayer().speed / 250.0, 1.0);
    p.save();
    p.setClipPath(mirrorClip);
    p.drawImage(mx, my, m_rearMirrorBuffer);
    if (speedF > 0.02) {
        p.setOpacity(0.36 * speedF);
        p.drawImage(QPointF(mx + 2.5 * speedF, my + 1.0 * speedF), m_rearMirrorBuffer);
        p.setOpacity(1.0);
        QRadialGradient vig(QPointF(mx + mw * 0.5, my + mh * 0.5), mw * 0.6);
        vig.setColorAt(0.45, QColor(0, 0, 0, 0));
        vig.setColorAt(1.0, QColor(0, 0, 0, qRound(185.0 * speedF)));
        p.setPen(Qt::NoPen);
        p.setBrush(vig);
        p.drawRect(QRectF(mx, my, mw, mh));
    }
    p.restore();

    // Outer titanium/chrome bevel frame
    p.setPen(QPen(QColor(85, 95, 112), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(mx + 6, my + 6, mw - 12, mh - 12, 14, 14);
    p.setPen(QPen(QColor(22, 25, 32), 3));
    p.drawRoundedRect(mx + 4, my + 4, mw - 8, mh - 8, 16, 16);

    // Auto-dimming sensor green LED dot on bottom chin
    p.setBrush(QColor(0, 240, 120));
    p.setPen(Qt::NoPen);
    p.drawEllipse(mx + mw / 2 - 2, my + mh - 7, 4, 4);
}

void RasterRenderer::renderSideMirrors(QPainter& p, const GameEngine& engine, int w, int /*h*/, bool updateLeft, bool updateRight) {
    APEX_PROFILE(Mirrors);
    const int mw = 160;
    const int mh = 100;
    qreal roadWidth = engine.getTrack().getInfo().roadWidth;
    TimeOfDay tod = engine.getTimeOfDay();

    // =========================================================
    // 1. LEFT EXTERIOR SIDE MIRROR (Driver Side)
    // =========================================================
    int lx = 20;
    int ly = 320;
    {
        // Arm mounting the mirror casing to the door.
        QPolygonF mountArm;
        mountArm << QPointF(lx + mw - 8, ly + mh * 0.45) << QPointF(lx + mw + 18, ly + mh * 0.38)
                 << QPointF(lx + mw + 22, ly + mh * 0.65) << QPointF(lx + mw - 8, ly + mh * 0.60);
        p.setBrush(QColor(20, 22, 26));
        p.setPen(QPen(QColor(42, 46, 54), 1));
        p.drawPolygon(mountArm);

        // Carbon mirror shell.
        QPainterPath shellPath;
        shellPath.addRoundedRect(lx, ly, mw, mh, 16, 16);
        p.setBrush(QColor(16, 18, 22));
        p.setPen(QPen(QColor(36, 40, 48), 2));
        p.drawPath(shellPath);

        // Outer Amber LED turn repeater indicator strip
        QColor indCol = (engine.getRenderPlayer().steerAngle < -0.15) ? QColor(255, 175, 20) : QColor(220, 160, 40, 110);
        p.setBrush(indCol);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(lx + 3, ly + mh * 0.35, 5, mh * 0.32), 2, 2);

        // Mirror reflection buffer (reused member buffer, zero heap allocations)
        if (m_leftMirrorBuffer.size() != QSize(mw, mh)) {
            m_leftMirrorBuffer = QImage(mw, mh, QImage::Format_ARGB32_Premultiplied);
            updateLeft = true;
        }

        if (updateLeft) {
            m_leftMirrorBuffer.fill(QColor(12, 16, 24));

            QPainter lmp(&m_leftMirrorBuffer);
            lmp.setRenderHint(QPainter::Antialiasing, true);
            lmp.setRenderHint(QPainter::SmoothPixmapTransform, true);

            // Background sky reflected behind
            const QImage& bg = RasterAssets::instance().getBackdrop(engine.getCurrentTheme(), tod);
            int bgW = bg.width();
            int bgH = bg.height();
            // A mirror reverses the scene, so the sky slides the other way from the forward view (+ heading, not -).
            drawSkyStrip(lmp, bg, 0, 0, mw, mh * 0.55, m_cameraHeading * 260.0 + bgW * 0.45, bgH / (mh * 0.55));

            // Real-time Road and Receding Traffic in Left Lanes
            m_sideMirrorDepth = 0.46; // a wide-angle mirror: more of the lanes beside and behind fits in
            renderRoad(lmp, engine, mw, mh, true, -roadWidth * 0.45);
            renderSceneryAndCars(lmp, engine, mw, mh, true, -roadWidth * 0.45);
            m_sideMirrorDepth = 0.0;

            // Reflection of the car's flank:
            // The rightmost 20% reflects your own sports car's red door flank and rear fender!
            QPolygonF carFlank;
            carFlank << QPointF(mw * 0.82, 0) << QPointF(mw, 0) << QPointF(mw, mh) << QPointF(mw * 0.74, mh);
            QLinearGradient flankGrad(mw * 0.74, 0, mw, 0);
            flankGrad.setColorAt(0.0, QColor(74, 82, 94));
            flankGrad.setColorAt(0.65, QColor(44, 50, 58));
            flankGrad.setColorAt(1.0, QColor(24, 28, 34));

            lmp.setBrush(flankGrad);
            lmp.setPen(QColor(45, 10, 10));
            lmp.drawPolygon(carFlank);
            // Door handle & air intake strake
            lmp.fillRect(QRectF(mw * 0.83, mh * 0.48, 16, 3), QColor(30, 10, 10));

            // Aspherical wide-angle blind spot dividing line
            lmp.setPen(QPen(QColor(220, 230, 255, 130), 1.5, Qt::DashLine));
            lmp.drawLine(mw * 0.28, 6, mw * 0.28, mh - 6);

            // Electrochromic anti-glare glass tint
            QColor tintCol = (tod == TIME_NIGHT) ? QColor(8, 42, 32, 70) : QColor(14, 55, 110, 35);
            lmp.fillRect(0, 0, mw, mh, tintCol);

            // Glass sheen
            QLinearGradient sheen(0, 0, mw, mh);
            sheen.setColorAt(0.0, QColor(255, 255, 255, 50));
            sheen.setColorAt(0.35, QColor(255, 255, 255, 15));
            sheen.setColorAt(0.7, QColor(255, 255, 255, 0));
            lmp.fillRect(0, 0, mw, mh, sheen);
            lmp.end();
        }

        // Clip and draw mirror glass
        QPainterPath leftClip;
        leftClip.addRoundedRect(lx + 8, ly + 8, mw - 16, mh - 16, 12, 12);
        p.save();
        p.setClipPath(leftClip);
        p.drawImage(lx, ly, m_leftMirrorBuffer);
        p.restore();

        // Glass bevel rim
        p.setPen(QPen(QColor(75, 85, 100), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(lx + 8, ly + 8, mw - 16, mh - 16, 12, 12);
    }

    // =========================================================
    // 2. RIGHT EXTERIOR SIDE MIRROR (Passenger Side)
    // =========================================================
    int rx = w - mw - 20;
    int ry = 320;
    {
        // Arm mounting the mirror to the passenger door.
        QPolygonF mountArm;
        mountArm << QPointF(rx + 8, ly + mh * 0.45) << QPointF(rx - 18, ly + mh * 0.38)
                 << QPointF(rx - 22, ly + mh * 0.65) << QPointF(rx + 8, ly + mh * 0.60);
        p.setBrush(QColor(20, 22, 26));
        p.setPen(QPen(QColor(42, 46, 54), 1));
        p.drawPolygon(mountArm);

        // Mirror shell.
        QPainterPath shellPath;
        shellPath.addRoundedRect(rx, ry, mw, mh, 16, 16);
        p.setBrush(QColor(16, 18, 22));
        p.setPen(QPen(QColor(36, 40, 48), 2));
        p.drawPath(shellPath);

        // Outer Amber LED turn repeater indicator strip
        QColor indCol = (engine.getRenderPlayer().steerAngle > 0.15) ? QColor(255, 175, 20) : QColor(220, 160, 40, 110);
        p.setBrush(indCol);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(rx + mw - 8, ry + mh * 0.35, 5, mh * 0.32), 2, 2);

        // Mirror reflection buffer (reused member buffer, zero heap allocations)
        if (m_rightMirrorBuffer.size() != QSize(mw, mh)) {
            m_rightMirrorBuffer = QImage(mw, mh, QImage::Format_ARGB32_Premultiplied);
            updateRight = true;
        }

        if (updateRight) {
            // Own buffer, cleared first: the glass below the sky is never left over from an earlier frame.
            m_rightMirrorBuffer.fill(QColor(12, 16, 24));
            QPainter rmp(&m_rightMirrorBuffer);
            rmp.setRenderHint(QPainter::Antialiasing, true);
            rmp.setRenderHint(QPainter::SmoothPixmapTransform, true);

            // Background sky reflected behind (mirrored scroll, as the left mirror)
            const QImage& bg = RasterAssets::instance().getBackdrop(engine.getCurrentTheme(), tod);
            int bgW = bg.width();
            int bgH = bg.height();
            drawSkyStrip(rmp, bg, 0, 0, mw, mh * 0.55, m_cameraHeading * 260.0 + bgW * 0.55, bgH / (mh * 0.55));

            // Real-time Road and Receding Traffic in Right Lanes
            m_sideMirrorDepth = 0.46; // wide-angle, as the left mirror
            renderRoad(rmp, engine, mw, mh, true, roadWidth * 0.45);
            renderSceneryAndCars(rmp, engine, mw, mh, true, roadWidth * 0.45);
            m_sideMirrorDepth = 0.0;

            // Reflection of the car's flank:
            // The leftmost 20% reflects your own sports car's right door flank and rear fender!
            QPolygonF carFlank;
            carFlank << QPointF(0, 0) << QPointF(mw * 0.18, 0) << QPointF(mw * 0.26, mh) << QPointF(0, mh);
            QLinearGradient flankGrad(0, 0, mw * 0.26, 0);
            flankGrad.setColorAt(0.0, QColor(24, 28, 34));
            flankGrad.setColorAt(0.35, QColor(44, 50, 58));
            flankGrad.setColorAt(1.0, QColor(74, 82, 94));

            rmp.setBrush(flankGrad);
            rmp.setPen(QColor(45, 10, 10));
            rmp.drawPolygon(carFlank);
            rmp.fillRect(QRectF(mw * 0.08, mh * 0.48, 16, 3), QColor(30, 10, 10));

            // Aspherical wide-angle blind spot dividing line
            rmp.setPen(QPen(QColor(220, 230, 255, 130), 1.5, Qt::DashLine));
            rmp.drawLine(mw * 0.72, 6, mw * 0.72, mh - 6);

            // Safety notice on a dark translucent plate, two lines. The font is as large as both lines fit the plate width.
            // The plate starts right of the first 30 px: the windscreen A-pillar hides the left edge of this mirror.
            const QString notice = QStringLiteral("OBJECTS ARE CLOSER\nTHAN THEY APPEAR");
            const QRectF plate(30, mh - 34, mw - 36, 22);
            rmp.setPen(Qt::NoPen);
            rmp.setBrush(QColor(0, 0, 0, 150));
            rmp.drawRoundedRect(plate, 3, 3);
            QFont ef("Arial", 7, QFont::Bold);
            while (ef.pointSizeF() > 4.5 && QFontMetricsF(ef).horizontalAdvance(QStringLiteral("OBJECTS ARE CLOSER")) > plate.width() - 8) {
                ef.setPointSizeF(ef.pointSizeF() - 0.5);
            }
            rmp.setFont(ef);
            rmp.setPen(QColor(235, 240, 250, 235));
            rmp.drawText(plate, Qt::AlignCenter, notice);

            // Electrochromic anti-glare glass tint & sheen
            QColor tintCol = (tod == TIME_NIGHT) ? QColor(8, 42, 32, 70) : QColor(14, 55, 110, 35);
            rmp.fillRect(0, 0, mw, mh, tintCol);

            QLinearGradient sheen(0, 0, mw, mh);
            sheen.setColorAt(0.0, QColor(255, 255, 255, 50));
            sheen.setColorAt(0.35, QColor(255, 255, 255, 15));
            sheen.setColorAt(0.7, QColor(255, 255, 255, 0));
            rmp.fillRect(0, 0, mw, mh, sheen);
            rmp.end();
        }

        // Clip and draw mirror glass
        QPainterPath rightClip;
        rightClip.addRoundedRect(rx + 8, ry + 8, mw - 16, mh - 16, 12, 12);
        p.save();
        p.setClipPath(rightClip);
        p.drawImage(rx, ry, m_rightMirrorBuffer);
        p.restore();

        // Glass bevel rim
        p.setPen(QPen(QColor(75, 85, 100), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(rx + 8, ry + 8, mw - 16, mh - 16, 12, 12);
    }
}

const QImage& RasterRenderer::dashboardFor(TimeOfDay tod) const {
    const QImage& base = RasterAssets::instance().getDashboard();
    if (tod == TIME_DAY) {
        return base;
    }
    QImage& cache = (tod == TIME_NIGHT) ? m_dashNight : m_dashSunset;
    if (cache.size() != base.size()) {
        cache = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter t(&cache);
        t.setCompositionMode(QPainter::CompositionMode_SourceAtop); // tint only where the dash has pixels
        t.fillRect(cache.rect(), tod == TIME_NIGHT ? QColor(5, 9, 24, 135) : QColor(255, 110, 40, 36));
    }
    return cache;
}

QPoint RasterRenderer::cockpitOffset(const PlayerCar& pl) const {
    qreal dx = pl.rollG * 60.0;
    qreal dy = pl.pitchG * 90.0 - pl.verticalOffset * 0.85;
    if (pl.vibration > 0 && !m_hud.reducedMotion) { // engine and road buzz: a fast, tiny wobble
        dx += std::sin(m_rainAnimTime * 61.0) * 1.5;
        dy += std::sin(m_rainAnimTime * 47.0 + 0.7) * 1.5;
    }
    if (pl.landingShake > 0 && !m_hud.reducedMotion) { // the thump of a landing: time-driven, decays with the shake
        dx += pl.landingShake * 4.0 * std::sin(m_rainAnimTime * 53.0);
        dy += pl.landingShake * 7.0 * std::sin(m_rainAnimTime * 38.0);
    }
    return QPoint(qRound(qBound(-12.0, dx, 12.0)), qRound(qBound(-16.0, dy, 16.0)));
}

void RasterRenderer::renderCockpit(QPainter& p, const GameEngine& engine, int w, int h) {
    APEX_PROFILE(Cockpit);
    const PlayerCar& player = engine.getRenderPlayer();

    const QPoint rig = cockpitOffset(player);
    int dashX = rig.x();
    int dashY = rig.y();

    const TimeOfDay interiorTod = engine.getTimeOfDay();
    const QImage& dash = dashboardFor(interiorTod);
    p.drawImage(QRect(dashX, dashY, w, h), dash);

    // Night: ambient light strips along the dash trim, added to the dark panel, and the glow of the screen on the console.
    if (interiorTod == TIME_NIGHT) {
        const qreal ksx = w / 1280.0, ksy = h / 720.0;
        for (int i = 0; i < 8; ++i) {
            drawGlow(p, QPointF(dashX + (990.0 + i * 38.0) * ksx, dashY + 505.0 * ksy), QColor(0, 190, 255), qRound(30 * ksx), 0.32);
        }
        drawGlow(p, QPointF(dashX + 790.0 * ksx, dashY + 590.0 * ksy), QColor(40, 120, 200), qRound(150 * ksx), 0.18);
    }

    renderDashboardInstruments(p, engine, dashX, dashY, w, h);

    qreal scaleX = w / 1280.0;
    qreal scaleY = h / 720.0;
    int sx = dashX + qRound(615 * scaleX);
    int sy = dashY + qRound(505 * scaleY);
    int sw = qRound(355 * scaleX);
    int sh = qRound(175 * scaleY);
    QRect screenRect(sx, sy, sw, sh);
    renderInfotainmentScreen(p, engine, screenRect);
}

void RasterRenderer::renderRearCockpitView(QPainter& p, const GameEngine& engine, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();
    int vibY = (player.vibration > 0) ? (fxRng().generate() % 4 - 2) : 0;
    const QImage& rearDash = RasterAssets::instance().getRearCockpitView();
    p.drawImage(QRect(0, vibY, w, h), rearDash);
}

// One warning tell-tale: a small dark tile with a pictogram. Dark grey when off, the colour and a halo when on.
static void drawTellTale(QPainter& p, const QPointF& c, qreal s, int kind, bool lit, const QColor& col, bool highContrast, bool colorBlind) {
    const QRectF tile(c.x() - s / 2, c.y() - s / 2, s, s);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(highContrast ? QColor(6, 8, 12) : QColor(10, 12, 18, 170));
    p.drawRoundedRect(tile, 4, 4);
    if (lit) {
        QColor inner = col, outer = col;
        inner.setAlpha(120);
        outer.setAlpha(0);
        QRadialGradient halo(c, s * 1.1);
        halo.setColorAt(0.0, inner);
        halo.setColorAt(1.0, outer);
        p.setBrush(halo);
        p.drawEllipse(c, s * 1.1, s * 1.1);
        if (colorBlind) { // a second cue beyond hue: a ring around every lit lamp
            p.setPen(QPen(col, 1.4));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(tile.adjusted(-1.5, -1.5, 1.5, 1.5), 5, 5);
            p.setPen(Qt::NoPen);
        }
    }
    const QColor ink = lit ? col.lighter(125) : QColor(60, 66, 80);
    const qreal x = tile.left(), y = tile.top();
    p.setBrush(ink);
    switch (kind) {
    case 0: // engine block with its cylinder head and a tab
        p.drawRoundedRect(QRectF(x + s * 0.22, y + s * 0.40, s * 0.56, s * 0.30), 2, 2);
        p.drawRect(QRectF(x + s * 0.34, y + s * 0.28, s * 0.32, s * 0.14));
        p.drawRect(QRectF(x + s * 0.14, y + s * 0.50, s * 0.10, s * 0.12));
        break;
    case 1: // thermometer: a stem with a bulb
        p.drawRoundedRect(QRectF(x + s * 0.40, y + s * 0.16, s * 0.20, s * 0.50), s * 0.10, s * 0.10);
        p.drawEllipse(QPointF(x + s * 0.5, y + s * 0.72), s * 0.15, s * 0.15);
        break;
    case 2: // brake: a ring with an exclamation mark
        p.setPen(QPen(ink, qMax(1.4, s * 0.09)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(x + s / 2, y + s / 2), s * 0.32, s * 0.32);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawRoundedRect(QRectF(x + s * 0.46, y + s * 0.30, s * 0.08, s * 0.24), 1, 1);
        p.drawEllipse(QPointF(x + s / 2, y + s * 0.64), s * 0.05, s * 0.05);
        break;
    case 3: // battery: a case with two terminals
        p.setPen(QPen(ink, qMax(1.4, s * 0.09)));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(x + s * 0.16, y + s * 0.32, s * 0.68, s * 0.40), 2, 2);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawRect(QRectF(x + s * 0.30, y + s * 0.22, s * 0.12, s * 0.10));
        p.drawRect(QRectF(x + s * 0.58, y + s * 0.22, s * 0.12, s * 0.10));
        break;
    case 4: // low health: a medical cross
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(x + s * 0.40, y + s * 0.20, s * 0.20, s * 0.60), 2, 2);
        p.drawRoundedRect(QRectF(x + s * 0.20, y + s * 0.40, s * 0.60, s * 0.20), 2, 2);
        break;
    }
    p.restore();
}

void RasterRenderer::renderDashboardInstruments(QPainter& p, const GameEngine& engine, int dashX, int dashY, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();
    const RasterAssets& assets = RasterAssets::instance();
    bool isNight = (engine.getTimeOfDay() == TIME_NIGHT);

    qreal scaleX = w / 1280.0;
    qreal scaleY = h / 720.0;
    // The dials are smaller and sit high in the binnacle, so the steering wheel rim crosses only their lowest edge and
    // both faces stay readable.
    qreal dialScale = qMin(scaleX, scaleY) * 0.78;

    // 1. SPEEDOMETER (Left Dial)
    int dialSize = qRound(180 * dialScale);
    int speedX = dashX + qRound(200 * scaleX);
    int speedY = dashY + qRound(440 * scaleY);
    p.drawImage(QRect(speedX, speedY, dialSize, dialSize), assets.getGaugeDialSpeed(isNight));

    // Active neon arc sweep along speedometer perimeter
    {
        qreal speedRatio = qBound(0.0, player.speed / 300.0, 1.0);
        int spanAngle16 = qRound(-speedRatio * 270.0 * 16.0);
        int startAngle16 = 225 * 16;
        qreal pad = 11.0 * dialScale;
        QRectF arcRect(speedX + pad, speedY + pad, dialSize - 2 * pad, dialSize - 2 * pad);
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 225, 255, 70), qMax(3.0, 6.0 * dialScale), Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, startAngle16, spanAngle16);
        p.setPen(QPen(QColor(120, 245, 255, 210), qMax(1.5, 2.5 * dialScale), Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, startAngle16, spanAngle16);
        p.restore();
    }

    qreal speedAngle = 135.0 + (qBound(0.0, player.speed, 300.0) / 300.0) * 270.0;
    p.save();
    p.translate(speedX + dialSize / 2.0, speedY + dialSize / 2.0);
    p.rotate(speedAngle - 270.0);
    const QImage& needle = assets.getNeedle();
    int needleW = qRound(needle.width() * dialScale);
    int needleH = qRound(needle.height() * dialScale);
    p.drawImage(QRect(-needleW / 2, -needleH + qRound(16 * dialScale), needleW, needleH), needle); // scaled to the dial
    p.restore();

    QFont numFont("Arial", qMax(9, qRound(18 * dialScale)), QFont::Bold);
    p.setFont(numFont);
    p.setPen(isNight ? QColor(0, 240, 255) : QColor(255, 230, 80));
    p.drawText(QRect(speedX, speedY + qRound(115 * dialScale), dialSize, qRound(30 * dialScale)), Qt::AlignCenter, QString::number(shownSpeed(player.speed))); // km/h or mph as chosen in Settings

    // 2. TACHOMETER (Right Dial)
    int rpmX = dashX + qRound(360 * scaleX);
    int rpmY = dashY + qRound(440 * scaleY);
    p.drawImage(QRect(rpmX, rpmY, dialSize, dialSize), assets.getGaugeDialRpm(isNight));

    // Active color-shifting LED arc sweep along tachometer perimeter
    {
        qreal rpmRatio = qBound(0.0, player.rpm / 8000.0, 1.0); // the same scale as the needle and the dial face
        int spanAngle16 = qRound(-rpmRatio * 270.0 * 16.0);
        int startAngle16 = 225 * 16;
        qreal pad = 11.0 * dialScale;
        QRectF arcRect(rpmX + pad, rpmY + pad, dialSize - 2 * pad, dialSize - 2 * pad);
        QColor rpmArcCol = (rpmRatio > 0.82) ? QColor(255, 50, 55)
                                             : (rpmRatio > 0.60 ? QColor(255, 185, 30) : QColor(0, 230, 165));
        p.save();
        p.setBrush(Qt::NoBrush);
        QColor glow = rpmArcCol;
        glow.setAlpha(75);
        p.setPen(QPen(glow, qMax(3.0, 6.0 * dialScale), Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, startAngle16, spanAngle16);
        QColor core = rpmArcCol.lighter(130);
        core.setAlpha(220);
        p.setPen(QPen(core, qMax(1.5, 2.5 * dialScale), Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, startAngle16, spanAngle16);
        p.restore();
    }

    qreal rpmAngle = 135.0 + (qBound(800.0, player.rpm, 8000.0) / 8000.0) * 270.0;
    p.save();
    p.translate(rpmX + dialSize / 2.0, rpmY + dialSize / 2.0);
    p.rotate(rpmAngle - 270.0);
    p.drawImage(QRect(-needleW / 2, -needleH + qRound(16 * dialScale), needleW, needleH), needle);
    p.restore();

    QString gearStr;
    if (player.gear == -1) {
        gearStr = "R";
    } else if (player.gear == 0) {
        gearStr = "N";
    } else {
        gearStr = QString("D%1").arg(player.gear);
    }

    p.setFont(numFont);
    p.setPen(isNight ? QColor(255, 160, 40) : QColor(0, 240, 255));
    p.drawText(QRect(rpmX, rpmY + qRound(115 * dialScale), dialSize, qRound(30 * dialScale)), Qt::AlignCenter, gearStr);

    // Convex sapphire glass lens glare over both dials
    auto drawLensGlare = [&](int gx, int gy) {
        QLinearGradient lens(gx, gy, gx + dialSize * 0.75, gy + dialSize * 0.75);
        lens.setColorAt(0.0, QColor(255, 255, 255, 36));
        lens.setColorAt(0.35, QColor(255, 255, 255, 10));
        lens.setColorAt(0.55, QColor(255, 255, 255, 0));
        p.setBrush(lens);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QRectF(gx + 6 * dialScale, gy + 6 * dialScale, dialSize - 12 * dialScale, dialSize - 12 * dialScale));
    };
    drawLensGlare(speedX, speedY);
    drawLensGlare(rpmX, rpmY);

    // Backlight bloom behind each dial (cached glow sprites, added to the dark binnacle): stronger at night.
    {
        const QPointF c1(speedX + dialSize / 2.0, speedY + dialSize / 2.0), c2(rpmX + dialSize / 2.0, rpmY + dialSize / 2.0);
        const bool redline = player.rpm / 8000.0 > 0.82;
        drawGlow(p, c1, QColor(0, 200, 255), qRound(dialSize * 0.85), isNight ? 0.30 : 0.14);
        drawGlow(p, c2, redline ? QColor(255, 60, 50) : QColor(255, 170, 40), qRound(dialSize * 0.85), isNight ? 0.28 : 0.12);
    }

    // Shift lights along the top of the binnacle: they come on from 3500 rpm, green, then amber, then red, and blink at the
    // limiter (steady when reduced motion is on).
    {
        const qreal ratio = qBound(0.0, (player.rpm - 3500.0) / 4300.0, 1.0);
        const int lit = qRound(ratio * 10.0);
        const bool off = ratio > 0.97 && !m_hud.reducedMotion && (static_cast<int>(m_rainAnimTime * 14.0) % 2 == 0);
        p.save();
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 10; ++i) {
            const qreal lx = dashX + (215.0 + i * 30.0) * scaleX;
            const qreal ly = dashY + 424.0 * scaleY;
            const QColor col = i < 5 ? QColor(60, 235, 110) : (i < 8 ? QColor(255, 190, 40) : QColor(255, 55, 55));
            const QRectF cell(lx - 8 * dialScale, ly - 3 * dialScale, 16 * dialScale, 6 * dialScale);
            if (i < lit && !off) {
                drawGlow(p, QPointF(lx, ly), col, qRound(14 * dialScale + 4), 0.9);
                p.setBrush(col.lighter(125));
            } else {
                p.setBrush(QColor(col.red() / 5, col.green() / 5, col.blue() / 5, 200));
            }
            p.drawRoundedRect(cell, 2, 2);
        }
        p.restore();
    }

    // Warning lights (K3): a column of five tell-tales just right of the tachometer, clear of both dials. Each one is lit by
    // the damage model. The car has no battery or temperature sensor, so the battery lamp follows a heavy engine hit and the
    // temperature lamp follows the engine running at the redline. During the self-test (the countdown, and the first 1.2 s
    // of the race) every lamp is lit.
    {
        const bool selfTest = (player.startActive && !player.raceGo) || (player.raceTime < 1.2 && !player.raceFinished);
        const qreal s = 24.0 * dialScale;
        const qreal cx = rpmX + dialSize + s * 0.9;
        const qreal top = rpmY + dialSize * 0.20;
        const qreal step = s + 6.0 * dialScale;
        const struct Lamp { int kind; bool lit; QColor col; } lamps[5] = {
            {0, player.damage[PlayerCar::PartEngine] > 0.15, warnColor()},              // check engine
            {1, player.rpm >= 7600.0, badColor()},                                      // temperature / oil (redline)
            {2, player.isHandbraking || player.damage[PlayerCar::PartFront] > 0.6, badColor()}, // brake
            {3, player.damage[PlayerCar::PartEngine] > 0.5, badColor()},               // battery / charging
            {4, player.health < 25, badColor()}                                         // low health
        };
        for (int i = 0; i < 5; ++i) {
            drawTellTale(p, QPointF(cx, top + i * step), s, lamps[i].kind, selfTest || lamps[i].lit, lamps[i].col,
                         m_hud.highContrast, m_hud.colorBlind);
        }
    }
}

void RasterRenderer::renderSteeringWheel(QPainter& p, const GameEngine& engine, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();
    const QImage& wheel = RasterAssets::instance().getSteeringWheel();

    qreal wheelKick = 0;
    if (player.impactCameraShake > 0 && !m_hud.reducedMotion) {
        wheelKick = std::sin(m_rainAnimTime * 37.0) * player.impactCameraShake * feel().shakeGain; // a quick twitch that dies away
    }
    // The drawn wheel eases toward the steering (about 60 ms behind), so it turns smoothly instead of snapping.
    m_wheelAngle += (player.steerAngle * 85.0 - m_wheelAngle) * (1.0 - std::exp(-m_frameDt * 16.0));
    // The wheel sits low and a little smaller (78%), so only its upper rim and spokes rise into the cockpit and the dials
    // above stay readable. It scales with the window like the dash image does.
    const qreal sx = w / 1280.0, sy = h / 720.0;
    const QPoint rig = cockpitOffset(player); // the same offset as the dash, so the wheel stays on its column
    qreal wheelCenterX = 330.0 * sx + rig.x();
    qreal wheelCenterY = h - 20.0 * sy + rig.y();
    qreal wheelRot = m_wheelAngle + wheelKick;

    p.save();
    p.translate(wheelCenterX, wheelCenterY);
    p.scale(0.78 * qMin(sx, sy), 0.78 * qMin(sx, sy));
    p.rotate(wheelRot);
    p.drawImage(-wheel.width() / 2, -wheel.height() / 2, wheel);

    // Gloved hands at ten and two o'clock. They are drawn in wheel space, so they turn with the rim.
    {
        const qreal R = wheel.width() * 0.45; // the rim radius
        p.setRenderHint(QPainter::Antialiasing, true);
        for (int side = -1; side <= 1; side += 2) {
            p.save();
            p.translate(side * R * 0.87, -R * 0.50); // 60 degrees either side of the top
            p.rotate(side * 60.0);                  // lie along the rim
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(26, 28, 34)); // palm and back of the glove
            p.drawRoundedRect(QRectF(-38, -22, 76, 44), 16, 16);
            p.setBrush(QColor(40, 43, 52)); // padded knuckle band
            p.drawRoundedRect(QRectF(-30, -20, 60, 14), 7, 7);
            p.setBrush(QColor(20, 22, 27)); // four fingers wrapped over the rim
            for (int f = 0; f < 4; ++f) {
                p.drawRoundedRect(QRectF(-30 + f * 15.5, 10, 13, 26), 6, 6);
            }
            p.setBrush(QColor(34, 37, 45)); // thumb resting on the inside of the rim
            p.drawRoundedRect(QRectF(side > 0 ? -44 : 30, -6, 16, 28), 7, 7);
            p.setPen(QPen(QColor(88, 94, 108, 150), 1.6)); // stitching highlight
            p.drawLine(QPointF(-26, -4), QPointF(26, -4));
            p.restore();
        }
    }

    // 12 o'clock motorsport centering stripe (matches selected car color)
    QColor stripeCol = (player.selectedCar == 1) ? QColor(255, 40, 50) : ((player.selectedCar == 2) ? QColor(245, 185, 45) : ((player.selectedCar == 3) ? QColor(45, 220, 110) : QColor(228, 182, 86)));
    p.setBrush(stripeCol);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(-6, -wheel.height() / 2 + 8, 12, 16), 2, 2);

    // Center Hub Badge & Supercar Emblem
    QRectF hubBadge(-26, -26, 52, 52);
    p.setBrush(QColor(16, 20, 26, 235));
    p.setPen(QPen(stripeCol, 1.8));
    p.drawEllipse(hubBadge);

    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(stripeCol);
    QString crestText = (player.selectedCar == 1) ? "V12" : ((player.selectedCar == 2) ? "SPEC-R" : ((player.selectedCar == 3) ? "ENFORCE" : "GT-R"));
    p.drawText(hubBadge, Qt::AlignCenter, crestText);

    p.restore();
}

void RasterRenderer::renderWindshieldEffects(QPainter& p, const GameEngine& engine, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();

    // High speed blur
    if (player.speed > 200) {
        qreal intensity = (player.speed - 200) / 100.0;
        QRadialGradient vignette(w / 2.0, h / 2.0, w * 0.7);
        vignette.setColorAt(0.0, QColor(0, 0, 0, 0));
        vignette.setColorAt(0.7, QColor(0, 0, 0, 0));
        vignette.setColorAt(1.0, QColor(255, 255, 255, (int)(40 * intensity)));
        p.fillRect(0, 0, w, h, vignette);
    }

    // Red Damage Impact Vignette Flash — enhanced for clarity
    if (player.damageFlashTimer > 0) {
        const qreal flashSeconds = feel().damageFlashSeconds;
        qreal intensity = qMin(1.0, player.damageFlashTimer / flashSeconds);
        // Initial white flash frame for violent impacts
        if (player.damageFlashTimer > flashSeconds - 0.2 && !m_hud.reducedMotion) {
            int flashAlpha = qBound(0, (int)(220 * (player.damageFlashTimer - (flashSeconds - 0.2)) / 0.2), 180);
            p.fillRect(0, 0, w, h, QColor(255, 255, 255, flashAlpha));
        }
        QRadialGradient damVig(w / 2.0, h / 2.0, w * 0.60);
        damVig.setColorAt(0.0, QColor(200, 0, 0, (int)(30 * intensity)));
        damVig.setColorAt(0.40, QColor(220, 20, 20, (int)(90 * intensity)));
        damVig.setColorAt(1.0, QColor(240, 25, 25, (int)(220 * intensity)));
        p.fillRect(0, 0, w, h, damVig);
    }

    // Everything that lives ON the glass (steam, cracks, sparks and shards, rain) is clipped to the windshield opening, so
    // it can no longer spill over the dashboard, the dials and the steering wheel. The opening is measured on the 1280 x 720
    // dash image: between the A-pillars, down to the dash line.
    p.save();
    {
        const qreal gsx = w / 1280.0, gsy = h / 720.0;
        QPainterPath glass;
        glass.addPolygon(QPolygonF({QPointF(200 * gsx, 42 * gsy), QPointF(1082 * gsx, 42 * gsy), QPointF(1124 * gsx, 484 * gsy), QPointF(612 * gsx, 440 * gsy), QPointF(150 * gsx, 478 * gsy)}));
        glass.closeSubpath();
        p.setClipPath(glass);
    }

    // Radiator Steam / Smoke Billows on Low Health (< 40%)
    if (player.health < 40) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        qreal steamPhase = m_rainAnimTime * 3.5;
        for (int s = 0; s < 10; ++s) {
            qreal sx = w * 0.42 + (s * 39) % (int)(w * 0.24) + qSin(steamPhase + s) * 16.0;
            qreal sy = h * 0.64 - fmod(steamPhase * 75.0 + s * 35.0, h * 0.38);
            int rad = 18 + (s % 3) * 9;
            QRadialGradient sGrad(sx, sy, rad);
            sGrad.setColorAt(0.0, QColor(245, 245, 255, 100));
            sGrad.setColorAt(0.5, QColor(215, 225, 240, 40));
            sGrad.setColorAt(1.0, QColor(190, 205, 220, 0));
            p.setBrush(sGrad);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(sx, sy), rad, rad);
        }
        p.restore();
    }

    // Windshield damage (K2): three cumulative stages by car health (light below 70, medium below 40, heavy below 15),
    // all cut from one fixed set of crack lines. The collision flash adds a brief star crack at the impact point.
    // The impact sits in the upper windshield (above the speed readout), 200 px down the 600 x 400 crack image.
    const qreal impactY = h * 0.25 - 90;
    if (!player.thirdPersonView) {
        if (player.health < 70) {
            const int stage = player.health < 15 ? 2 : (player.health < 40 ? 1 : 0);
            static const qreal stageAlpha[3] = {0.6, 0.8, 0.95};
            const QImage& crack = RasterAssets::instance().getWindshieldCrack(stage);
            p.setOpacity(stageAlpha[stage]);
            p.drawImage(QPointF(w / 2 - crack.width() / 2, impactY), crack);
            p.setOpacity(1.0);
        }
        if (player.crashTimer > 0) {
            const QImage& star = RasterAssets::instance().getWindshieldStarCrack();
            p.setOpacity(qMin(1.0, player.crashTimer));
            p.drawImage(QPointF(w / 2 - star.width() / 2, impactY + 200 - star.height() / 2), star);
            p.setOpacity(1.0);
        }
    }

    // Crash sparks, glass shards and smoke across the windshield.
    const QVector<CrashSpark>& sparks = engine.getSparks();
    for (const CrashSpark& spk : sparks) {
        if (spk.life <= 0) {
            continue;
        }
        qreal relZ = spk.worldZ - player.worldZ;
        if (relZ < -150 || relZ > 1350) {
            continue; // Close-range collision impact particles
        }

        qreal progress = 1.0 - (spk.life / spk.maxLife);
        qreal screenX = (w * 0.5) + (spk.x - player.x) * (w * 0.65) + (spk.vx * progress * 600.0);
        qreal screenY = (h * 0.58) - (spk.y * 1.5) - (spk.vy * progress * 1.6);

        qreal alphaRatio = spk.life / spk.maxLife;
        int alpha = qBound(0, (int)(alphaRatio * 255), 255);
        qreal drawSize = spk.size * 2.4;

        if (screenX >= -40 && screenX <= w + 40 && screenY >= -40 && screenY <= h) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            if (spk.type == 0) {
                // Radiant golden metal friction spark
                QRadialGradient spkGrad(screenX, screenY, drawSize * 2.2);
                spkGrad.setColorAt(0.0, QColor(255, 255, 230, alpha));
                spkGrad.setColorAt(0.4, QColor(255, 200, 50, (int)(alpha * 0.85)));
                spkGrad.setColorAt(1.0, QColor(255, 90, 10, 0));
                p.setBrush(spkGrad);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(screenX, screenY), drawSize * 2.2, drawSize * 2.2);
            } else if (spk.type == 1) {
                // Shattered glass shard
                p.setPen(QPen(QColor(240, 250, 255, alpha), 1.5));
                p.setBrush(QColor(210, 240, 255, (int)(alpha * 0.75)));
                QPolygonF shard;
                shard << QPointF(screenX - drawSize, screenY)
                      << QPointF(screenX, screenY - drawSize * 1.4)
                      << QPointF(screenX + drawSize * 0.8, screenY + drawSize * 0.6)
                      << QPointF(screenX - drawSize * 0.4, screenY + drawSize * 0.8);
                p.drawPolygon(shard);
            } else {
                // Expanding smoke / steam puff
                QRadialGradient smkGrad(screenX, screenY, drawSize * 3.0);
                smkGrad.setColorAt(0.0, QColor(220, 225, 235, (int)(alpha * 0.60)));
                smkGrad.setColorAt(0.6, QColor(170, 175, 185, (int)(alpha * 0.30)));
                smkGrad.setColorAt(1.0, QColor(140, 145, 155, 0));
                p.setBrush(smkGrad);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(screenX, screenY), drawSize * 3.0, drawSize * 2.4);
            }
            p.restore();
        }
    }

    // Rain on the front glass (plan D9): streaks that run with the speed, and beads that build up and are cleared by the
    // wipers (they live about 3 s with the wipers on, 9 s with them off). Positions are a fixed function of the index and
    // the animation clock, so the picture is the same for the same time and uses no random numbers.
    if (engine.weather() == WEATHER_RAIN) {
        p.setPen(QColor(190, 225, 255, 140));
        qreal speedStretch = qMax(1.0, player.speed / 40.0);
        for (int i = 0; i < 45; ++i) {
            int rx = (i * 97 + (int)(m_rainAnimTime * 800)) % (w - 240) + 120;
            int ry = (i * 73 + (int)(m_rainAnimTime * 1400)) % (int)(h * 0.58) + 40;
            p.drawLine(rx, ry, rx + qRound(speedStretch * 2), ry + qRound(speedStretch * 7));
        }
        const qreal life = player.wipersActive ? 3.0 : 9.0;
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 70; ++i) {
            const qreal phase = std::fmod(i * 0.6180339887, 1.0);
            const qreal age = std::fmod(m_rainAnimTime / life + phase, 1.0); // 0 fresh, 1 about to be wiped
            const qreal bx = 150 + std::fmod(i * 193.0 + 37.0, qMax(1.0, w - 300.0));
            const qreal by = 60 + std::fmod(i * 131.0 + 11.0, h * 0.5) + age * 18.0; // beads creep down as they grow
            const qreal r = 1.5 + 3.5 * age;
            p.setBrush(QColor(200, 228, 255, qRound(40 + 90 * age)));
            p.drawEllipse(QPointF(bx, by), r, r * 1.25);
        }
    }

    p.restore(); // end of the glass clip

    // Total Wreck Center Screen Warning Banner
    if (player.isWrecked) {
        QRect wreckBox(w / 2 - 260, h * 0.32, 520, 84);
        p.setBrush(QColor(180, 15, 15, 225));
        p.setPen(QPen(QColor(255, 220, 50), 3));
        p.drawRoundedRect(wreckBox, 10, 10);

        QFont wf("Arial", 16, QFont::Bold);
        p.setFont(wf);
        p.setPen(Qt::white);
        p.drawText(QRect(wreckBox.left(), wreckBox.top() + 10, wreckBox.width(), 32), Qt::AlignCenter, "TOTAL WRECK - VEHICLE DESTROYED");
        QFont subWf("Arial", 12, QFont::Bold);
        p.setFont(subWf);
        p.setPen(QColor(255, 230, 80));
        p.drawText(QRect(wreckBox.left(), wreckBox.top() + 45, wreckBox.width(), 26), Qt::AlignCenter, "PRESS [R] TO TOW & REPAIR");
    }
}

// One foot pedal seen from the driver's seat: a pivot arm from a floor bracket to a trapezoidal pad (narrower at the far
// edge, for the perspective) with rubber grip ribs. A pressed pedal sinks toward the floor and glows faintly.
// The box is the pedal's rest rectangle, the same one the mouse hit-test uses.
static void drawPedal(QPainter& p, const QRectF& box, bool pressed, const QColor& glow) {
    const qreal W = box.width(), H = box.height();
    const qreal sink = pressed ? 7.0 : 0.0;
    const QRectF pad = box.translated(0, sink);
    const qreal cx = pad.center().x();
    const qreal top = pad.top(), bottom = pad.bottom();

    // Footwell recess behind the pedal
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(8, 10, 14, 170));
    p.drawRoundedRect(box.adjusted(-5, -6, 5, 5), 6, 6);

    if (pressed) { // a faint glow on the floor under the pad
        QRadialGradient g(pad.center(), W * 0.85);
        QColor inner = glow, outer = glow;
        inner.setAlpha(60);
        outer.setAlpha(0);
        g.setColorAt(0.0, inner);
        g.setColorAt(1.0, outer);
        p.setBrush(g);
        p.drawEllipse(pad.center(), W * 0.85, H * 0.85);
    }

    // Pivot arm and floor bracket
    const qreal pivotY = box.top() - 14.0;
    QLinearGradient armG(cx, pivotY, cx, top);
    armG.setColorAt(0.0, QColor(72, 78, 90));
    armG.setColorAt(1.0, QColor(30, 34, 40));
    p.setBrush(armG);
    p.drawRoundedRect(QRectF(cx - 3.5, pivotY, 7.0, top - pivotY + 6.0), 3, 3);
    p.setBrush(QColor(20, 23, 28));
    p.drawRoundedRect(QRectF(cx - 10, pivotY - 6, 20, 10), 3, 3);
    p.setBrush(QColor(96, 104, 118));
    p.drawEllipse(QPointF(cx, pivotY - 1), 2.2, 2.2);

    // The pad: dark gunmetal trapezoid with rounded lower corners
    const qreal topHalf = 0.40 * W, botHalf = 0.5 * W;
    QPainterPath face;
    face.moveTo(cx - topHalf, top);
    face.lineTo(cx + topHalf, top);
    face.lineTo(cx + botHalf, bottom - 4);
    face.quadTo(cx + botHalf, bottom, cx + botHalf - 4, bottom);
    face.lineTo(cx - botHalf + 4, bottom);
    face.quadTo(cx - botHalf, bottom, cx - botHalf, bottom - 4);
    face.closeSubpath();

    QLinearGradient padG(cx, top, cx, bottom);
    padG.setColorAt(0.0, QColor(60, 65, 75));
    padG.setColorAt(0.55, QColor(36, 39, 46));
    padG.setColorAt(1.0, QColor(20, 22, 27));
    p.setBrush(padG);
    p.setPen(QPen(pressed ? glow.darker(170) : QColor(92, 100, 114), 1.2));
    p.drawPath(face);

    // Rubber grip ribs across the face, narrowing with the perspective, clipped to the pad
    p.save();
    p.setClipPath(face);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 5; ++i) {
        const qreal f = 0.22 + 0.12 * i;             // how far down the face the rib sits
        const qreal y = top + f * H;
        const qreal half = (0.40 + 0.10 * f) * W - 5.0;
        p.setBrush(QColor(12, 13, 16));
        p.drawRoundedRect(QRectF(cx - half, y, 2.0 * half, H * 0.055), 2, 2);
        p.setBrush(QColor(78, 84, 96, 140));           // lit lower lip of the rib
        p.drawRect(QRectF(cx - half, y + H * 0.055, 2.0 * half, 1.0));
    }
    p.restore();

    // Highlight along the far edge
    p.setPen(QPen(QColor(150, 158, 172, 130), 1.2));
    p.drawLine(QPointF(cx - topHalf + 3, top + 1), QPointF(cx + topHalf - 3, top + 1));
}

void RasterRenderer::renderSportPedals(QPainter& p, const GameEngine& engine, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    // Brake on the left (wider), throttle on the right (narrower and taller); no click prompts in the cockpit view.
    drawPedal(p, QRectF(w - 215, h - 110, 85, 82), player.isBraking, QColor(255, 40, 40));
    drawPedal(p, QRectF(w - 115, h - 122, 75, 96), player.isAccelerating, QColor(0, 255, 130));
    p.restore();
}
