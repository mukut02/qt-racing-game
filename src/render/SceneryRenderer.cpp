#include "RasterRenderer.h"
#include "FrameProfiler.h"
#include "NetworkManager.h"
#include "Tuning.h"
#include <cmath>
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
    qreal hopLift = 0;        // px the car is lifted over a crest (the sprite only; its contact shadow stays on the road)
    SceneryType scenery = SCENERY_PALM_TREE; // what a non-car sprite is (night lighting)
};

// Render-only crest hop for rival cars. A rival at speed v gets the take-off test that GameEngine::updateAirborne applies to
// the player (road acceleration v^2 * d(slope)/dz below -kAirGravity), evaluated over the track as a pure function of the
// rival's worldZ and speed: nothing is stored and the simulation is untouched. If a take-off point lies within the last
// 0.7 s of the rival's travel, the sprite follows a parabola that is 0 at take-off, 0 at landing and 25 px at the top.
static qreal rivalCrestHopPx(const Track& track, qreal worldZ, qreal speedKmh) {
    if (speedKmh < tuning::kAirMinKmh) {
        return 0.0;
    }
    const qreal segLen = track.getInfo().segmentLength;
    if (segLen <= 0.0) {
        return 0.0;
    }
    const qreal v = (speedKmh / 3.6) * tuning::kWorldUnitsPerMps + tuning::kLowSpeedFlowBoost; // world units per second
    const qreal span = v * 0.7;                                                               // world units flown in 0.7 s
    auto slopeAt = [&](int k) { return (track.getSegment(k + 1).elevation - track.getSegment(k).elevation) / segLen; };
    const int kFirst = static_cast<int>(std::floor((worldZ - span) / segLen));
    const int kLast = static_cast<int>(std::floor(worldZ / segLen));
    for (int k = kFirst; k <= kLast; ++k) {
        const qreal zTake = (k + 1) * segLen; // the road ahead of segment k falls away from here
        if (zTake < worldZ - span || zTake > worldZ) {
            continue;
        }
        const qreal roadAcc = v * v * (slopeAt(k + 1) - slopeAt(k)) / segLen;
        if (roadAcc < -tuning::kAirGravity) {
            const qreal ph = (worldZ - zTake) / span; // 0 at take-off, 1 after 0.7 s
            return 100.0 * ph * (1.0 - ph);           // parabola, peak 25 px at the middle of the flight
        }
    }
    return 0.0;
}

static bool isLitSign(SceneryType t) {
    return t == SCENERY_BILLBOARD_1 || t == SCENERY_BILLBOARD_2 || t == SCENERY_HOARDING_NEON || t == SCENERY_HIGHWAY_GANTRY;
}

const QImage& RasterRenderer::sceneryFor(SceneryType type, TimeOfDay tod) const {
    const QImage& day = RasterAssets::instance().getScenery(type);
    if (tod != TIME_NIGHT || isLitSign(type)) {
        return day;
    }
    auto it = m_sceneryNight.find(type);
    if (it != m_sceneryNight.end()) {
        return it.value();
    }
    QImage dim = day.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter g(&dim);
    g.setCompositionMode(QPainter::CompositionMode_SourceAtop); // only the object's own pixels, never the see-through ones
    g.fillRect(dim.rect(), QColor(6, 10, 28, 135));
    g.end();
    return m_sceneryNight.insert(type, dim).value();
}

