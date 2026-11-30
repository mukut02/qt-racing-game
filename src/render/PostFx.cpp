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

// ---------------------------------------------------------------------------
// Post-processing: cinematic elliptical vignette + per-time-of-day colour grade.
// The layer is rasterised once into a cached image and only rebuilt on resize
// or when the time of day / track theme changes, so it costs one blit per frame.
// ---------------------------------------------------------------------------
void RasterRenderer::renderPostFX(QPainter& p, const GameEngine& engine, int w, int h) {
    APEX_PROFILE(PostFx);
    if (w <= 0 || h <= 0) {
        return;
    }
    TimeOfDay tod = engine.getTimeOfDay();
    TrackTheme theme = engine.getCurrentTheme();
    qint64 key = ((qint64)w << 32) | ((qint64)h << 8) | ((qint64)tod << 4) | (qint64)theme;

    if (key != m_postFxKey || m_postFxOverlay.size() != QSize(w, h)) {
        m_postFxKey = key;
        m_postFxOverlay = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        m_postFxOverlay.fill(Qt::transparent);

        QPainter fx(&m_postFxOverlay);
        fx.setRenderHint(QPainter::Antialiasing, true);

        // 1. Subtle colour grade wash
        QColor grade;
        if (tod == TIME_NIGHT) {
            grade = (theme == THEME_NEON_METROPOLIS) ? QColor(60, 20, 110, 20) : QColor(20, 40, 95, 22);
        } else if (tod == TIME_SUNSET) {
            grade = QColor(255, 120, 40, 14);
        } else {
            grade = QColor(255, 236, 200, 8);
        }
        fx.fillRect(0, 0, w, h, grade);

        // 2. Elliptical cinematic vignette (darkens corners, focuses the eye on the road)
        fx.save();
        fx.translate(w / 2.0, h * 0.46);
        fx.scale((qreal)w / (qreal)h, 1.0);
        QRadialGradient vig(0, 0, h * 0.78);
        vig.setColorAt(0.0, QColor(0, 0, 0, 0));
        vig.setColorAt(0.58, QColor(0, 0, 0, 0));
        vig.setColorAt(0.85, QColor(0, 0, 0, 60));
        vig.setColorAt(1.0, QColor(0, 0, 0, 140));
        fx.fillRect(QRectF(-h, -h, 2.0 * h, 2.0 * h), vig);
        fx.restore();

        // 3. Soft sky glow band near the horizon (sun scatter) for day & sunset
        if (tod != TIME_NIGHT) {
            QLinearGradient glow(0, h * 0.20, 0, h * 0.48);
            QColor gc = (tod == TIME_SUNSET) ? QColor(255, 170, 90) : QColor(255, 250, 235);
            gc.setAlpha(0);
            glow.setColorAt(0.0, gc);
            gc.setAlpha(tod == TIME_SUNSET ? 30 : 18);
            glow.setColorAt(0.8, gc);
            gc.setAlpha(0);
            glow.setColorAt(1.0, gc);
            fx.fillRect(0, (int)(h * 0.20), w, (int)(h * 0.28), glow);
        }
        fx.end();
    }

    p.drawImage(0, 0, m_postFxOverlay);
}
