#include <algorithm>
#include <cmath>
#include "RasterRenderer.h"
#include "Tuning.h"
#include "FrameProfiler.h"
#include "FxRandom.h"
#include "NetworkManager.h"
#include "JuiceMath.h"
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

// Opaque bounding box of a side sprite (alpha above 16), cached per image: the car is fitted to its body, not to the
// transparent margin around it.
static QRect sideSpriteBounds(const QImage& img) {
    static QHash<qint64, QRect> cache;
    const qint64 key = img.cacheKey();
    const auto it = cache.constFind(key);
    if (it != cache.constEnd()) {
        return it.value();
    }
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(img.pixel(x, y)) <= 16) {
                continue;
            }
            x0 = qMin(x0, x);
            y0 = qMin(y0, y);
            x1 = qMax(x1, x);
            y1 = qMax(y1, y);
        }
    }
    const QRect box = x1 < 0 ? QRect(0, 0, img.width(), img.height()) : QRect(QPoint(x0, y0), QPoint(x1, y1));
    cache.insert(key, box);
    return box;
}

void RasterRenderer::renderSideWindowsAndAdjacentCars(QPainter& p, const GameEngine& engine, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();
    // Geometry is written in the 1280x720 base frame and scaled to the window. The glass moves with the cockpit, using the
    // same offset as the dash; the cars stay put, as the road does.
    const qreal sx = w / 1280.0;
    const qreal sy = h / 720.0;
    const QPoint rig = cockpitOffset(player);

    // Right glass is the mirror image of the left about the centre line.
    auto glassPoint = [&](bool left, qreal bx, qreal by) {
        const qreal x = left ? bx : 1280.0 - bx;
        return QPointF(x * sx + rig.x(), by * sy + rig.y());
    };
    auto glassPath = [&](bool left) {
        QPainterPath path;
        path.moveTo(glassPoint(left, 0, 34));
        path.lineTo(glassPoint(left, 140, 34));
        path.lineTo(glassPoint(left, 185, 480));
        path.lineTo(glassPoint(left, 0, 465));
        path.closeSubpath();
        return path;
    };
    const QPainterPath leftPath = glassPath(true);
    const QPainterPath rightPath = glassPath(false);

    // Dynamic tinted quarter glass reflections with highway motion streaks
    const int sRefY = (int)(player.worldZ * 0.4) % 300 + 80;
    auto tintGlass = [&](bool left, const QPainterPath& path) {
        p.save();
        p.setClipPath(path);
        QLinearGradient g(glassPoint(left, 0, 34), glassPoint(left, 185, 480));
        g.setColorAt(0.0, QColor(20, 25, 35, 120));
        g.setColorAt(0.5, QColor(40, 50, 70, 70));
        g.setColorAt(1.0, QColor(10, 15, 22, 140));
        p.fillPath(path, g);
        // Road speed reflection line
        p.setPen(QColor(255, 255, 255, 45));
        p.drawLine(glassPoint(left, 0, sRefY), glassPoint(left, 160, sRefY + 80));
        p.restore();
    };
    tintGlass(true, leftPath);
    tintGlass(false, rightPath);

    // Cars one lane over are seen through the side glass. Each car is placed by the bearing from the driver's eye to its
    // nose and tail: the wider the bearing, the further back it sits on the window. Bearings past 96 degrees (the rear
    // quarter) are outside the glass; the side mirrors show those cars instead.
    struct SideCar {
        const NPCCar* npc;
        qreal dist;
        bool left;
        QRectF target;
    };
    QVector<SideCar> sideCars;
    const qreal roadWidth = engine.getTrack().getInfo().roadWidth;
    const qreal horizon = cameraHorizon(engine, h) / sy; // base px
    // Base-px x on the left window for a bearing in degrees: 50 degrees is the front edge of the glass (x 155), and
    // smaller bearings lie behind the pillar.
    auto windowX = [](qreal bearingDeg) { return 155.0 - (bearingDeg - 50.0) * 3.4; };
    const QVector<NPCCar>& traffic = engine.getRenderTraffic();
    const int totalTrackLen = engine.getTrack().trackLength();
    for (const NPCCar& npc : traffic) {
        if (npc.isGhost) {
            continue;
        }
        qreal relZ = npc.worldZ - player.worldZ;
        if (relZ < -totalTrackLen / 2) {
            relZ += totalTrackLen;
        }
        if (relZ > totalTrackLen / 2) {
            relZ -= totalTrackLen;
        }
        if (relZ < -650.0 || relZ > 1550.0) {
            continue;
        }
        const qreal lat = npc.x - player.x;
        if (qAbs(lat) < 0.30 || qAbs(lat) > 1.6) {
            continue; // same lane, or too far out to see
        }

        const bool truck = npc.type == VEHICLE_TRUCK_SEMI;
        const qreal halfLen = truck ? 1100.0 : 520.0;
        const qreal roofH = truck ? 720.0 : 420.0;
        const qreal D = qAbs(lat) * roadWidth; // sideways distance to the car, base units
        const qreal thetaNose = qRadiansToDegrees(std::atan2(D, relZ + halfLen));
        const qreal thetaTail = qRadiansToDegrees(std::atan2(D, relZ - halfLen));
        if (thetaNose > 96.0) {
            continue;
        }

        const bool left = lat < 0;
        const qreal xNose = windowX(thetaNose);
        const qreal xTail = windowX(thetaTail); // always the smaller x: the tail is further back
        const qreal xa = left ? xTail : 1280.0 - xNose;
        const qreal xb = left ? xNose : 1280.0 - xTail;
        // Vertical: the eye is 600 above the road; roof and tyres are projected onto the glass by their angle below the horizon.
        const qreal dist = std::hypot(D, relZ);
        const qreal yRoof = horizon + std::atan2(600.0 - roofH, dist) * 57.2958 * 6.0;
        const qreal yTire = horizon + std::atan2(600.0, dist) * 57.2958 * 6.0;
        sideCars.append({&npc, dist, left, QRectF(xa * sx, yRoof * sy, (xb - xa) * sx, (yTire - yRoof) * sy)});
    }
    // Far cars first, so the nearer ones are drawn over them.
    std::sort(sideCars.begin(), sideCars.end(), [](const SideCar& a, const SideCar& b) { return a.dist > b.dist; });
    for (const SideCar& sc : sideCars) {
        const QImage& sprite = RasterAssets::instance().getVehicleSide(sc.npc->type, !sc.left);
        if (sprite.isNull()) {
            continue;
        }
        p.save();
        p.setClipPath(sc.left ? leftPath : rightPath);
        p.drawImage(sc.target, sprite, QRectF(sideSpriteBounds(sprite)));
        p.restore();
    }
}

// Amber warning in the side mirror (and a soft glow on the screen edge) when a car is in the blind spot: from about 900
// units behind the door to 260 ahead, one lane over. It pulses unless reduced motion is on.
void RasterRenderer::renderBlindSpotWarnings(QPainter& p, const GameEngine& engine, int w, int /*h*/) {
    const PlayerCar& player = engine.getRenderPlayer();
    const int totalTrackLen = engine.getTrack().trackLength();
    bool left = false, right = false;
    for (const NPCCar& npc : engine.getRenderTraffic()) {
        if (npc.isGhost) {
            continue;
        }
        qreal relZ = npc.worldZ - player.worldZ;
        if (relZ < -totalTrackLen / 2) {
            relZ += totalTrackLen;
        }
        if (relZ > totalTrackLen / 2) {
            relZ -= totalTrackLen;
        }
        if (relZ < -900.0 || relZ > 260.0) {
            continue;
        }
        const qreal lat = npc.x - player.x;
        if (qAbs(lat) < 0.2 || qAbs(lat) > 1.1) {
            continue;
        }
        (lat < 0 ? left : right) = true;
    }
    if (!left && !right) {
        return;
    }
    const qreal pulse = m_hud.reducedMotion ? 1.0 : 0.65 + 0.35 * std::sin(m_rainAnimTime * 9.0);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    auto warn = [&](bool isLeft) {
        const int edgeX = isLeft ? 0 : w;
        QLinearGradient edge(edgeX, 0, isLeft ? 70 : w - 70, 0);
        edge.setColorAt(0.0, QColor(255, 170, 20, qRound(110 * pulse)));
        edge.setColorAt(1.0, QColor(255, 170, 20, 0));
        p.fillRect(isLeft ? QRect(0, 60, 70, 400) : QRect(w - 70, 60, 70, 400), edge);
        // the triangle sits in the mirror glass, near the car-side corner
        const QPointF c(isLeft ? 148.0 : w - 148.0, 346.0);
        QPolygonF tri;
        tri << QPointF(c.x(), c.y() - 13) << QPointF(c.x() + 13, c.y() + 10) << QPointF(c.x() - 13, c.y() + 10);
        drawGlow(p, c, QColor(255, 170, 20), 26, 0.9 * pulse, false);
        p.setBrush(QColor(255, 176, 24, qRound(240 * pulse)));
        p.setPen(QPen(QColor(60, 30, 0), 1.2));
        p.drawPolygon(tri);
        p.setPen(QColor(40, 20, 0));
        p.setFont(QFont("Arial", 9, QFont::Black));
        p.drawText(QRectF(c.x() - 8, c.y() - 4, 16, 16), Qt::AlignCenter, "!");
    };
    if (left) {
        warn(true);
    }
    if (right) {
        warn(false);
    }
    p.restore();
}