void RasterRenderer::drawSignHalo(QPainter& p, SceneryType type, int w, int h) const {
    if (type == SCENERY_HIGHWAY_GANTRY || w < 8) {
        return; // the gantry spans the road: a halo that wide would be a fog bank
    }
    const QColor c = type == SCENERY_HOARDING_NEON ? QColor(255, 70, 200) : QColor(110, 180, 255);
    const qreal r = w * 0.72;
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.translate(0, h * 0.34);
    p.scale(1.0, qMin(1.0, h * 0.5 / r)); // an ellipse around the sign face
    QRadialGradient g(0, 0, r);
    g.setColorAt(0.0, QColor(c.red(), c.green(), c.blue(), 120));
    g.setColorAt(0.6, QColor(c.red(), c.green(), c.blue(), 40));
    g.setColorAt(1.0, QColor(c.red(), c.green(), c.blue(), 0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(QPointF(0, 0), r, r);
    p.restore();
}

void RasterRenderer::drawLampLight(QPainter& p, int w, int h) const {
    if (h < 14) {
        return;
    }
    const QPointF lamp(-w / 2.0 + w * 0.83, h * 0.16); // where the streetlight sprite draws its luminaire
    const qreal poolRx = w * 0.95, poolRy = qMax(2.0, h * 0.045);
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.setPen(Qt::NoPen);
    QLinearGradient beam(lamp, QPointF(lamp.x(), h));
    beam.setColorAt(0.0, QColor(255, 215, 140, 75));
    beam.setColorAt(1.0, QColor(255, 200, 120, 8));
    p.setBrush(beam);
    p.drawPolygon(QPolygonF({lamp + QPointF(-w * 0.07, 0), lamp + QPointF(w * 0.07, 0), QPointF(lamp.x() + poolRx, h), QPointF(lamp.x() - poolRx, h)}));
    p.translate(lamp.x(), h);
    p.scale(1.0, poolRy / poolRx);
    QRadialGradient pool(0, 0, poolRx);
    pool.setColorAt(0.0, QColor(255, 210, 135, 110));
    pool.setColorAt(1.0, QColor(255, 190, 100, 0));
    p.setBrush(pool);
    p.drawEllipse(QPointF(0, 0), poolRx, poolRx);
    p.restore();
    // Radius in steps of 4 px keeps the glow cache small.
    drawGlow(p, lamp, QColor(255, 220, 150), qBound(4, qRound(h * 0.14 / 4.0) * 4, 96), 0.95);
}

void RasterRenderer::renderSceneryAndCars(QPainter& p, const GameEngine& engine, int w, int h, bool isMirror, qreal mirrorOffsetAngle) {
    APEX_PROFILE(Scenery);
    Q_UNUSED(mirrorOffsetAngle);
    const Track& track = engine.getTrack();
    const PlayerCar& player = engine.getRenderPlayer();
    int segLen = track.getInfo().segmentLength;

    // Segments come from the road pass, already projected over curves and hills, so scenery follows the road.
    const QVector<RoadSegment>& segs = isMirror ? m_mirrorSegments : m_forwardSegments;
    if (segs.isEmpty()) {
        return;
    }

    QVector<RenderableSprite> spritesToDraw;
    int drawDist = segs.size();

    // Roadside scenery and gantries, walked far to near so nearer sprites sort later.
    for (int n = drawDist - 1; n >= 0; --n) {
        const RoadSegment& s = segs[n];
        if (s.p1.camZ <= 40.0) {
            continue;
        }

        qreal projScale = s.p1.scale * (w / 2.0);

        auto addScenery = [&](SceneryType st, qreal lateralOffset) {
            const QImage& sImg = sceneryFor(st, engine.getTimeOfDay());
            qreal screenX = s.p1.screenX + (lateralOffset * s.p1.screenW);
            qreal screenY = s.p1.screenY;

            int sw = 0;
            int sh = 0;
            if (st == SCENERY_HIGHWAY_GANTRY) {
                // The gantry spans the whole road, so it is sized from the road width, not the projection scale.
                sw = qRound(s.p1.screenW * 2.35);
                sh = qRound(sw * ((qreal)sImg.height() / sImg.width()));
            } else if (st == SCENERY_WIND_TURBINE) {
                sh = qRound(projScale * 2200.0);
                sw = qRound(sh * ((qreal)sImg.width() / sImg.height()));
            } else if (st == SCENERY_ROCK_ARCH) {
                sw = qRound(projScale * 1800.0);
                sh = qRound(sw * ((qreal)sImg.height() / sImg.width()));
            } else if (st == SCENERY_PALM_TREE || st == SCENERY_PINE_TREE) {
                sh = qRound(projScale * 1100.0);
                sw = qRound(sh * ((qreal)sImg.width() / sImg.height()));
            } else if (st == SCENERY_STREETLIGHT) {
                sh = qRound(projScale * 1050.0);
                sw = qRound(sh * ((qreal)sImg.width() / sImg.height()));
            } else if (st == SCENERY_BILLBOARD_1 || st == SCENERY_BILLBOARD_2) {
                sh = qRound(projScale * 1650.0);
                sw = qRound(sh * ((qreal)sImg.width() / sImg.height()));
            } else if (st == SCENERY_HOARDING_NEON) {
                sh = qRound(projScale * 1350.0);
                sw = qRound(sh * ((qreal)sImg.width() / sImg.height()));
            } else if (st == SCENERY_UTILITY_POLE) {
                sh = qRound(projScale * 1250.0);
                sw = qRound(sh * ((qreal)sImg.width() / sImg.height()));
            } else if (st == SCENERY_BOULDER || st == SCENERY_CACTUS) {
                sh = qRound(projScale * 650.0);
                sw = qRound(sh * ((qreal)sImg.height() / sImg.width()));
            } else {
                sh = qRound(projScale * 800.0);
                sw = qRound(sh * ((qreal)sImg.width() / sImg.height()));
            }

            if (sw >= 3 && screenX + sw / 2 > -120 && screenX - sw / 2 < w + 120 && screenY > 10 && screenY < h + 250) {
                RenderableSprite rs;
                rs.camZ = s.p1.camZ;
                rs.screenX = screenX;
                rs.screenY = screenY;
                rs.scale = s.p1.scale;
                rs.sprite = sImg;
                rs.scenery = st;
                rs.width = sw;
                rs.height = sh;
                rs.anchorYRatio = 1.0; // Foundation rests on ground
                rs.clipY = s.clip;
                spritesToDraw.append(rs);
            }
        };

        if (s.hasGantry) {
            addScenery(SCENERY_HIGHWAY_GANTRY, 0.0);
        }
        // Thin by a hash of the segment index: the track places scenery on multiples of 7, 8, 16 and so on, so a plain
        // modulo of the index would keep or drop everything together. The hash is stable, so nothing flickers.
        const int keepEvery = 1 << m_sceneryDensity;
        if (((quint32(s.index) * 2654435761u) >> 16) % keepEvery != 0) {
            continue;
        }
        if (s.hasSceneryLeft) {
            addScenery(s.sceneryLeft, s.sceneryLeftX);
        }
        if (s.hasSceneryRight) {
            addScenery(s.sceneryRight, s.sceneryRightX);
        }
    }

    // Traffic sits on the projected road surface.
    QVector<NPCCar> traffic = engine.getRenderTraffic(); // a copy of a few small structs; the ghost is appended
    if (!isMirror && engine.hasGhost()) {
        traffic.append(engine.ghostCar());
    }
    int totalTrackLen = track.trackLength();
    qreal camZ = cameraZ(player, isMirror); // the race-flow camera (plan G6) may stand behind the car

    int baseIndex = (int)std::floor(camZ / segLen);
    qreal playerSubOffset = camZ - (baseIndex * (qreal)segLen);

    for (const NPCCar& npc : traffic) {
        qreal relZ = npc.worldZ - camZ;
        if (relZ < -totalTrackLen / 2) {
            relZ += totalTrackLen;
        }
        if (relZ > totalTrackLen / 2) {
            relZ -= totalTrackLen;
        }

        bool visibleInThisPass = isMirror ? (relZ < 0 && relZ > -5500) : (relZ > 0 && relZ < 26000);
        if (!visibleInThisPass) {
            continue;
        }

        qreal relCamZ = isMirror ? -relZ : relZ;
        if (relCamZ <= 8.0) {
            continue;
        }

        // Fractional position along the segment the car is on.
        qreal segPos = isMirror ? ((-playerSubOffset + relCamZ) / (qreal)segLen)
                                : ((playerSubOffset + relCamZ) / (qreal)segLen);

        int idx = (int)segPos;
        if (idx < 0 || idx >= segs.size() - 1) {
            continue;
        }

        qreal fraction = qBound(0.0, segPos - idx, 1.0);

        const RoadSegment& s = segs[idx];

        // Interpolate between the segment ends so the car stays on the asphalt instead of stepping per segment.
        qreal roadScreenX = s.p1.screenX + (s.p2.screenX - s.p1.screenX) * fraction;
        qreal roadScreenY = s.p1.screenY + (s.p2.screenY - s.p1.screenY) * fraction;
        qreal roadScreenW = s.p1.screenW + (s.p2.screenW - s.p1.screenW) * fraction;
        qreal roadScale = s.p1.scale + (s.p2.scale - s.p1.scale) * fraction;
        qreal roadCamZ = s.p1.camZ + (s.p2.camZ - s.p1.camZ) * fraction;
        qreal roadClip = s.clip;

        qreal screenX = roadScreenX + (npc.x * roadScreenW);
        qreal screenY = roadScreenY;
        qreal scale = roadScale;

        bool showRear = isMirror ? npc.isOncoming : !npc.isOncoming;
        bool flashLeft = (npc.turnLeft || npc.hazardLights) && npc.blinkerFlash;
        bool flashRight = (npc.turnRight || npc.hazardLights) && npc.blinkerFlash;
        const QImage& carImg = RasterAssets::instance().getVehicle(npc.type, showRear, npc.isBraking, flashLeft, flashRight);

        qreal projScale = scale * (w / 2.0);
        qreal worldCarW = (npc.type == VEHICLE_TRUCK_SEMI) ? 580.0 : 470.0;
        int cw = qRound(projScale * worldCarW);
        int ch = qRound(cw * ((qreal)carImg.height() / carImg.width()));

        // Tires touch the asphalt at 81.8% of the sprite height (carY + carHeight = 180 of 220 in RasterAssets).
        const qreal tireAnchorRatio = 0.818;
        qreal carTopY = screenY - (ch * tireAnchorRatio);

        // A car fully behind a hill crest is not drawn.
        if (roadClip < screenY && roadClip <= carTopY) {
            continue;
        }

        if (cw >= 3 && screenX + cw / 2 > -100 && screenX - cw / 2 < w + 100 && screenY > 10 && screenY < h + 250) {
            const qreal hop = rivalCrestHopPx(track, npc.worldZ, npc.speed);
            RenderableSprite rs;
            rs.camZ = roadCamZ;
            rs.screenX = screenX;
            rs.screenY = screenY - hop;
            rs.hopLift = hop;
            rs.scale = scale;
            rs.sprite = carImg;
            rs.width = cw;
            rs.height = ch;
            rs.rotation = isMirror ? -npc.skidAngle : npc.skidAngle;
            rs.drawSkidSmoke = npc.isCrashing && (qAbs(npc.skidAngle) > 0.06);
            rs.anchorYRatio = tireAnchorRatio;
            rs.clipY = roadClip;

            // Fade cars in from the horizon haze so they do not pop in.
            qreal distFade = 1.0;
            if (!isMirror && relCamZ > 14000.0) {
                distFade = qBound(0.0, (26000.0 - relCamZ) / 10000.0, 1.0);
            } else if (isMirror && relCamZ > 3000.0) {
                distFade = qBound(0.0, (5500.0 - relCamZ) / 2000.0, 1.0);
            }
            rs.opacity = npc.isGhost ? distFade * 0.4 : distFade; // the ghost is see-through
            rs.isCar = true;
            rs.showRear = showRear;
            rs.isBraking = npc.isBraking;
            rs.racerTag = npc.racerName;
            rs.racerPos = npc.currentPosition;
            rs.racerId = npc.id;
            rs.isRemotePlayer = npc.isRemotePlayer;

            spritesToDraw.append(rs);
        }
    }

    std::sort(spritesToDraw.begin(), spritesToDraw.end(), [](const RenderableSprite& a, const RenderableSprite& b) {
        return a.camZ > b.camZ;
    });

    // Each sprite is clipped at the hill crest line.
    for (const RenderableSprite& s : spritesToDraw) {
        p.save();
        if (s.opacity < 0.999) {
            p.setOpacity(s.opacity);
        }
        if (s.clipY < s.screenY) {
            p.setClipRect(QRectF(-200, -200, w + 400, s.clipY + 200));
        }
        p.translate(s.screenX, s.screenY - (s.height * s.anchorYRatio));
        if (qAbs(s.rotation) > 0.001) {
            p.rotate(s.rotation * 57.2958);
        }
        // Contact shadow and tail-light pool on the asphalt.
        if (s.isCar && s.width >= 18) {
            // The sprite is lifted by hopLift over a crest, the shadow is not: it is drawn at the road and gets a little
            // lighter and smaller the higher the car is (on the ground: full strength).
            const qreal hopF = qBound(0.0, s.hopLift / 25.0, 1.0);
            qreal contactY = s.height * s.anchorYRatio + s.hopLift;
            p.setPen(Qt::NoPen);

            p.setBrush(QColor(4, 6, 10, qRound(160 * (1.0 - 0.45 * hopF))));
            p.drawEllipse(QPointF(0, contactY + s.height * 0.015), s.width * 0.46 * (1.0 - 0.2 * hopF), qMax(2.5, s.height * 0.075) * (1.0 - 0.2 * hopF));

            // Fast tail-light reflection pool
            QColor glowCol = s.showRear
                                 ? (s.isBraking ? QColor(255, 35, 35, 110) : QColor(235, 30, 35, 60))
                                 : QColor(245, 245, 255, 75);
            qreal poolRx = s.width * (s.isBraking ? 0.22 : 0.16);
            qreal poolRy = qMax(2.0, s.height * 0.055);
            qreal poolY = contactY + s.height * 0.035;
            p.setBrush(glowCol);
            p.drawEllipse(QPointF(-s.width * 0.26, poolY), poolRx, poolRy);
            p.drawEllipse(QPointF(s.width * 0.26, poolY), poolRx, poolRy);
        }

        // 3D Ground Contact Ambient Occlusion Shadow for Roadside Scenery Objects (Trees, Rocks, Arches, Poles)
        if (!s.isCar && s.width >= 22 && s.camZ < 2200.0) {
            qreal contactY = s.height * s.anchorYRatio;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(6, 8, 14, 115));
            p.drawEllipse(QPointF(0, contactY), s.width * 0.34, qMax(2.5, s.height * 0.045));
        }

        QRect destRect(-s.width / 2, 0, s.width, s.height);
        const bool nightScenery = !s.isCar && engine.getTimeOfDay() == TIME_NIGHT;
        if (nightScenery && isLitSign(s.scenery)) {
            drawSignHalo(p, s.scenery, s.width, s.height);
        }
        p.drawImage(destRect, s.sprite);
        if (nightScenery && s.scenery == SCENERY_STREETLIGHT) {
            drawLampLight(p, s.width, s.height);
        }

        // Real-Time 3D Phong Specular Sun/Moon Rim & Volumetric Canopy Highlight on Surroundings
        if (!s.isCar && s.width >= 32 && s.camZ < 1900.0) {
            TimeOfDay scTod = engine.getTimeOfDay();
            // Sun/Moon directional light vector L relative to object screen X
            qreal sunBias = (scTod == TIME_SUNSET) ? -0.35 : 0.30;
            qreal rimX = sunBias * (s.width * 0.22);
            qreal rimY = s.height * 0.28;
            qreal rimRx = s.width * 0.26;
            qreal rimRy = s.height * 0.22;
            QColor scSpecCol = (scTod == TIME_SUNSET) ? QColor(255, 195, 115, 64)
                                                      : (scTod == TIME_NIGHT ? QColor(120, 190, 255, 48) : QColor(255, 252, 230, 58));
            QRadialGradient scPhong(rimX, rimY, qMax(rimRx, rimRy));
            scPhong.setColorAt(0.0, scSpecCol);
            scPhong.setColorAt(0.55, QColor(scSpecCol.red(), scSpecCol.green(), scSpecCol.blue(), scSpecCol.alpha() / 3));
            scPhong.setColorAt(1.0, QColor(255, 255, 255, 0));
            p.setPen(Qt::NoPen);
            p.setBrush(scPhong);
            p.drawEllipse(QPointF(rimX, rimY), rimRx, rimRy);
        }

        // Real-Time Dynamic 3D Multi-Lobe Phong Clear-Coat & Gouraud Lateral Shading on Traffic/Multiplayer Cars
        // Shifts physically across the car roof dome, left/right 3D fender haunches, and C-pillars based on V and L
        if (s.isCar && s.width >= 24) {
            qreal viewLateral = qBound(-1.0, (s.screenX - w * 0.5) / (w * 0.45), 1.0);
            qreal specShiftX = -viewLateral * (s.width * 0.16);
            qreal roofCrownY = s.height * 0.34;
            qreal specRadX = s.width * 0.29;
            qreal specRadY = s.height * 0.14;

            TimeOfDay carTod = engine.getTimeOfDay();
            QColor phongCol = (carTod == TIME_SUNSET) ? QColor(255, 220, 165, 138) : (carTod == TIME_NIGHT ? QColor(165, 225, 255, 118) : QColor(255, 255, 255, 142));
            p.setPen(Qt::NoPen);

            // 1. Primary 3D Roof Dome Blinn-Phong Hotspot (N . H)^64
            QRadialGradient roofPhong(specShiftX, roofCrownY, specRadX);
            roofPhong.setColorAt(0.0, phongCol);
            roofPhong.setColorAt(0.45, QColor(phongCol.red(), phongCol.green(), phongCol.blue(), phongCol.alpha() / 3));
            roofPhong.setColorAt(1.0, QColor(255, 255, 255, 0));
            p.setBrush(roofPhong);
            p.drawEllipse(QPointF(specShiftX, roofCrownY), specRadX, specRadY);

            // 2. Left & Right 3D Widebody Fender Haunch Phong Lobes (curved shoulder volume)
            qreal haunchY = s.height * 0.56;
            qreal haunchRx = s.width * 0.15;
            qreal haunchRy = s.height * 0.10;
            for (int side = -1; side <= 1; side += 2) {
                qreal sideBoost = qBound(0.35, 1.0 - side * viewLateral * 0.55, 1.35);
                int hAlpha = qBound(20, qRound(phongCol.alpha() * 0.82 * sideBoost), 175);
                QPointF hPt(side * s.width * 0.33 + specShiftX * 0.35, haunchY);
                QRadialGradient hGrad(hPt, haunchRx);
                hGrad.setColorAt(0.0, QColor(phongCol.red(), phongCol.green(), phongCol.blue(), hAlpha));
                hGrad.setColorAt(0.55, QColor(phongCol.red(), phongCol.green(), phongCol.blue(), hAlpha / 3));
                hGrad.setColorAt(1.0, QColor(255, 255, 255, 0));
                p.setBrush(hGrad);
                p.drawEllipse(hPt, haunchRx, haunchRy);
            }

            // 3. 3D Beltline Horizon-Crease Specular Ribbon & C-Pillar Fresnel Rim
            if (s.width >= 38) {
                qreal creaseY = s.height * 0.52;
                QLinearGradient creaseGrad(-s.width * 0.40, creaseY, s.width * 0.40, creaseY);
                creaseGrad.setColorAt(0.0, QColor(255, 255, 255, 0));
                creaseGrad.setColorAt(0.22, QColor(phongCol.red(), phongCol.green(), phongCol.blue(), 110));
                creaseGrad.setColorAt(0.50, QColor(255, 255, 255, 45));
                creaseGrad.setColorAt(0.78, QColor(phongCol.red(), phongCol.green(), phongCol.blue(), 110));
                creaseGrad.setColorAt(1.0, QColor(255, 255, 255, 0));
                p.fillRect(QRectF(-s.width * 0.40, creaseY, s.width * 0.80, qMax(1.5, s.height * 0.032)), creaseGrad);

                // C-Pillar & Roofline 3D Fresnel Edge Highlights
                p.setPen(QPen(QColor(phongCol.red(), phongCol.green(), phongCol.blue(), 125), qMax(1.0, s.width * 0.015), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(-s.width * 0.24, s.height * 0.28), QPointF(-s.width * 0.35, s.height * 0.50));
                p.drawLine(QPointF(s.width * 0.24, s.height * 0.28), QPointF(s.width * 0.35, s.height * 0.50));
            }
        }

        // 3D Volumetric Low-Poly Prism & Wireframe Mesh Pass (Sayanaditya 3D Feature [1]/[Z])
        if (player.zBuffer3DMode && s.isCar && s.width >= 18) {
            qreal roofTopY = s.height * 0.28;
            qreal roofBotY = s.height * 0.48;
            qreal bodyBotY = s.height * 0.78;
            qreal rwTop = s.width * 0.27;
            qreal rwBot = s.width * 0.41;

            // 1. 3D Shaded Upper Cabin Prism Facet
            QPointF roofFacet[4] = {
                QPointF(-rwTop, roofTopY),
                QPointF(rwTop, roofTopY),
                QPointF(rwBot, roofBotY),
                QPointF(-rwBot, roofBotY)};
            p.setBrush(QColor(0, 230, 255, 42));
            p.setPen(QPen(QColor(0, 245, 255, 210), 1.4));
            p.drawPolygon(roofFacet, 4);

            // 2. 3D Lower Chassis Bounding Prism Edges
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(0, 240, 255, 185), 1.3));
            p.drawRect(QRectF(-rwBot, roofBotY, rwBot * 2.0, bodyBotY - roofBotY));
            p.drawLine(QPointF(-rwTop, roofTopY), QPointF(-rwBot, bodyBotY));
            p.drawLine(QPointF(rwTop, roofTopY), QPointF(rwBot, bodyBotY));

            // 3. 3D Extruded Rear Aero Wing Bar
            QRectF wingRect(-s.width * 0.36, s.height * 0.51, s.width * 0.72, qMax(2.5, s.height * 0.036));
            p.setBrush(QColor(14, 22, 34, 220));
            p.setPen(QPen(QColor(0, 245, 255, 220), 1.2));
            p.drawRect(wingRect);
        }

        // Floating Motorsport Position & Driver Name Tag above Rival Race Cars
        if (!isMirror && s.isCar && s.width >= 22 && s.isRemotePlayer) {
            int tagW = qBound(110, s.width + 20, 160);
            int tagH = 18;
            int roofY = qRound(s.height * 0.31);
            QRect tagRect(-tagW / 2, roofY - tagH - 5, tagW, tagH);
            p.setBrush(QColor(0, 230, 255, 230));
            p.setPen(QPen(QColor(255, 255, 255), 1.5));
            p.drawRoundedRect(tagRect, 4, 4);
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(8, 16, 26));
            int pNum = (s.racerId >= 9000 && s.racerId < 9100) ? (s.racerId - 9000 + 1) : 2;
            p.drawText(tagRect, Qt::AlignCenter, QString("[P%1] %2").arg(pNum).arg(s.racerTag.isEmpty() ? QString("Racer %1").arg(pNum) : s.racerTag));
        } else if (!isMirror && s.isCar && s.width >= 22 && !s.racerTag.isEmpty() && s.racerPos > 0) {
            int tagW = qBound(78, s.width, 134);
            int tagH = 16;
            int roofY = qRound(s.height * 0.31);
            QRect tagRect(-tagW / 2, roofY - tagH - 3, tagW, tagH);
            p.setBrush(QColor(10, 14, 22, 220));
            QColor posCol = (s.racerPos == 1) ? QColor(255, 205, 55)
                                              : (s.racerPos <= 3 ? QColor(0, 230, 255) : QColor(185, 200, 225));
            p.setPen(QPen(posCol, 1.3));
            p.drawRoundedRect(tagRect, 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Bold));
            p.setPen(posCol);
            p.drawText(tagRect, Qt::AlignCenter, QString("P%1 • %2").arg(s.racerPos).arg(s.racerTag));
        }

        // Realistic tire skid smoke puffs billowed across asphalt during crashes
        if (s.drawSkidSmoke) {
            p.setPen(Qt::NoPen);
            int smokeRadius = qMax(4, qRound(s.width * 0.16));
            QRadialGradient smokeGrad(0, s.height * 0.72, smokeRadius);
            smokeGrad.setColorAt(0.0, QColor(220, 220, 225, 170));
            smokeGrad.setColorAt(0.6, QColor(190, 195, 205, 90));
            smokeGrad.setColorAt(1.0, QColor(170, 175, 185, 0));
            p.setBrush(smokeGrad);
            p.drawEllipse(QPointF(-s.width * 0.30, s.height * 0.72), smokeRadius, smokeRadius * 0.7);
            p.drawEllipse(QPointF(s.width * 0.30, s.height * 0.72), smokeRadius, smokeRadius * 0.7);
        }
        p.restore();
    }

    // 3D Motorsport Start Line & Finish Line Overhead Archway Gantry
    if (!isMirror) {
        int finishSegIdx = (int)(player.finishLineZ / (qreal)segLen) % track.segmentCount();
        for (int n = segs.size() - 1; n >= 0; --n) {
            const RoadSegment& gs = segs[n];
            bool isStartArch = (gs.index == 19);
            bool isFinishArch = (gs.index == finishSegIdx);
            if ((!isStartArch && !isFinishArch) || gs.p1.camZ <= 20.0 || gs.p1.screenW < 18) {
                continue;
            }

            qreal cx = gs.p1.screenX;
            qreal by = gs.p1.screenY;
            qreal rw = gs.p1.screenW;
            qreal pillarXL = cx - rw * 1.15;
            qreal pillarXR = cx + rw * 1.15;
            qreal pillarW = qMax(4.0, rw * 0.09);
            qreal archH = rw * 0.56;
            qreal beamH = qMax(14.0, rw * 0.17);
            qreal topY = by - archH;

            p.save();
            // Left & Right Checkered Race Pylons
            p.setBrush(QColor(20, 22, 28));
            p.setPen(QPen(QColor(218, 175, 92), 1.5));
            p.drawRect(QRectF(pillarXL - pillarW * 0.5, topY, pillarW, archH));
            p.drawRect(QRectF(pillarXR - pillarW * 0.5, topY, pillarW, archH));

            // Overhead Carbon & Champagne-Gold Banner Bridge
            QRectF bannerRect(pillarXL - pillarW * 0.5, topY, (pillarXR - pillarXL) + pillarW, beamH);
            QLinearGradient bGrad(bannerRect.topLeft(), bannerRect.bottomLeft());
            bGrad.setColorAt(0.0, QColor(28, 32, 40));
            bGrad.setColorAt(0.5, QColor(14, 16, 22));
            bGrad.setColorAt(1.0, QColor(24, 28, 36));
            p.setBrush(bGrad);
            p.setPen(QPen(isFinishArch ? QColor(255, 205, 55) : QColor(0, 230, 255), 2.0));
            p.drawRoundedRect(bannerRect, 4, 4);

            // Checkered strips on left and right ends of overhead bridge
            if (rw > 70) {
                int chkW = qMax(4, qRound(beamH * 0.35));
                for (int r = 0; r < 2; ++r) {
                    for (int c = 0; c < 4; ++c) {
                        p.fillRect(QRectF(bannerRect.left() + 4 + c * chkW, topY + 3 + r * chkW, chkW, chkW),
                                   ((r + c) % 2 == 0) ? Qt::white : Qt::black);
                        p.fillRect(QRectF(bannerRect.right() - 4 - (c + 1) * chkW, topY + 3 + r * chkW, chkW, chkW),
                                   ((r + c) % 2 == 0) ? Qt::white : Qt::black);
                    }
                }
            }

            // Banner Title Text & 5 FIA Starting / Finish Gantry Lights
            int fontPt = qBound(6, qRound(beamH * 0.34), 18);
            p.setFont(QFont("Arial", fontPt, QFont::Bold));
            p.setPen(isFinishArch ? QColor(255, 220, 80) : QColor(190, 248, 255));
            p.drawText(bannerRect, Qt::AlignCenter,
                       isFinishArch ? QString("FINISH LINE — GRAND PRIX (%1 CARS)").arg(player.totalRacers)
                                    : QString("START LINE — %1-CAR GRID").arg(player.totalRacers));

            qreal lightR = qBound(2.0, beamH * 0.14, 7.0);
            for (int l = -2; l <= 2; ++l) {
                QPointF lp(cx + l * rw * 0.14, bannerRect.bottom() + lightR + 2);
                p.setBrush((player.raceTime > 0.2 || isFinishArch) ? QColor(40, 245, 110) : QColor(255, 45, 45));
                p.setPen(QPen(QColor(20, 24, 30), 1));
                p.drawEllipse(lp, lightR, lightR);
            }
            p.restore();
        }
    }

    // 3D Crash Particles (Glowing friction sparks, crystalline glass shards, expanding smoke puffs)
    const QVector<CrashSpark>& sparks = engine.getSparks();
    for (const CrashSpark& spk : sparks) {
        if (spk.life <= 0) {
            continue;
        }
        qreal relZ = spk.worldZ - camZ;
        if (relZ < -totalTrackLen / 2) {
            relZ += totalTrackLen;
        }
        if (relZ > totalTrackLen / 2) {
            relZ -= totalTrackLen;
        }

        bool visibleInThisPass = isMirror ? (relZ < 0 && relZ > -2500) : (relZ > 0 && relZ < 5000);
        if (!visibleInThisPass) {
            continue;
        }

        qreal relCamZ = isMirror ? -relZ : relZ;
        if (relCamZ < 450) {
            continue; // Close-range collision sparks rendered on windshield layer
        }

        int n = qRound(relCamZ / (qreal)segLen);
        if (n < 0 || n >= segs.size()) {
            continue;
        }

        const RoadSegment& s = segs[n];
        qreal scale = s.p1.scale;
        qreal screenX = s.p1.screenX + (spk.x * s.p1.screenW);
        qreal screenY = s.p1.screenY - (scale * spk.y * (h / 2.0));

        qreal alphaRatio = spk.life / spk.maxLife;
        int alpha = qBound(0, (int)(alphaRatio * 255), 255);
        qreal drawSize = qMax(3.0, spk.size * scale * (w / 2.0) * 0.45);

        if (screenX >= -50 && screenX <= w + 50 && screenY >= -50 && screenY <= h + 50) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            if (spk.type == 0) {
                // Radiant golden metal friction spark
                QRadialGradient spkGrad(screenX, screenY, drawSize * 1.5);
                spkGrad.setColorAt(0.0, QColor(255, 255, 220, alpha));
                spkGrad.setColorAt(0.4, QColor(255, 190, 40, (int)(alpha * 0.85)));
                spkGrad.setColorAt(1.0, QColor(255, 90, 10, 0));
                p.setBrush(spkGrad);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(screenX, screenY), drawSize * 1.5, drawSize * 1.5);
            } else if (spk.type == 1) {
                // Crystalline shattered glass shard
                p.setPen(QColor(230, 245, 255, alpha));
                p.setBrush(QColor(200, 235, 255, (int)(alpha * 0.75)));
                QPolygonF shard;
                shard << QPointF(screenX - drawSize, screenY)
                      << QPointF(screenX, screenY - drawSize * 1.4)
                      << QPointF(screenX + drawSize * 0.8, screenY + drawSize * 0.6)
                      << QPointF(screenX - drawSize * 0.4, screenY + drawSize * 0.8);
                p.drawPolygon(shard);
            } else {
                // Expanding smoke / steam puff
                QRadialGradient smkGrad(screenX, screenY, drawSize * 2.2);
                smkGrad.setColorAt(0.0, QColor(210, 215, 225, (int)(alpha * 0.55)));
                smkGrad.setColorAt(0.6, QColor(160, 165, 175, (int)(alpha * 0.28)));
                smkGrad.setColorAt(1.0, QColor(130, 135, 145, 0));
                p.setBrush(smkGrad);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(screenX, screenY), drawSize * 2.2, drawSize * 1.8);
            }
            p.restore();
        }
    }
}
