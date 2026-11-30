#include "RasterRenderer.h"
#include "FrameProfiler.h"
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

qreal RasterRenderer::cameraHorizon(const GameEngine& engine, int h) const {
    const PlayerCar& pl = engine.getRenderPlayer();
    qreal horizon = h * 0.42 + pl.pitchG * 140.0;
    if (pl.thirdPersonView || pl.lookingBack || m_rig.active) {
        return horizon;
    }
    horizon -= m_hud.cockpitPitch * h;

    // Look down on descents: a road that falls away appears lower on screen by slope * camDepth * h / 2, so shift the
    // horizon up by 60% of that, up to 10% of the screen. Uphill needs nothing: the road rises above the dash anyway.
    const Track& track = engine.getTrack();
    const qreal segLen = track.getInfo().segmentLength;
    auto elevAt = [&](qreal z) {
        const int i = static_cast<int>(std::floor(z / segLen));
        const qreal t = z / segLen - i;
        const qreal a = track.getSegment(i).elevation;
        return a + (track.getSegment(i + 1).elevation - a) * t;
    };
    const qreal lookAhead = 10.0 * segLen;
    const qreal slope = (elevAt(pl.worldZ + lookAhead) - elevAt(pl.worldZ)) / lookAhead;
    const qreal camDepth = 0.80 * (1.0 + (pl.speed / 400.0) * 0.15);
    horizon += qBound(-0.10 * h, 0.6 * qMin(0.0, slope) * camDepth * h * 0.5, 0.0);
    // Keep the horizon at least 8% down the screen at the top tilt, so the backdrop never runs into the top edge.
    horizon = qMax(horizon, 0.08 * h);
    return horizon;
}

void RasterRenderer::renderBackdrop(QPainter& p, const GameEngine& engine, int w, int h) {
    APEX_PROFILE(Backdrop);
    const TrackTheme theme = engine.getCurrentTheme();
    const TimeOfDay tod = engine.getTimeOfDay();
    const PlayerCar& player = engine.getRenderPlayer();

    qreal pitchOffset = player.pitchG * 140.0;
    qreal currentHorizon = cameraHorizon(engine, h);

    // 1. Sky and backdrop: clouds, sun or moon, stars, mountains or city.
    const QImage& bg = RasterAssets::instance().getBackdrop(theme, tod);
    int bgW = bg.width();
    int bgH = bg.height();

    int destH = qRound(currentHorizon + 25);
    if (destH > 0 && bgH > 0) {
        // Keeps the panorama's aspect ratio so it wraps around without a seam.
        qreal scaleBg = (qreal)destH / (qreal)bgH;
        qreal destW = bgW * scaleBg;

        // Smooth camera heading panning without stretching or wrapping artifacts
        qreal panX = -fmod(m_cameraHeading * 420.0 - m_yawShiftPx, destW);
        if (panX > 0) {
            panX -= destW;
        }

        for (qreal x = panX; x < w; x += destW) {
            p.drawImage(QRectF(x, 0, destW + 0.5, destH), bg);
        }
    }

    // 1b. 3D Gouraud & Phong Shaded Approaching Mountain Ranges along Horizon
    renderApproachingMountains(p, engine, w, h, currentHorizon);

    // 2. Horizon haze blending the sky into the road.
    QLinearGradient haze(0, currentHorizon - 25, 0, currentHorizon + 35);
    if (tod == TIME_NIGHT) {
        haze.setColorAt(0.0, QColor(8, 10, 16, 0));
        haze.setColorAt(0.5, QColor(12, 16, 26, 160));
        haze.setColorAt(1.0, QColor(8, 10, 16, 0));
    } else if (tod == TIME_SUNSET) {
        haze.setColorAt(0.0, QColor(240, 110, 50, 0));
        haze.setColorAt(0.5, QColor(235, 115, 55, 120));
        haze.setColorAt(1.0, QColor(48, 62, 36, 0));
    } else {
        haze.setColorAt(0.0, QColor(160, 195, 235, 0));
        haze.setColorAt(0.5, QColor(180, 210, 245, 130));
        haze.setColorAt(1.0, QColor(52, 78, 42, 0));
    }
    p.fillRect(0, qRound(currentHorizon - 25), w, 60, haze);

    // 3. Drifting clouds, shaded vertically with a lighter rim.
    if (tod != TIME_NIGHT) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        qreal cloudShift = player.distanceTraveled * 80.0 + m_rainAnimTime * 25.0;
        QColor topCol = (tod == TIME_SUNSET) ? QColor(255, 225, 185, 105) : QColor(255, 255, 255, 115);
        QColor botCol = (tod == TIME_SUNSET) ? QColor(195, 110, 95, 55) : QColor(175, 195, 220, 60);

        for (int c = 0; c < 5; ++c) {
            qreal cx = fmod(c * 260.0 + cloudShift * (0.35 + c * 0.12) - (m_cameraHeading * 240.0), w + 300.0) - 150.0;
            qreal cy = 18 + (c % 3) * 22 + (int)(pitchOffset * 0.4);
            int cw = 150 + (c % 3) * 45;
            int ch = 34 + (c % 2) * 14;
            QLinearGradient cGrad(cx, cy - 12, cx, cy + ch);
            cGrad.setColorAt(0.0, topCol);
            cGrad.setColorAt(0.65, (tod == TIME_SUNSET) ? QColor(245, 165, 125, 80) : QColor(235, 242, 252, 85));
            cGrad.setColorAt(1.0, botCol);
            p.setBrush(cGrad);
            p.setPen(QPen(QColor(255, 255, 245, 90), 1.2)); // Phong forward-scattered silver lining
            p.drawRoundedRect(QRectF(cx, cy, cw, ch), ch / 2.0, ch / 2.0);
            p.drawRoundedRect(QRectF(cx + 25, cy - 12, cw * 0.55, ch * 0.9), ch * 0.45, ch * 0.45);
        }
        p.restore();
    }
}

