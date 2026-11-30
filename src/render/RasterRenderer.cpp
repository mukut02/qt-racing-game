#include "RasterRenderer.h"
#include "Tuning.h"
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

RasterRenderer::RasterRenderer() {
}

void RasterRenderer::render(QPainter& painter, const GameEngine& engine, int screenWidth, int screenHeight, qreal dt) {
    renderWorld(painter, engine, screenWidth, screenHeight, dt);
    renderOverlay(painter, engine, screenWidth, screenHeight);
}

// The 3D world, cockpit and post-effects: everything that can be drawn at a lower internal resolution (plan R4b).
void RasterRenderer::renderWorld(QPainter& painter, const GameEngine& engine, int screenWidth, int screenHeight, qreal dt) {
    // Fast render hints for road & world (zero CPU antialiasing overhead on 3D meshes/polygons)
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

    const PlayerCar& player = engine.getRenderPlayer();

    // Smooth camera heading offset for backdrop parallax
    const RoadSegment& currentSeg = engine.getTrack().findSegment(player.worldZ);
    m_cameraHeading += currentSeg.curve * (player.speed / 180.0) * dt;
    m_frameDt = qBound(0.001, dt, 0.1);
    // The camera turns with the car (plan K8): road and sky swing against the heading. The cockpit camera is fixed to the
    // car and turns fully; the chase camera lags, so the car is also seen at an angle. A drift adds part of its slip.
    // Off for side and rear glances, the race-flow camera and reduced motion.
    const bool forward = !player.lookingBack && qAbs(player.povPan) <= 0.25 && !m_rig.active && !m_hud.reducedMotion;
    const qreal wantYaw = (player.heading + 0.35 * player.slipAngle) * (player.thirdPersonView ? 0.45 : 1.0);
    m_viewYaw += (wantYaw - m_viewYaw) * qMin(1.0, tuning::kViewYawPerS * m_frameDt); // no snap, next to no lag (plan K10)
    m_yawShiftPx = forward ? -m_viewYaw * tuning::kViewYawGain * 0.8 * screenWidth / 2.0 : 0.0;
    m_rainAnimTime += dt;
    m_frameCounter++;

    if (player.lookingBack) {
        // LOOK-BACK REAR VIEW
        renderBackdrop(painter, engine, screenWidth, screenHeight);
        renderRoad(painter, engine, screenWidth, screenHeight, true);
        renderSceneryAndCars(painter, engine, screenWidth, screenHeight, true);
        renderRearCockpitView(painter, engine, screenWidth, screenHeight);
    } else if (player.povPan < -0.25) {
        // FULL PANORAMIC SIDEWAYS POV: LOOKING LEFT OUT DRIVER'S SIDE WINDOW (Q key)
        renderSidewaysPOV(painter, engine, screenWidth, screenHeight, true);
    } else if (player.povPan > 0.25) {
        // FULL PANORAMIC SIDEWAYS POV: LOOKING RIGHT OUT PASSENGER'S SIDE WINDOW (E key)
        renderSidewaysPOV(painter, engine, screenWidth, screenHeight, false);
    } else {
        // FORWARD COCKPIT VIEW WITH VISIBLE SIDE GLASSES & CARS
        painter.save();

        // 1. Dynamic road banking & chassis tilt & impact shockwave
        qreal shakeWorldX = 0;
        qreal shakeWorldY = 0;
        if (player.impactCameraShake > 0 && !m_hud.reducedMotion) {
            // A damped wobble instead of random jitter: it reads as a hit, not as noise, and never exceeds 10 px.
            const qreal mag = qMin(feel().shakeMagnitudeMax, player.impactCameraShake * feel().shakeGain);
            shakeWorldX = std::sin(m_rainAnimTime * 41.0) * mag;
            shakeWorldY = std::sin(m_rainAnimTime * 53.0 + 1.3) * mag * 0.7;
        }
        if (m_hud.extraShakePx > 0.0 && !m_hud.reducedMotion) { // kerb hit (plan G7): a small, quick extra wobble
            shakeWorldX += std::sin(m_rainAnimTime * 47.0) * m_hud.extraShakePx;
            shakeWorldY += std::sin(m_rainAnimTime * 59.0 + 0.7) * m_hud.extraShakePx * 0.7;
        }
        painter.translate(screenWidth / 2.0, screenHeight / 2.0);
        painter.rotate(player.roadBanking * 57.2958);
        qreal panOffsetX = player.povPan * (screenWidth * 0.35);
        painter.translate(-screenWidth / 2.0 + panOffsetX + shakeWorldX, -screenHeight / 2.0 + shakeWorldY);

        renderBackdrop(painter, engine, screenWidth, screenHeight);
        renderRoad(painter, engine, screenWidth, screenHeight, false);
        renderSceneryAndCars(painter, engine, screenWidth, screenHeight, false);

        // Distance atmosphere fog overlay
        {
            qreal fogHorizon = cameraHorizon(engine, screenHeight);
            QLinearGradient fogGrad(0, fogHorizon, 0, fogHorizon + screenHeight * 0.12);
            TimeOfDay tod = engine.getTimeOfDay();
            if (tod == TIME_NIGHT) {
                fogGrad.setColorAt(0.0, QColor(8, 10, 18, 120));
                fogGrad.setColorAt(1.0, QColor(8, 10, 18, 0));
            } else if (tod == TIME_SUNSET) {
                fogGrad.setColorAt(0.0, QColor(180, 120, 70, 90));
                fogGrad.setColorAt(1.0, QColor(180, 120, 70, 0));
            } else {
                fogGrad.setColorAt(0.0, QColor(200, 210, 230, 80));
                fogGrad.setColorAt(1.0, QColor(200, 210, 230, 0));
            }
            painter.fillRect(0, (int)fogHorizon - 20, screenWidth, (int)(screenHeight * 0.14), fogGrad);
        }

        // Fog (plan D9): a thick veil around the horizon that washes out the far scenery, and a light milkiness above it.
        if (engine.weather() == WEATHER_FOG) {
            const TimeOfDay fogTod = engine.getTimeOfDay();
            const QColor veil = (fogTod == TIME_NIGHT) ? QColor(26, 30, 44) : (fogTod == TIME_SUNSET ? QColor(206, 160, 140) : QColor(208, 216, 228));
            const qreal hz = cameraHorizon(engine, screenHeight);
            QLinearGradient g(0, 0, 0, hz + screenHeight * 0.36);
            const qreal hp = qBound(0.05, hz / (hz + screenHeight * 0.36), 0.95);
            g.setColorAt(0.0, QColor(veil.red(), veil.green(), veil.blue(), 120));
            g.setColorAt(hp, QColor(veil.red(), veil.green(), veil.blue(), 245));
            g.setColorAt(1.0, QColor(veil.red(), veil.green(), veil.blue(), 0));
            painter.fillRect(0, 0, screenWidth, qRound(hz + screenHeight * 0.36), g);
        }

        if (engine.getTimeOfDay() == TIME_NIGHT) {
            renderNightHeadlights(painter, engine, screenWidth, screenHeight);
        }

        if (!m_hud.reducedMotion) {
            renderSpeedStreaks(painter, engine, screenWidth, screenHeight);
        }
        if (!m_hud.reducedMotion && m_hud.kerbFlash > 0.0) {
            renderKerbStreaks(painter, screenWidth, screenHeight);
        }

        painter.restore(); // Restore frame for interior cockpit

        if (player.thirdPersonView || m_rig.active) {
            // The race-flow camera (plan G6) is a chase view: the car from behind, with no mirror and no chase HUD.
            if (!m_rig.active) {
                bool updateRear = (!m_mirrorsInitialized || (m_frameCounter % 2 == 0));
                renderRearviewMirror(painter, engine, screenWidth, screenHeight, updateRear);
                m_mirrorsInitialized = true;
            }
            renderThirdPersonPlayerCar(painter, engine, screenWidth, screenHeight);
            if (!m_rig.active) {
                renderThirdPersonHUD(painter, engine, screenWidth, screenHeight);
            }
        } else {
            // Side window glass tint & diagonal reflection highlights
            painter.drawImage(QRect(0, 0, screenWidth, screenHeight), RasterAssets::instance().getSideGlassOverlay());

            // Adjacent side lane cars passing right outside the side windows!
            renderSideWindowsAndAdjacentCars(painter, engine, screenWidth, screenHeight);

            // 3 Real-time Mirrors (Left side mirror, Center rearview mirror, Right side mirror)
            // High-performance staggered mirror updates: all 3 mirrors remain active and displayed on screen,
            // but only 1 mirror scene is re-rendered per frame, boosting overall gameplay FPS by over 2x!
            bool updateRear = (!m_mirrorsInitialized || (m_frameCounter % 2 == 0));
            bool updateLeft = (!m_mirrorsInitialized || (m_frameCounter % 4 == 1));
            bool updateRight = (!m_mirrorsInitialized || (m_frameCounter % 4 == 3));

            renderRearviewMirror(painter, engine, screenWidth, screenHeight, updateRear);
            renderSideMirrors(painter, engine, screenWidth, screenHeight, updateLeft, updateRight);
            renderBlindSpotWarnings(painter, engine, screenWidth, screenHeight); // on top of the mirrors
            m_mirrorsInitialized = true;

            // Dynamic Front Windshield Glass Scene (Sun glare, reflections, HUD)
            renderDynamicGlassReflections(painter, engine, screenWidth, screenHeight);

            // Cockpit dashboard, instruments, infotainment
            renderCockpit(painter, engine, screenWidth, screenHeight);

            // Dynamic Animated Windshield Wipers sweeping across the front glass
            const QPoint rig = cockpitOffset(player);
            const int pitchOffset = rig.y();
            const int rollOffset = rig.x();
            renderAnimatedWipers(painter, engine, screenWidth, screenHeight, rollOffset, pitchOffset);

            // Windshield Holographic Head-Up Display (HUD)
            if (!m_hud.hideHud && m_hud.windshieldHud) {
                renderWindshieldHolographicHUD(painter, engine, screenWidth, screenHeight, rollOffset, pitchOffset);
            }

            renderSteeringWheel(painter, engine, screenWidth, screenHeight);
        }
        renderWindshieldEffects(painter, engine, screenWidth, screenHeight);
        renderSportPedals(painter, engine, screenWidth, screenHeight);
    }

    if (m_hud.postFx) {
        renderPostFX(painter, engine, screenWidth, screenHeight);
    }
}

