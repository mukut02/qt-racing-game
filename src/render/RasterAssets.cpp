#include "RasterAssets.h"
#include "FxRandom.h"
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QColor>
#include <QFont>
#include <QtMath>
#include "GameData.h"
#include <QRandomGenerator>
#include <QElapsedTimer>

RasterAssets& RasterAssets::instance() {
    static RasterAssets s_instance;
    return s_instance;
}

RasterAssets::RasterAssets() {
}

static qint64 s_initMs = 0;

qint64 RasterAssets::lastInitMs() {
    return s_initMs;
}

void RasterAssets::initialize() {
    QElapsedTimer timer;
    timer.start();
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
    generateGlassDirt();
    generateHeadlightBeam();
    generateWiperAndGlare();
    s_initMs = timer.elapsed();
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

namespace {
// The body paint of each sprite type, as in createVehicleSprite.
QColor baseBodyColor(VehicleType type) {
    switch (type) {
        case VEHICLE_SPORTS_RED: return QColor(220, 28, 34);
        case VEHICLE_SEDAN_SILVER: return QColor(118, 128, 142);
        case VEHICLE_SUV_BLACK: return QColor(28, 48, 38);
        case VEHICLE_COMPACT_BLUE: return QColor(235, 172, 38);
        default: return QColor(226, 229, 235);
    }
}
qreal hueDistance(qreal a, qreal b) { // degrees, 0..180
    qreal d = std::fabs(a - b);
    return d > 180.0 ? 360.0 - d : d;
}
} // namespace

QImage RasterAssets::recolourBody(const QImage& src, VehicleType type, QRgb targetMid) {
    QImage img = src.convertToFormat(QImage::Format_ARGB32); // straight alpha, so the colours can be edited directly
    const QColor base = baseBodyColor(type);
    const qreal bh = base.hsvHueF() * 360.0, bs = base.hsvSaturationF(), bv = base.valueF();
    const QColor target = QColor::fromRgb(targetMid);
    const qreal th = target.hsvHueF() < 0 ? 0.0 : target.hsvHueF() * 360.0, ts = target.hsvSaturationF(), tv = target.valueF();
    const bool coloured = bs >= 0.35; // red, green and amber bodies are found by hue; the silver one by being grey and mid-bright
    for (int y = 0; y < img.height(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const QRgb px = line[x];
            if (qAlpha(px) == 0) {
                continue;
            }
            const QColor c = QColor::fromRgb(px);
            const qreal s = c.hsvSaturationF(), v = c.valueF();
            if (coloured) {
                if (s < bs * 0.45 || hueDistance(c.hsvHueF() * 360.0, bh) > 18.0) {
                    continue;
                }
            } else {
                if (s > 0.28 || v < bv * 0.55 || v > std::min(1.0, bv * 1.45) || (c.hsvHueF() >= 0 && hueDistance(c.hsvHueF() * 360.0, bh) > 40.0 && s > 0.12)) {
                    continue;
                }
            }
            // Brightness: the body's own range maps onto the target's, so highlights and shade survive.
            const qreal nv = v <= bv ? (bv > 0.0 ? v * tv / bv : tv) : tv + (v - bv) * (1.0 - tv) / qMax(0.01, 1.0 - bv);
            const qreal ns = qBound(0.0, ts * (bs > 0.05 ? qMin(1.3, s / bs) : 1.0), 1.0);
            QColor out;
            out.setHsvF(th / 360.0, ns, qBound(0.0, nv, 1.0));
            line[x] = qRgba(out.red(), out.green(), out.blue(), qAlpha(px));
        }
    }
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

const QImage& RasterAssets::getLiveryVehicle(int carIdx, int livery, bool rearView, bool brakeLights, bool turnLeft, bool turnRight) const {
    carIdx = qBound(0, carIdx, kCarCount - 1);
    const VehicleType type = kCars[carIdx].sprite;
    const QImage& base = getVehicle(type, rearView, brakeLights, turnLeft, turnRight);
    livery = qBound(0, livery, kLiveriesPerCar - 1);
    const LiverySpec& l = kCars[carIdx].liveries[livery];
    if (!l.recolour) {
        return base;
    }
    const quint64 key = quint64(carIdx * kLiveriesPerCar + livery) * 100000ull + quint64((int)type * 1000 + (rearView ? 100 : 0) + (brakeLights ? 10 : 0) + (turnLeft ? 1 : (turnRight ? 2 : 0)));
    auto it = m_liverySprites.constFind(key);
    if (it != m_liverySprites.constEnd()) {
        return it.value();
    }
    return m_liverySprites.insert(key, recolourBody(base, type, l.bodyRgb | 0xFF000000u)).value();
}

const QImage& RasterAssets::getLiverySide(int carIdx, int livery, bool facingLeft) const {
    carIdx = qBound(0, carIdx, kCarCount - 1);
    const VehicleType type = kCars[carIdx].sprite;
    const QImage& base = getVehicleSide(type, facingLeft);
    livery = qBound(0, livery, kLiveriesPerCar - 1);
    const LiverySpec& l = kCars[carIdx].liveries[livery];
    if (!l.recolour) {
        return base;
    }
    const quint64 key = quint64(carIdx * kLiveriesPerCar + livery) * 100000ull + 50000ull + quint64((int)type * 10 + (facingLeft ? 1 : 0));
    auto it = m_liverySprites.constFind(key);
    if (it != m_liverySprites.constEnd()) {
        return it.value();
    }
    return m_liverySprites.insert(key, recolourBody(base, type, l.bodyRgb | 0xFF000000u)).value();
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
            int n = (assetRng().generate() % 24) - 12;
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
                int n = (assetRng().generate() % (noiseAmp * 2 + 1)) - noiseAmp;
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

namespace {

// One crack: a polyline with a tier (0 light, 1 medium, 2 heavy) and a stroke width. Each one is drawn with a dark shadow
// line offset a little, so it reads as a cut in the glass on any background.
struct CrackLine {
    QVector<QPointF> pts;
    int tier = 0;
    qreal width = 1.8;
};

// Radial cracks from an impact point, a few rings, and short branches. The generator is local and fixed-seeded, so the
// lines are the same every run and do not disturb the shared asset stream.
QVector<CrackLine> buildCrackLines(const QPointF& impact, int radialCount, qreal maxLen, quint32 seed) {
    QRandomGenerator rng(seed);
    QVector<CrackLine> lines;
    for (int i = 0; i < radialCount; ++i) {
        const int tier = (i < 8) ? 0 : (i < 14 ? 1 : 2);
        qreal rad = qDegreesToRadians(i * 360.0 / radialCount + (rng.bounded(-4, 5)));
        CrackLine c;
        c.tier = tier;
        c.width = 1.4 + rng.bounded(0, 8) * 0.1;
        QPointF cur = impact + QPointF(14.0 * qCos(rad), 14.0 * qSin(rad));
        c.pts << cur;
        qreal travelled = 0;
        const int steps = 4 + rng.bounded(0, 3);
        for (int s = 0; s < steps && travelled < maxLen; ++s) {
            rad += qDegreesToRadians(rng.bounded(-9, 10));
            const qreal len = 22.0 + rng.bounded(0, 27);
            cur += QPointF(len * qCos(rad), len * qSin(rad));
            travelled += len;
            c.pts << cur;
        }
        lines << c;
        // every third crack throws a short branch, which only the heavy stage shows
        if (i % 3 == 0 && c.pts.size() > 2) {
            const QPointF from = c.pts[c.pts.size() / 2];
            const qreal side = (rng.bounded(0, 2) == 0) ? 35.0 : -35.0;
            qreal br = rad + qDegreesToRadians(side);
            CrackLine b;
            b.tier = 2;
            b.width = 1.2;
            QPointF bc = from;
            b.pts << bc;
            for (int s = 0; s < 3; ++s) {
                br += qDegreesToRadians(rng.bounded(-8, 9));
                bc += QPointF(18.0 * qCos(br), 18.0 * qSin(br));
                b.pts << bc;
            }
            lines << b;
        }
    }
    // concentric fractures, jittered so they are not circles
    const qreal ringRadius[3] = {16.0, 38.0, 70.0};
    const int ringTier[3] = {0, 1, 2};
    for (int r = 0; r < 3; ++r) {
        CrackLine ring;
        ring.tier = ringTier[r];
        ring.width = 1.6;
        const int n = 26;
        for (int k = 0; k <= n; ++k) {
            const qreal a = qDegreesToRadians(k * 360.0 / n);
            const qreal rr = ringRadius[r] * (0.82 + rng.bounded(0, 37) * 0.01);
            ring.pts << impact + QPointF(rr * qCos(a), rr * qSin(a));
        }
        lines << ring;
    }
    return lines;
}

void paintCrackLines(QImage& img, const QVector<CrackLine>& lines, int maxTier) {
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    for (const CrackLine& c : lines) {
        if (c.tier > maxTier || c.pts.size() < 2) {
            continue;
        }
        QPainterPath path;
        path.moveTo(c.pts[0]);
        for (int k = 1; k < c.pts.size(); ++k) {
            path.lineTo(c.pts[k]);
        }
        // dark shadow under the glass edge, then the bright crack line itself
        p.setPen(QPen(QColor(10, 14, 22, 120), c.width + 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.save();
        p.translate(1.4, 1.6);
        p.drawPath(path);
        p.restore();
        p.setPen(QPen(QColor(238, 244, 250, 190), c.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    }
    p.end();
}

} // namespace

void RasterAssets::generateCrackTexture() {
    const int W = 600;
    const int H = 400;
    const QPointF impact(W / 2.0, H / 2.0);
    // One fixed line set: the stages are cumulative, so heavier damage only ever adds cracks to the lighter picture.
    const QVector<CrackLine> lines = buildCrackLines(impact, 22, 120.0, 0xC2AC4u);
    for (int stage = 0; stage < 3; ++stage) {
        m_windshieldCracks[stage] = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
        paintCrackLines(m_windshieldCracks[stage], lines, stage);
    }

    // The collision flash: a smaller star with fewer, longer radial cracks.
    const int S = 300;
    m_windshieldStarCrack = QImage(S, S, QImage::Format_ARGB32_Premultiplied);
    const QVector<CrackLine> star = buildCrackLines(QPointF(S / 2.0, S / 2.0), 9, 80.0, 0x57A2u);
    paintCrackLines(m_windshieldStarCrack, star, 2);
}

void RasterAssets::generateGlassDirt() {
    // Seeded speckle and a few smudges across the dash frame, with its own generator so no other sprite changes.
    const int W = 1280;
    const int H = 720;
    m_glassDirt = QImage(W, H, QImage::Format_ARGB32_Premultiplied);
    m_glassDirt.fill(Qt::transparent);
    QPainter p(&m_glassDirt);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    QRandomGenerator rng(0xD1274u);
    for (int i = 0; i < 1400; ++i) {
        const qreal r = 0.6 + rng.bounded(0, 19) * 0.1;
        p.setBrush(QColor(150, 142, 124, 18 + rng.bounded(0, 53)));
        p.drawEllipse(QPointF(rng.bounded(0, W), rng.bounded(0, H)), r, r * (0.7 + rng.bounded(0, 6) * 0.1));
    }
    for (int i = 0; i < 45; ++i) {
        const qreal r = 6.0 + rng.bounded(0, 13);
        const QPointF c(rng.bounded(0, W), rng.bounded(0, H));
        QRadialGradient smudge(c, r);
        smudge.setColorAt(0.0, QColor(92, 86, 74, 26));
        smudge.setColorAt(1.0, QColor(92, 86, 74, 0));
        p.setBrush(smudge);
        p.drawEllipse(c, r, r);
    }
    for (int i = 0; i < 24; ++i) {
        // bug splats: a dark centre with a pale rim
        const QPointF c(rng.bounded(0, W), rng.bounded(0, H));
        const qreal r = 1.8 + rng.bounded(0, 15) * 0.1;
        p.setBrush(QColor(255, 250, 235, 40));
        p.drawEllipse(c, r + 0.8, r + 0.8);
        p.setBrush(QColor(60, 52, 44, 110));
        p.drawEllipse(c, r, r);
    }
    p.end();
}