void RasterRenderer::renderApproachingMountains(QPainter& p, const GameEngine& engine, int w, int /*h*/, qreal horizonY) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    const TrackTheme theme = engine.getCurrentTheme();
    const TimeOfDay tod = engine.getTimeOfDay();
    const PlayerCar& player = engine.getRenderPlayer();
    qreal worldZ = player.worldZ;
    qreal speed = player.speed;

    // Traffic Rider Illusion:
    // Continuous approach progress scaling with distance traveled and forward velocity
    qreal approachCycle = fmod(worldZ * 0.00015, 1.0);
    qreal approachScale = 0.86 + approachCycle * 0.46 + (speed / 300.0) * 0.16;

    // Palette setup based on Theme & TimeOfDay
    QColor farLit, farShad, nearLit, nearShad, snowLit, snowShad, rimCol;
    if (theme == THEME_ALPINE_CLIMB) {
        if (tod == TIME_NIGHT) {
            farLit = QColor(28, 38, 56);
            farShad = QColor(14, 20, 32);
            nearLit = QColor(36, 48, 70);
            nearShad = QColor(18, 24, 38);
            snowLit = QColor(95, 115, 150);
            snowShad = QColor(48, 62, 85);
            rimCol = QColor(140, 165, 205);
        } else if (tod == TIME_SUNSET) {
            farLit = QColor(195, 105, 115);
            farShad = QColor(115, 52, 72);
            nearLit = QColor(170, 75, 92);
            nearShad = QColor(88, 32, 48);
            snowLit = QColor(255, 215, 190);
            snowShad = QColor(165, 85, 105);
            rimCol = QColor(255, 230, 180);
        } else {
            farLit = QColor(130, 160, 195);
            farShad = QColor(82, 105, 138);
            nearLit = QColor(105, 130, 165);
            nearShad = QColor(56, 75, 105);
            snowLit = QColor(255, 255, 255);
            snowShad = QColor(205, 222, 245);
            rimCol = QColor(255, 255, 255);
        }
    } else if (theme == THEME_RED_ROCK) {
        if (tod == TIME_NIGHT) {
            farLit = QColor(50, 26, 22);
            farShad = QColor(26, 13, 12);
            nearLit = QColor(42, 20, 16);
            nearShad = QColor(20, 10, 8);
            rimCol = QColor(85, 45, 35);
        } else if (tod == TIME_SUNSET) {
            farLit = QColor(240, 95, 45);
            farShad = QColor(135, 40, 25);
            nearLit = QColor(210, 65, 30);
            nearShad = QColor(95, 25, 18);
            rimCol = QColor(255, 180, 80);
        } else {
            farLit = QColor(215, 120, 60);
            farShad = QColor(145, 70, 35);
            nearLit = QColor(190, 95, 45);
            nearShad = QColor(120, 48, 25);
            rimCol = QColor(248, 165, 90);
        }
    } else if (theme == THEME_SUNSET_COAST) {
        if (tod == TIME_NIGHT) {
            farLit = QColor(24, 32, 46);
            farShad = QColor(12, 18, 26);
            nearLit = QColor(32, 42, 60);
            nearShad = QColor(16, 22, 34);
            rimCol = QColor(80, 110, 150);
        } else if (tod == TIME_SUNSET) {
            farLit = QColor(210, 100, 65);
            farShad = QColor(110, 42, 55);
            nearLit = QColor(165, 65, 60);
            nearShad = QColor(75, 25, 40);
            rimCol = QColor(255, 190, 90);
        } else {
            farLit = QColor(105, 160, 135);
            farShad = QColor(65, 110, 92);
            nearLit = QColor(82, 138, 108);
            nearShad = QColor(46, 82, 64);
            rimCol = QColor(160, 215, 180);
        }
    } else { // THEME_NEON_METROPOLIS
        farLit = QColor(32, 42, 65);
        farShad = QColor(16, 20, 34);
        nearLit = QColor(42, 54, 82);
        nearShad = QColor(22, 28, 44);
        rimCol = QColor(0, 240, 255);
    }

    // -------------------------------------------------------------
    // LAYER 1: FAR TOWERING MOUNTAIN MASSIF
    // -------------------------------------------------------------
    qreal farScroll = m_yawShiftPx - (m_cameraHeading * 220.0) + fmod(worldZ * 0.006, 1200.0);
    qreal farH = 110.0 * (0.85 + approachCycle * 0.35);

    const int numFarPeaks = 8;
    const qreal farSpacing = 280.0;
    for (int i = -2; i < numFarPeaks + 2; ++i) {
        qreal peakBaseX = i * farSpacing + fmod(farScroll, farSpacing);
        qreal peakApexX = peakBaseX + 130.0;
        qreal peakApexY = horizonY - farH * (0.85 + (i % 3) * 0.22);
        qreal peakLeftX = peakBaseX - 60.0;
        qreal peakRightX = peakBaseX + 320.0;
        qreal peakRidgeX = peakBaseX + 135.0;

        // Lit Left Facet (Gouraud Vertex-Interpolated Illumination + Phong Ridge Specular)
        QPolygonF litPoly;
        litPoly << QPointF(peakLeftX, horizonY) << QPointF(peakApexX, peakApexY) << QPointF(peakRidgeX, horizonY);
        QLinearGradient farLitGrad(peakApexX, peakApexY, (peakLeftX + peakRidgeX) * 0.5, horizonY);
        farLitGrad.setColorAt(0.0, farLit.lighter(132)); // High-altitude Phong sun glint at apex vertex
        farLitGrad.setColorAt(0.45, farLit);
        farLitGrad.setColorAt(1.0, farShad.lighter(115));
        p.setBrush(farLitGrad);
        p.setPen(Qt::NoPen);
        p.drawPolygon(litPoly);

        // Shadowed Right Facet (Gouraud Vertex-Interpolated Ambient-Diffuse Transition)
        QPolygonF shadPoly;
        shadPoly << QPointF(peakRidgeX, horizonY) << QPointF(peakApexX, peakApexY) << QPointF(peakRightX, horizonY);
        QLinearGradient farShadGrad(peakApexX, peakApexY, peakRightX, horizonY);
        farShadGrad.setColorAt(0.0, farShad.lighter(118));
        farShadGrad.setColorAt(0.55, farShad);
        farShadGrad.setColorAt(1.0, farShad.darker(135));
        p.setBrush(farShadGrad);
        p.drawPolygon(shadPoly);

        // Snow Cap / Mesa Top / Neon Spire
        if (theme == THEME_ALPINE_CLIMB) {
            qreal capH = (horizonY - peakApexY) * 0.32;
            qreal capY = peakApexY + capH;
            qreal capLeftX = peakApexX - 35.0;
            qreal capRightX = peakApexX + 45.0;

            QPolygonF snowLitPoly;
            snowLitPoly << QPointF(capLeftX, capY) << QPointF(peakApexX, peakApexY) << QPointF(peakRidgeX, capY);
            QLinearGradient sLitG(peakApexX, peakApexY, capLeftX, capY);
            sLitG.setColorAt(0.0, QColor(255, 255, 255)); // Phong specular ice glint
            sLitG.setColorAt(1.0, snowLit);
            p.setBrush(sLitG);
            p.drawPolygon(snowLitPoly);

            QPolygonF snowShadPoly;
            snowShadPoly << QPointF(peakRidgeX, capY) << QPointF(peakApexX, peakApexY) << QPointF(capRightX, capY);
            QLinearGradient sShadG(peakApexX, peakApexY, capRightX, capY);
            sShadG.setColorAt(0.0, snowLit);
            sShadG.setColorAt(1.0, snowShad);
            p.setBrush(sShadG);
            p.drawPolygon(snowShadPoly);
        } else if (theme == THEME_RED_ROCK) {
            p.setPen(QPen(rimCol, 2));
            p.drawLine(QPointF(peakApexX - 25, peakApexY), QPointF(peakApexX + 25, peakApexY));
            p.setPen(Qt::NoPen);
        } else if (theme == THEME_NEON_METROPOLIS) {
            p.setPen(QPen(rimCol, 2));
            p.drawLine(QPointF(peakApexX, peakApexY), QPointF(peakApexX, peakApexY - 24));
            p.setPen(Qt::NoPen);
        }
    }

    // -------------------------------------------------------------
    // LAYER 2: NEAR APPROACHING MOUNTAIN PASS (The Traffic Rider Illusion)
    // Towering crags that visibly grow taller, approach, and reveal passes
    // -------------------------------------------------------------
    qreal nearScroll = m_yawShiftPx - (m_cameraHeading * 390.0) + fmod(worldZ * 0.022, 960.0);
    qreal nearH = 165.0 * approachScale;

    const int numNearPeaks = 6;
    const qreal nearSpacing = 360.0;
    for (int i = -2; i < numNearPeaks + 2; ++i) {
        qreal peakBaseX = i * nearSpacing + fmod(nearScroll, nearSpacing);
        qreal peakApexX = peakBaseX + 160.0;
        qreal peakApexY = horizonY - nearH * (0.80 + ((i + 1) % 4) * 0.20);
        qreal peakLeftX = peakBaseX - 40.0;
        qreal peakRightX = peakBaseX + 380.0;
        qreal peakRidgeX = peakBaseX + 170.0;

        // Lit Left Slope (Gouraud Vertex-Interpolated + Phong Specular Crest Lobe)
        QPolygonF litPoly;
        litPoly << QPointF(peakLeftX, horizonY) << QPointF(peakApexX, peakApexY) << QPointF(peakRidgeX, horizonY);
        QLinearGradient nearLitGrad(peakApexX - 18.0, peakApexY, peakLeftX + 40.0, horizonY);
        nearLitGrad.setColorAt(0.0, nearLit.lighter(145)); // Phong specular crest hotspot
        nearLitGrad.setColorAt(0.38, nearLit.lighter(112));
        nearLitGrad.setColorAt(1.0, nearShad.lighter(115));
        p.setBrush(nearLitGrad);
        p.setPen(Qt::NoPen);
        p.drawPolygon(litPoly);

        // Shadowed Right Slope (Gouraud Vertex-Interpolated Deep Valley Shadow)
        QPolygonF shadPoly;
        shadPoly << QPointF(peakRidgeX, horizonY) << QPointF(peakApexX, peakApexY) << QPointF(peakRightX, horizonY);
        QLinearGradient nearShadGrad(peakApexX, peakApexY, peakRightX, horizonY);
        nearShadGrad.setColorAt(0.0, nearLit.darker(115));
        nearShadGrad.setColorAt(0.45, nearShad);
        nearShadGrad.setColorAt(1.0, nearShad.darker(145));
        p.setBrush(nearShadGrad);
        p.drawPolygon(shadPoly);

        // Dramatic Phong Specular Mountain Crest & Ridge Highlights
        p.setPen(QPen(rimCol, 1.8));
        p.drawLine(QPointF(peakLeftX, horizonY), QPointF(peakApexX, peakApexY));
        p.setPen(QPen(QColor(rimCol.red(), rimCol.green(), rimCol.blue(), 135), 1.3));
        p.drawLine(QPointF(peakApexX, peakApexY), QPointF(peakRidgeX, horizonY));
        p.setPen(Qt::NoPen);

        // Snow Cap / Mesa Strata / Neon Grid
        if (theme == THEME_ALPINE_CLIMB) {
            qreal capH = (horizonY - peakApexY) * 0.28;
            qreal capY = peakApexY + capH;
            qreal capLeftX = peakApexX - 42.0;
            qreal capRightX = peakApexX + 52.0;

            QPolygonF snowLitPoly;
            snowLitPoly << QPointF(capLeftX, capY) << QPointF(peakApexX, peakApexY) << QPointF(peakRidgeX, capY);
            QLinearGradient nSnowLit(peakApexX, peakApexY, capLeftX, capY);
            nSnowLit.setColorAt(0.0, QColor(255, 255, 255));
            nSnowLit.setColorAt(0.55, snowLit.lighter(112));
            nSnowLit.setColorAt(1.0, snowLit);
            p.setBrush(nSnowLit);
            p.drawPolygon(snowLitPoly);

            QPolygonF snowShadPoly;
            snowShadPoly << QPointF(peakRidgeX, capY) << QPointF(peakApexX, peakApexY) << QPointF(capRightX, capY);
            QLinearGradient nSnowShad(peakApexX, peakApexY, capRightX, capY);
            nSnowShad.setColorAt(0.0, snowLit);
            nSnowShad.setColorAt(1.0, snowShad.darker(120));
            p.setBrush(nSnowShad);
            p.drawPolygon(snowShadPoly);
        } else if (theme == THEME_RED_ROCK) {
            p.setPen(QPen(rimCol, 2));
            qreal bandY1 = peakApexY + 28 * approachScale;
            qreal bandY2 = peakApexY + 65 * approachScale;
            p.drawLine(QPointF(peakApexX - 35, bandY1), QPointF(peakApexX + 45, bandY1));
            p.drawLine(QPointF(peakApexX - 65, bandY2), QPointF(peakApexX + 85, bandY2));
            p.setPen(Qt::NoPen);
        } else if (theme == THEME_NEON_METROPOLIS) {
            p.setPen(QColor(0, 240, 255, 180));
            for (int wy = (int)peakApexY + 20; wy < (int)horizonY - 10; wy += 14) {
                p.drawPoint(peakApexX - 10, wy);
                p.drawPoint(peakApexX + 10, wy);
                p.drawPoint(peakApexX - 25, wy + 6);
                p.drawPoint(peakApexX + 25, wy + 6);
            }
            p.setPen(Qt::NoPen);
        }
    }

    // -------------------------------------------------------------
    // LAYER 3: HORIZON FOOTHILLS & ATMOSPHERIC ROAD-BASE HAZE
    // Anchors the mountains cleanly right at the road vanishing point
    // -------------------------------------------------------------
    QPainterPath foothills;
    foothills.moveTo(0, horizonY);
    qreal footScroll = m_yawShiftPx - (m_cameraHeading * 480.0) + fmod(worldZ * 0.04, 600.0);
    for (int fx = 0; fx <= w; fx += 50) {
        qreal fy = horizonY - 26.0 - 14.0 * qSin((fx + footScroll) * 0.015) - 8.0 * qCos((fx + footScroll) * 0.035);
        foothills.lineTo(fx, fy);
    }
    foothills.lineTo(w, horizonY + 2);
    foothills.lineTo(0, horizonY + 2);
    foothills.closeSubpath();
    QColor footColor = (theme == THEME_RED_ROCK) ? QColor(95, 42, 22) : (theme == THEME_ALPINE_CLIMB ? QColor(36, 48, 38) : (theme == THEME_SUNSET_COAST ? QColor(48, 62, 45) : QColor(18, 22, 35)));
    QLinearGradient footGouraud(0, horizonY - 46.0, 0, horizonY + 2.0);
    footGouraud.setColorAt(0.0, footColor.lighter(145));
    footGouraud.setColorAt(0.5, footColor);
    footGouraud.setColorAt(1.0, footColor.darker(140));
    p.fillPath(foothills, footGouraud);

    // Soft atmospheric haze band across the mountain base
    QLinearGradient hazeGrad(0, horizonY - 45, 0, horizonY + 2);
    QColor hazeCol = (tod == TIME_NIGHT) ? QColor(10, 14, 22, 130) : (tod == TIME_SUNSET ? QColor(245, 140, 75, 110) : QColor(210, 230, 255, 120));
    hazeGrad.setColorAt(0.0, QColor(hazeCol.red(), hazeCol.green(), hazeCol.blue(), 0));
    hazeGrad.setColorAt(1.0, hazeCol);
    p.fillRect(0, horizonY - 45, w, 47, hazeGrad);

    p.restore();
}