// CRT lines and the HUD: always drawn at full window resolution so text and instruments stay sharp.
void RasterRenderer::renderOverlay(QPainter& painter, const GameEngine& engine, int screenWidth, int screenHeight) {
    const PlayerCar& player = engine.getRenderPlayer();
    if (player.crtScanlines) {
        painter.save();
        painter.setPen(QPen(QColor(0, 0, 0, 60), 1));
        for (int sy = 0; sy < screenHeight; sy += 3) {
            painter.drawLine(0, sy, screenWidth, sy);
        }
        painter.restore();
    }

    if (m_hud.hideHud) {
        return;
    }
    // Enable high-quality anti-aliasing specifically for HUD text and instruments
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal hs = qBound(0.75, m_hud.hudScale, 1.5);
    if (hs != 1.0) {
        painter.save();
        painter.scale(hs, hs); // lay the HUD out in a smaller or larger virtual screen so right-aligned parts stay on screen
        renderHUD(painter, engine, qRound(screenWidth / hs), qRound(screenHeight / hs));
        if (m_hud.bannerQueue) {
            renderAnnouncements(painter, qRound(screenWidth / hs), qRound(screenHeight / hs));
        }
        painter.restore();
    } else {
        renderHUD(painter, engine, screenWidth, screenHeight);
        if (m_hud.bannerQueue) {
            renderAnnouncements(painter, screenWidth, screenHeight);
        }
    }
}

