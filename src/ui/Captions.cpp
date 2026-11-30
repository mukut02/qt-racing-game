#include "GameWindow.h"
#include "CaptionMath.h"
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QSettings>

// Sound-cue captions (plan G15). An option under Settings > Accessibility, off by default. Short text with an icon for
// the rival beside you, the horn, a crash, the kerb rumble, tyre squeal and gear shifts. Presentation only: it reads the
// player and the traffic and never writes them. Reduced motion: no fade. HUD size: the text and spacing follow it.

void GameWindow::updateCaptions(qreal rawDt) {
    if (!m_captionsOn) {
        m_captions.clear();
        return;
    }
    const PlayerCar& p = m_engine.getPlayer();
    captions::Inputs in;
    in.racing = raceLive() && !m_pauseOpen && !m_resultsOpen;
    in.kmh = p.speed;
    in.horn = p.hornActive;
    in.kerb = juice::kerbContact(p.x) || p.isOffroad;
    in.gear = p.gear;
    // The same slip value the audio mixer feeds the tyre squeal (see the frame loop).
    in.slip = qAbs(p.steerAngle) * qBound(0.0, (p.speed - 60.0) / 120.0, 1.0) * (p.isBraking ? 1.0 : 0.6);
    for (const NPCCar& n : m_engine.getTraffic()) {
        if (n.isOncoming) {
            continue;
        }
        in.rivals.append({n.x - p.x, n.worldZ - p.worldZ});
    }
    m_captions.update(rawDt, in);
}

void GameWindow::renderCaptions(QPainter& p) {
    if (!m_captionsOn || m_captions.visible().isEmpty()) {
        return;
    }
    const qreal s = qBound(0.75, m_hudScale, 1.5);
    QFont f = p.font();
    f.setBold(true);
    f.setPixelSize(qRound(15 * s));
    p.save();
    p.setFont(f);
    const QFontMetrics fm(f);
    const int pad = qRound(8 * s), gap = qRound(6 * s), rowH = fm.height() + 2 * pad / 2;
    // Bottom centre, clear of the top bar and the side panels. In the cockpit they sit just above the dashboard so they
    // never cover its screen.
    const int bottom = m_engine.getPlayer().thirdPersonView ? height() - qRound(120 * s) : qRound(height() * 0.58);
    int y = bottom - m_captions.visible().size() * (rowH + gap);
    for (const captions::Caption& c : m_captions.visible()) {
        const qreal a = captions::Tracker::alpha(c, m_reducedMotion);
        const int iconW = fm.horizontalAdvance(c.icon) + pad;
        const int w = iconW + fm.horizontalAdvance(c.text) + 2 * pad;
        const QRect r((width() - w) / 2, y, w, rowH);
        p.setOpacity(a);
        p.setPen(m_highContrast ? QPen(Qt::white, 2) : QPen(QColor(255, 255, 255, 90), 1));
        p.setBrush(QColor(0, 0, 0, m_highContrast ? 255 : 190));
        p.drawRoundedRect(r, 6 * s, 6 * s);
        p.setPen(m_colorBlind ? QColor(240, 228, 66) : QColor(255, 200, 60));
        p.drawText(QRect(r.left() + pad, r.top(), iconW, rowH), Qt::AlignVCenter | Qt::AlignLeft, c.icon);
        p.setPen(Qt::white);
        p.drawText(QRect(r.left() + pad + iconW, r.top(), w - iconW - pad, rowH), Qt::AlignVCenter | Qt::AlignLeft, c.text);
        y += rowH + gap;
    }
    p.restore();
}