void RasterRenderer::renderRoad(QPainter& p, const GameEngine& engine, int w, int h, bool isMirror, qreal mirrorOffsetAngle) {
    APEX_PROFILE(Road);
    const Track& track = engine.getTrack();
    const PlayerCar& player = engine.getRenderPlayer();
    int segLen = track.getInfo().segmentLength;
    qreal roadWidth = track.getInfo().roadWidth;
    int laneCount = 4;

    qreal horizonY = isMirror ? (h * 0.50) : (h * 0.42);
    qreal currentHorizon = isMirror ? horizonY + (player.pitchG * 140.0) : cameraHorizon(engine, h);

    qreal speedFovBoost = 1.0 + (player.speed / 400.0) * 0.15;
    // FOV kick (plan G7): dividing the projection depth widens the lens. Mirrors and the race-flow camera always use 1,
    // so the rear mirror (which shares this code) is unchanged.
    const qreal fov = (isMirror || m_rig.active) ? 1.0 : m_fovScale;
    qreal camDepth = (isMirror && m_sideMirrorDepth > 0.0) ? m_sideMirrorDepth : 0.80 * speedFovBoost / fov;
    qreal camHeight = 950;
    // The race-flow camera (plan G6) moves the road's viewpoint: sideways, up and along the track. Without a rig these
    // offsets are zero and the camera sits on the car, exactly as before.
    const bool rigged = m_rig.active && !isMirror;
    qreal camX = player.x * roadWidth + mirrorOffsetAngle + (rigged ? m_rig.xOffsetNorm * roadWidth : 0.0);
    const qreal camZBase = cameraZ(player, isMirror);

    int baseIndex = (int)std::floor(camZBase / segLen); // floor, not truncation: the race-flow camera can be behind Z = 0
    qreal basePercent = fmod(camZBase, (qreal)segLen) / (qreal)segLen;
    if (basePercent < 0) {
        basePercent += 1.0;
    }
    const RoadSegment& baseSeg0 = track.getSegment(baseIndex);
    const RoadSegment& baseSeg1 = track.getSegment(baseIndex + 1);
    qreal baseElevation = baseSeg0.elevation + (baseSeg1.elevation - baseSeg0.elevation) * basePercent;
    // In the air the camera rises with the car (all of it in the chase view, up to 300 units in the cockpit so the road
    // does not vanish), which is what makes a jump feel like a jump.
    const qreal airLift = isMirror ? 0.0 : ((player.thirdPersonView || rigged) ? 0.65 * player.airHeight : qMin(player.airHeight, 300.0));
    qreal eyeHeight = baseElevation + camHeight + (player.verticalOffset * 12.5) + airLift + (rigged ? m_rig.heightOffset : 0.0);
    qreal camZ = camZBase;

    const bool foggy = engine.weather() == WEATHER_FOG;
    // Fog shortens the view. A camera pulled back behind the car needs the road between it and the car too.
    const int behindSegs = rigged ? qCeil(qMax(0.0, -m_rig.zOffset) / segLen) : 0;
    int drawDistance = (isMirror ? 16 : (foggy ? 36 : m_drawSegments)) + behindSegs;

    // Atmospheric perspective: distant road, terrain & markings blend into the horizon haze
    TrackTheme theme = engine.getCurrentTheme();
    QColor fogCol;
    {
        TimeOfDay fogTod = engine.getTimeOfDay();
        if (fogTod == TIME_NIGHT) {
            fogCol = (theme == THEME_NEON_METROPOLIS) ? QColor(36, 18, 58) : QColor(16, 20, 34);
        } else if (fogTod == TIME_SUNSET) {
            fogCol = (theme == THEME_RED_ROCK) ? QColor(214, 128, 82) : QColor(206, 120, 96);
        } else {
            fogCol = (theme == THEME_RED_ROCK) ? QColor(222, 196, 168) : QColor(176, 200, 226);
        }
    }
    const qreal fogFar = (drawDistance - behindSegs) * (qreal)segLen; // fog is measured from the camera, as before
    const qreal fogNear = fogFar * (foggy ? 0.01 : 0.06);
    auto fogAmount = [&](qreal z) {
        qreal t = qBound(0.0, (z - fogNear) / (fogFar - fogNear), 1.0);
        return t * (2.0 - t) * (foggy ? 0.985 : 0.92); // ease-out curve; thick fog nearly hides the far road
    };
    auto fogMix = [&](const QColor& c, qreal f) {
        return QColor(c.red() + qRound((fogCol.red() - c.red()) * f),
                      c.green() + qRound((fogCol.green() - c.green()) * f),
                      c.blue() + qRound((fogCol.blue() - c.blue()) * f));
    };
    qreal maxy = h;

    qreal baseCurve = isMirror ? -baseSeg0.curve : baseSeg0.curve;
    qreal dx = -baseCurve * basePercent;
    qreal x = -dx * basePercent;

    QVector<RoadSegment> segs;
    segs.reserve(drawDistance);

    for (int n = 0; n < drawDistance; ++n) {
        int segIdx = isMirror ? (baseIndex - n) : (baseIndex + n);
        RoadSegment seg = track.getSegment(segIdx);

        qreal segZ1 = (isMirror ? (baseIndex - n) : (baseIndex + n)) * segLen;
        qreal segZ2 = (isMirror ? (baseIndex - n - 1) : (baseIndex + n + 1)) * segLen;

        qreal curCurve = isMirror ? -seg.curve : seg.curve;
        x += dx;
        dx += curCurve;

        seg.p1.worldX = x;
        seg.p1.worldY = seg.elevation;
        seg.p1.worldZ = segZ1;

        seg.p2.worldX = x + dx;
        seg.p2.worldY = isMirror ? track.getSegment(segIdx - 1).elevation : track.getSegment(segIdx + 1).elevation;
        seg.p2.worldZ = segZ2;

        qreal p1CamZ = isMirror ? (camZ - seg.p1.worldZ) : (seg.p1.worldZ - camZ);
        qreal p2CamZ = isMirror ? (camZ - seg.p2.worldZ) : (seg.p2.worldZ - camZ);

        if (p1CamZ <= 1.0) {
            p1CamZ = 1.0;
        }
        if (p2CamZ <= 1.0) {
            p2CamZ = 1.0;
        }

        seg.p1.camZ = p1CamZ;
        seg.p2.camZ = p2CamZ;

        seg.p1.scale = camDepth / p1CamZ;
        seg.p2.scale = camDepth / p2CamZ;

        qreal p1CamX = seg.p1.worldX - camX;
        qreal p2CamX = seg.p2.worldX - camX;

        const qreal swing = isMirror ? 0.0 : m_yawShiftPx; // the whole projected world turns with the camera
        seg.p1.screenX = qRound((w / 2.0) + swing + (seg.p1.scale * p1CamX * (w / 2.0)));
        seg.p1.screenY = qRound(currentHorizon - (seg.p1.scale * (seg.p1.worldY - eyeHeight) * (h / 2.0)));
        seg.p1.screenW = qRound(seg.p1.scale * roadWidth * (w / 2.0));

        seg.p2.screenX = qRound((w / 2.0) + swing + (seg.p2.scale * p2CamX * (w / 2.0)));
        seg.p2.screenY = qRound(currentHorizon - (seg.p2.scale * (seg.p2.worldY - eyeHeight) * (h / 2.0)));
        seg.p2.screenW = qRound(seg.p2.scale * roadWidth * (w / 2.0));

        segs.append(seg);
    }

    TimeOfDay tod = engine.getTimeOfDay();

    // Pre-calculate nearest traffic lateral distance once per frame (hoisted out of road segment loop)
    qreal arMinLat = 9.9;
    if (!isMirror && player.arGuidesEnabled) {
        for (const NPCCar& npc : engine.getRenderTraffic()) {
            qreal dz = npc.worldZ - player.worldZ;
            if (dz > 80.0 && dz < 1650.0) {
                arMinLat = qMin(arMinLat, qAbs(npc.x - player.x));
            }
        }
    }

    for (int n = 0; n < segs.size(); ++n) {
        RoadSegment& s = segs[n];

        if (s.p1.camZ <= 1.0 || s.p2.screenY >= s.p1.screenY || s.p2.screenY >= maxy) {
            s.clip = maxy;
            continue;
        }

        // Terrain Color
        QColor terrainColor;
        if (tod == TIME_NIGHT) {
            terrainColor = (s.index % 2 == 0) ? QColor(14, 16, 24) : QColor(10, 12, 18);
        } else if (tod == TIME_DAY) {
            if (engine.getCurrentTheme() == THEME_RED_ROCK) {
                terrainColor = (s.index % 2 == 0) ? QColor(175, 105, 55) : QColor(165, 95, 48);
            } else {
                terrainColor = (s.index % 2 == 0) ? QColor(58, 88, 48) : QColor(52, 78, 42);
            }
        } else {
            if (engine.getCurrentTheme() == THEME_RED_ROCK) {
                terrainColor = (s.index % 2 == 0) ? QColor(145, 75, 40) : QColor(135, 65, 34);
            } else {
                terrainColor = (s.index % 2 == 0) ? QColor(48, 70, 42) : QColor(42, 62, 36);
            }
        }

        const qreal fog1 = fogAmount(s.p1.camZ);
        const qreal fog2 = fogAmount(s.p2.camZ);
        const qreal fog = fog1;

        // Per-Vertex 3D Surface Normals N1 (at near edge p1) and N2 (at far edge p2) for Gouraud & Phong Shading
        qreal slope1 = (s.p2.worldY - s.p1.worldY) / (qreal)segLen;
        qreal slope2 = (n + 1 < segs.size()) ? ((segs[n + 1].p2.worldY - segs[n + 1].p1.worldY) / (qreal)segLen) : slope1;
        qreal bankNext = (n + 1 < segs.size()) ? segs[n + 1].roadBank : s.roadBank;

        // Directional Sun/Moon Light Vector L = (lx, ly, lz) & Halfway Vector H = normalize(L + V)
        qreal sunAzimuth = (tod == TIME_SUNSET) ? -0.25 : 0.32;
        qreal lx = sunAzimuth - m_cameraHeading * 0.15;

        // Vertex 1 & Vertex 2 Gouraud Lambertian (N.L) factors
        qreal nDotL1 = qBound(0.55, 1.0 + slope1 * 2.8 - s.roadBank * lx * 0.45, 1.42);
        qreal nDotL2 = qBound(0.55, 1.0 + slope2 * 2.8 - bankNext * lx * 0.45, 1.42);

        // Terrain strip shaded per vertex: lighting and fog are interpolated from p2 to p1.
        {
            QColor tCol1 = fogMix(QColor(
                                      qBound(6, qRound(terrainColor.red() * nDotL1), 245),
                                      qBound(6, qRound(terrainColor.green() * nDotL1), 245),
                                      qBound(8, qRound(terrainColor.blue() * nDotL1), 250)),
                                  fog1);
            QColor tCol2 = fogMix(QColor(
                                      qBound(6, qRound(terrainColor.red() * nDotL2 * 0.92), 245),
                                      qBound(6, qRound(terrainColor.green() * nDotL2 * 0.92), 245),
                                      qBound(8, qRound(terrainColor.blue() * nDotL2 * 0.92), 250)),
                                  fog2);
            QLinearGradient terrainGouraud(0, s.p2.screenY, 0, s.p1.screenY + 1);
            terrainGouraud.setColorAt(0.0, tCol2);
            terrainGouraud.setColorAt(1.0, tCol1);
            p.fillRect(0, s.p2.screenY, w, s.p1.screenY - s.p2.screenY + 1, terrainGouraud);
        }

        // 3D Sculpted Roadside Terrain Embankments / Canyon Berms with Gouraud Facet & Phong Ridge Lighting
        if (!isMirror && n < 56 && s.p1.screenW > 18) {
            qreal bIn1 = s.p1.screenW * 1.28;
            qreal bIn2 = s.p2.screenW * 1.28;
            qreal bMid1 = s.p1.screenW * 1.92;
            qreal bMid2 = s.p2.screenW * 1.92;
            qreal bOut1 = s.p1.screenW * 2.85;
            qreal bOut2 = s.p2.screenW * 2.85;

            // Procedural 3D terrain ridge elevation modulated along track index
            qreal ridgeWave1 = 0.65 + 0.35 * qSin(s.index * 0.35);
            qreal ridgeWave2 = 0.65 + 0.35 * qSin((s.index + 1) * 0.35);
            qreal ridgeH1 = s.p1.screenW * 0.24 * ridgeWave1;
            qreal ridgeH2 = s.p2.screenW * 0.24 * ridgeWave2;

            QColor baseBerm = (tod == TIME_NIGHT) ? QColor(18, 22, 30)
                                                  : (theme == THEME_RED_ROCK ? QColor(138, 72, 42)
                                                                             : (theme == THEME_ALPINE_CLIMB ? QColor(175, 192, 212)
                                                                                                            : (theme == THEME_NEON_METROPOLIS ? QColor(34, 38, 52)
                                                                                                                                              : QColor(58, 78, 48))));
            if (s.index % 2) {
                baseBerm = baseBerm.darker(107);
            }

            // Evaluate 3D surface normal N of left & right inner embankment slopes for Gouraud + Phong
            // Left embankment faces right (+X) and up (+Y); Right embankment faces left (-X) and up (+Y)
            qreal leftNdotL = qBound(0.42, 0.88 + 0.45 * lx + slope1 * 1.8, 1.48);
            qreal rightNdotL = qBound(0.42, 0.88 - 0.45 * lx + slope1 * 1.8, 1.48);
            qreal leftPhong = qPow(qBound(0.0, 0.72 + 0.28 * lx, 1.0), 16.0) * (1.0 - fog1);
            qreal rightPhong = qPow(qBound(0.0, 0.72 - 0.28 * lx, 1.0), 16.0) * (1.0 - fog1);

            QColor leftInner1 = fogMix(baseBerm.lighter(qRound(100 * leftNdotL + leftPhong * 38.0)), fog1);
            QColor leftInner2 = fogMix(baseBerm.lighter(qRound(94 * leftNdotL)), fog2);
            QColor leftOuter = fogMix(baseBerm.darker(128), fog1);

            QColor rightInner1 = fogMix(baseBerm.lighter(qRound(100 * rightNdotL + rightPhong * 38.0)), fog1);
            QColor rightInner2 = fogMix(baseBerm.lighter(qRound(94 * rightNdotL)), fog2);
            QColor rightOuter = fogMix(baseBerm.darker(128), fog1);

            p.setPen(Qt::NoPen);
            // Left 3D Embankment Inner Slope (Roadside -> Ridge Crest)
            QPointF leftSlope[4] = {
                QPointF(s.p1.screenX - bMid1, s.p1.screenY - ridgeH1),
                QPointF(s.p2.screenX - bMid2, s.p2.screenY - ridgeH2),
                QPointF(s.p2.screenX - bIn2, s.p2.screenY),
                QPointF(s.p1.screenX - bIn1, s.p1.screenY)};
            QLinearGradient lgSlope(s.p1.screenX - bMid1, s.p1.screenY - ridgeH1, s.p1.screenX - bIn1, s.p1.screenY);
            lgSlope.setColorAt(0.0, leftInner1);
            lgSlope.setColorAt(1.0, leftInner2.darker(115));
            p.setBrush(lgSlope);
            p.drawPolygon(leftSlope, 4);

            // Left 3D Embankment Outer Back-Slope (Ridge Crest -> Outer Terrain)
            QPointF leftBack[4] = {
                QPointF(s.p1.screenX - bOut1, s.p1.screenY),
                QPointF(s.p2.screenX - bOut2, s.p2.screenY),
                QPointF(s.p2.screenX - bMid2, s.p2.screenY - ridgeH2),
                QPointF(s.p1.screenX - bMid1, s.p1.screenY - ridgeH1)};
            p.setBrush(leftOuter);
            p.drawPolygon(leftBack, 4);

            // Right 3D Embankment Inner Slope (Roadside -> Ridge Crest)
            QPointF rightSlope[4] = {
                QPointF(s.p1.screenX + bIn1, s.p1.screenY),
                QPointF(s.p2.screenX + bIn2, s.p2.screenY),
                QPointF(s.p2.screenX + bMid2, s.p2.screenY - ridgeH2),
                QPointF(s.p1.screenX + bMid1, s.p1.screenY - ridgeH1)};
            QLinearGradient rgSlope(s.p1.screenX + bMid1, s.p1.screenY - ridgeH1, s.p1.screenX + bIn1, s.p1.screenY);
            rgSlope.setColorAt(0.0, rightInner1);
            rgSlope.setColorAt(1.0, rightInner2.darker(115));
            p.setBrush(rgSlope);
            p.drawPolygon(rightSlope, 4);

            // Right 3D Embankment Outer Back-Slope
            QPointF rightBack[4] = {
                QPointF(s.p1.screenX + bMid1, s.p1.screenY - ridgeH1),
                QPointF(s.p2.screenX + bMid2, s.p2.screenY - ridgeH2),
                QPointF(s.p2.screenX + bOut2, s.p2.screenY),
                QPointF(s.p1.screenX + bOut1, s.p1.screenY)};
            p.setBrush(rightOuter);
            p.drawPolygon(rightBack, 4);

            // 3D Phong Specular Ridge Crest Rim Line along both Embankment Peaks
            if (n < 32) {
                QColor ridgeSpec = fogMix((tod == TIME_SUNSET) ? QColor(255, 200, 130, 120)
                                                               : (tod == TIME_NIGHT ? QColor(110, 175, 255, 95) : QColor(235, 245, 255, 115)),
                                          fog1);
                p.setPen(QPen(ridgeSpec, qMax(1.0, s.p1.screenW * 0.008)));
                p.drawLine(QPointF(s.p2.screenX - bMid2, s.p2.screenY - ridgeH2),
                           QPointF(s.p1.screenX - bMid1, s.p1.screenY - ridgeH1));
                p.drawLine(QPointF(s.p2.screenX + bMid2, s.p2.screenY - ridgeH2),
                           QPointF(s.p1.screenX + bMid1, s.p1.screenY - ridgeH1));
                p.setPen(Qt::NoPen);
            }
        }

        // Gravel / dirt shoulder with Gouraud lateral bevel shading
        {
            QColor shoulderCol = (tod == TIME_NIGHT) ? QColor(22, 22, 26)
                                                     : (theme == THEME_RED_ROCK ? QColor(120, 74, 44) : QColor(86, 80, 66));
            if (s.index % 2) {
                shoulderCol = shoulderCol.darker(108);
            }
            qreal o1 = s.p1.screenW * 1.32;
            qreal o2 = s.p2.screenW * 1.32;
            QPointF shoulderPts[4] = {
                QPointF(s.p1.screenX - o1, s.p1.screenY),
                QPointF(s.p2.screenX - o2, s.p2.screenY),
                QPointF(s.p2.screenX + o2, s.p2.screenY),
                QPointF(s.p1.screenX + o1, s.p1.screenY)};
            p.setPen(Qt::NoPen);
            QColor shLit = fogMix(shoulderCol.lighter(qRound(100 * nDotL1)), fog1);
            QColor shEdge = fogMix(shoulderCol.darker(132), fog2);
            QLinearGradient shGrad(s.p1.screenX - o1, s.p1.screenY, s.p1.screenX + o1, s.p1.screenY);
            shGrad.setColorAt(0.0, shEdge);
            shGrad.setColorAt(0.18, shLit);
            shGrad.setColorAt(0.82, shLit);
            shGrad.setColorAt(1.0, shEdge);
            p.setBrush(shGrad);
            p.drawPolygon(shoulderPts, 4);
        }

        // 3D Beveled Rumble Strips / Kerbs (Raised 3D Lip + Gouraud Top Face + Phong Specular Edge)
        qreal r1w = s.p1.screenW * 1.12;
        qreal r2w = s.p2.screenW * 1.12;
        qreal kerbLip1 = qMax(1.0, s.p1.screenW * 0.016);
        qreal kerbLip2 = qMax(0.8, s.p2.screenW * 0.016);
        QColor rumbleColor;
        if (tod == TIME_NIGHT) {
            rumbleColor = s.isRumbleRed ? QColor(170, 28, 32) : QColor(160, 165, 178);
        } else {
            rumbleColor = s.isRumbleRed ? QColor(228, 38, 42) : QColor(248, 248, 252);
        }

        // Top 3D raised kerb face
        QPointF rumblePts[4] = {
            QPointF(s.p1.screenX - r1w, s.p1.screenY - kerbLip1),
            QPointF(s.p2.screenX - r2w, s.p2.screenY - kerbLip2),
            QPointF(s.p2.screenX + r2w, s.p2.screenY - kerbLip2),
            QPointF(s.p1.screenX + r1w, s.p1.screenY - kerbLip1)};
        QColor kerbTopCol = fogMix(rumbleColor.lighter(qRound(104 * nDotL1)), fog1);
        p.setBrush(kerbTopCol);
        p.setPen(Qt::NoPen);
        p.drawPolygon(rumblePts, 4);

        // Outer 3D vertical bevel lip of the kerb
        if (!isMirror && n < 36) {
            QColor kerbBevel = fogMix(rumbleColor.darker(155), fog1);
            p.setPen(QPen(kerbBevel, qMax(1.2, kerbLip1)));
            p.drawLine(QPointF(s.p2.screenX - r2w, s.p2.screenY), QPointF(s.p1.screenX - r1w, s.p1.screenY));
            p.drawLine(QPointF(s.p2.screenX + r2w, s.p2.screenY), QPointF(s.p1.screenX + r1w, s.p1.screenY));
            p.setPen(Qt::NoPen);
        }

        // Asphalt Road Surface with 3D Per-Vertex Gouraud Shading & Blinn-Phong Specular Reflection
        QColor roadColor;
        if (tod == TIME_NIGHT) {
            roadColor = (s.index % 2 == 0) ? QColor(20, 22, 28) : QColor(16, 18, 24);
        } else if (tod == TIME_DAY) {
            roadColor = (s.index % 2 == 0) ? QColor(54, 56, 62) : QColor(48, 50, 56);
        } else {
            roadColor = (s.index % 2 == 0) ? QColor(44, 46, 52) : QColor(38, 40, 46);
        }

        // Evaluate 3D Blinn-Phong Specular Factor (N . H)^alpha on Road Surface
        // View vector V from camera eye to segment center, Halfway vector H = normalize(L + V)
        qreal viewDistNorm = qBound(0.0, s.p1.camZ / (fogFar * 0.85), 1.0);
        qreal nDotH = qBound(0.0, 0.86 + slope1 * 1.45 - qAbs(viewDistNorm - 0.38) * 0.42, 1.0);
        bool isWetRoad = (engine.weather() == WEATHER_RAIN || (theme == THEME_NEON_METROPOLIS));
        qreal phongExp = isWetRoad ? 24.0 : 36.0;
        qreal phongSpec = qPow(nDotH, phongExp) * (isWetRoad ? 1.85 : 0.95);
        int specBoost1 = qRound(phongSpec * (tod == TIME_SUNSET ? 46.0 : (tod == TIME_NIGHT ? 28.0 : 34.0)));
        int specBoost2 = qRound(phongSpec * 0.82 * (tod == TIME_SUNSET ? 46.0 : (tod == TIME_NIGHT ? 28.0 : 34.0)));

        int luma1 = qBound(-20, qRound((nDotL1 - 1.0) * 68.0), 28);
        int luma2 = qBound(-20, qRound((nDotL2 - 1.0) * 68.0), 28);

        QColor roadVertex1 = fogMix(QColor(
                                        qBound(8, roadColor.red() + luma1 + specBoost1, 245),
                                        qBound(8, roadColor.green() + luma1 + qRound(specBoost1 * (tod == TIME_SUNSET ? 0.72 : 0.95)), 245),
                                        qBound(10, roadColor.blue() + luma1 + qRound(specBoost1 * (tod == TIME_SUNSET ? 0.50 : 1.05)), 250)),
                                    fog1);

        QColor roadVertex2 = fogMix(QColor(
                                        qBound(8, roadColor.red() + luma2 + specBoost2, 245),
                                        qBound(8, roadColor.green() + luma2 + qRound(specBoost2 * (tod == TIME_SUNSET ? 0.72 : 0.95)), 245),
                                        qBound(10, roadColor.blue() + luma2 + qRound(specBoost2 * (tod == TIME_SUNSET ? 0.50 : 1.05)), 250)),
                                    fog2);

        // 3D Road Camber / Banking & Uneven Crown Tilt on road edges
        qreal bank1 = player.zBuffer3DMode ? (s.roadBank * s.p1.screenW * 0.045) : 0.0;
        qreal bank2 = player.zBuffer3DMode ? (s.roadBank * s.p2.screenW * 0.045) : 0.0;

        QPointF roadPts[4] = {
            QPointF(s.p1.screenX - s.p1.screenW, s.p1.screenY - bank1),
            QPointF(s.p2.screenX - s.p2.screenW, s.p2.screenY - bank2),
            QPointF(s.p2.screenX + s.p2.screenW, s.p2.screenY + bank2),
            QPointF(s.p1.screenX + s.p1.screenW, s.p1.screenY + bank1)};

        // Smooth Gouraud Vertex Interpolation across the 3D Road Quad (p2 -> p1 + lateral crown)
        if (!isMirror && n < 45) {
            QLinearGradient roadGouraud(s.p2.screenX, s.p2.screenY, s.p1.screenX, s.p1.screenY);
            roadGouraud.setColorAt(0.0, roadVertex2);
            roadGouraud.setColorAt(1.0, roadVertex1);
            p.setBrush(roadGouraud);
        } else {
            p.setBrush(roadVertex1);
        }
        p.drawPolygon(roadPts, 4);

        // Real-Time Lateral Phong Specular Reflection Lobe across Asphalt Crown
        if (!isMirror && n < 34 && s.p1.screenW > 28 && specBoost1 > 3) {
            qreal specCenterRatio = qBound(-0.55, lx * 0.65 - s.roadBank * 0.25, 0.55);
            qreal sc1 = s.p1.screenX + s.p1.screenW * specCenterRatio;
            qreal sc2 = s.p2.screenX + s.p2.screenW * specCenterRatio;
            qreal lobeW1 = s.p1.screenW * (isWetRoad ? 0.52 : 0.34);
            qreal lobeW2 = s.p2.screenW * (isWetRoad ? 0.52 : 0.34);
            QPointF specQuad[4] = {
                QPointF(sc1 - lobeW1, s.p1.screenY),
                QPointF(sc2 - lobeW2, s.p2.screenY),
                QPointF(sc2 + lobeW2, s.p2.screenY),
                QPointF(sc1 + lobeW1, s.p1.screenY)};
            int peakAlpha = qBound(0, qRound(specBoost1 * (isWetRoad ? 2.4 : 1.35) * (1.0 - fog1)), 135);
            QColor specHighlight = (tod == TIME_SUNSET) ? QColor(255, 185, 115, peakAlpha) : (tod == TIME_NIGHT ? QColor(125, 185, 255, peakAlpha) : QColor(225, 238, 255, peakAlpha));
            QLinearGradient phongLobeGrad(sc1 - lobeW1, s.p1.screenY, sc1 + lobeW1, s.p1.screenY);
            phongLobeGrad.setColorAt(0.0, QColor(specHighlight.red(), specHighlight.green(), specHighlight.blue(), 0));
            phongLobeGrad.setColorAt(0.5, specHighlight);
            phongLobeGrad.setColorAt(1.0, QColor(specHighlight.red(), specHighlight.green(), specHighlight.blue(), 0));
            p.setBrush(phongLobeGrad);
            p.drawPolygon(specQuad, 4);
        }

        // Solid white edge lines along both road edges (real highway marking)
        {
            QColor edgeCol = fogMix((tod == TIME_NIGHT) ? QColor(170, 175, 190) : QColor(235, 235, 240), fog);
            qreal e1 = s.p1.screenW * 0.955;
            qreal e2 = s.p2.screenW * 0.955;
            qreal ew1 = qMax(0.6, s.p1.screenW * 0.014);
            qreal ew2 = qMax(0.6, s.p2.screenW * 0.014);
            p.setBrush(edgeCol);
            for (int side = -1; side <= 1; side += 2) {
                QPointF edgePts[4] = {
                    QPointF(s.p1.screenX + side * e1 - ew1, s.p1.screenY),
                    QPointF(s.p2.screenX + side * e2 - ew2, s.p2.screenY),
                    QPointF(s.p2.screenX + side * e2 + ew2, s.p2.screenY),
                    QPointF(s.p1.screenX + side * e1 + ew1, s.p1.screenY)};
                p.drawPolygon(edgePts, 4);
            }
        }

        // Lane Dividers
        for (int l = 1; l < laneCount; ++l) {
            qreal laneRatio = -1.0 + (2.0 * l) / (qreal)laneCount;
            qreal p1lx = s.p1.screenX + s.p1.screenW * laneRatio;
            qreal p2lx = s.p2.screenX + s.p2.screenW * laneRatio;
            qreal lw1 = qMax(1.0, s.p1.screenW * 0.018);
            qreal lw2 = qMax(1.0, s.p2.screenW * 0.018);

            if (false && l == 1) {
                // Solid Double Yellow Line separating Lane 0 (Oncoming) from Lanes 1-3 (Same-Direction)
                QColor yellowColor = (tod == TIME_NIGHT) ? QColor(210, 160, 20) : QColor(255, 205, 30);
                p.setBrush(fogMix(yellowColor, fog));

                qreal off1 = lw1 * 0.9;
                qreal off2 = lw2 * 0.9;
                QPointF yPts1[4] = {
                    QPointF(p1lx - off1 - lw1 * 0.4, s.p1.screenY),
                    QPointF(p2lx - off2 - lw2 * 0.4, s.p2.screenY),
                    QPointF(p2lx - off2 + lw2 * 0.4, s.p2.screenY),
                    QPointF(p1lx - off1 + lw1 * 0.4, s.p1.screenY)};
                p.drawPolygon(yPts1, 4);

                QPointF yPts2[4] = {
                    QPointF(p1lx + off1 - lw1 * 0.4, s.p1.screenY),
                    QPointF(p2lx + off2 - lw2 * 0.4, s.p2.screenY),
                    QPointF(p2lx + off2 + lw2 * 0.4, s.p2.screenY),
                    QPointF(p1lx + off1 + lw1 * 0.4, s.p1.screenY)};
                p.drawPolygon(yPts2, 4);
            } else {
                // Dashed White dividing lines between same-direction lanes
                if ((s.index / 2) % 2 == 0) {
                    p.setBrush(fogMix((tod == TIME_NIGHT) ? QColor(180, 185, 200) : QColor(245, 245, 250), fog));
                    QPointF dashPts[4] = {
                        QPointF(p1lx - lw1, s.p1.screenY),
                        QPointF(p2lx - lw2, s.p2.screenY),
                        QPointF(p2lx + lw2, s.p2.screenY),
                        QPointF(p1lx + lw1, s.p1.screenY)};
                    p.drawPolygon(dashPts, 4);
                }
            }
        }

        // Asphalt tire-wear ruts & subtle horizon specular sheen across each lane (optimized)
        if (!isMirror && n < 22 && (n % 2 == 0) && s.p1.screenW > 35) {
            QColor rutCol = fogMix(roadColor.darker(114), fog);
            QColor sheenCol = fogMix((tod == TIME_SUNSET) ? QColor(88, 66, 68) : (tod == TIME_NIGHT ? QColor(34, 40, 56) : QColor(70, 74, 82)), fog);
            for (int l = 0; l < laneCount; ++l) {
                qreal lc = -1.0 + (2.0 * l + 1.0) / (qreal)laneCount;
                // Center lane specular highlight strip
                qreal sw1 = s.p1.screenW * 0.045;
                qreal sw2 = s.p2.screenW * 0.045;
                qreal cx1 = s.p1.screenX + s.p1.screenW * lc;
                qreal cx2 = s.p2.screenX + s.p2.screenW * lc;
                QPointF sheenPts[4] = {
                    QPointF(cx1 - sw1, s.p1.screenY),
                    QPointF(cx2 - sw2, s.p2.screenY),
                    QPointF(cx2 + sw2, s.p2.screenY),
                    QPointF(cx1 + sw1, s.p1.screenY)};
                p.setBrush(sheenCol);
                p.drawPolygon(sheenPts, 4);

                // Dual wheel-rut wear tracks per lane
                qreal rw1 = s.p1.screenW * 0.028;
                qreal rw2 = s.p2.screenW * 0.028;
                p.setBrush(rutCol);
                for (int wheel = -1; wheel <= 1; wheel += 2) {
                    qreal wx1 = cx1 + wheel * s.p1.screenW * 0.11;
                    qreal wx2 = cx2 + wheel * s.p2.screenW * 0.11;
                    QPointF rutPts[4] = {
                        QPointF(wx1 - rw1, s.p1.screenY),
                        QPointF(wx2 - rw2, s.p2.screenY),
                        QPointF(wx2 + rw2, s.p2.screenY),
                        QPointF(wx1 + rw1, s.p1.screenY)};
                    p.drawPolygon(rutPts, 4);
                }
            }
        }

        // Retro-reflective Cat's-Eye Road Studs & 3D Highway Steel W-Beam Guardrails (optimized near-range)
        if (!isMirror && n < 26 && s.p1.screenW > 30) {
            if (s.index % 2 == 0) {
                qreal studR = qBound(1.2, s.p1.screenW * 0.0085, 4.5);
                // Amber center median reflector stud
                qreal medX = s.p1.screenX - s.p1.screenW * 0.5;
                p.setBrush(fogMix(QColor(255, 195, 40), fog * 0.6));
                p.drawEllipse(QPointF(medX, s.p1.screenY), studR * 1.2, studR * 0.75);

                // White/cyan lane reflector studs
                p.setBrush(fogMix((tod == TIME_NIGHT) ? QColor(180, 235, 255) : QColor(255, 255, 245), fog * 0.6));
                p.drawEllipse(QPointF(s.p1.screenX, s.p1.screenY), studR, studR * 0.7);
                p.drawEllipse(QPointF(s.p1.screenX + s.p1.screenW * 0.5, s.p1.screenY), studR, studR * 0.7);

                // Red right-shoulder & amber left-shoulder edge reflectors
                p.setBrush(fogMix(QColor(255, 65, 55), fog * 0.6));
                p.drawEllipse(QPointF(s.p1.screenX + s.p1.screenW * 0.96, s.p1.screenY), studR, studR * 0.7);
                p.setBrush(fogMix(QColor(255, 185, 35), fog * 0.6));
                p.drawEllipse(QPointF(s.p1.screenX - s.p1.screenW * 0.96, s.p1.screenY), studR, studR * 0.7);
            }

            // 3D Galvanized Steel Highway W-Beam Guardrail on both road shoulders
            qreal railH1 = s.p1.screenW * 0.068;
            qreal railH2 = s.p2.screenW * 0.068;
            qreal beamH1 = railH1 * 0.52;
            qreal beamH2 = railH2 * 0.52;
            QColor postCol = fogMix((tod == TIME_NIGHT) ? QColor(34, 38, 46) : QColor(78, 84, 94), fog);
            QColor railLit = fogMix((tod == TIME_NIGHT) ? QColor(78, 86, 104) : (tod == TIME_SUNSET ? QColor(210, 175, 160) : QColor(195, 202, 214)), fog);
            QColor railShd = fogMix((tod == TIME_NIGHT) ? QColor(38, 42, 54) : QColor(112, 118, 130), fog);

            for (int side = -1; side <= 1; side += 2) {
                qreal gx1 = s.p1.screenX + side * s.p1.screenW * 1.22;
                qreal gx2 = s.p2.screenX + side * s.p2.screenW * 1.22;

                // Vertical steel I-beam support post every 2 segments
                if (s.index % 2 == 0) {
                    qreal pw = qMax(1.5, s.p1.screenW * 0.014);
                    p.fillRect(QRectF(gx1 - pw * 0.5, s.p1.screenY - railH1, pw, railH1), postCol);
                }

                // Upper corrugated W-beam strip (Phong Metallic Specular + Gouraud Slope Interpolation)
                QPointF upperBeam[4] = {
                    QPointF(gx1, s.p1.screenY - railH1),
                    QPointF(gx2, s.p2.screenY - railH2),
                    QPointF(gx2, s.p2.screenY - railH2 + beamH2 * 0.55),
                    QPointF(gx1, s.p1.screenY - railH1 + beamH1 * 0.55)};
                QLinearGradient upperPhong(gx1, s.p1.screenY - railH1, gx1, s.p1.screenY - railH1 + beamH1 * 0.55);
                upperPhong.setColorAt(0.0, railLit.lighter(132)); // Sharp Phong metallic specular ridge
                upperPhong.setColorAt(0.55, railLit);
                upperPhong.setColorAt(1.0, railShd);
                p.setBrush(upperPhong);
                p.drawPolygon(upperBeam, 4);

                // Lower corrugated W-beam recess (Gouraud Shaded Recess + Secondary Specular Lip)
                QPointF lowerBeam[4] = {
                    QPointF(gx1, s.p1.screenY - railH1 + beamH1 * 0.55),
                    QPointF(gx2, s.p2.screenY - railH2 + beamH2 * 0.55),
                    QPointF(gx2, s.p2.screenY - railH2 + beamH2),
                    QPointF(gx1, s.p1.screenY - railH1 + beamH1)};
                QLinearGradient lowerPhong(gx1, s.p1.screenY - railH1 + beamH1 * 0.55, gx1, s.p1.screenY - railH1 + beamH1);
                lowerPhong.setColorAt(0.0, railShd.darker(118));
                lowerPhong.setColorAt(0.65, railShd);
                lowerPhong.setColorAt(1.0, railLit);
                p.setBrush(lowerPhong);
                p.drawPolygon(lowerBeam, 4);
            }
        }

        // Motorsport Starting Grid Boxes & Checkered Start / Finish Line across all 4 lanes
        int finishSegIdx = (int)(player.finishLineZ / (qreal)segLen) % track.segmentCount();
        bool isStartLine = (s.index == 5 || s.index == 6 || s.index == 19 || s.index == 20);
        bool isFinishLine = (s.index == finishSegIdx || s.index == (finishSegIdx + 1) % track.segmentCount());
        if (isStartLine || isFinishLine) {
            int numChecks = 16;
            for (int c = 0; c < numChecks; ++c) {
                qreal rA = -0.96 + (1.92 * c) / numChecks;
                qreal rB = -0.96 + (1.92 * (c + 1)) / numChecks;
                bool isWhite = ((c + s.index) % 2 == 0);
                p.setBrush(fogMix(isWhite ? QColor(248, 248, 252) : QColor(14, 16, 20), fog * 0.4));
                QPointF chkPts[4] = {
                    QPointF(s.p1.screenX + s.p1.screenW * rA, s.p1.screenY),
                    QPointF(s.p2.screenX + s.p2.screenW * rA, s.p2.screenY),
                    QPointF(s.p2.screenX + s.p2.screenW * rB, s.p2.screenY),
                    QPointF(s.p1.screenX + s.p1.screenW * rB, s.p1.screenY)};
                p.drawPolygon(chkPts, 4);
            }
        } else if (s.index >= 7 && s.index <= 18) {
            // Painted White Motorsport Starting Grid Launch Brackets
            p.setBrush(fogMix(QColor(240, 244, 250, 210), fog * 0.5));
            for (int l = 0; l < 4; ++l) {
                if ((s.index + l) % 2 != 0) {
                    continue;
                }
                qreal lc = -0.75 + l * 0.50;
                QPointF frontBar[4] = {
                    QPointF(s.p2.screenX + s.p2.screenW * (lc - 0.16), s.p2.screenY),
                    QPointF(s.p2.screenX + s.p2.screenW * (lc + 0.16), s.p2.screenY),
                    QPointF(s.p1.screenX + s.p1.screenW * (lc + 0.16), s.p2.screenY + (s.p1.screenY - s.p2.screenY) * 0.22),
                    QPointF(s.p1.screenX + s.p1.screenW * (lc - 0.16), s.p2.screenY + (s.p1.screenY - s.p2.screenY) * 0.22)};
                p.drawPolygon(frontBar, 4);
            }
        }

        // 3D Wireframe Perspective Depth Grid along road edges when 3D Mode ([1]/[Z]) is ON
        // Kept as a faint hint of depth: only the nearer segments, every fourth line, fading out quickly, so the road
        // texture stays the star instead of a cyan mesh.
        if (!isMirror && player.zBuffer3DMode && n >= 4 && n <= 30 && (n % 4 == 0)) {
            int gAlpha = qBound(6, 72 - n * 2, 72);
            p.setPen(QPen(QColor(0, 235, 255, gAlpha), 1.0));
            p.drawLine(QPointF(s.p1.screenX - s.p1.screenW, s.p1.screenY - bank1),
                       QPointF(s.p1.screenX + s.p1.screenW, s.p1.screenY + bank1));
        }

        // 3D AR Bumper Trajectory Rails & Passing-Gap Target Corridor on Road Surface ([3]/[F])
        if (!isMirror && player.arGuidesEnabled && n >= 6 && n <= 42) {
            if (n % 2 == 0) {
                int railAlpha = qBound(30, 170 - n * 4, 170);
                // The colour-blind setting swaps in the blue / yellow / orange set (white for the draft), and a car
                // dead ahead also doubles the rail width, so the warning does not rest on colour alone (plan G15).
                const bool cb = m_hud.colorBlind;
                const bool blocked = arMinLat < 0.165;
                QColor railCol = blocked ? (cb ? badColor() : QColor(255, 50, 60))
                                 : arMinLat < 0.27 ? (cb ? warnColor() : QColor(255, 195, 35))
                                 : player.slipstreamActive ? (cb ? QColor(245, 248, 255) : QColor(0, 240, 255))
                                                           : (cb ? goodColor().lighter(135) : QColor(45, 245, 130));
                railCol.setAlpha(railAlpha);
                p.setPen(QPen(railCol, qMax(1.8, s.p1.screenW * 0.0075) * (cb && blocked ? 2.0 : 1.0)));
                for (int side = -1; side <= 1; side += 2) {
                    qreal rx = player.x + side * 0.165;
                    p.drawLine(QPointF(s.p1.screenX + s.p1.screenW * rx, s.p1.screenY),
                               QPointF(s.p2.screenX + s.p2.screenW * rx, s.p2.screenY));
                }
                // 3D Forward Chevrons inside player AR rail
                qreal cx1 = s.p1.screenX + s.p1.screenW * player.x;
                qreal cx2 = s.p2.screenX + s.p2.screenW * player.x;
                qreal cw1 = s.p1.screenW * 0.095;
                p.drawLine(QPointF(cx1 - cw1, s.p1.screenY), QPointF(cx2, s.p2.screenY));
                p.drawLine(QPointF(cx1 + cw1, s.p1.screenY), QPointF(cx2, s.p2.screenY));
            }
            // Sayanaditya's 3D AR Passing-Gap Target Corridor & Floating Gate in clearest overtaking lane
            if (n >= 12 && n <= 36) {
                qreal gx = player.adasBestLaneX;
                const QColor gapBase = m_hud.colorBlind ? goodColor().lighter(135) : QColor(0, 255, 155);
                QColor gapFill = gapBase;
                gapFill.setAlpha(30);
                QColor gapEdge = gapBase;
                gapEdge.setAlpha(150);
                QPointF gapPoly[4] = {
                    QPointF(s.p1.screenX + s.p1.screenW * (gx - 0.18), s.p1.screenY),
                    QPointF(s.p2.screenX + s.p2.screenW * (gx - 0.18), s.p2.screenY),
                    QPointF(s.p2.screenX + s.p2.screenW * (gx + 0.18), s.p2.screenY),
                    QPointF(s.p1.screenX + s.p1.screenW * (gx + 0.18), s.p1.screenY)};
                p.setBrush(gapFill);
                p.setPen((n == 12 || n == 36 || n % 4 == 0) ? QPen(gapEdge, 1.8) : Qt::NoPen);
                p.drawPolygon(gapPoly, 4);

                if (n == 22 && s.p1.screenW > 45) {
                    qreal gateX = s.p1.screenX + s.p1.screenW * gx;
                    qreal gateW = qBound(76.0, s.p1.screenW * 0.34, 150.0);
                    QRectF gateBadge(gateX - gateW * 0.5, s.p1.screenY - 22, gateW, 16);
                    p.setBrush(QColor(8, 28, 20, 215));
                    p.setPen(QPen(gapBase, 1.4));
                    p.drawRoundedRect(gateBadge, 4, 4);
                    p.setFont(QFont("Arial", 6, QFont::Bold));
                    p.setPen(gapBase.lighter(125));
                    p.drawText(gateBadge, Qt::AlignCenter, "▲ AR PASSING GAP ▲");
                }
            }
        }

        s.clip = maxy;
        maxy = s.p2.screenY;
    }

    if (isMirror) {
        m_mirrorSegments = segs;
    } else {
        m_forwardSegments = segs;
    }
}
