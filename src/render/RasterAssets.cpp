#include "RasterAssets.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QColor>
#include <QFont>
#include <QtMath>
#include <QRandomGenerator>

RasterAssets& RasterAssets::instance() {
    static RasterAssets s_instance;
    return s_instance;
}

RasterAssets::RasterAssets() {
}

void RasterAssets::initialize() {
    generateCockpitAssets();
    generateSteeringWheel();
    generateSideMirrors();
    generateSideGlass();
    generateSidePOVs();
    generateRearCockpit();
    generateGauges();
    generateBackdrops();
    generateSceneryAssets();
    generateVehicles();
    generateSideVehicles();
    generateTextures();
    generateCrackTexture();
    generateHeadlightBeam();
    generateWiperAndGlare();
}

const QImage& RasterAssets::getBackdrop(TrackTheme theme, TimeOfDay tod) const {
    int key = (int)theme * 10 + (int)tod;
    auto it = m_backdrops.constFind(key);
    if (it != m_backdrops.constEnd()) {
        return it.value();
    }
    int fallbackKey = (int)theme * 10 + (int)TIME_SUNSET;
    auto itFb = m_backdrops.constFind(fallbackKey);
    if (itFb != m_backdrops.constEnd()) {
        return itFb.value();
    }
    return m_backdrops.constBegin().value();
}

const QImage& RasterAssets::getScenery(SceneryType type) const {
    auto it = m_scenery.constFind(type);
    if (it != m_scenery.constEnd()) {
        return it.value();
    }
    return m_scenery.constFind(SCENERY_PALM_TREE).value();
}

const QImage& RasterAssets::getGrassTexture(TrackTheme theme) const {
    switch (theme) {
        case THEME_ALPINE_CLIMB:
            return m_grassAlpineTex;
        case THEME_NEON_METROPOLIS:
            return m_grassNeonTex;
        case THEME_RED_ROCK:
            return m_grassDesertTex;
        case THEME_SUNSET_COAST:
        default:
            return m_grassSunsetTex;
    }
}

const QImage& RasterAssets::getVehicle(VehicleType type, bool rearView, bool brakeLights, bool turnLeft, bool turnRight) const {
    int key = (int)type * 1000 + (rearView ? 1 : 0) * 100 + (brakeLights ? 1 : 0) * 10 + (turnLeft ? 1 : (turnRight ? 2 : 0));
    auto it = m_vehicleSprites.constFind(key);
    if (it != m_vehicleSprites.constEnd()) {
        return it.value();
    }
    int fallbackKey = (int)type * 1000 + (rearView ? 1 : 0) * 100 + (brakeLights ? 1 : 0) * 10;
    auto itFallback = m_vehicleSprites.constFind(fallbackKey);
    if (itFallback != m_vehicleSprites.constEnd()) {
        return itFallback.value();
    }
    return m_vehicleSprites.constBegin().value();
}

const QImage& RasterAssets::getVehicleSide(VehicleType type, bool facingLeft) const {
    int key = (int)type * 10 + (facingLeft ? 1 : 0);
    auto it = m_vehicleSideSprites.constFind(key);
    if (it != m_vehicleSideSprites.constEnd()) {
        return it.value();
    }
    return m_vehicleSideSprites.constBegin().value();
}

void RasterAssets::generateTextures() {
    const int S = 256;
    m_asphaltTex = QImage(S, S, QImage::Format_ARGB32_Premultiplied);
    m_asphaltTex.fill(QColor(42, 44, 48));
    for (int y = 0; y < S; ++y) {
        QRgb* line = (QRgb*)m_asphaltTex.scanLine(y);
        for (int x = 0; x < S; ++x) {
            int n = (QRandomGenerator::global()->generate() % 24) - 12;
            int r = qBound(0, 42 + n, 255);
            int g = qBound(0, 44 + n, 255);
            int b = qBound(0, 48 + n, 255);
            line[x] = qRgba(r, g, b, 255);
        }
    }

    auto makeTerrainTex = [](const QColor& baseCol, int noiseAmp) {
        QImage t(S, S, QImage::Format_ARGB32_Premultiplied);
        t.fill(baseCol);
        for (int y = 0; y < S; ++y) {
            QRgb* line = (QRgb*)t.scanLine(y);
            for (int x = 0; x < S; ++x) {
                int n = (QRandomGenerator::global()->generate() % (noiseAmp * 2 + 1)) - noiseAmp;
                int r = qBound(0, baseCol.red() + n, 255);
                int g = qBound(0, baseCol.green() + n, 255);
                int b = qBound(0, baseCol.blue() + n, 255);
                line[x] = qRgba(r, g, b, 255);
            }
        }
        return t;
    };

    m_grassSunsetTex = makeTerrainTex(QColor(65, 88, 48), 16);
    m_grassAlpineTex = makeTerrainTex(QColor(52, 75, 45), 20);
    m_grassNeonTex = makeTerrainTex(QColor(22, 24, 35), 10);
    m_grassDesertTex = makeTerrainTex(QColor(165, 115, 68), 22);
}

void RasterAssets::generateCrackTexture() {
    const int W = 600;
    const int H = 400;
    m_windshieldCrack = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_windshieldCrack.fill(Qt::transparent);
    QPainter p(&m_windshieldCrack);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPointF impact(W / 2.0, H / 2.0);
    p.setPen(QPen(QColor(255, 255, 255, 220), 2));

    p.drawEllipse(impact, 14, 14);
    p.drawEllipse(impact, 26, 26);

    for (int a = 0; a < 360; a += 30) {
        qreal rad = qDegreesToRadians((qreal)a);
        QPointF cur = impact;
        for (int step = 0; step < 5; ++step) {
            rad += qDegreesToRadians((qreal)((QRandomGenerator::global()->generate() % 20) - 10));
            qreal len = 25.0 + (QRandomGenerator::global()->generate() % 35);
            QPointF next = cur + QPointF(len * qCos(rad), len * qSin(rad));
            p.drawLine(cur, next);
            cur = next;
        }
    }
    p.end();
}