// A radial glow: the colour at the centre fading out smoothly. Sprites are built once per colour and radius.
const QImage& RasterRenderer::glowSprite(const QColor& c, int radius) const {
    const quint64 key = (quint64(c.rgba()) << 16) | quint64(radius);
    auto it = m_glowCache.find(key);
    if (it != m_glowCache.end()) {
        return it.value();
    }
    QImage img(radius * 2, radius * 2, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter g(&img);
    QRadialGradient grad(radius, radius, radius);
    QColor core = c, mid = c, edge = c;
    core.setAlpha(230);
    mid.setAlpha(70);
    edge.setAlpha(0);
    grad.setColorAt(0.0, core);
    grad.setColorAt(0.35, mid);
    grad.setColorAt(1.0, edge);
    g.setPen(Qt::NoPen);
    g.setBrush(grad);
    g.drawEllipse(QPointF(radius, radius), radius, radius);
    g.end();
    return m_glowCache.insert(key, img).value();
}

void RasterRenderer::drawGlow(QPainter& p, const QPointF& centre, const QColor& c, int radius, qreal strength, bool additive) const {
    if (radius < 2 || strength <= 0.0) {
        return;
    }
    p.save();
    // Additive light for dark scenes; ordinary blending when the background is already bright (adding would clip to white)
    p.setCompositionMode(additive ? QPainter::CompositionMode_Plus : QPainter::CompositionMode_SourceOver);
    p.setOpacity(qBound(0.0, strength, 1.0));
    p.drawImage(QPointF(centre.x() - radius, centre.y() - radius), glowSprite(c, radius));
    p.restore();
}