// The projected road surface at `depth` units ahead of the race-flow camera: the centre line x, the surface y and the road
// width on screen, from the segments renderRoad just projected. False when the depth is beyond what was drawn.
bool RasterRenderer::roadAtDepth(const PlayerCar& player, qreal segLen, qreal depth, qreal& screenX, qreal& screenY, qreal& screenW) const {
    if (m_forwardSegments.isEmpty() || segLen <= 0.0) {
        return false;
    }
    const qreal camZ = player.worldZ + m_rig.zOffset;
    const qreal sub = camZ - std::floor(camZ / segLen) * segLen;
    const qreal segPos = (sub + depth) / segLen;
    const int idx = static_cast<int>(std::floor(segPos));
    if (idx < 0 || idx >= m_forwardSegments.size() - 1) {
        return false;
    }
    const qreal f = qBound(0.0, segPos - idx, 1.0);
    const RoadSegment& s = m_forwardSegments[idx];
    screenX = s.p1.screenX + (s.p2.screenX - s.p1.screenX) * f;
    screenY = s.p1.screenY + (s.p2.screenY - s.p1.screenY) * f;
    screenW = s.p1.screenW + (s.p2.screenW - s.p1.screenW) * f;
    return true;
}

void RasterRenderer::renderThirdPersonPlayerCar(QPainter& p, const GameEngine& engine, int w, int h) {
    APEX_PROFILE(Cars);
    const PlayerCar& player = engine.getRenderPlayer();
    renderRainSpray(p, engine, w, h);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Dynamic chase-camera suspension, cornering sway & body roll
    int vibX = (player.vibration > 0) ? (fxRng().generate() % 3 - 1) : 0;
    int vibY = (player.vibration > 0) ? (fxRng().generate() % 3 - 1) : 0;
    qreal bumpUpwardPx = qBound(-4.5, player.verticalOffset, 14.0); // Subtle upward bump/crest hop
    qreal groundContactY = h - 34.0 + player.pitchG * 20.0;
    // -1..1: how far the nose is turned out of what this speed allows (plan K8, K9)
    const qreal yawNorm = player.heading / tuning::steerBySpeed(player.speed, tuning::kYawSlowRad, tuning::kYawFastRad);
    qreal carCenterX = w * 0.5 + yawNorm * 45.0 - player.rollG * 28.0 + vibX;
    // In the air the car rises a little on screen (the camera rises with it too), so a jump reads clearly in the chase view.
    qreal carBottomY = groundContactY - bumpUpwardPx + vibY - qBound(0.0, player.airHeight * 0.06, 28.0);
    // Race-flow camera (plan G6): the car stays on the road the camera sees. Its ground point is the road surface at its
    // distance from the camera, clamped to the bottom edge (a car close to the camera sits there, as in the chase view),
    // and it is drawn at the size a car that far away would be (760 / distance: 1.0 at 760 units, 0.42 at 1800).
    const bool rigged = m_rig.active;
    qreal rigScale = 1.0;
    if (rigged) {
        const qreal depth = qMax(1.0, -m_rig.zOffset);
        rigScale = qBound(0.3, 760.0 / depth, 1.0);
        qreal roadX = 0.0, roadY = 0.0, roadW = 0.0;
        if (roadAtDepth(player, engine.getTrack().getInfo().segmentLength, depth, roadX, roadY, roadW)) {
            carCenterX = roadX + player.x * roadW + (carCenterX - w * 0.5) * rigScale;
            carBottomY = qMin(roadY, h - 36.0) - (bumpUpwardPx + qBound(0.0, player.airHeight * 0.06, 28.0)) * rigScale;
        } else {
            carCenterX = w * 0.5 + (carCenterX - w * 0.5) * rigScale;
            carBottomY = (h - 36.0) - (bumpUpwardPx + qBound(0.0, player.airHeight * 0.06, 28.0)) * rigScale;
        }
    }
    qreal bodyRollDeg = player.steerAngle * 4.2 + player.rollG * 8.0;
    qreal yawShift = yawNorm * 14.0; // Subtle 3D cornering perspective shift

    const qreal W = 316.0;

    // 1. Skid marks, drawn only while the tires grip the road.
    if ((player.isHandbraking || (player.isBraking && player.speed > 110.0) || player.crashTimer > 1.5) && bumpUpwardPx < 4.5) {
        p.setPen(QPen(QColor(10, 12, 16, 155), 14, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(carCenterX - W * 0.36 - yawShift * 0.8, groundContactY - 4),
                   QPointF(carCenterX - W * 0.38 - yawShift * 2.2, h + 15));
        p.drawLine(QPointF(carCenterX + W * 0.36 - yawShift * 0.8, groundContactY - 4),
                   QPointF(carCenterX + W * 0.38 - yawShift * 2.2, h + 15));
    }

    // 1b. Drift tyre smoke (plan G7): puffs rise and spread from both rear wheels, thicker the deeper the slide, and
    // they trail to the side the car is sliding away from. Not drawn with reduced motion.
    {
        const qreal smokeA = juice::driftSmokeAlpha(player.slipAngle, player.speed, feel().juice);
        if (smokeA > 0.02 && !m_hud.reducedMotion && bumpUpwardPx < 4.5) {
            const int puffs = 8;
            const qreal trail = player.slipAngle > 0 ? -1.0 : 1.0; // smoke is left behind on the outside of the slide
            p.save();
            p.setPen(Qt::NoPen);
            for (int side = -1; side <= 1; side += 2) {
                for (int k = 0; k < puffs; ++k) {
                    const qreal ph = std::fmod(m_rainAnimTime * 1.9 + k / qreal(puffs) + (side > 0 ? 0.37 : 0.0), 1.0);
                    const qreal radius = (7.0 + ph * 34.0) * (rigged ? rigScale : 1.0);
                    const qreal px = carCenterX + side * W * 0.34 * (rigged ? rigScale : 1.0) + trail * ph * 46.0 - yawShift * ph * 2.0;
                    const qreal py = groundContactY - 6.0 - ph * 30.0;
                    const qreal a = smokeA * (1.0 - ph) * (0.55 + 0.45 * std::sin(k * 1.7));
                    p.setBrush(QColor(214, 218, 226, qBound(0, qRound(a * 255.0), 255)));
                    p.drawEllipse(QPointF(px, py), radius, radius * 0.72);
                }
            }
            p.restore();
        }
    }

    // Nitro: a blue exhaust glow behind the car while it burns.
    if (player.nitroActive && !m_hud.reducedMotion) {
        const qreal gs = rigged ? rigScale : 1.0;
        for (int side = -1; side <= 1; side += 2) {
            drawGlow(p, QPointF(carCenterX + side * W * 0.22 * gs, carBottomY - 26.0 * gs), QColor(70, 160, 255), qRound(52 * gs), 0.9);
        }
    }

    p.translate(carCenterX, carBottomY);
    if (rigged) {
        p.scale(rigScale, rigScale);
    }
    if (!rigged && !m_hud.reducedMotion) {
        // Seen from behind, a turned car leans its far end (the upper part of the picture) toward where the nose points.
        p.shear(-qBound(-0.35, (player.heading + 0.35 * player.slipAngle) * 1.6, 0.35), 0.0);
    }

    // Deep multi-layer ground contact AO shadow stays anchored on the road surface (+bumpUpwardPx below car)
    {
        // In the air the body rises on screen (airLift, above), but the contact shadow stays on the road: it is moved back
        // down by airLift, and shrinks (scale 1 -> 0.6) and fades (alpha * (1 - airHeight/450)) as the car gets higher.
        const qreal airLift = qBound(0.0, player.airHeight * 0.06, 28.0);
        const qreal airF = qBound(0.0, player.airHeight / 450.0, 1.0);
        qreal shadowDropY = qMax(0.0, bumpUpwardPx * 0.92) + airLift;
        qreal shadowScale = qBound(0.84, 1.0 - bumpUpwardPx * 0.008, 1.04) * (1.0 - 0.4 * airF);
        int shadowAlpha = qRound(qBound(140, 235 - qRound(bumpUpwardPx * 5.0), 240) * (1.0 - airF));
        QRadialGradient aoGrad(0, -6 + shadowDropY, W * 0.54 * shadowScale);
        aoGrad.setColorAt(0.0, QColor(4, 6, 10, shadowAlpha));
        aoGrad.setColorAt(0.68, QColor(6, 8, 12, qRound(shadowAlpha * 0.68)));
        aoGrad.setColorAt(1.0, QColor(6, 8, 12, 0));
        p.setBrush(aoGrad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0, -4 + shadowDropY), W * 0.56 * shadowScale, 24 * shadowScale);

        // Dual crimson tail-light / brake-light reflection pools on the tarmac behind the car
        QColor tailPoolCol = player.isBraking ? QColor(255, 30, 35, 165) : QColor(235, 25, 35, 95);
        qreal poolRx = player.isBraking ? 78.0 : 54.0;
        qreal poolRy = player.isBraking ? 22.0 : 14.0;
        for (int side = -1; side <= 1; side += 2) {
            QPointF pc(side * W * 0.31, 6);
            QRadialGradient pg(pc, poolRx);
            pg.setColorAt(0.0, tailPoolCol);
            QColor mid = tailPoolCol;
            mid.setAlpha(tailPoolCol.alpha() / 3);
            pg.setColorAt(0.55, mid);
            pg.setColorAt(1.0, QColor(0, 0, 0, 0));
            p.setBrush(pg);
            p.drawEllipse(pc, poolRx, poolRy);
        }
    }

    // 2. Rear tires, with tread grooves that spin.
    {
        qreal tireW = 54.0;
        qreal tireH = 48.0;
        qreal leftTireX = -W * 0.45;
        qreal rightTireX = W * 0.45 - tireW;
        qreal tireY = -tireH + 2;

        auto drawRearTire = [&](qreal tx, bool isLeftTire) {
            // 3D Cylindrical Tire Barrel Shading (Gouraud crown + Phong rubber sheen)
            QLinearGradient tGrad(tx, tireY, tx + tireW, tireY);
            tGrad.setColorAt(0.0, QColor(8, 10, 14));
            tGrad.setColorAt(0.28, QColor(36, 40, 50));
            tGrad.setColorAt(0.52, QColor(52, 58, 72)); // 3D cylindrical Phong rubber highlight
            tGrad.setColorAt(0.76, QColor(26, 30, 38));
            tGrad.setColorAt(1.0, QColor(8, 10, 14));
            p.setBrush(tGrad);
            p.setPen(QPen(QColor(6, 8, 12), 1.5));
            p.drawRoundedRect(QRectF(tx, tireY, tireW, tireH), 9, 9);

            // 3D Outer Sidewall Shoulder Bevel & Foreshortened Deep-Dish Alloy Rim Lip during Cornering
            qreal outerEdgeX = isLeftTire ? (tx + 4.0) : (tx + tireW - 10.0);
            QLinearGradient rimLipGrad(outerEdgeX, tireY + 5, outerEdgeX, tireY + tireH - 5);
            rimLipGrad.setColorAt(0.0, QColor(195, 208, 228, 200));
            rimLipGrad.setColorAt(0.5, QColor(75, 84, 100, 180));
            rimLipGrad.setColorAt(1.0, QColor(175, 190, 210, 190));
            p.setBrush(rimLipGrad);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(outerEdgeX, tireY + 6, 5.5, tireH - 12), 2.5, 2.5);

            // Animated spinning 3D tread sipes + specular groove edge
            int treadOffset = (int)(player.distanceTraveled * 2400.0) % 10;
            for (int ty = (int)tireY + 6 + treadOffset; ty < (int)(tireY + tireH - 4); ty += 10) {
                p.setPen(QPen(QColor(14, 16, 22, 220), 2.0));
                p.drawLine(QPointF(tx + 7, ty), QPointF(tx + tireW - 7, ty));
                p.setPen(QPen(QColor(78, 86, 104, 145), 1.0));
                p.drawLine(QPointF(tx + 9, ty + 1.5), QPointF(tx + tireW - 9, ty + 1.5));
            }
        };
        drawRearTire(leftTireX, true);
        drawRearTire(rightTireX, false);
    }

    // Suspension travel and roll move the sprung body over bumps.
    p.translate(0.0, -bumpUpwardPx * 0.28);
    p.rotate(bodyRollDeg);

    int carModel = player.selectedCar;

    // 2b. Underglow Lighting (Special JDM feature on DRIFT SPEC-R)
    if (carModel == 2) {
        QRadialGradient underglow(0, 0, W * 0.48);
        underglow.setColorAt(0.0, QColor(0, 240, 255, 175));
        underglow.setColorAt(0.5, QColor(0, 200, 255, 75));
        underglow.setColorAt(1.0, QColor(0, 180, 255, 0));
        p.setBrush(underglow);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0, 4), W * 0.46, 22);
    }

    // 3 to 7. The car's body, rear fascia and wing. Drawn by a lambda so that, in a livery (plan D13), the same drawing
    // goes into a buffer first and the body paint is recoloured there with RasterAssets::recolourBody.
    auto drawBody = [&](QPainter& p) {
    // 3. Diffuser and exhausts, which differ per car model.
    {
        bool spitFlames = player.nitroActive || (player.isAccelerating && (player.rpm > 5800.0 || player.boostBar > 0.35));

        if (carModel == 1) {
            // VORTEX V12: Double-Deck Le Mans Diffuser + Center Triple-Jet Exhaust Cluster
            QPolygonF diffuser;
            diffuser << QPointF(-W * 0.38, -38) << QPointF(W * 0.38, -38)
                     << QPointF(W * 0.34, -10) << QPointF(-W * 0.34, -10);
            p.setBrush(QColor(18, 20, 24));
            p.setPen(QPen(QColor(215, 38, 48), 1.5));
            p.drawPolygon(diffuser);
            // 6 Aerodynamic Red Strakes
            p.setPen(QPen(QColor(215, 38, 48), 2.0));
            for (int s = -3; s <= 3; ++s) {
                if (s == 0) {
                    continue;
                }
                p.drawLine(QPointF(s * 22.0, -36), QPointF(s * 20.0, -10));
            }

            // High-Mounted Center Triple-Jet Cluster (/\ configuration)
            QPointF triTips[3] = {QPointF(0.0, -48.0), QPointF(-16.0, -34.0), QPointF(16.0, -34.0)};
            for (int t = 0; t < 3; ++t) {
                p.setBrush(QColor(160, 165, 175));
                p.setPen(QPen(QColor(240, 245, 255), 1.5));
                p.drawEllipse(triTips[t], 8.5, 8.0);
                p.setBrush(spitFlames ? QColor(255, 220, 100) : QColor(14, 16, 20));
                p.setPen(Qt::NoPen);
                p.drawEllipse(triTips[t], 6.0, 5.5);
                if (spitFlames) {
                    qreal flicker = 0.75 + (fxRng().generateDouble() * 0.55);
                    QRadialGradient flameGrad(triTips[t].x(), triTips[t].y() + 6, 22.0 * flicker);
                    flameGrad.setColorAt(0.0, QColor(255, 255, 255, 245));
                    flameGrad.setColorAt(0.35, QColor(0, 230, 255, 220));
                    flameGrad.setColorAt(0.70, QColor(255, 80, 20, 160));
                    flameGrad.setColorAt(1.0, QColor(255, 30, 10, 0));
                    p.setBrush(flameGrad);
                    p.drawEllipse(QPointF(triTips[t].x(), triTips[t].y() + 6), 13.0 * flicker, 20.0 * flicker);
                }
            }
        } else if (carModel == 2) {
            // DRIFT SPEC-R: Angled Dual JDM Blast Pipes on Left Rear Bumper
            QPolygonF diffuser;
            diffuser << QPointF(-W * 0.35, -34) << QPointF(W * 0.35, -34)
                     << QPointF(W * 0.31, -12) << QPointF(-W * 0.31, -12);
            p.setBrush(QColor(16, 18, 22));
            p.setPen(QPen(QColor(235, 168, 38), 1.5));
            p.drawPolygon(diffuser);

            // Dual Jumbo Slash-Cut Blast Pipes angled out to the left
            QPointF blastTips[2] = {QPointF(-94.0, -22.0), QPointF(-72.0, -22.0)};
            for (int b = 0; b < 2; ++b) {
                p.setBrush(QColor(175, 160, 130));
                p.setPen(QPen(QColor(245, 215, 150), 1.8));
                p.drawEllipse(blastTips[b], 11.0, 9.0);
                p.setBrush(spitFlames ? QColor(255, 140, 20) : QColor(12, 14, 18));
                p.setPen(Qt::NoPen);
                p.drawEllipse(blastTips[b], 8.0, 6.5);
                if (spitFlames) {
                    qreal flicker = 0.8 + (fxRng().generateDouble() * 0.5);
                    QRadialGradient flameGrad(blastTips[b].x() - 4, blastTips[b].y() + 8, 24.0 * flicker);
                    flameGrad.setColorAt(0.0, QColor(255, 240, 180, 240));
                    flameGrad.setColorAt(0.40, QColor(255, 120, 20, 210));
                    flameGrad.setColorAt(0.80, QColor(220, 40, 10, 140));
                    flameGrad.setColorAt(1.0, QColor(180, 20, 0, 0));
                    p.setBrush(flameGrad);
                    p.drawEllipse(QPointF(blastTips[b].x() - 5, blastTips[b].y() + 7), 16.0 * flicker, 22.0 * flicker);
                }
            }
        } else if (carModel == 3) {
            // TITAN ENFORCER: Reinforced Armored Steel Bash Bumper + Dual Heavy Rectangular Exhausts
            QRectF bashBar(-W * 0.44, -28, W * 0.88, 12);
            p.setBrush(QColor(28, 32, 36));
            p.setPen(QPen(QColor(85, 95, 105), 2.0));
            p.drawRoundedRect(bashBar, 3, 3);

            // Dual Heavy-Bore Rectangular Black Chrome Exhausts
            QRectF rectExLeft(-106, -26, 24, 11);
            QRectF rectExRight(82, -26, 24, 11);
            QRectF rectEx[2] = {rectExLeft, rectExRight};
            for (int r = 0; r < 2; ++r) {
                p.setBrush(QColor(60, 65, 72));
                p.setPen(QPen(QColor(135, 145, 155), 1.5));
                p.drawRoundedRect(rectEx[r], 2, 2);
                p.setBrush(spitFlames ? QColor(255, 130, 30) : QColor(10, 12, 14));
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(rectEx[r].adjusted(3, 2, -3, -2), 1, 1);
                if (spitFlames) {
                    qreal flicker = 0.8 + (fxRng().generateDouble() * 0.5);
                    QRadialGradient flameGrad(rectEx[r].center().x(), rectEx[r].center().y() + 8, 22.0 * flicker);
                    flameGrad.setColorAt(0.0, QColor(255, 220, 150, 240));
                    flameGrad.setColorAt(0.50, QColor(255, 80, 20, 180));
                    flameGrad.setColorAt(1.0, QColor(200, 20, 10, 0));
                    p.setBrush(flameGrad);
                    p.drawEllipse(rectEx[r].center() + QPointF(0, 6), 14.0 * flicker, 18.0 * flicker);
                }
            }
        } else {
            // APEX GT-R: Carbon Venturi Diffuser + Quad Titanium Exhaust Tips + F1 Strobe
            QPolygonF diffuser;
            diffuser << QPointF(-W * 0.34, -36) << QPointF(W * 0.34, -36)
                     << QPointF(W * 0.31, -12) << QPointF(-W * 0.31, -12);
            p.setBrush(QColor(22, 25, 30));
            p.setPen(QPen(QColor(68, 74, 84), 1.5));
            p.drawPolygon(diffuser);
            // 4 Vertical aerodynamic Venturi strakes
            p.setPen(QPen(QColor(185, 165, 120, 175), 2.0));
            for (int fin = -2; fin <= 2; ++fin) {
                if (fin == 0) {
                    continue;
                }
                qreal fx = fin * 30.0;
                p.drawLine(QPointF(fx, -34), QPointF(fx, -11));
            }

            // Quad Brushed Titanium Exhaust Tips
            qreal exCenters[4] = {-88.0, -70.0, 70.0, 88.0};
            for (int e = 0; e < 4; ++e) {
                QPointF ep(exCenters[e], -22.0);
                p.setBrush(QColor(155, 150, 140));
                p.setPen(QPen(QColor(215, 205, 185), 1.5));
                p.drawEllipse(ep, 7.5, 6.5);
                p.setBrush(spitFlames ? QColor(255, 150, 40) : QColor(16, 18, 22));
                p.setPen(Qt::NoPen);
                p.drawEllipse(ep, 5.2, 4.5);
                if (spitFlames) {
                    qreal flicker = 0.75 + (fxRng().generateDouble() * 0.55);
                    QRadialGradient flameGrad(ep.x(), ep.y() + 6, 18.0 * flicker);
                    flameGrad.setColorAt(0.0, QColor(220, 245, 255, 240));
                    flameGrad.setColorAt(0.35, QColor(60, 165, 255, 200));
                    flameGrad.setColorAt(0.70, QColor(255, 120, 20, 140));
                    flameGrad.setColorAt(1.0, QColor(255, 40, 10, 0));
                    p.setBrush(flameGrad);
                    p.drawEllipse(QPointF(ep.x(), ep.y() + 5), 11.0 * flicker, 16.0 * flicker);
                }
            }

            // Central F1 Rain Light in Diffuser
            QRectF f1Light(-10, -28, 20, 9);
            p.setBrush(player.isBraking ? QColor(255, 40, 40) : QColor(140, 18, 22));
            p.setPen(QPen(QColor(55, 60, 70), 1));
            p.drawRoundedRect(f1Light, 2, 2);
        }
    }

    // 4. Rear haunches and lower bumper.
    {
        QPainterPath lowerBody;
        if (carModel == 1) { // VORTEX V12 (low wedge body)
            lowerBody.moveTo(-W * 0.50, -32);
            lowerBody.cubicTo(-W * 0.52, -58, -W * 0.46, -82, -W * 0.36 + yawShift * 0.25, -88);
            lowerBody.lineTo(W * 0.36 + yawShift * 0.25, -88);
            lowerBody.cubicTo(W * 0.46, -82, W * 0.52, -58, W * 0.50, -32);
            lowerBody.lineTo(W * 0.38, -32);
            lowerBody.lineTo(W * 0.34, -22);
            lowerBody.lineTo(-W * 0.34, -22);
            lowerBody.lineTo(-W * 0.38, -32);
            lowerBody.closeSubpath();
        } else if (carModel == 2) { // DRIFT SPEC-R (Aggressive JDM Bolt-On Overfenders)
            lowerBody.moveTo(-W * 0.52, -30);
            lowerBody.cubicTo(-W * 0.54, -64, -W * 0.49, -88, -W * 0.39 + yawShift * 0.25, -96);
            lowerBody.lineTo(W * 0.39 + yawShift * 0.25, -96);
            lowerBody.cubicTo(W * 0.49, -88, W * 0.54, -64, W * 0.52, -30);
            lowerBody.lineTo(W * 0.35, -30);
            lowerBody.lineTo(W * 0.32, -22);
            lowerBody.lineTo(-W * 0.32, -22);
            lowerBody.lineTo(-W * 0.35, -30);
            lowerBody.closeSubpath();
        } else if (carModel == 3) { // TITAN ENFORCER (Heavy Muscular Boxy Interceptor Shoulders)
            lowerBody.moveTo(-W * 0.49, -32);
            lowerBody.lineTo(-W * 0.49, -70);
            lowerBody.lineTo(-W * 0.41 + yawShift * 0.25, -98);
            lowerBody.lineTo(W * 0.41 + yawShift * 0.25, -98);
            lowerBody.lineTo(W * 0.49, -70);
            lowerBody.lineTo(W * 0.49, -32);
            lowerBody.lineTo(W * 0.36, -32);
            lowerBody.lineTo(W * 0.34, -24);
            lowerBody.lineTo(-W * 0.34, -24);
            lowerBody.lineTo(-W * 0.36, -32);
            lowerBody.closeSubpath();
        } else { // APEX GT-R (Sculpted Twin-Turbo Coupe)
            lowerBody.moveTo(-W * 0.48, -32);
            lowerBody.cubicTo(-W * 0.51, -62, -W * 0.47, -86, -W * 0.38 + yawShift * 0.25, -94);
            lowerBody.lineTo(W * 0.38 + yawShift * 0.25, -94);
            lowerBody.cubicTo(W * 0.47, -86, W * 0.51, -62, W * 0.48, -32);
            lowerBody.lineTo(W * 0.35, -32);
            lowerBody.lineTo(W * 0.32, -24);
            lowerBody.lineTo(-W * 0.32, -24);
            lowerBody.lineTo(-W * 0.35, -32);
            lowerBody.closeSubpath();
        }

        // 4a. True 3D Foreshortened Receding Left & Right Side Door Flanks & NACA Air Intakes
        // Gives the car unmistakable 3D depth from front fenders back to the wide rear haunches
        {
            QColor flankLight, flankDark;
            if (carModel == 1) {
                flankLight = QColor(235, 48, 58);
                flankDark = QColor(58, 8, 14);
            } else if (carModel == 2) {
                flankLight = QColor(245, 182, 48);
                flankDark = QColor(62, 38, 8);
            } else if (carModel == 3) {
                flankLight = QColor(58, 148, 106);
                flankDark = QColor(14, 34, 24);
            } else {
                flankLight = QColor(118, 130, 148);
                flankDark = QColor(24, 28, 36);
            }

            for (int side = -1; side <= 1; side += 2) {
                QPolygonF sideFlank;
                qreal rearOutX = side * W * 0.49;
                qreal rearTopX = side * W * 0.38 + yawShift * 0.25;
                qreal frontOutX = side * W * 0.36 + yawShift * 0.65;
                qreal frontTopX = side * W * 0.29 + yawShift * 0.60;
                sideFlank << QPointF(rearOutX, -42)
                          << QPointF(frontOutX, -76)
                          << QPointF(frontTopX, -104)
                          << QPointF(rearTopX, -92);
                QLinearGradient fGrad(frontTopX, -104, rearOutX, -42);
                qreal sideNdotL = qBound(0.45, 0.90 - side * (player.steerAngle * 0.42 + player.rollG * 0.45), 1.35);
                fGrad.setColorAt(0.0, flankLight.lighter(qRound(105 * sideNdotL)));
                fGrad.setColorAt(0.55, flankLight.darker(115));
                fGrad.setColorAt(1.0, flankDark);
                p.setBrush(fGrad);
                p.setPen(QPen(flankLight.lighter(135), 1.1));
                p.drawPolygon(sideFlank);

                // 3D Recessed NACA Side Air Intake Duct behind the doors
                QPolygonF nacaDuct;
                nacaDuct << QPointF(side * W * 0.41 + yawShift * 0.30, -68)
                         << QPointF(side * W * 0.35 + yawShift * 0.45, -86)
                         << QPointF(side * W * 0.32 + yawShift * 0.42, -88)
                         << QPointF(side * W * 0.37 + yawShift * 0.28, -66);
                p.setBrush(QColor(10, 12, 16, 230));
                p.setPen(QPen(flankLight.lighter(150), 1.0));
                p.drawPolygon(nacaDuct);
            }
        }

        // Dynamic 3D Gouraud + Horizon-Band Metallic Shader on Widebody Rear Haunches
        qreal lightShiftX = -yawShift * 1.8 - bodyRollDeg * 3.5;
        qreal pitchLightBoost = qBound(0.85, 1.0 - player.pitchG * 0.45, 1.25);
        QLinearGradient bodyGrad(lightShiftX, -98, -lightShiftX * 0.5, -22);
        if (player.selectedCar == 1) { // VORTEX V12 (Rosso Corsa Crimson)
            bodyGrad.setColorAt(0.0, QColor(255, 88, 96).lighter(qRound(100 * pitchLightBoost)));
            bodyGrad.setColorAt(0.18, QColor(235, 38, 48));
            bodyGrad.setColorAt(0.34, QColor(68, 8, 14));   // 3D Automotive Dark Horizon Reflection Band
            bodyGrad.setColorAt(0.48, QColor(215, 32, 42)); // Lower bumper secondary sky bounce
            bodyGrad.setColorAt(0.76, QColor(115, 14, 22));
            bodyGrad.setColorAt(1.0, QColor(28, 4, 8));
        } else if (player.selectedCar == 2) { // DRIFT SPEC-R (Solar Amber-Gold)
            bodyGrad.setColorAt(0.0, QColor(255, 222, 98).lighter(qRound(100 * pitchLightBoost)));
            bodyGrad.setColorAt(0.18, QColor(232, 162, 32));
            bodyGrad.setColorAt(0.34, QColor(74, 44, 6)); // 3D Automotive Dark Horizon Reflection Band
            bodyGrad.setColorAt(0.48, QColor(212, 142, 26));
            bodyGrad.setColorAt(0.76, QColor(118, 74, 12));
            bodyGrad.setColorAt(1.0, QColor(34, 20, 4));
        } else if (player.selectedCar == 3) { // TITAN ENFORCER (Tactical Emerald-Obsidian)
            bodyGrad.setColorAt(0.0, QColor(92, 202, 148).lighter(qRound(100 * pitchLightBoost)));
            bodyGrad.setColorAt(0.18, QColor(52, 142, 102));
            bodyGrad.setColorAt(0.34, QColor(14, 38, 28)); // 3D Automotive Dark Horizon Reflection Band
            bodyGrad.setColorAt(0.48, QColor(44, 118, 84));
            bodyGrad.setColorAt(0.76, QColor(20, 58, 42));
            bodyGrad.setColorAt(1.0, QColor(8, 20, 14));
        } else { // APEX GT-R (Liquid Gunmetal Metallic)
            bodyGrad.setColorAt(0.0, QColor(172, 186, 208).lighter(qRound(100 * pitchLightBoost)));
            bodyGrad.setColorAt(0.18, QColor(104, 116, 134));
            bodyGrad.setColorAt(0.34, QColor(24, 28, 36)); // 3D Automotive Dark Horizon Reflection Band
            bodyGrad.setColorAt(0.48, QColor(86, 96, 114));
            bodyGrad.setColorAt(0.76, QColor(38, 44, 54));
            bodyGrad.setColorAt(1.0, QColor(14, 16, 22));
        }
        p.setBrush(bodyGrad);
        p.setPen(QPen(QColor(155, 168, 188), 1.6));
        p.drawPath(lowerBody);

        // Real-Time 3D Multi-Lobe Blinn-Phong Specular Clear-Coat on Left & Right Widebody Rear Haunches
        // Evaluates primary (N . H)^64 white-hot core + secondary (N . H)^16 metallic sheen + Fresnel rim
        p.save();
        p.setClipPath(lowerBody);
        p.setPen(Qt::NoPen);
        TimeOfDay carTod = engine.getTimeOfDay();
        QColor specTone = (carTod == TIME_SUNSET) ? QColor(255, 220, 168, 195) : (carTod == TIME_NIGHT ? QColor(175, 230, 255, 175) : QColor(255, 255, 255, 210));
        for (int side = -1; side <= 1; side += 2) {
            qreal sideNdotH = qBound(0.40, 0.88 - side * (player.steerAngle * 0.45 + player.rollG * 0.55), 1.30);
            int lobeAlpha = qBound(40, qRound(specTone.alpha() * sideNdotH), 245);
            QPointF haunchSpecCenter(side * W * 0.38 + yawShift * 0.18 - bodyRollDeg * 1.4, -77.0);

            // Broad anisotropic metallic sheen lobe (N . H)^16
            QRadialGradient broadPhong(haunchSpecCenter, 58.0);
            broadPhong.setColorAt(0.0, QColor(specTone.red(), specTone.green(), specTone.blue(), lobeAlpha));
            broadPhong.setColorAt(0.42, QColor(specTone.red(), specTone.green(), specTone.blue(), lobeAlpha / 2));
            broadPhong.setColorAt(1.0, QColor(255, 255, 255, 0));
            p.setBrush(broadPhong);
            p.drawEllipse(haunchSpecCenter, 58.0, 22.0);

            // Tight mirror clear-coat hotspot (N . H)^64
            QPointF corePt = haunchSpecCenter + QPointF(-side * 6.0, -3.0);
            QRadialGradient corePhong(corePt, 24.0);
            corePhong.setColorAt(0.0, QColor(255, 255, 255, qMin(255, lobeAlpha + 30)));
            corePhong.setColorAt(0.5, QColor(specTone.red(), specTone.green(), specTone.blue(), lobeAlpha / 2));
            corePhong.setColorAt(1.0, QColor(255, 255, 255, 0));
            p.setBrush(corePhong);
            p.drawEllipse(corePt, 24.0, 9.5);
        }
        // Horizontal Phong beltline horizon crease reflection
        QLinearGradient creasePhong(-W * 0.47, -87, W * 0.47, -87);
        creasePhong.setColorAt(0.0, QColor(255, 255, 255, 0));
        creasePhong.setColorAt(0.18, QColor(255, 255, 255, 185));
        creasePhong.setColorAt(0.50, QColor(specTone.red(), specTone.green(), specTone.blue(), 85));
        creasePhong.setColorAt(0.82, QColor(255, 255, 255, 185));
        creasePhong.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.fillRect(QRectF(-W * 0.47, -90, W * 0.94, 5.5), creasePhong);
        p.restore();

        // Muscular 3D wheel-arch fender flare Fresnel sky-reflection highlights
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(235, 245, 255, 215), 2.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(-W * 0.47, -75), QPointF(-W * 0.34, -89));
        p.drawLine(QPointF(W * 0.47, -75), QPointF(W * 0.34, -89));
    }

    // 5. Fastback cabin, C-pillars and exterior mirrors.
    {
        // Left & Right aerodynamic exterior wing mirrors with 3D stalk & Phong specular cap
        for (int side = -1; side <= 1; side += 2) {
            qreal mx = (side < 0) ? (-W * 0.42 + yawShift * 0.35) : (W * 0.42 - 25 + yawShift * 0.35);
            QRectF mirRect(mx, -114, 25, 11);
            QLinearGradient mGrad(mirRect.topLeft(), mirRect.bottomLeft());
            mGrad.setColorAt(0.0, QColor(145, 158, 178));
            mGrad.setColorAt(0.45, QColor(42, 48, 58));
            mGrad.setColorAt(1.0, QColor(18, 20, 26));
            p.setBrush(mGrad);
            p.setPen(QPen(QColor(210, 222, 240), 1.2));
            p.drawRoundedRect(mirRect, 4, 4);
        }

        QPainterPath cabinPath;
        cabinPath.moveTo(-W * 0.36 + yawShift * 0.25, -92);
        cabinPath.cubicTo(-W * 0.31 + yawShift * 0.45, -124, -W * 0.23 + yawShift * 0.55, -138, -W * 0.16 + yawShift * 0.6, -140);
        cabinPath.lineTo(W * 0.16 + yawShift * 0.6, -140);
        cabinPath.cubicTo(W * 0.23 + yawShift * 0.55, -138, W * 0.31 + yawShift * 0.45, -124, W * 0.36 + yawShift * 0.25, -92);
        cabinPath.closeSubpath();

        qreal roofLightShiftX = -yawShift * 1.4 - bodyRollDeg * 3.0;
        QLinearGradient roofGrad(roofLightShiftX, -140, -roofLightShiftX * 0.4, -92);
        if (carModel == 1) { // VORTEX V12
            roofGrad.setColorAt(0.0, QColor(250, 68, 78));
            roofGrad.setColorAt(0.42, QColor(165, 22, 32));
            roofGrad.setColorAt(1.0, QColor(36, 8, 12));
        } else if (carModel == 2) { // DRIFT SPEC-R Carbon Roof
            roofGrad.setColorAt(0.0, QColor(95, 104, 118));
            roofGrad.setColorAt(0.42, QColor(32, 36, 44));
            roofGrad.setColorAt(1.0, QColor(12, 14, 16));
        } else if (carModel == 3) { // TITAN ENFORCER
            roofGrad.setColorAt(0.0, QColor(88, 152, 118));
            roofGrad.setColorAt(0.42, QColor(34, 68, 52));
            roofGrad.setColorAt(1.0, QColor(14, 26, 20));
        } else { // APEX GT-R
            roofGrad.setColorAt(0.0, QColor(162, 176, 198));
            roofGrad.setColorAt(0.42, QColor(68, 78, 92));
            roofGrad.setColorAt(1.0, QColor(24, 28, 36));
        }
        p.setBrush(roofGrad);
        p.setPen(QPen(QColor(175, 188, 208), 1.6));
        p.drawPath(cabinPath);

        // 3D Sculpted Flying-Buttress C-Pillar Sail Panels & Raised Central Power Dome
        {
            p.save();
            p.setClipPath(cabinPath);
            p.setPen(Qt::NoPen);

            // Raised 3D Central Roof / Engine Spine Dome
            QPolygonF powerDome;
            powerDome << QPointF(-18 + yawShift * 0.58, -140)
                      << QPointF(18 + yawShift * 0.58, -140)
                      << QPointF(26 + yawShift * 0.28, -92)
                      << QPointF(-26 + yawShift * 0.28, -92);
            QLinearGradient domeGrad(-24 + yawShift * 0.4, -120, 24 + yawShift * 0.4, -120);
            domeGrad.setColorAt(0.0, QColor(0, 0, 0, 75));
            domeGrad.setColorAt(0.35, QColor(255, 255, 255, 65));
            domeGrad.setColorAt(0.55, QColor(255, 255, 255, 95));
            domeGrad.setColorAt(1.0, QColor(0, 0, 0, 85));
            p.setBrush(domeGrad);
            p.drawPolygon(powerDome);

            // Dual-Lobe 3D Phong Specular Crown Hotspot on Fastback Roof Dome
            QPointF roofSpecPt(yawShift * 0.52 - bodyRollDeg * 2.2, -133.0);
            QRadialGradient roofPhong(roofSpecPt, 62.0);
            roofPhong.setColorAt(0.0, QColor(255, 255, 255, 210));
            roofPhong.setColorAt(0.38, QColor(225, 240, 255, 95));
            roofPhong.setColorAt(1.0, QColor(255, 255, 255, 0));
            p.setBrush(roofPhong);
            p.drawEllipse(roofSpecPt, 62.0, 16.0);
            p.restore();

            // Left & Right 3D Flying-Buttress C-Pillar Specular Bevel Ribs
            p.setPen(QPen(QColor(240, 248, 255, 195), 2.2, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(-W * 0.16 + yawShift * 0.58, -138), QPointF(-W * 0.34 + yawShift * 0.26, -93));
            p.drawLine(QPointF(W * 0.16 + yawShift * 0.58, -138), QPointF(W * 0.34 + yawShift * 0.26, -93));
        }

        if (carModel == 1) {
            // VORTEX V12: Transparent Engine Canopy with Red V12 Cylinder Heads & Le Mans Dorsal Shark Fin
            QPolygonF engineGlass;
            engineGlass << QPointF(-W * 0.16 + yawShift * 0.55, -132)
                        << QPointF(W * 0.16 + yawShift * 0.55, -132)
                        << QPointF(W * 0.23 + yawShift * 0.30, -94)
                        << QPointF(-W * 0.23 + yawShift * 0.30, -94);
            p.setBrush(QColor(12, 16, 22, 230));
            p.setPen(QPen(QColor(215, 38, 48), 1.2));
            p.drawPolygon(engineGlass);

            // Exposed Glowing Red V12 Engine Blocks
            p.setBrush(QColor(215, 35, 45, 190));
            p.setPen(QPen(QColor(255, 205, 55), 1.2));
            p.drawRoundedRect(QRectF(-22 + yawShift * 0.42, -122, 18, 20), 3, 3);
            p.drawRoundedRect(QRectF(4 + yawShift * 0.42, -122, 18, 20), 3, 3);

            // Le Mans Center Aerodynamic Dorsal Shark Fin
            QPolygonF sharkFin;
            sharkFin << QPointF(yawShift * 0.58 - 2.5, -146)
                     << QPointF(yawShift * 0.58 + 2.5, -146)
                     << QPointF(yawShift * 0.25 + 3.0, -88)
                     << QPointF(yawShift * 0.25 - 3.0, -88);
            p.setBrush(QColor(22, 25, 30));
            p.setPen(QPen(QColor(215, 38, 48), 1.5));
            p.drawPolygon(sharkFin);

        } else if (carModel == 2) {
            // DRIFT SPEC-R: JDM Carbon Deck & Decal Accent
            QPolygonF rearGlass;
            rearGlass << QPointF(-W * 0.15 + yawShift * 0.55, -132)
                      << QPointF(W * 0.15 + yawShift * 0.55, -132)
                      << QPointF(W * 0.22 + yawShift * 0.30, -95)
                      << QPointF(-W * 0.22 + yawShift * 0.30, -95);
            p.setBrush(QColor(12, 14, 18, 240));
            p.setPen(QPen(QColor(235, 168, 38), 1.2));
            p.drawPolygon(rearGlass);

            // Japanese Drift Graphic banner
            p.setFont(QFont("Arial", 6, QFont::Bold));
            p.setPen(QColor(255, 205, 55));
            p.drawText(QRectF(-35 + yawShift * 0.42, -118, 70, 14), Qt::AlignCenter, "DRIFT SPEC");

        } else if (carModel == 3) {
            // TITAN ENFORCER: Horizontal Armored Steel Window Louvers + Roof Emergency Strobe Bar
            QPolygonF rearGlass;
            rearGlass << QPointF(-W * 0.15 + yawShift * 0.55, -132)
                      << QPointF(W * 0.15 + yawShift * 0.55, -132)
                      << QPointF(W * 0.22 + yawShift * 0.30, -95)
                      << QPointF(-W * 0.22 + yawShift * 0.30, -95);
            p.setBrush(QColor(10, 12, 14, 250));
            p.setPen(QPen(QColor(60, 68, 76), 1.5));
            p.drawPolygon(rearGlass);

            // Heavy Matte Black Steel Louver Slats
            p.setPen(QPen(QColor(42, 48, 54), 3.0));
            for (int lv = 0; lv < 4; ++lv) {
                qreal ly = -126.0 + lv * 8.0;
                qreal halfSpan = 38.0 + lv * 5.0;
                p.drawLine(QPointF(-halfSpan + yawShift * 0.4, ly), QPointF(halfSpan + yawShift * 0.4, ly));
            }

            // Tactical Emergency Pursuit Strobe Lightbar on Roof
            QRectF strobeBar(-34 + yawShift * 0.55, -147, 68, 8);
            p.setBrush(QColor(20, 24, 30));
            p.setPen(QPen(QColor(90, 100, 115), 1.2));
            p.drawRoundedRect(strobeBar, 3, 3);
            bool strobePhase = ((int)(m_rainAnimTime * 8.0) % 2 == 0);
            p.setBrush(strobePhase ? QColor(0, 160, 255) : QColor(255, 35, 45));
            p.drawRoundedRect(QRectF(strobeBar.left() + 2, strobeBar.top() + 1.5, 30, 5), 1.5, 1.5);
            p.setBrush(strobePhase ? QColor(255, 35, 45) : QColor(0, 160, 255));
            p.drawRoundedRect(QRectF(strobeBar.right() - 32, strobeBar.top() + 1.5, 30, 5), 1.5, 1.5);

        } else {
            // APEX GT-R: Twin Satin Champagne-Gold Centre Racing Stripes & Carbon Louvers
            p.setBrush(QColor(228, 182, 86, 215));
            p.setPen(Qt::NoPen);
            for (int s = -1; s <= 1; s += 2) {
                QPolygonF stripe;
                qreal sxTop = s * 10.0 + yawShift * 0.55;
                qreal sxBot = s * 13.0 + yawShift * 0.25;
                stripe << QPointF(sxTop - 4.5, -139) << QPointF(sxTop + 4.5, -139)
                       << QPointF(sxBot + 6.0, -86) << QPointF(sxBot - 6.0, -86);
                p.drawPolygon(stripe);
            }

            QPolygonF rearGlass;
            rearGlass << QPointF(-W * 0.15 + yawShift * 0.55, -132)
                      << QPointF(W * 0.15 + yawShift * 0.55, -132)
                      << QPointF(W * 0.22 + yawShift * 0.30, -95)
                      << QPointF(-W * 0.22 + yawShift * 0.30, -95);
            QLinearGradient glassGrad(0, -132, 0, -95);
            glassGrad.setColorAt(0.0, QColor(14, 18, 24, 235));
            glassGrad.setColorAt(1.0, QColor(6, 8, 12, 245));
            p.setBrush(glassGrad);
            p.setPen(QPen(QColor(78, 86, 98), 1.2));
            p.drawPolygon(rearGlass);

            // Twin-Turbo V8 Champagne-Gold Intake Plenum
            p.setBrush(QColor(195, 152, 72, 165));
            p.setPen(QPen(QColor(240, 198, 105, 180), 1));
            p.drawRoundedRect(QRectF(-18 + yawShift * 0.42, -124, 15, 22), 3, 3);
            p.drawRoundedRect(QRectF(3 + yawShift * 0.42, -124, 15, 22), 3, 3);

            // 5 Horizontal Carbon Engine Bay Louvers with 3D top-edge Phong highlight
            for (int lv = 0; lv < 5; ++lv) {
                qreal ly = -127.0 + lv * 6.8;
                qreal halfSpan = 42.0 + lv * 4.2;
                qreal lxShift = yawShift * (0.52 - lv * 0.04);
                p.setPen(QPen(QColor(22, 25, 32), 2.6));
                p.drawLine(QPointF(-halfSpan + lxShift, ly), QPointF(halfSpan + lxShift, ly));
                p.setPen(QPen(QColor(155, 170, 195, 115), 1.0));
                p.drawLine(QPointF(-halfSpan + 4 + lxShift, ly - 1.2), QPointF(halfSpan - 4 + lxShift, ly - 1.2));
            }
        }

        // Curved Automotive Rear Glass S-Curve Phong Sky-Reflection Ribbon (across all models)
        {
            QPainterPath glassSpec;
            qreal gx = -W * 0.11 + yawShift * 0.45 - bodyRollDeg * 1.5;
            glassSpec.moveTo(gx - 8, -131);
            glassSpec.lineTo(gx + 14, -131);
            glassSpec.cubicTo(gx + 4, -118, gx - 4, -106, gx - 16, -95);
            glassSpec.lineTo(gx - 30, -95);
            glassSpec.cubicTo(gx - 18, -106, gx - 12, -118, gx - 8, -131);
            glassSpec.closeSubpath();
            QLinearGradient gSpecGrad(0, -131, 0, -95);
            gSpecGrad.setColorAt(0.0, QColor(235, 248, 255, 95));
            gSpecGrad.setColorAt(0.5, QColor(200, 230, 255, 45));
            gSpecGrad.setColorAt(1.0, QColor(235, 248, 255, 80));
            p.setBrush(gSpecGrad);
            p.setPen(Qt::NoPen);
            p.drawPath(glassSpec);
        }
    }

    // 6. Rear grille, tail lights and license plate, which differ per car model.
    {
        QRectF fasciaRect(-W * 0.43, -84, W * 0.86, 26);
        p.setBrush(QColor(14, 16, 20));
        p.setPen(QPen(QColor(62, 68, 78), 1.5));
        p.drawRoundedRect(fasciaRect, 6, 6);

        if (carModel == 1) {
            // VORTEX V12: thin chevron LED tail blades
            p.setPen(QPen(player.isBraking ? QColor(255, 45, 45) : QColor(215, 25, 35), player.isBraking ? 4.0 : 2.5));
            // Left Chevron Blade (> shape)
            QPolygonF leftChev;
            leftChev << QPointF(-W * 0.38, -79) << QPointF(-W * 0.22, -72) << QPointF(-W * 0.38, -65);
            p.drawPolyline(leftChev);
            // Right Chevron Blade (< shape)
            QPolygonF rightChev;
            rightChev << QPointF(W * 0.38, -79) << QPointF(W * 0.22, -72) << QPointF(W * 0.38, -65);
            p.drawPolyline(rightChev);

        } else if (carModel == 2) {
            // DRIFT SPEC-R: Iconic Skyline Dual Twin-Circle Round LED Tail Lights
            auto drawRoundLights = [&](qreal centerX) {
                for (int c = -1; c <= 1; c += 2) {
                    QPointF rCenter(centerX + c * 16.0, -72);
                    // Outer red halo ring
                    p.setBrush(player.isBraking ? QColor(255, 30, 30) : QColor(195, 18, 24));
                    p.setPen(QPen(QColor(255, 180, 180), 1.2));
                    p.drawEllipse(rCenter, 11, 11);
                    // Inner dark core
                    p.setBrush(player.isBraking ? QColor(255, 230, 200) : QColor(20, 10, 12));
                    p.setPen(Qt::NoPen);
                    p.drawEllipse(rCenter, player.isBraking ? 7 : 5, player.isBraking ? 7 : 5);
                }
            };
            drawRoundLights(-W * 0.28);
            drawRoundLights(W * 0.28);

        } else if (carModel == 3) {
            // TITAN ENFORCER: Solid Blocky Armored Rectangular LED Tail Light Clusters
            auto drawArmoredCluster = [&](qreal tx) {
                QRectF br(tx, -80, 64, 18);
                p.setBrush(player.isBraking ? QColor(255, 25, 25) : QColor(160, 14, 20));
                p.setPen(QPen(QColor(90, 100, 110), 2.0));
                p.drawRoundedRect(br, 3, 3);
                // Protective steel cage bars
                p.setPen(QPen(QColor(30, 34, 40), 2.0));
                p.drawLine(tx + 21, -80, tx + 21, -62);
                p.drawLine(tx + 42, -80, tx + 42, -62);
            };
            drawArmoredCluster(-W * 0.40);
            drawArmoredCluster(W * 0.40 - 64);

        } else {
            // APEX GT-R: Continuous Crimson LED Lightbar Strip + Dual Halo Clusters
            p.setPen(QPen(player.isBraking ? QColor(255, 65, 65) : QColor(225, 28, 38), player.isBraking ? 3.5 : 2.2));
            p.drawLine(QPointF(-W * 0.41, -80), QPointF(W * 0.41, -80));

            auto drawTailCluster = [&](qreal tx, bool isLeft) {
                QRectF tl(tx, -79, 76, 17);
                p.setBrush(player.isBraking ? QColor(255, 35, 35) : QColor(185, 16, 26));
                p.setPen(QPen(QColor(255, 120, 120), 1.2));
                p.drawRoundedRect(tl, 4, 4);

                p.setBrush(player.isBraking ? QColor(255, 225, 200) : QColor(255, 95, 95));
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(tl.adjusted(8, 4, -8, -4), 2, 2);

                bool blink = ((int)(m_rainAnimTime * 7.0) % 2 == 0) &&
                             ((isLeft && player.steerAngle < -0.15) || (!isLeft && player.steerAngle > 0.15) || player.crashTimer > 0);
                if (blink) {
                    p.setBrush(QColor(255, 190, 25));
                    p.drawRect(QRectF(isLeft ? tx + 2 : tx + 52, -65, 22, 3.5));
                }

                if (player.isBraking) {
                    QRadialGradient bloom(tl.center(), 48);
                    bloom.setColorAt(0.0, QColor(255, 40, 40, 145));
                    bloom.setColorAt(0.55, QColor(255, 20, 25, 55));
                    bloom.setColorAt(1.0, QColor(255, 0, 0, 0));
                    p.setBrush(bloom);
                    p.drawEllipse(tl.center(), 48, 28);
                }
            };
            drawTailCluster(-W * 0.41, true);
            drawTailCluster(W * 0.41 - 76, false);
        }

        // Center Rear License Plate & Model Tag
        QRectF plate(-42, -54, 84, 18);
        p.setBrush(QColor(22, 25, 32));
        p.setPen(QPen(QColor(215, 175, 95), 1.5));
        p.drawRoundedRect(plate, 3, 3);
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(245, 210, 130));
        p.drawText(plate, Qt::AlignCenter, player.carModelName);
    }

    // 7. Rear spoilers and wings, which differ per car model.
    {
        qreal aeroLift = qBound(0.0, (player.speed - 80.0) / 180.0, 1.0) * 8.0 + (player.isBraking ? 5.0 : 0.0);

        if (carModel == 1) {
            // Vortex V12: wide deck spoiler with a red edge.
            qreal wingY = -92.0 - aeroLift * 0.8;
            QPainterPath activeBlade;
            activeBlade.moveTo(-W * 0.46 + yawShift * 0.25, wingY);
            activeBlade.lineTo(W * 0.46 + yawShift * 0.25, wingY);
            activeBlade.lineTo(W * 0.43 + yawShift * 0.25, wingY + 7);
            activeBlade.lineTo(-W * 0.43 + yawShift * 0.25, wingY + 7);
            activeBlade.closeSubpath();
            p.setBrush(QColor(24, 27, 34));
            p.setPen(QPen(QColor(255, 45, 45), 1.8));
            p.drawPath(activeBlade);

        } else if (carModel == 2) {
            // DRIFT SPEC-R: Massive High-Rise Aluminum Drift "Park-Bench" GT Spoiler
            qreal wingY = -122.0 - aeroLift * 0.5;
            // Tall Staggered Aluminum Stanchions
            p.setBrush(QColor(185, 190, 200));
            p.setPen(QPen(QColor(40, 44, 52), 1.5));
            p.drawRect(QRectF(-68 + yawShift * 0.25, wingY + 6, 8, 30));
            p.drawRect(QRectF(60 + yawShift * 0.25, wingY + 6, 8, 30));

            // Massive Wide Aluminum Wing Airfoil
            QPainterPath bigWing;
            bigWing.moveTo(-W * 0.51 + yawShift * 0.25, wingY);
            bigWing.lineTo(W * 0.51 + yawShift * 0.25, wingY);
            bigWing.lineTo(W * 0.48 + yawShift * 0.25, wingY + 12);
            bigWing.lineTo(-W * 0.48 + yawShift * 0.25, wingY + 12);
            bigWing.closeSubpath();
            QLinearGradient driftGrad(0, wingY, 0, wingY + 12);
            driftGrad.setColorAt(0.0, QColor(45, 48, 55));
            driftGrad.setColorAt(1.0, QColor(18, 20, 24));
            p.setBrush(driftGrad);
            p.setPen(QPen(QColor(245, 185, 45), 1.6));
            p.drawPath(bigWing);

            // Giant Drift Wing Endplates
            p.setBrush(QColor(235, 168, 38));
            p.setPen(QPen(QColor(20, 22, 26), 1.2));
            p.drawRoundedRect(QRectF(-W * 0.52 + yawShift * 0.25, wingY - 6, 8, 24), 2, 2);
            p.drawRoundedRect(QRectF(W * 0.52 - 8 + yawShift * 0.25, wingY - 6, 8, 24), 2, 2);

        } else if (carModel == 3) {
            // TITAN ENFORCER: Aggressive NASCAR Drag Ducktail Spoiler with Reinforcing Struts
            qreal wingY = -102.0;
            QPainterPath ducktail;
            ducktail.moveTo(-W * 0.46 + yawShift * 0.25, wingY + 6);
            ducktail.lineTo(-W * 0.43 + yawShift * 0.25, wingY - 6);
            ducktail.lineTo(W * 0.43 + yawShift * 0.25, wingY - 6);
            ducktail.lineTo(W * 0.46 + yawShift * 0.25, wingY + 6);
            ducktail.closeSubpath();
            p.setBrush(QColor(24, 30, 26));
            p.setPen(QPen(QColor(95, 115, 105), 2.0));
            p.drawPath(ducktail);

            // Steel stay rods
            p.setPen(QPen(QColor(160, 170, 180), 2.0));
            p.drawLine(QPointF(-48 + yawShift * 0.25, wingY - 4), QPointF(-48 + yawShift * 0.25, wingY + 14));
            p.drawLine(QPointF(48 + yawShift * 0.25, wingY - 4), QPointF(48 + yawShift * 0.25, wingY + 14));

        } else {
            // APEX GT-R: Active Carbon-Fiber Swan-Neck GT Rear Wing
            qreal wingY = -98.0 - aeroLift;
            p.setBrush(QColor(155, 148, 135));
            p.setPen(QPen(QColor(40, 44, 52), 1.2));
            p.drawRect(QRectF(-56 + yawShift * 0.25, wingY + 4, 7, 14 + aeroLift));
            p.drawRect(QRectF(49 + yawShift * 0.25, wingY + 4, 7, 14 + aeroLift));

            QPainterPath wingBlade;
            wingBlade.moveTo(-W * 0.44 + yawShift * 0.25, wingY + 3);
            wingBlade.quadTo(yawShift * 0.25, wingY - (player.isBraking ? 7.0 : 3.0), W * 0.44 + yawShift * 0.25, wingY + 3);
            wingBlade.lineTo(W * 0.42 + yawShift * 0.25, wingY + 11);
            wingBlade.quadTo(yawShift * 0.25, wingY + 7, -W * 0.42 + yawShift * 0.25, wingY + 11);
            wingBlade.closeSubpath();

            QLinearGradient wingGrad(0, wingY - 5, 0, wingY + 11);
            wingGrad.setColorAt(0.0, QColor(48, 52, 62));
            wingGrad.setColorAt(0.5, QColor(22, 25, 30));
            wingGrad.setColorAt(1.0, QColor(12, 14, 18));
            p.setBrush(wingGrad);
            p.setPen(QPen(QColor(218, 175, 92), 1.4));
            p.drawPath(wingBlade);

            p.setBrush(QColor(24, 27, 34));
            p.setPen(QPen(QColor(185, 155, 95), 1.2));
            p.drawRoundedRect(QRectF(-W * 0.45 + yawShift * 0.25, wingY - 2, 7, 18), 2, 2);
            p.drawRoundedRect(QRectF(W * 0.45 - 7 + yawShift * 0.25, wingY - 2, 7, 18), 2, 2);
        }
    }

    };
    {
        const int livery = engine.getProfile().equippedLivery(carModel);
        const LiverySpec& ls = kCars[qBound(0, carModel, kCarCount - 1)].liveries[qBound(0, livery, kLiveriesPerCar - 1)];
        if (ls.recolour) {
            const QSize bufSize(640, 360);
            const QPointF origin(320, 300); // where the car's local origin sits in the buffer
            QImage buf(bufSize, QImage::Format_ARGB32_Premultiplied);
            buf.fill(Qt::transparent);
            {
                QPainter bp(&buf);
                bp.setRenderHints(p.renderHints());
                bp.translate(origin);
                drawBody(bp);
            }
            buf = RasterAssets::recolourBody(buf, kCars[qBound(0, carModel, kCarCount - 1)].sprite, ls.bodyRgb | 0xFF000000u);
            p.drawImage(QPointF(-origin.x(), -origin.y()), buf);
        } else {
            drawBody(p);
        }
    }

    // 8. Tire smoke during drifts, handbrake turns and hard braking.
    if (player.isHandbraking || (player.isBraking && player.speed > 125.0) || player.crashTimer > 1.2) {
        p.setPen(Qt::NoPen);
        for (int side = -1; side <= 1; side += 2) {
            for (int puff = 0; puff < 3; ++puff) {
                qreal px = side * (W * 0.38 + puff * 12.0) + (fxRng().generate() % 9 - 4);
                qreal py = -10.0 + puff * 6.0;
                qreal rad = 22.0 + puff * 9.0;
                QRadialGradient sg(px, py, rad);
                sg.setColorAt(0.0, QColor(235, 240, 248, 145 - puff * 35));
                sg.setColorAt(0.6, QColor(195, 202, 215, 75 - puff * 20));
                sg.setColorAt(1.0, QColor(160, 168, 180, 0));
                p.setBrush(sg);
                p.drawEllipse(QPointF(px, py), rad, rad * 0.65);
            }
        }
    }

    // The tail lights bloom over the finished car, much more when braking (a cached sprite per size, plan: visual polish).
    for (int side = -1; side <= 1; side += 2) {
        drawGlow(p, QPointF(side * W * 0.30, -70), QColor(255, 40, 40), player.isBraking ? 92 : 62, player.isBraking ? 0.95 : 0.7, engine.getTimeOfDay() == TIME_NIGHT);
    }

    p.restore();
}

// Rain spray behind the player's car in the chase view: pale puffs that drift back and fade, more of them the faster
// the car goes. A fixed function of the animation clock and the index, so it needs no random numbers.
void RasterRenderer::renderRainSpray(QPainter& p, const GameEngine& engine, int w, int h) const {
    const PlayerCar& player = engine.getRenderPlayer();
    if (engine.weather() != WEATHER_RAIN || player.speed < 50.0) {
        return;
    }
    const int puffs = qBound(6, int(player.speed / 12.0), 22);
    p.save();
    p.setPen(Qt::NoPen);
    for (int i = 0; i < puffs; ++i) {
        const qreal age = std::fmod(m_rainAnimTime * 1.6 + i * 0.137, 1.0);
        const qreal side = (i % 2 == 0) ? -1.0 : 1.0;
        const qreal x = w * 0.5 + side * (w * 0.07 + age * w * 0.05) + std::sin(i * 2.3) * w * 0.02;
        const qreal y = h * 0.80 - age * h * 0.10;
        const qreal r = 5.0 + age * 16.0;
        p.setBrush(QColor(225, 235, 248, qRound(110 * (1.0 - age))));
        p.drawEllipse(QPointF(x, y), r * 1.6, r);
    }
    p.restore();
}
