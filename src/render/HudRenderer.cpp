#include "RasterRenderer.h"
#include "FrameProfiler.h"
#include "Tuning.h"
#include "NetworkManager.h"
#include "TyreFuel.h"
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

// The camera button names the view the C key switches TO. In chase view that is the cockpit; in the cockpit it is only a
// small "CHASE [C]" hint for the first six seconds of a race, so the top bar stays clear afterwards.
QString RasterRenderer::cameraHintText(const PlayerCar& player) {
    if (player.thirdPersonView) {
        return QStringLiteral("1ST PERSON VIEW [C]");
    }
    if (player.raceTime < 6.0 && !player.raceFinished) {
        return QStringLiteral("CHASE [C]");
    }
    return QString();
}

void RasterRenderer::renderInfotainmentScreen(QPainter& p, const GameEngine& engine, const QRect& screenRect) {
    p.save();
    p.setClipRect(screenRect);

    // Near-black background with a slight blue tint.
    p.fillRect(screenRect, QColor(8, 12, 18));

    const InfotainmentState& info = engine.getInfotainment();
    const PlayerCar& player = engine.getRenderPlayer();

    int sx = screenRect.left();
    int sy = screenRect.top();
    int sw = screenRect.width();
    int sh = screenRect.height();

    // -------------------------------------------------------------
    // TOP NAVIGATION TAB BAR (Height: 22 px)
    // -------------------------------------------------------------
    QRect tabStrip(sx, sy, sw, 22);
    p.fillRect(tabStrip, QColor(14, 18, 26));
    p.setPen(QColor(35, 45, 60));
    p.drawLine(sx, sy + 22, sx + sw, sy + 22);

    struct TabInfo {
        InfotainmentMode mode;
        QString title;
    } tabs[4] = {
        {INFO_MODE_WEB, "WEB"},
        {INFO_MODE_MUSIC, "MUSIC"},
        {INFO_MODE_RADAR, "GPS"},
        {INFO_MODE_CAR, "CAR"}};

    int tabW = sw / 4;
    QFont tabFont("Arial", 7, QFont::Bold);
    p.setFont(tabFont);

    for (int t = 0; t < 4; ++t) {
        int tx = sx + t * tabW;
        QRect tRect(tx, sy, tabW, 22);
        bool isActive = (info.mode == tabs[t].mode);

        if (isActive) {
            p.fillRect(tRect, QColor(22, 30, 44));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 240, 255));
            p.drawRect(tx + 4, sy + 20, tabW - 8, 2); // Neon active underline
            p.setPen(QColor(0, 240, 255));
        } else {
            p.setPen(QColor(130, 145, 170));
        }
        p.drawText(tRect, Qt::AlignCenter, tabs[t].title);
    }

    int contentY = sy + 24;

    // -------------------------------------------------------------
    // 1. MODE: WEB BROWSER
    // -------------------------------------------------------------
    if (info.mode == INFO_MODE_WEB) {
        // Browser URL & Navigation Bar (Height: 20 px)
        QRect urlBar(sx + 4, contentY + 2, sw - 8, 19);
        p.setBrush(QColor(18, 24, 34));
        p.setPen(QPen(QColor(42, 54, 72), 1));
        p.drawRoundedRect(urlBar, 4, 4);

        // Security Lock Icon & URL
        p.setPen(QColor(0, 220, 120));
        QFont urlFont("Arial", 6, QFont::Bold);
        p.setFont(urlFont);
        p.drawText(urlBar.left() + 6, urlBar.top() + 13, "SSL");

        p.setPen(QColor(190, 215, 245));
        p.drawText(QRect(urlBar.left() + 28, urlBar.top(), urlBar.width() - 60, 19), Qt::AlignVCenter | Qt::AlignLeft, info.currentUrl);

        // Refresh icon
        p.setPen(QColor(110, 130, 160));
        p.drawText(urlBar.right() - 28, urlBar.top() + 13, "SYNC");

        // Bookmark Category Pills (Height: 17 px)
        int catY = contentY + 24;
        struct CatPill {
            int page;
            QString label;
            QColor col;
        } pills[4] = {
            {0, "FEED", QColor(0, 220, 255)},
            {1, "NEWS", QColor(255, 180, 40)},
            {2, "WX", QColor(80, 220, 120)},
            {3, "SPEC", QColor(255, 70, 70)}};

        int pillW = (sw - 18) / 4;
        for (int c = 0; c < 4; ++c) {
            int px = sx + 4 + c * (pillW + 3);
            QRect pRect(px, catY, pillW, 16);
            bool isCurPage = (info.currentWebPage == pills[c].page);
            p.setBrush(isCurPage ? QColor(pills[c].col.red(), pills[c].col.green(), pills[c].col.blue(), 55) : QColor(16, 20, 28));
            p.setPen(QPen(isCurPage ? pills[c].col : QColor(36, 44, 58), 1));
            p.drawRoundedRect(pRect, 3, 3);

            QFont pf("Arial", 6, QFont::Bold);
            p.setFont(pf);
            p.setPen(isCurPage ? Qt::white : QColor(140, 155, 175));
            p.drawText(pRect, Qt::AlignCenter, pills[c].label);
        }

        // Web Page Body Content
        int pageY = catY + 19;
        int pageH = sh - (pageY - sy) - 4;
        QRect pageRect(sx + 4, pageY, sw - 8, pageH);
        p.fillRect(pageRect, QColor(12, 16, 24));
        p.setPen(QPen(QColor(28, 36, 48), 1));
        p.drawRect(pageRect);

        if (info.currentWebPage == 0) {
            // PAGE 0: "Speedr" Live Highway Driver Social Feed
            QFont postF("Arial", 6, QFont::Normal);
            p.setFont(postF);

            struct Post {
                QString user;
                QString msg;
                QString time;
                QColor tagCol;
            } posts[3] = {
                {"@HighwayPatrol", "ALERT: Speed enforcement active Sec 2. Limit 120.", "1m", QColor(255, 190, 40)},
                {"@TurboGT_Driver", "Clocked 294 km/h through coastal sweep!", "2m", QColor(0, 240, 255)},
                {"@TruckerDave", "Heavy freight in lane 3. Pass on left lanes.", "4m", QColor(80, 220, 120)}};

            int postH = pageH / 3;
            for (int i = 0; i < 3; ++i) {
                int py = pageY + i * postH;
                if (i > 0) {
                    p.setPen(QColor(24, 30, 42));
                    p.drawLine(pageRect.left() + 4, py, pageRect.right() - 4, py);
                }
                // Avatar badge
                p.setBrush(posts[i].tagCol);
                p.setPen(Qt::NoPen);
                p.drawEllipse(pageRect.left() + 5, py + 3, 10, 10);

                QFont uf("Arial", 6, QFont::Bold);
                p.setFont(uf);
                p.setPen(posts[i].tagCol);
                p.drawText(pageRect.left() + 19, py + 11, posts[i].user);

                p.setPen(QColor(110, 125, 145));
                p.setFont(postF);
                p.drawText(pageRect.right() - 22, py + 11, posts[i].time);

                p.setPen(QColor(210, 225, 240));
                p.drawText(QRect(pageRect.left() + 5, py + 13, pageRect.width() - 10, 13), Qt::AlignLeft | Qt::AlignVCenter, posts[i].msg);
            }
        } else if (info.currentWebPage == 1) {
            // PAGE 1: Global Leaderboards & Racing News
            QFont nhf("Arial", 6, QFont::Bold);
            p.setFont(nhf);
            p.setPen(QColor(255, 210, 50));
            p.drawText(pageRect.left() + 6, pageY + 12, "★ WORLD SPEEDWAY PURSUIT ★");

            QFont tf("Arial", 6, QFont::Normal);
            p.setFont(tf);
            p.setPen(QColor(180, 195, 215));

            p.drawText(pageRect.left() + 6, pageY + 26, QString("1. GhostRider (PRO) - 312 KM/H • 148K PTS"));
            p.drawText(pageRect.left() + 6, pageY + 39, QString("2. CyberDrifter - 298 KM/H • 112K PTS"));

            // Current player's live ranking
            p.setPen(QColor(0, 240, 255));
            QFont yf("Arial", 6, QFont::Bold);
            p.setFont(yf);
            p.drawText(pageRect.left() + 6, pageY + 53, QString("3. [YOU] Apex - %1 KM/H • %2 PTS").arg((int)player.speed).arg(player.score));

            p.setPen(QColor(130, 145, 165));
            p.setFont(tf);
            p.drawText(pageRect.left() + 6, pageY + 66, "Breaking: Clear skies on Pacific Coast Highway.");
        } else if (info.currentWebPage == 2) {
            // PAGE 2: Highway Satellite Doppler Weather Radar
            int radarRadius = qMin(pageH / 2 - 4, 28);
            int rcx = pageRect.left() + radarRadius + 8;
            int rcy = pageY + pageH / 2;

            // Doppler rings
            p.setBrush(QColor(10, 24, 18));
            p.setPen(QPen(QColor(30, 90, 60), 1));
            p.drawEllipse(QPoint(rcx, rcy), radarRadius, radarRadius);
            p.drawEllipse(QPoint(rcx, rcy), radarRadius / 2, radarRadius / 2);
            p.drawLine(rcx - radarRadius, rcy, rcx + radarRadius, rcy);
            p.drawLine(rcx, rcy - radarRadius, rcx, rcy + radarRadius);

            // Rotating sweep line
            qreal sweepAngle = info.webAnimTimer * 2.8;
            p.setPen(QPen(QColor(40, 255, 120), 1.5));
            p.drawLine(rcx, rcy, rcx + qCos(sweepAngle) * radarRadius, rcy + qSin(sweepAngle) * radarRadius);

            // Telemetry readouts on right
            int wxX = rcx + radarRadius + 10;
            QFont wf("Arial", 6, QFont::Bold);
            p.setFont(wf);
            p.setPen(QColor(80, 240, 140));
            p.drawText(wxX, pageY + 13, "DOPPLER SATELLITE: CLEAR");

            QFont wsf("Arial", 6, QFont::Normal);
            p.setFont(wsf);
            p.setPen(QColor(185, 205, 225));
            p.drawText(wxX, pageY + 26, "Surface Temp: 24°C • Grip: 98%");
            p.drawText(wxX, pageY + 39, "Wind: 14 KM/H WNW • Gusts: 20");
            p.drawText(wxX, pageY + 52, "Visibility: 10+ KM • Precip: 0%");
            p.drawText(wxX, pageY + 65, "Status: OPTIMAL TRACK COND.");
        } else {
            // PAGE 3: Supercar Wiki & Engine Specs
            QFont shf("Arial", 6, QFont::Bold);
            p.setFont(shf);
            p.setPen(QColor(255, 75, 75));
            p.drawText(pageRect.left() + 6, pageY + 13, "APEX GT-R // 4.0L TWIN-TURBO V8");

            QFont sf("Arial", 6, QFont::Normal);
            p.setFont(sf);
            p.setPen(QColor(190, 205, 225));
            p.drawText(pageRect.left() + 6, pageY + 26, "Power: 740 HP @ 7,800 RPM • 850 Nm");
            p.drawText(pageRect.left() + 6, pageY + 39, QString("Live Boost: %1 PSI • RPM: %2").arg(QString::number(player.boostBar * 22.0, 'f', 1)).arg((int)player.rpm));
            p.drawText(pageRect.left() + 6, pageY + 52, "Oil Temp: 94°C • Coolant: 89°C");
            p.drawText(pageRect.left() + 6, pageY + 65, "Tire Press: 34 PSI (FL/FR/RL/RR)");
        }
    }
    // -------------------------------------------------------------
    // 2. MODE: MUSIC PLAYER
    // -------------------------------------------------------------
    else if (info.mode == INFO_MODE_MUSIC) {
        struct TrackMeta {
            QString title;
            QString artist;
            QString album;
            QColor accent;
        } songList[4] = {
            {"MIDNIGHT HIGHWAY 101", "Apex Synth Collective", "Neon Horizon", QColor(0, 240, 255)},
            {"TURBO OUTRUN 84", "Kavinsky Soundworks", "Redline Velocity", QColor(255, 60, 160)},
            {"PACIFIC SUNSET CHILL", "Sunset Dreamwave", "Golden Memories", QColor(255, 180, 40)},
            {"NEO MATRIX OVERDRIVE", "Tokyo Cyber Knights", "Expressway Run", QColor(80, 255, 120)}};

        const TrackMeta& curSong = songList[info.currentTrack];

        // Album Art Thumbnail (Left: 52x52 px)
        QRect artRect(sx + 10, contentY + 8, 52, 52);
        p.fillRect(artRect, QColor(14, 18, 28));
        p.setPen(QPen(curSong.accent, 1.5));
        p.drawRoundedRect(artRect, 4, 4);

        // Procedural retro album art (neon sun & wireframe grid)
        p.save();
        p.setClipRect(artRect);
        p.setBrush(curSong.accent);
        p.setPen(Qt::NoPen);
        p.drawEllipse(artRect.center().x(), artRect.center().y() - 5, 16, 16); // Sun
        p.setPen(QColor(255, 255, 255, 120));
        for (int gy = artRect.center().y(); gy < artRect.bottom(); gy += 6) {
            p.drawLine(artRect.left(), gy, artRect.right(), gy); // Grid
        }
        p.restore();

        // Play status badge below album art
        QRect playBadge(sx + 10, contentY + 64, 52, 14);
        p.setBrush(info.isPlaying ? QColor(20, 80, 45) : QColor(80, 50, 20));
        p.setPen(QPen(info.isPlaying ? QColor(40, 230, 90) : QColor(240, 160, 40), 1));
        p.drawRoundedRect(playBadge, 3, 3);
        QFont pbf("Arial", 5, QFont::Bold);
        p.setFont(pbf);
        p.setPen(Qt::white);
        p.drawText(playBadge, Qt::AlignCenter, info.isPlaying ? "PLAYING" : "PAUSED");

        // Song Title & Artist (Right of album art)
        int infoX = sx + 70;
        QFont titleFont("Arial", 8, QFont::Bold);
        p.setFont(titleFont);
        p.setPen(Qt::white);
        p.drawText(infoX, contentY + 16, curSong.title);

        QFont artFont("Arial", 6, QFont::Normal);
        p.setFont(artFont);
        p.setPen(QColor(165, 185, 210));
        p.drawText(infoX, contentY + 28, QString("%1 • %2").arg(curSong.artist).arg(curSong.album));

        // 16-Band Animated Visualizer Spectrum (Jumping bars to the beat!)
        int vizX = infoX;
        int vizY = contentY + 34;
        int vizW = sw - (vizX - sx) - 12;
        int vizH = 24;
        int barW = (vizW - 15 * 2) / 16;

        for (int b = 0; b < 16; ++b) {
            int bx = vizX + b * (barW + 2);
            qreal lvl = info.isPlaying ? qBound(0.08, (qreal)info.visualizer[b], 1.0) : 0.05;
            int bh = qRound(lvl * vizH);
            int by = vizY + vizH - bh;

            QLinearGradient barGrad(bx, by, bx, vizY + vizH);
            barGrad.setColorAt(0.0, (b < 4) ? QColor(0, 240, 255) : ((b < 11) ? QColor(255, 220, 40) : QColor(255, 60, 140)));
            barGrad.setColorAt(1.0, QColor(20, 30, 50));
            p.fillRect(bx, by, barW, bh, barGrad);
        }

        // Scrubber Progress Bar & Timestamps
        int scrubY = contentY + 84;
        int scrubW = sw - 24;
        QRect scrubRect(sx + 12, scrubY, scrubW, 5);
        p.fillRect(scrubRect, QColor(24, 30, 42));

        qreal progress = qBound(0.0, info.trackElapsed / info.trackDuration, 1.0);
        int fillW = qRound(scrubW * progress);
        p.fillRect(sx + 12, scrubY, fillW, 5, curSong.accent);

        QFont timeFont("Arial", 5, QFont::Normal);
        p.setFont(timeFont);
        p.setPen(QColor(135, 150, 175));
        int elMin = (int)info.trackElapsed / 60;
        int elSec = (int)info.trackElapsed % 60;
        int durMin = (int)info.trackDuration / 60;
        int durSec = (int)info.trackDuration % 60;
        p.drawText(sx + 12, scrubY + 14, QString("%1:%2").arg(elMin).arg(elSec, 2, 10, QChar('0')));
        p.drawText(sx + scrubW - 18, scrubY + 14, QString("%1:%2").arg(durMin).arg(durSec, 2, 10, QChar('0')));

        // Interactive Media Control Buttons: [ |◀ PREV ] [ ▶ PLAY/PAUSE ] [ NEXT ▶| ]
        int btnW = 55;
        int btnH = 18;
        int btnY = scrubY + 18;
        int btnStartX = (sw - (3 * btnW + 2 * 10)) / 2 + sx;

        // Prev button
        QRect prevBtn(btnStartX, btnY, btnW, btnH);
        p.setBrush(QColor(22, 28, 40));
        p.setPen(QPen(QColor(42, 54, 72), 1));
        p.drawRoundedRect(prevBtn, 3, 3);
        QFont ctlFont("Arial", 6, QFont::Bold);
        p.setFont(ctlFont);
        p.setPen(Qt::white);
        p.drawText(prevBtn, Qt::AlignCenter, "|◀ PREV");

        // Play/Pause button
        QRect playBtn(btnStartX + btnW + 10, btnY, btnW, btnH);
        p.setBrush(curSong.accent);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(playBtn, 3, 3);
        p.setPen(QColor(10, 14, 22));
        p.drawText(playBtn, Qt::AlignCenter, info.isPlaying ? "PAUSE" : "PLAY");

        // Next button
        QRect nextBtn(btnStartX + 2 * (btnW + 10), btnY, btnW, btnH);
        p.setBrush(QColor(22, 28, 40));
        p.setPen(QPen(QColor(42, 54, 72), 1));
        p.drawRoundedRect(nextBtn, 3, 3);
        p.setPen(Qt::white);
        p.drawText(nextBtn, Qt::AlignCenter, "NEXT ▶|");

        // Volume Indicator
        p.setPen(QColor(120, 140, 165));
        p.drawText(sx + sw - 60, btnY + 12, QString("VOL %1%").arg((int)(info.volume * 100)));
    }
    // -------------------------------------------------------------
    // 3. MODE: GPS RADAR
    // -------------------------------------------------------------
    else if (info.mode == INFO_MODE_RADAR) {
        QRect radarRect(sx + 8, contentY + 4, sw - 16, sh - 32);
        p.setBrush(QColor(14, 20, 30));
        p.setPen(QPen(QColor(35, 48, 68), 1));
        p.drawRoundedRect(radarRect, 6, 6);

        p.setPen(QPen(QColor(0, 220, 255, 180), 3));
        int currentSegIdx = (int)(player.worldZ / engine.getTrack().getInfo().segmentLength);

        qreal rx = radarRect.center().x();
        qreal ry = radarRect.bottom() - 15;
        QPainterPath radarRoad;
        radarRoad.moveTo(rx, ry);
        qreal curX = rx;
        for (int step = 0; step < 24; ++step) {
            const RoadSegment& s = engine.getTrack().getSegment(currentSegIdx + step * 2);
            curX += s.curve * 2.2;
            ry -= (radarRect.height() - 25) / 24.0;
            radarRoad.lineTo(curX, ry);
        }
        p.drawPath(radarRoad);

        p.setBrush(QColor(50, 255, 120));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(rx + player.x * 24.0, radarRect.bottom() - 15), 5, 5);

        for (const NPCCar& npc : engine.getRenderTraffic()) {
            qreal relZ = npc.worldZ - player.worldZ;
            if (relZ > 0 && relZ < 2400) {
                qreal dotY = (radarRect.bottom() - 15) - (relZ / 2400.0) * (radarRect.height() - 30);
                qreal dotX = rx + npc.x * 28.0;
                if (npc.isRemotePlayer) {
                    p.setBrush(QColor(0, 240, 255));
                    p.setPen(QPen(Qt::white, 1.2));
                    p.drawRect(QRectF(dotX - 3.5, dotY - 3.5, 7, 7));
                    p.setPen(Qt::NoPen);
                } else {
                    p.setBrush(QColor(255, 60, 60));
                    p.drawEllipse(QPointF(dotX, dotY), 4, 4);
                }
            }
        }

        const RoadSegment& cseg = engine.getTrack().findSegment(player.worldZ);
        p.setPen(QColor(0, 240, 255));
        QFont rf("Arial", 7, QFont::Bold);
        p.setFont(rf);
        p.drawText(radarRect.left() + 8, radarRect.top() + 14, QString("GPS LIVE • SEC %1: %2").arg(player.currentSector).arg(cseg.sectorName));
    }
    // -------------------------------------------------------------
    // 4. MODE: CAR DIAGNOSTICS & TELEMETRY
    // -------------------------------------------------------------
    else {
        // One row under the other, each drawn only while it still fits: the screen is small on small windows, so the rows
        // are in order of importance (plan D8: the Endurance tyre line comes right under the health bar).
        const int tx = sx + 12, tw = sw - 24, bottom = screenRect.bottom() - 2;
        int y = contentY + 4;
        auto fits = [&](int rowHeight) { return y + rowHeight <= bottom; };
        auto label = [&](const QString& text, int pointSize, const QColor& color, int rowHeight) {
            p.setFont(QFont("Arial", pointSize, QFont::Bold));
            p.setPen(color);
            p.drawText(QRect(tx, y, tw, rowHeight), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, text);
            y += rowHeight;
        };
        auto bar = [&](qreal fill, const QBrush& brush, int barHeight) {
            p.fillRect(QRect(tx, y, tw, barHeight), QColor(25, 30, 40));
            p.fillRect(QRect(tx, y, qRound(tw * qBound(0.0, fill, 1.0)), barHeight), brush);
            y += barHeight + 3;
        };
        const QColor dim(150, 165, 185);

        // Health bar
        if (fits(23)) {
            label(QString("CAR HEALTH: %1%").arg(player.health), 7, QColor(170, 185, 205), 12);
            const QColor hCol = (player.health > 60) ? QColor(40, 220, 80) : ((player.health > 30) ? QColor(245, 180, 30) : QColor(240, 35, 35));
            bar(player.health / 100.0, hCol, 8);
        }
        // Endurance tyres and fuel (plan D8): the same line the third-person pod shows
        if (engine.tyresFuelEnabled() && fits(13)) {
            const bool warn = tyrefuel::hudWarn(player.tyreWear, player.fuel, player.pitStopTimer);
            label(tyrefuel::hudLine(player.tyreCompound, player.tyreWear, player.fuel, player.pitStopTimer), 7,
                  warn ? QColor(255, 90, 80) : QColor(165, 180, 200), 13);
        }
        // Alert banner, when the HUD's own banner queue is not showing announcements (plan G7)
        if (!m_hud.bannerQueue && !player.lastAnnouncement.isEmpty() && fits(22)) {
            const QRect alertRect(tx, y + 1, tw, 20);
            p.setBrush(QColor(210, 35, 35, 220));
            p.setPen(QPen(QColor(255, 220, 60), 2));
            p.drawRoundedRect(alertRect, 4, 4);
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(alertRect, Qt::AlignCenter, player.lastAnnouncement);
            y += 23;
        }
        // Crashes and near-miss combo
        if (fits(14)) {
            label(QString("CRASHES: %1   COMBO: x%2").arg(player.crashCount).arg(player.nearMissCombo), 8, QColor(230, 235, 245), 14);
        }
        // Boost bar
        if (fits(21)) {
            label("TURBO CHARGER", 7, dim, 11);
            QLinearGradient bGrad(tx, 0, tx + tw, 0);
            bGrad.setColorAt(0.0, QColor(0, 200, 255));
            bGrad.setColorAt(0.7, QColor(255, 200, 40));
            bGrad.setColorAt(1.0, QColor(255, 40, 40));
            bar(player.boostBar, bGrad, 7);
        }
        // Slipstream gauge: fills while drafting behind a car ahead
        if (fits(18)) {
            label("SLIPSTREAM", 7, dim, 11);
            bar(player.slipstreamStrength, QColor(0, 240, 255), 4);
        }
        if (fits(14)) {
            label(QString("SCORE: %1  |  DISTANCE: %2 KM").arg(player.score).arg(QString::number(player.distanceTraveled, 'f', 1)), 8,
                  QColor(0, 240, 255), 14);
        }
        if (fits(13)) {
            label(QString("G-FORCE DYNAMICS: PITCH %1G \u2022 ROLL %2G").arg(QString::number(player.pitchG, 'f', 2)).arg(QString::number(player.rollG, 'f', 2)),
                  7, QColor(120, 140, 165), 13);
        }
    }

    p.restore();
}

// ---------------------------------------------------------------------------
// HUD style: every widget is a hudPanel (dark glass, thin edge, a short accent stripe on the left) with text drawn by
// hudText, so size, weight and colour come from one place.
// ---------------------------------------------------------------------------
static void hudPanel(QPainter& p, const QRect& r, const QColor& accent, const QColor& fill = QColor(14, 20, 30, 225)) {
    p.setBrush(fill);
    p.setPen(QPen(QColor(70, 90, 120, 150), 1.0));
    p.drawRoundedRect(r, 5, 5);
    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    p.drawRoundedRect(QRect(r.left() + 1, r.top() + 3, 3, r.height() - 6), 1.5, 1.5);
}

static void hudText(QPainter& p, const QRect& r, const QString& s, int pointSize, QFont::Weight weight, const QColor& c, Qt::Alignment a) {
    p.setFont(QFont("Arial", pointSize, weight));
    p.setPen(c);
    p.drawText(r, a | Qt::TextSingleLine, s);
}

// The nitro meter's spot: the bottom row of the top bar, between the centre pod and the health bar. Empty (null rect)
// when the window is too narrow to hold it.
static QRect hudNitroSlot(int w) {
    const int x0 = w / 2 + 170, x1 = w - 16 - 124 - 112 - 10; // right of the centre pod, left of the hits count
    return x1 - x0 >= 90 ? QRect(x0, 30, qMin(170, x1 - x0), 17) : QRect();
}

static QColor hudMix(const QColor& a, const QColor& b, qreal t) {
    const qreal k = qBound(0.0, t, 1.0);
    return QColor(qRound(a.red() + (b.red() - a.red()) * k), qRound(a.green() + (b.green() - a.green()) * k),
                  qRound(a.blue() + (b.blue() - a.blue()) * k), qRound(a.alpha() + (b.alpha() - a.alpha()) * k));
}

// A slanted block, leaning forward like the segments of an arcade boost gauge.
static QPolygonF hudSlant(qreal x, qreal top, qreal width, qreal height, qreal skew) {
    return QPolygonF({QPointF(x + skew, top), QPointF(x + skew + width, top), QPointF(x + width, top + height), QPointF(x, top + height)});
}

struct NitroMeterState {
    qreal bar = 0;      // 0..1
    qreal relockAt = 0; // a dry bar unlocks again at this level
    bool burning = false;
    bool locked = false;
    qreal time = 0; // drives the pulses; frozen when the race clock is
    bool still = false; // reduced motion: no pulse, sweep or flash
    QColor bad;         // the locked colour (follows the colour-blind setting)
};

// Nitro meter: slanted segments from deep blue to ice white. Burning pulses a glow and runs a highlight along the lit
// segments; a dry bar turns red, says WAIT and marks the level where it unlocks; a full bar flashes and says MAX.
static void drawNitroMeter(QPainter& p, const QRect& r, const NitroMeterState& s) {
    const qreal bar = qBound(0.0, s.bar, 1.0);
    const bool full = !s.burning && !s.locked && bar >= 0.999;
    const qreal wave = s.still ? 1.0 : 0.5 + 0.5 * qSin(s.time * (s.burning ? 16.0 : 7.0)); // 0..1
    const QColor ice(210, 248, 255);
    const QColor accent = s.locked ? s.bad : (s.burning || full ? hudMix(QColor(0, 200, 255), ice, wave) : QColor(0, 170, 255));

    p.save();
    if (s.burning || full) { // soft glow: wider and fainter strokes around the panel
        for (int ring = 3; ring >= 1; --ring) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(0, 220, 255, qRound((18 + 40 * wave) / ring)), ring * 1.6));
            p.drawRoundedRect(r, 5, 5);
        }
    }
    hudPanel(p, r, accent, s.burning ? QColor(8, 40, 66, 235) : (s.locked ? QColor(40, 12, 16, 230) : QColor(14, 20, 30, 230)));
    if (s.burning || full) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(accent, 1.4));
        p.drawRoundedRect(r, 5, 5);
    }

    // Lightning bolt, then the state word.
    const qreal bx = r.left() + 7, by = r.top() + 3, bh = r.height() - 6;
    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    p.drawPolygon(QPolygonF({QPointF(bx + 5, by), QPointF(bx, by + bh * 0.58), QPointF(bx + 3.5, by + bh * 0.58), QPointF(bx + 2.5, by + bh),
                             QPointF(bx + 8, by + bh * 0.40), QPointF(bx + 4.5, by + bh * 0.40)}));
    const QString word = s.locked ? "WAIT" : (full ? "MAX" : "NITRO");
    hudText(p, QRect(r.left() + 18, r.top(), 38, r.height()), word, 7, QFont::Black, s.locked ? hudMix(s.bad, Qt::white, 0.35 * wave) : ice,
            Qt::AlignLeft | Qt::AlignVCenter);

    const qreal left = r.left() + 57, trackW = r.right() - 5 - left, top = r.top() + 3.5, height = r.height() - 7;
    const qreal skew = 4.0, gap = 2.0;
    const int count = qBound(5, int(trackW / 9.0), 12);
    const qreal pitch = (trackW - skew + gap) / count, segW = pitch - gap;
    const qreal sweep = std::fmod(s.time * 22.0, count + 4.0) - 2.0; // the highlight's position, in segments
    p.setPen(Qt::NoPen); // hudText left its pen behind, which would outline every segment
    for (int i = 0; i < count; ++i) {
        const qreal x = left + i * pitch;
        p.setBrush(s.locked ? QColor(70, 28, 34) : QColor(30, 42, 60));
        p.drawPolygon(hudSlant(x, top, segW, height, skew));
        const qreal fill = qBound(0.0, bar * count - i, 1.0);
        if (fill <= 0.0) {
            continue;
        }
        const qreal along = qreal(i) / qMax(1, count - 1);
        QColor c = along < 0.6 ? hudMix(QColor(35, 105, 255), QColor(0, 225, 255), along / 0.6)
                               : hudMix(QColor(0, 225, 255), ice, (along - 0.6) / 0.4);
        if (s.locked) {
            c = hudMix(s.bad.darker(165), s.bad, along);
        }
        if (s.burning && !s.still) {
            c = hudMix(c, Qt::white, 1.0 - qAbs(sweep - i) / 2.0);
        }
        if (full) {
            c = hudMix(c, Qt::white, s.still ? 0.25 : 0.75 * wave);
        }
        p.setBrush(c);
        p.drawPolygon(hudSlant(x, top, segW * fill, height, skew));
    }
    if (s.locked) { // where the bar unlocks
        const qreal x = left + qBound(0.0, s.relockAt, 1.0) * (trackW - skew);
        p.setPen(QPen(Qt::white, 1.6));
        p.drawLine(QPointF(x + skew + 0.5, r.top() + 2), QPointF(x - 0.5, r.bottom() - 1));
    }
    p.restore();
}

// Upcoming-corner cue: solid chevrons pointing the way the corner turns (two for a bend, three for a sharp one), lit in
// sequence toward that side, over a panel that brightens on that side and names it.
static void drawTurnCue(QPainter& p, const QRect& r, bool isLeft, bool sharp, const QColor& cue, qreal time, bool still) {
    const qreal dir = isLeft ? -1.0 : 1.0;
    p.save();
    QLinearGradient wash(isLeft ? r.right() : r.left(), 0, isLeft ? r.left() : r.right(), 0);
    wash.setColorAt(0.0, QColor(14, 20, 30, 230));
    wash.setColorAt(1.0, hudMix(QColor(14, 20, 30, 235), cue, 0.45));
    p.setBrush(wash);
    p.setPen(QPen(cue, 1.3));
    p.drawRoundedRect(r, 5, 5);
    p.setPen(Qt::NoPen);
    p.setBrush(cue); // the accent stripe sits on the side the road goes
    p.drawRoundedRect(QRectF(isLeft ? r.left() + 1.5 : r.right() - 3.5, r.top() + 2.5, 3.0, r.height() - 5.0), 1.5, 1.5);

    const int n = sharp ? 3 : 2;
    const qreal cy = r.top() + r.height() / 2.0, mid = r.left() + r.width() / 2.0, half = r.height() / 2.0 - 2.5;
    const qreal phase = std::fmod(time * (sharp ? 10.0 : 7.0), n + 1.0);
    for (int k = 0; k < n; ++k) { // k counts toward the turn, so the light runs that way
        const qreal x = mid + dir * (k - (n - 1) / 2.0) * 13.0;
        const qreal lit = still ? 1.0 : qMax(0.0, 1.0 - qAbs(phase - k));
        QColor c = hudMix(cue, Qt::white, still ? 0.0 : 0.65 * lit);
        c.setAlpha(qRound(195 + 60 * lit));
        p.setPen(QPen(QColor(5, 8, 14, 200), 0.8));
        p.setBrush(c);
        p.drawPolygon(QPolygonF({QPointF(x - dir * 6, cy - half), QPointF(x, cy - half), QPointF(x + dir * 7, cy), QPointF(x, cy + half),
                                 QPointF(x - dir * 6, cy + half), QPointF(x + dir * 1, cy)}));
    }
    if (r.width() >= 180) {
        const QString word = QString(sharp ? "SHARP " : "") + (isLeft ? "LEFT" : "RIGHT");
        hudText(p, r.adjusted(12, 0, -12, 0), word, 7, QFont::Black, hudMix(cue, Qt::white, 0.55),
                (isLeft ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter);
    }
    p.restore();
}

// How far along the progress bar and the map the player is: through the race, or through this lap in a lap race.
static qreal progressAlongMap(const GameEngine& engine, const PlayerCar& player) {
    if (!engine.lapRace()) {
        return qBound(0.0, player.worldZ / qMax(1.0, player.finishLineZ), 1.0);
    }
    const qreal lap = engine.getTrack().trackLength();
    return player.raceFinished ? 1.0 : qBound(0.0, std::fmod(qMax(0.0, player.worldZ), lap) / lap, 1.0);
}

static QString hudLapClock(qreal seconds) {
    if (seconds <= 0.0) {
        return QStringLiteral("-:--.--");
    }
    const int cs = qRound(seconds * 100.0);
    return QString("%1:%2.%3").arg(cs / 6000).arg((cs / 100) % 60, 2, 10, QChar('0')).arg(cs % 100, 2, 10, QChar('0'));
}

void RasterRenderer::renderHUD(QPainter& p, const GameEngine& engine, int w, int h) {
    APEX_PROFILE(Hud);
    Q_UNUSED(h);
    const PlayerCar& player = engine.getRenderPlayer();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    const int barH = 50;
    const int cx = w / 2;
    const QColor gold(255, 206, 70);
    const QColor dim(150, 168, 194);

    // Top bar: one dark glass strip with a thin accent line. Every widget below is a hudPanel of the same style.
    if (m_hud.highContrast) {
        p.fillRect(0, 0, w, barH, Qt::black);
    }
    QLinearGradient barGrad(0, 0, 0, barH);
    barGrad.setColorAt(0.0, QColor(8, 12, 18, 245));
    barGrad.setColorAt(1.0, QColor(12, 16, 26, 215));
    p.fillRect(0, 0, w, barH, barGrad);
    QLinearGradient lineGrad(0, 0, w, 0);
    lineGrad.setColorAt(0.0, QColor(0, 230, 255, 200));
    lineGrad.setColorAt(0.5, QColor(0, 230, 255, 40));
    lineGrad.setColorAt(1.0, QColor(0, 230, 255, 200));
    p.fillRect(0, barH - 2, w, 2, lineGrad);

    // -------------------------------------------------------------
    // LEFT POD, in priority order from the left (plan G8): POSITION, PROGRESS, SPEED AND GEAR, TIME. The track, the
    // difficulty and the camera button are small and last, on the bottom row.
    // -------------------------------------------------------------
    const int lx = 14;
    {
        // 1. Position: the biggest thing in the bar. It flashes green with an arrow for a moment after an overtake.
        const QRect posBox(lx, 4, 82, 42);
        const qreal pulse = qBound(0.0, m_hud.overtakePulse, 1.0);
        const QColor posAccent = pulse > 0.0 ? goodColor() : gold;
        hudPanel(p, posBox, posAccent, pulse > 0.0 ? QColor(40, 225, 90, qRound(40 + 110 * pulse)) : QColor(18, 24, 36, 210));
        hudText(p, QRect(posBox.left() + 4, posBox.top() + 1, posBox.width() - 4, 28), QString("P%1").arg(player.currentPosition), 20,
                QFont::Black, pulse > 0.0 ? QColor(220, 255, 230) : gold, Qt::AlignCenter);
        hudText(p, QRect(posBox.left() + 4, posBox.top() + 27, posBox.width() - 4, 13),
                pulse > 0.0 && m_hud.overtakeGained > 0 ? QString("▲ +%1").arg(m_hud.overtakeGained) : QString("OF %1").arg(player.totalRacers), 7,
                QFont::Bold, pulse > 0.0 ? goodColor() : dim, Qt::AlignCenter);
    }
    {
        // 2. Progress: sector and distance over a four-sector circuit bar.
        const int px = lx + 92;
        const QString progressText =
            engine.lapRace() ? QString("LAP %1/%2  •  SECTOR %3/4").arg(engine.currentLap()).arg(engine.lapCount()).arg(player.currentSector)
                             : QString("SECTOR %1/4  •  %2 KM").arg(player.currentSector).arg(QString::number(player.distanceTraveled, 'f', 1));
        hudText(p, QRect(px, 4, 160, 14), progressText, 8, QFont::Bold, QColor(205, 220, 240), Qt::AlignLeft | Qt::AlignVCenter);
        const int barX = px, barW = 156, barY = 21, gap = 3, segW = (barW - 3 * gap) / 4;
        const qreal circuitProg = progressAlongMap(engine, player); // this lap in a lap race
        for (int sc = 0; sc < 4; ++sc) {
            const QRect seg(barX + sc * (segW + gap), barY, segW, 6);
            p.fillRect(seg, QColor(28, 36, 50));
            const qreal fill = qBound(0.0, circuitProg * 4.0 - sc, 1.0);
            p.fillRect(QRect(seg.left(), seg.top(), qRound(seg.width() * fill), seg.height()), QColor(0, 230, 255));
        }
        // The last row: track and difficulty, small and dim.
        QString diffText = "NORMAL";
        QColor diffColor = QColor(255, 200, 40);
        if (engine.getDifficulty() == DIFFICULTY_EASY) {
            diffText = "EASY";
            diffColor = goodColor();
        } else if (engine.getDifficulty() == DIFFICULTY_PRO) {
            diffText = "PRO 2.5x";
            diffColor = badColor();
        }
        p.setFont(QFont("Arial", 7, QFont::Bold));
        const QString trackText = engine.getTrack().getInfo().name.toUpper();
        const int tw = QFontMetrics(p.font()).horizontalAdvance(trackText);
        hudText(p, QRect(px, 32, 160, 14), trackText, 7, QFont::Bold, QColor(120, 215, 235), Qt::AlignLeft | Qt::AlignVCenter);
        hudText(p, QRect(px + tw + 8, 32, 80, 14), diffText, 7, QFont::Bold, diffColor, Qt::AlignLeft | Qt::AlignVCenter);
    }
    {
        // 3. Speed and gear: the speed is large so it reads at a glance; the gear is a chip beside the unit.
        const int sx = lx + 92 + 170;
        hudText(p, QRect(sx, 1, 80, 30), QString::number(shownSpeed(player.speed)), 22, QFont::Black, Qt::white, Qt::AlignRight | Qt::AlignVCenter);
        hudText(p, QRect(sx + 84, 4, 40, 12), speedUnit(), 7, QFont::Bold, dim, Qt::AlignLeft | Qt::AlignVCenter);
        const QString gearStr = (player.gear == -1) ? "R" : (player.gear == 0 ? "N" : QString("D%1").arg(player.gear));
        const QColor gearCol = player.gear == -1 ? badColor() : gold;
        const QRect gearChip(sx + 84, 16, 28, 14);
        p.setBrush(QColor(gearCol.red(), gearCol.green(), gearCol.blue(), 40));
        p.setPen(QPen(gearCol, 1.2));
        p.drawRoundedRect(gearChip, 4, 4);
        hudText(p, gearChip, gearStr, 8, QFont::Black, gearCol, Qt::AlignCenter);
    }
    {
        // 4. Time, and the camera button (clickable: see handleMousePress) on the last row.
        const int tx = lx + 92 + 170 + 124;
        const qreal dispTime = player.raceFinished ? player.finishTime : player.raceTime;
        hudText(p, QRect(tx, 4, 70, 10), "TIME", 6, QFont::Bold, dim, Qt::AlignLeft | Qt::AlignVCenter);
        hudText(p, QRect(tx, 12, 80, 18), QString("%1 s").arg(QString::number(dispTime, 'f', 1)), 12, QFont::Bold, QColor(255, 225, 120),
                Qt::AlignLeft | Qt::AlignVCenter);
        const QString camHint = cameraHintText(player);
        if (!camHint.isEmpty()) {
            const QRect camBtn(lx + 92 + 170, 30, 180, 16);
            p.setBrush(player.thirdPersonView ? QColor(140, 95, 25, 90) : QColor(0, 110, 160, 80));
            p.setPen(QPen(player.thirdPersonView ? QColor(245, 200, 95) : QColor(0, 235, 255), 1.2));
            p.drawRoundedRect(camBtn, 4, 4);
            hudText(p, camBtn, camHint, 7, QFont::Bold, player.thirdPersonView ? QColor(255, 230, 150) : QColor(180, 248, 255), Qt::AlignCenter);
        }
    }

    // -------------------------------------------------------------
    // CENTRE POD: the gap to the cars either side on top, and one short cue below (an upcoming corner or crest, or the
    // key hints for the first seconds of a race). It stays inside the bar, so nothing covers the road. The old navigator
    // text (slope, camber, "expressway") is gone. It is narrower on a narrow window so it never runs into the left pod.
    // -------------------------------------------------------------
    const int centreW = qBound(0, qMin(260, 2 * (cx - 490)), 260);
    if (centreW >= 120) {
        const QRect gapRect(cx - centreW / 2, 6, centreW, 22);
        if (!player.raceFinished && player.totalRacers > 1) {
            const QVector<RaceStandingEntry> order = engine.getRaceStandings();
            int me = -1;
            for (int i = 0; i < order.size(); ++i) {
                if (order[i].isPlayer) {
                    me = i;
                }
            }
            if (me >= 0) {
                hudPanel(p, gapRect, QColor(0, 230, 255), QColor(14, 20, 30, 230));
                QStringList parts;
                if (me > 0) {
                    parts << QString("\u25B2 +%1s").arg((order[me - 1].progressZ - player.worldZ) / 3100.0, 0, 'f', 1);
                }
                if (me + 1 < order.size()) {
                    parts << QString("\u25BC -%1s").arg((player.worldZ - order[me + 1].progressZ) / 3100.0, 0, 'f', 1);
                }
                const QRect inner = gapRect.adjusted(6, 0, 0, 0);
                for (int k = 0; k < parts.size(); ++k) {
                    hudText(p, QRect(inner.left() + k * inner.width() / parts.size(), inner.top(), inner.width() / parts.size(), inner.height()), parts[k], 9,
                            QFont::Bold, k == 0 && me > 0 ? QColor(235, 242, 255) : QColor(190, 205, 225), Qt::AlignCenter);
                }
            }
        }
        const QRect cueRect(cx - centreW / 2, 30, centreW, 17);
        const RoadSegment& aheadSeg = engine.getTrack().findSegment(player.worldZ + 550.0);
        const qreal aheadCurve = aheadSeg.curve;
        if (qAbs(aheadCurve) > 0.6) {
            const bool sharp = qAbs(aheadCurve) > 1.8;
            // A positive curve bends the road to the right on screen (RoadRenderer adds it to the road's x).
            drawTurnCue(p, cueRect, aheadCurve < 0, sharp, sharp ? badColor() : warnColor(), player.raceTime, m_hud.reducedMotion);
        } else if (player.crestWarning) {
            const QColor cue(255, 195, 45);
            hudPanel(p, cueRect, cue, QColor(48, 38, 14, 230));
            hudText(p, cueRect, "▲ CREST", 7, QFont::Black, cue, Qt::AlignCenter);
        } else if (player.raceTime < 12.0 && !player.raceFinished) {
            hudText(p, cueRect, "[Y] REPAIR   [N] LIGHTS   [M] MENU", 7, QFont::Bold, QColor(120, 140, 168), Qt::AlignCenter);
        }
    }

    // -------------------------------------------------------------
    // INTERACTIVE FEATURE BUTTONS BAR (1, 2, 3, 4) + LIVE ADAS HUD
    // -------------------------------------------------------------
    if (!player.raceFinished && !player.lookingBack && qAbs(player.povPan) < 0.25) {
        int btnW = 132;
        int btnH = 22;
        int btnGap = 8;
        int totalW = 4 * btnW + 3 * btnGap;
        int startX = cx - totalW / 2;
        int btnY = 114; // under the rear-view mirror (it spans y 18 to 108); InputHandling hit-tests the same row

        struct FeatPill {
            QString label;
            bool active;
            QColor col;
        };
        FeatPill pills[4] = {
            {QString("[1] 3D MESH: %1").arg(player.zBuffer3DMode ? "ON" : "OFF"), player.zBuffer3DMode, QColor(0, 230, 255)},
            {engine.devHud() ? QString("[2] ADAS: %1").arg(player.adasEnabled ? "ON" : "OFF") : QString("ASSIST [G]  %1").arg(player.adasEnabled ? "ON" : "OFF"), player.adasEnabled, QColor(45, 240, 130)},
            {engine.devHud() ? QString("[3] AR GAP: %1").arg(player.arGuidesEnabled ? "ON" : "OFF") : QString("LINE [F]  %1").arg(player.arGuidesEnabled ? "ON" : "OFF"), player.arGuidesEnabled, QColor(255, 205, 55)},
            {QString("[4] PIXEL: %1px").arg(player.pixelSize), player.pixelSize > 1, QColor(235, 115, 255)}};

        // In the cockpit the centre top of the glass belongs to the rear-view mirror, so the chips stack in the top-right
        // corner instead of covering it.
        const bool cockpit = !player.thirdPersonView;
        int shown = 0;
        p.setFont(QFont("Arial", 7, QFont::Bold));
        for (int i = 0; i < 4; ++i) {
            if (!engine.devHud() && (i == 0 || i == 3)) {
                continue; // developer toggles (G4)
            }
            QRect r = cockpit ? QRect(w - btnW - 14, 58 + shown * (btnH + 4), btnW, btnH) : QRect(startX + i * (btnW + btnGap), btnY, btnW, btnH);
            ++shown;
            // A small status chip: a lit dot when the aid is on, dim when it is off.
            hudPanel(p, r, pills[i].active ? pills[i].col : QColor(70, 84, 108), QColor(12, 16, 26, 200));
            p.setPen(Qt::NoPen);
            p.setBrush(pills[i].active ? pills[i].col : QColor(60, 72, 92));
            p.drawEllipse(QPointF(r.left() + 13, r.center().y()), 3.0, 3.0);
            p.setPen(pills[i].active ? Qt::white : QColor(150, 168, 192));
            p.drawText(r.adjusted(22, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, pills[i].label);
        }

        // Live Windshield ADAS Autopilot Banner when ADAS ([2]/[G]) is ON
        if (player.adasEnabled) {
            QRect adasBox = cockpit ? QRect(w - 14 - 300, 58 + shown * (btnH + 4) + 2, 300, 24) : QRect(cx - 195, 138, 390, 20);
            bool intervening = player.adasInterventionActive || (player.adasRadarDistM < 65.0);
            QColor aCol = intervening ? QColor(255, 195, 40) : QColor(45, 240, 130);
            hudPanel(p, adasBox, aCol, QColor(10, 18, 26, 215));
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(aCol);
            QString laneDir = (player.adasBestLaneX < player.x - 0.08) ? "◀◀ STEERING LEFT"
                                                                       : ((player.adasBestLaneX > player.x + 0.08) ? "STEERING RIGHT ▶▶"
                                                                                                                   : "✓ LANE CENTRED");
            QString radarStr = (player.adasRadarDistM < 90.0)
                                   ? QString("ADAS  %1 m  \u2022  %2").arg(qRound(player.adasRadarDistM)).arg(laneDir)
                                   : QString("ADAS  \u2022  %1").arg(laneDir);
            p.drawText(adasBox, Qt::AlignCenter, radarStr);
        }
    }

    // -------------------------------------------------------------
    // RIGHT POD: SCORE and COMBO on the top row, HEALTH and HITS on the bottom row.
    // The nitro meter is drawn below, in its own slot between the centre pod and the health bar (hudNitroSlot).
    // -------------------------------------------------------------
    const int rx = w - 16;
    {
        hudText(p, QRect(rx - 150, 3, 150, 10), "SCORE", 6, QFont::Bold, dim, Qt::AlignRight | Qt::AlignVCenter);
        hudText(p, QRect(rx - 190, 11, 190, 22), QString::number(player.score), 16, QFont::Black, QColor(0, 235, 255), Qt::AlignRight | Qt::AlignVCenter);
        if (player.nearMissCombo > 1) {
            const QRect comboPill(rx - 300, 10, 84, 20);
            hudPanel(p, comboPill, QColor(255, 160, 30), QColor(255, 130, 20, 45));
            hudText(p, comboPill.adjusted(4, 0, 0, 0), QString("x%1 COMBO").arg(player.nearMissCombo), 8, QFont::Black, QColor(255, 210, 40), Qt::AlignCenter);
        }

        // Health: ten segments, green to red.
        const int segW = 10, segH = 9, segGap = 2, totalSegs = 10;
        const int hpX = rx - totalSegs * (segW + segGap) + segGap, hpY = 35;
        const int activeSegs = qBound(0, qRound((player.health / 100.0) * totalSegs), totalSegs);
        const QColor hpCol = (player.health > 60) ? goodColor() : ((player.health > 30) ? warnColor() : badColor());
        for (int s = 0; s < totalSegs; ++s) {
            p.fillRect(QRect(hpX + s * (segW + segGap), hpY, segW, segH), s < activeSegs ? hpCol : QColor(30, 36, 48));
        }
        hudText(p, QRect(hpX - 40, hpY - 2, 36, 13), QString("%1%").arg(player.health), 8, QFont::Black, hpCol, Qt::AlignRight | Qt::AlignVCenter);
        hudText(p, QRect(hpX - 112, hpY - 2, 68, 13), QString("%1 HITS").arg(player.crashCount), 7, QFont::Bold,
                player.crashCount > 0 ? QColor(255, 110, 110) : dim, Qt::AlignRight | Qt::AlignVCenter);
    }

    // Drift score meter (plan G7): under the track map on the right, so neither camera's road view is covered. It fades in
    // while the car slides, shows the points building and the chain multiplier, and keeps the banked score for a moment.
    if (m_hud.driftMeterAlpha > 0.01 && !player.raceFinished) {
        const QRect box(w - 222, 312, 208, 38);
        p.save();
        p.setOpacity(m_hud.reducedMotion ? 1.0 : qBound(0.0, m_hud.driftMeterAlpha, 1.0));
        p.setBrush(QColor(12, 16, 24, 225));
        p.setPen(QPen(m_hud.driftBankedPoints > 0 ? goodColor() : QColor(255, 140, 40), 1.5));
        p.drawRoundedRect(box, 7, 7);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(170, 190, 215));
        p.drawText(QRect(box.left() + 10, box.top() + 3, 90, 12), Qt::AlignLeft | Qt::AlignVCenter, m_hud.driftBankedPoints > 0 ? "DRIFT BANKED" : "DRIFT");
        p.setFont(QFont("Arial", 14, QFont::Black));
        const int shownPts = m_hud.driftBankedPoints > 0 ? m_hud.driftBankedPoints : qRound(player.driftScore);
        p.setPen(m_hud.driftBankedPoints > 0 ? goodColor() : QColor(255, 190, 70));
        p.drawText(QRect(box.left() + 10, box.top() + 12, 110, 24), Qt::AlignLeft | Qt::AlignVCenter, QString("+%1").arg(shownPts));
        if (m_hud.driftBankedPoints == 0) {
            p.setFont(QFont("Arial", 11, QFont::Bold));
            p.setPen(QColor(255, 230, 120));
            p.drawText(QRect(box.right() - 82, box.top() + 3, 72, 16), Qt::AlignRight | Qt::AlignVCenter, QString("x%1").arg(1.0 + 0.5 * player.driftChain, 0, 'f', 1));
            const QRect track(box.right() - 82, box.top() + 24, 72, 6);
            p.fillRect(track, QColor(30, 36, 48));
            p.fillRect(QRect(track.left(), track.top(), qRound(track.width() * qBound(0.0, player.driftScore / 1000.0, 1.0)), track.height()), QColor(255, 150, 40));
        }
        p.restore();
    }

    // Nitro meter (Alt): in the top bar's bottom row (hudNitroSlot). Hidden after the finish or when the window is too
    // narrow.
    const QRect nitroSlot = hudNitroSlot(w);
    if (!player.raceFinished && !nitroSlot.isNull()) {
        drawNitroMeter(p, nitroSlot, {player.nitroBar, feel().nitro.relockBar, player.nitroActive, player.nitroLocked, player.raceTime, m_hud.reducedMotion, badColor()});
    }

    // Lap times (this lap, the one before, the best of this race) in a small panel on the left edge: under the bar in
    // the cockpit, under the standings tower when that is up. The middle is left to the rear-view mirror.
    if (engine.lapRace() && !player.raceFinished) {
        const QVector<qreal>& laps = engine.lapTimes();
        const bool finalLap = engine.currentLap() == engine.lapCount();
        const QRect panel(14, m_hud.broadcastPanels ? 310 : 56, 160, 56);
        hudPanel(p, panel, finalLap ? QColor(255, 205, 55) : QColor(0, 230, 255), QColor(14, 20, 30, 220));
        const QString labels[3] = {finalLap ? QStringLiteral("FINAL LAP") : QStringLiteral("THIS LAP"), QStringLiteral("LAST"), QStringLiteral("BEST")};
        const qreal times[3] = {engine.currentLapTime(), laps.isEmpty() ? 0.0 : laps.last(), engine.bestLapTime()};
        for (int k = 0; k < 3; ++k) {
            const QRect row(panel.left() + 10, panel.top() + 4 + k * 16, panel.width() - 18, 16);
            const QColor col = k == 0 ? (finalLap ? QColor(255, 225, 120) : QColor(235, 242, 255)) : QColor(190, 205, 225);
            hudText(p, row, labels[k], 8, QFont::Bold, col, Qt::AlignLeft | Qt::AlignVCenter);
            hudText(p, row, hudLapClock(times[k]), 9, QFont::Bold, col, Qt::AlignRight | Qt::AlignVCenter);
        }
    }

    // -------------------------------------------------------------------------
    // BROADCAST PANELS: LEFT LIVE STANDINGS TOWER & RIGHT 2D TRACK MAP
    // On in the chase camera, off in the cockpit so nothing covers the road. U toggles them (plan G8).
    // -------------------------------------------------------------------------
    if (m_hud.broadcastPanels && !player.raceFinished && !player.lookingBack && qAbs(player.povPan) < 0.25) {
        QVector<RaceStandingEntry> liveStandings = engine.getRaceStandings();
        qreal finishZ = qMax(1000.0, player.finishLineZ);
        qreal totalCircuitKm = finishZ / 20000.0;
        qreal doneCircuitKm = qBound(0.0, player.worldZ / 20000.0, totalCircuitKm);
        qreal remCircuitKm = qMax(0.0, totalCircuitKm - doneCircuitKm);

        // 1. LEFT SIDE PANEL: LIVE 8-CAR STANDINGS TOWER (x = 14, y = 56, w = 208, h = 246)
        QRect towerRect(14, 56, 208, 246);
        if (m_hud.highContrast) {
            p.fillRect(towerRect, Qt::black);
        }
        QLinearGradient tGrad(towerRect.topLeft(), towerRect.bottomRight());
        tGrad.setColorAt(0.0, QColor(12, 16, 24, 215));
        tGrad.setColorAt(1.0, QColor(8, 10, 16, 230));
        p.setBrush(tGrad);
        p.setPen(QPen(QColor(70, 90, 120, 170), 1.2));
        p.drawRoundedRect(towerRect, 8, 8);

        // Tower Header
        QRect tHdr(towerRect.left() + 6, towerRect.top() + 6, towerRect.width() - 12, 22);
        p.setBrush(QColor(24, 32, 46, 200));
        p.setPen(QPen(QColor(0, 220, 255, 110), 1));
        p.drawRoundedRect(tHdr, 4, 4);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(245, 205, 105));
        p.drawText(tHdr.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, "LIVE STANDINGS");
        p.setPen(QColor(0, 230, 255));
        p.drawText(tHdr.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignRight,
                   QString("P%1 / %2").arg(player.currentPosition).arg(player.totalRacers));

        qreal leaderZ = liveStandings.isEmpty() ? player.worldZ : liveStandings[0].progressZ;
        // Select up to 8 rows: always include P1 (index 0) and a window of 7 rows around the player
        QVector<int> displayIndices;
        if (liveStandings.size() <= 8) {
            for (int i = 0; i < liveStandings.size(); ++i) {
                displayIndices.append(i);
            }
        } else {
            displayIndices.append(0);
            int pIdx = qBound(0, player.currentPosition - 1, (int)liveStandings.size() - 1);
            int startIdx = qBound(1, pIdx - 3, (int)liveStandings.size() - 7);
            for (int k = 0; k < 7; ++k) {
                displayIndices.append(startIdx + k);
            }
        }
        for (int row = 0; row < displayIndices.size(); ++row) {
            int i = displayIndices[row];
            const RaceStandingEntry& e = liveStandings[i];
            int ry = towerRect.top() + 33 + row * 26;
            QRect rBox(towerRect.left() + 6, ry, towerRect.width() - 12, 23);

            if (e.isPlayer) {
                p.setBrush(QColor(0, 220, 255, 58));
                p.setPen(QPen(QColor(0, 240, 255, 210), 1.3));
            } else if (i == 0) {
                p.setBrush(QColor(245, 195, 65, 32));
                p.setPen(QPen(QColor(245, 195, 65, 90), 1));
            } else {
                p.setBrush(QColor(18, 22, 32, 165));
                p.setPen(Qt::NoPen);
            }
            p.drawRoundedRect(rBox, 4, 4);

            // Position badge pill
            QRect posBadge(rBox.left() + 4, ry + 3, 22, 17);
            QColor pCol = (i == 0) ? QColor(255, 205, 55) : (i <= 2 ? QColor(0, 225, 255) : QColor(150, 168, 192));
            p.setBrush(pCol);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(posBadge, 3, 3);
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(10, 14, 20));
            p.drawText(posBadge, Qt::AlignCenter, QString("P%1").arg(e.position));

            // Driver Name
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(e.isPlayer ? QColor(145, 250, 255) : Qt::white);
            QString shortName = e.isPlayer && player.watchingName.isEmpty() ? QString("YOU • %1").arg(player.carModelName) : e.name;
            p.drawText(QRect(rBox.left() + 31, ry, 108, 23), Qt::AlignVCenter | Qt::AlignLeft, shortName);

            // Live Gap to Leader
            qreal gapSec = qMax(0.0, (leaderZ - e.progressZ) / 3100.0);
            QString gapTxt = (i == 0) ? "LEADER" : (e.hasFinished ? "FIN" : QString("+%1s").arg(QString::number(gapSec, 'f', 1)));
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(i == 0 ? QColor(55, 240, 120) : (e.isPlayer ? QColor(255, 215, 90) : QColor(165, 182, 205)));
            p.drawText(QRect(rBox.right() - 56, ry, 50, 23), Qt::AlignVCenter | Qt::AlignRight, gapTxt);
        }

        // 2. RIGHT SIDE PANEL: 2D CIRCUIT TRACK MAP & TELEMETRY (x = w - 222, y = 56, w = 208, h = 246)
        QRect mapCard(w - 222, 56, 208, 246);
        if (m_hud.highContrast) {
            p.fillRect(mapCard, Qt::black);
        }
        QLinearGradient mGrad(mapCard.topLeft(), mapCard.bottomRight());
        mGrad.setColorAt(0.0, QColor(12, 16, 24, 215));
        mGrad.setColorAt(1.0, QColor(8, 10, 16, 230));
        p.setBrush(mGrad);
        p.setPen(QPen(QColor(70, 90, 120, 170), 1.2));
        p.drawRoundedRect(mapCard, 8, 8);

        // Map Header
        QRect mHdr(mapCard.left() + 6, mapCard.top() + 6, mapCard.width() - 12, 22);
        p.setBrush(QColor(24, 32, 46, 200));
        p.setPen(QPen(QColor(0, 220, 255, 110), 1));
        p.drawRoundedRect(mHdr, 4, 4);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(245, 205, 105));
        p.drawText(mHdr.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, "CIRCUIT TRACK MAP");
        p.setPen(QColor(0, 230, 255));
        p.drawText(mHdr.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignRight,
                   QString("SEC %1/4").arg(player.currentSector));

        // Inner Map Viewport Box
        QRectF mapBox(mapCard.left() + 10, mapCard.top() + 33, mapCard.width() - 20, 152);
        p.setBrush(QColor(8, 12, 18, 210));
        p.setPen(QPen(QColor(42, 54, 72), 1));
        p.drawRoundedRect(mapBox, 6, 6);

        // Subtle telemetry radar grid lines inside map box
        p.setPen(QPen(QColor(26, 36, 50, 140), 1, Qt::DotLine));
        for (int gx = 1; gx <= 3; ++gx) {
            qreal lx = mapBox.left() + (mapBox.width() * gx) / 4.0;
            p.drawLine(QPointF(lx, mapBox.top() + 4), QPointF(lx, mapBox.bottom() - 4));
        }
        for (int gy = 1; gy <= 2; ++gy) {
            qreal ly = mapBox.top() + (mapBox.height() * gy) / 3.0;
            p.drawLine(QPointF(mapBox.left() + 4, ly), QPointF(mapBox.right() - 4, ly));
        }

        // Build 2D Winding Circuit Path from actual Track Curvature (Start Z=0 to the finish, or one lap of a lap race)
        const qreal mapSpan = engine.lapRace() ? qreal(engine.getTrack().trackLength()) : finishZ;
        const int N_SAMPLES = 60;
        QVector<QPointF> rawPts;
        rawPts.reserve(N_SAMPLES + 1);
        qreal cxPt = 0.0, cyPt = 0.0;
        qreal heading = -M_PI * 0.5; // Start heading upward
        const Track& trk = engine.getTrack();
        for (int s = 0; s <= N_SAMPLES; ++s) {
            rawPts.append(QPointF(cxPt, cyPt));
            qreal zSample = (mapSpan * s) / (qreal)N_SAMPLES;
            const RoadSegment& rSeg = trk.findSegment(zSample);
            heading += rSeg.curve * 0.048;
            cxPt += qCos(heading) * 10.0 + qSin(s * 0.21) * 2.2;
            cyPt += qSin(heading) * 10.0;
        }

        qreal minX = rawPts[0].x(), maxX = rawPts[0].x();
        qreal minY = rawPts[0].y(), maxY = rawPts[0].y();
        for (const QPointF& pt : rawPts) {
            minX = qMin(minX, pt.x());
            maxX = qMax(maxX, pt.x());
            minY = qMin(minY, pt.y());
            maxY = qMax(maxY, pt.y());
        }
        qreal spanX = qMax(1.0, maxX - minX);
        qreal spanY = qMax(1.0, maxY - minY);
        QRectF innerMap = mapBox.adjusted(18, 16, -18, -16);

        QVector<QPointF> mapPts(N_SAMPLES + 1);
        QPainterPath fullCircuitPath;
        for (int s = 0; s <= N_SAMPLES; ++s) {
            qreal nx = (rawPts[s].x() - minX) / spanX;
            qreal ny = (rawPts[s].y() - minY) / spanY;
            mapPts[s] = QPointF(innerMap.left() + nx * innerMap.width(),
                                innerMap.top() + ny * innerMap.height());
            if (s == 0) {
                fullCircuitPath.moveTo(mapPts[s]);
            } else {
                fullCircuitPath.lineTo(mapPts[s]);
            }
        }

        auto posOnCircuit = [&](qreal worldZVal) -> QPointF {
            const qreal along = engine.lapRace() && worldZVal > 0.0 ? std::fmod(worldZVal, mapSpan) : worldZVal;
            qreal t = qBound(0.0, along / mapSpan, 1.0) * N_SAMPLES;
            int idx = qBound(0, (int)t, N_SAMPLES - 1);
            qreal frac = t - idx;
            return mapPts[idx] + (mapPts[idx + 1] - mapPts[idx]) * frac;
        };

        // Draw Circuit Outer Shoulder & Asphalt Ribbon
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(45, 56, 74), 8.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(fullCircuitPath);
        p.setPen(QPen(QColor(22, 28, 38), 5.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(fullCircuitPath);

        // Draw Completed Player Route in Glowing Cyan
        const qreal circuitProg = progressAlongMap(engine, player);
        int playerMaxIdx = qBound(0, (int)(circuitProg * N_SAMPLES), N_SAMPLES);
        if (playerMaxIdx >= 1) {
            QPainterPath donePath;
            donePath.moveTo(mapPts[0]);
            for (int s = 1; s <= playerMaxIdx; ++s) {
                donePath.lineTo(mapPts[s]);
            }
            donePath.lineTo(posOnCircuit(player.worldZ));
            p.setPen(QPen(QColor(0, 235, 255, 220), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(donePath);
        }

        // Start Node [S] & Finish Line Node [FIN]
        QPointF startPt = mapPts.first();
        QPointF finPt = mapPts.last();
        p.setBrush(QColor(40, 235, 115));
        p.setPen(QPen(Qt::white, 1.2));
        p.drawEllipse(startPt, 4.5, 4.5);

        p.setBrush(QColor(255, 205, 55));
        p.setPen(QPen(Qt::white, 1.4));
        p.drawEllipse(finPt, 5.5, 5.5);
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(255, 220, 85));
        // In a lap race the finish is the start line, so the label sits there.
        const QPointF labelPt = engine.lapRace() ? startPt : finPt;
        p.drawText(QRectF(labelPt.x() - 22, labelPt.y() - 14, 44, 11), Qt::AlignCenter, "FIN");

        // Plot Rival Race Cars on the 2D Track Map
        for (const NPCCar& npc : engine.getRenderTraffic()) {
            QPointF nPt = posOnCircuit(npc.worldZ);
            if (npc.isRemotePlayer) {
                p.setBrush(QColor(0, 240, 255));
                p.setPen(QPen(Qt::white, 1.2));
                p.drawRect(QRectF(nPt.x() - 3.5, nPt.y() - 3.5, 7, 7));
            } else {
                QColor nCol = (npc.currentPosition == 1) ? QColor(255, 205, 55)
                                                         : (npc.currentPosition <= 3 ? QColor(0, 225, 255) : QColor(255, 85, 85));
                p.setBrush(nCol);
                p.setPen(QPen(QColor(12, 16, 22), 1.0));
                p.drawEllipse(nPt, 3.6, 3.6);
            }
        }

        // Plot Player Beacon [YOU] on the 2D Track Map with Pulsing Halo
        QPointF pPt = posOnCircuit(player.worldZ);
        p.setBrush(QColor(0, 245, 255, 75));
        p.setPen(QPen(QColor(0, 245, 255, 190), 1.2));
        p.drawEllipse(pPt, 7.5, 7.5);
        p.setBrush(QColor(255, 255, 255));
        p.setPen(QPen(QColor(0, 230, 255), 1.8));
        p.drawEllipse(pPt, 4.2, 4.2);

        // Track Map Footer: Distance & Finish Progress Telemetry
        int footY = mapCard.top() + 192;
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(210, 225, 245));
        p.drawText(QRect(mapCard.left() + 12, footY, mapCard.width() - 24, 14),
                   Qt::AlignVCenter | Qt::AlignLeft,
                   QString("DIST: %1 / %2 KM").arg(QString::number(doneCircuitKm, 'f', 1)).arg(QString::number(totalCircuitKm, 'f', 1)));
        p.setPen(QColor(245, 205, 95));
        p.drawText(QRect(mapCard.left() + 12, footY, mapCard.width() - 24, 14),
                   Qt::AlignVCenter | Qt::AlignRight,
                   QString("%1%").arg(qRound(circuitProg * 100.0)));

        p.setPen(QColor(155, 175, 200));
        p.drawText(QRect(mapCard.left() + 12, footY + 16, mapCard.width() - 24, 14),
                   Qt::AlignVCenter | Qt::AlignLeft,
                   QString("REM TO FINISH: %1 KM").arg(QString::number(remCircuitKm, 'f', 1)));

        QRect progBar(mapCard.left() + 12, footY + 32, mapCard.width() - 24, 6);
        p.fillRect(progBar, QColor(22, 28, 40));
        QLinearGradient pGrad(progBar.topLeft(), progBar.topRight());
        pGrad.setColorAt(0.0, QColor(0, 220, 255));
        pGrad.setColorAt(1.0, QColor(255, 205, 65));
        p.fillRect(QRect(progBar.left(), progBar.top(), qRound(progBar.width() * circuitProg), progBar.height()), pGrad);
    }

    // Championship Final Race Standings Leaderboard Overlay when crossing the Finish Line!
    if (player.raceFinished && !m_hud.resultsOpen) {
        int bw = qMin(660, w - 40);
        int bh = 408;
        int bx = (w - bw) / 2;
        int by = (h - bh) / 2 - 10;
        QRect boardRect(bx, by, bw, bh);

        QLinearGradient bGrad(boardRect.topLeft(), boardRect.bottomRight());
        bGrad.setColorAt(0.0, QColor(12, 16, 24, 246));
        bGrad.setColorAt(1.0, QColor(6, 9, 14, 252));
        p.setBrush(bGrad);
        p.setPen(QPen(QColor(245, 200, 85), 2.5));
        p.drawRoundedRect(boardRect, 12, 12);

        // Header Banner
        QRect hdrRect(bx + 14, by + 12, bw - 28, 36);
        p.setBrush(QColor(245, 195, 70, 40));
        p.setPen(QPen(QColor(245, 200, 85, 180), 1));
        p.drawRoundedRect(hdrRect, 6, 6);
        p.setFont(QFont("Arial", 11, QFont::Black));
        p.setPen(QColor(255, 220, 95));
        p.drawText(hdrRect, Qt::AlignCenter,
                   QString("CHECKERED FLAG — FINAL RACE STANDINGS (YOU: P%1/%2)")
                       .arg(player.currentPosition)
                       .arg(player.totalRacers));

        // Career Coin Reward Banner (Position + Clean Race Bonus x Difficulty Multiplier)
        QRect coinBanner(bx + 14, by + 53, bw - 28, 36);
        QLinearGradient cg(coinBanner.topLeft(), coinBanner.bottomRight());
        cg.setColorAt(0.0, QColor(58, 44, 10, 220));
        cg.setColorAt(0.5, QColor(36, 28, 8, 220));
        cg.setColorAt(1.0, QColor(18, 26, 38, 220));
        p.setBrush(cg);
        p.setPen(QPen(QColor(255, 210, 65, 210), 1.5));
        p.drawRoundedRect(coinBanner, 6, 6);

        p.setFont(QFont("Arial", 9, QFont::Black));
        p.setPen(QColor(255, 225, 85));
        QString breakdown = QString("RACE REWARD: +%1 COINS  (P%2 Base: %3%4  ×  %5x Difficulty)")
                                .arg(player.lastRaceCoinsEarned)
                                .arg(player.currentPosition)
                                .arg(player.lastRaceBaseCoins)
                                .arg(player.lastRaceCleanBonus > 0 ? QString(" + %1 Clean").arg(player.lastRaceCleanBonus) : QString(""))
                                .arg(QString::number(player.lastRaceCoinMult, 'f', 2));
        p.drawText(coinBanner.adjusted(12, 0, -165, 0), Qt::AlignVCenter | Qt::AlignLeft, breakdown);

        p.setFont(QFont("Arial", 9, QFont::Black));
        p.setPen(QColor(75, 245, 150));
        p.drawText(coinBanner.adjusted(12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignRight,
                   QString("WALLET: %1 COINS").arg(engine.getProfile().coins));

        // Column Headers
        int rowStartY = by + 98;
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(150, 170, 195));
        p.drawText(bx + 26, rowStartY, "POS");
        p.drawText(bx + 90, rowStartY, "DRIVER / VEHICLE");
        p.drawText(bx + 380, rowStartY, "FINISH TIME");
        p.drawText(bx + 510, rowStartY, "GAP");

        QVector<RaceStandingEntry> standings = engine.getRaceStandings();
        qreal leaderTime = standings.isEmpty() ? player.finishTime : standings[0].finishTime;

        for (int i = 0; i < standings.size() && i < 8; ++i) {
            const RaceStandingEntry& e = standings[i];
            int ry = rowStartY + 10 + i * 26;
            QRect rowRect(bx + 14, ry, bw - 28, 23);

            if (e.isPlayer) {
                p.setBrush(QColor(0, 225, 255, 55));
                p.setPen(QPen(QColor(0, 240, 255), 1.5));
            } else if (i == 0) {
                p.setBrush(QColor(245, 195, 65, 35));
                p.setPen(QPen(QColor(245, 200, 80, 110), 1));
            } else {
                p.setBrush(QColor(20, 26, 38, 170));
                p.setPen(Qt::NoPen);
            }
            p.drawRoundedRect(rowRect, 4, 4);

            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(e.isPlayer ? QColor(120, 248, 255) : (i == 0 ? QColor(255, 220, 90) : QColor(220, 230, 245)));
            p.drawText(QRect(bx + 24, ry, 50, 23), Qt::AlignVCenter | Qt::AlignLeft, QString("P%1").arg(e.position));
            p.drawText(QRect(bx + 90, ry, 270, 23), Qt::AlignVCenter | Qt::AlignLeft, e.name);

            int mins = (int)(e.finishTime / 60.0);
            qreal secs = e.finishTime - mins * 60.0;
            QString timeStr = QString("%1:%2").arg(mins, 2, 10, QChar('0')).arg(QString::number(secs, 'f', 2).rightJustified(5, '0'));
            p.drawText(QRect(bx + 380, ry, 110, 23), Qt::AlignVCenter | Qt::AlignLeft, timeStr);

            QString gapStr = (i == 0) ? "WINNER" : QString("+%1s").arg(QString::number(qMax(0.01, e.finishTime - leaderTime), 'f', 2));
            p.setPen(i == 0 ? QColor(60, 240, 120) : QColor(180, 195, 215));
            p.drawText(QRect(bx + 510, ry, 95, 23), Qt::AlignVCenter | Qt::AlignLeft, gapStr);
        }

        // Dedicated bottom action footer pill with ample margins so text is never clipped
        QRect footRect(bx + 14, by + bh - 38, bw - 28, 26);
        p.setBrush(QColor(245, 195, 70, 32));
        p.setPen(QPen(QColor(245, 200, 85, 140), 1));
        p.drawRoundedRect(footRect, 5, 5);

        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(255, 230, 115));
        p.drawText(footRect, Qt::AlignCenter,
                   "PRESS [R] FOR NEW RACE   •   PRESS [C] TO SWITCH CAMERA VIEW   •   PRESS [M] FOR MENU");
    }

    // Top-Right Live Multiplayer Status Badge
    if (NetworkManager::instance().isConnected()) {
        QRect mpPill(w - 245, 10, 235, 22);
        p.setBrush(QColor(14, 22, 34, 230));
        p.setPen(QPen(QColor(0, 230, 255), 1.5));
        p.drawRoundedRect(mpPill, 5, 5);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(0, 240, 255));
        int playerCount = NetworkManager::instance().getConnectedPlayerCount();
        p.drawText(mpPill, Qt::AlignCenter,
                   QString("MP: %1 (%2/8 DRIVERS) • %3ms")
                       .arg(NetworkManager::instance().isHost() ? "HOST" : QString("P%1").arg(NetworkManager::instance().getMyPeerId() + 1))
                       .arg(playerCount)
                       .arg(NetworkManager::instance().getAveragePingMs()));
    }

    // Synchronized 3-2-1 Arcade Countdown Overlay
    qreal cd = NetworkManager::instance().getCountdownTimer();
    if (cd > 0) {
        // The cars are held until the countdown reaches zero, so no "GO!" here: the green-light banner says it.
        const int cdNum = qMin(3, qCeil(cd));
        const QString cdText = QString::number(cdNum);
        const QColor cdCol = (cdNum >= 3) ? QColor(255, 65, 65) : (cdNum == 2 ? QColor(255, 205, 45) : QColor(45, 240, 110));

        // Dark frosted backdrop pill
        QRect cdBox(w / 2 - 160, h / 2 - 130, 320, 140);
        p.setBrush(QColor(10, 15, 25, 235));
        p.setPen(QPen(cdCol, 2.5));
        p.drawRoundedRect(cdBox, 14, 14);

        QFont cdFont("Arial", 52, QFont::Black);
        p.setFont(cdFont);
        p.setPen(cdCol);
        p.drawText(QRect(w / 2 - 150, h / 2 - 130, 300, 85), Qt::AlignCenter, cdText);

        QFont cdSub("Arial", 10, QFont::Bold);
        p.setFont(cdSub);
        p.setPen(QColor(220, 235, 255));
        p.drawText(QRect(w / 2 - 150, h / 2 - 35, 300, 30), Qt::AlignCenter, "SYNCHRONIZED MULTIPLAYER START");
    }

    p.restore();
}

// ---------------------------------------------------------------------------
// Speed streaks: thin motion lines radiating from the vanishing point at speed.
// Drawn in the world layer (under the cockpit) so they read as wind / motion blur.
// ---------------------------------------------------------------------------
void RasterRenderer::renderSpeedStreaks(QPainter& p, const GameEngine& engine, int w, int h) {
    const PlayerCar& player = engine.getRenderPlayer();
    if (player.speed < 140.0) {
        return;
    }

    qreal intensity = qBound(0.0, (player.speed - 140.0) / 140.0, 1.0);
    QPointF vp(w * 0.5, h * 0.42 + player.pitchG * 140.0);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < 32; ++i) {
        quint32 hsh = (quint32)(i + 1) * 2654435761u;
        qreal ang = ((hsh % 3600) / 3600.0) * 2.0 * M_PI;
        QPointF dir(qCos(ang), qSin(ang) * 0.62);

        // Keep the road surface in front of the car clean
        if (dir.y() > 0.18 && qAbs(dir.x()) < 0.75) {
            continue;
        }

        qreal speedMul = 1.4 + ((hsh >> 12) % 100) / 70.0;
        qreal life = fmod(m_rainAnimTime * speedMul + (hsh % 1000) / 1000.0, 1.0);
        qreal r0 = (0.30 + life * 0.80) * w * 0.5;
        qreal len = (30.0 + 170.0 * life) * intensity;
        int alpha = qBound(0, (int)(85.0 * intensity * life * (1.0 - life) * 4.0 * m_hud.streakGain), 255); // boost: 1.5x (plan G7)
        if (alpha < 4) {
            continue;
        }

        p.setPen(QPen(QColor(255, 255, 255, alpha), 1.0 + life * 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(vp + dir * r0, vp + dir * (r0 + len));
    }
    p.restore();
}

void RasterRenderer::renderThirdPersonHUD(QPainter& p, const GameEngine& engine, int w, int h) {
    APEX_PROFILE(Hud);
    Q_UNUSED(w);
    const PlayerCar& player = engine.getRenderPlayer();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Bottom-left pod: rev arc, digital speed, gear and boost
    // Endurance adds a tyre and fuel line, so the pod grows upward by that line instead of letting it hang below.
    const int tyreRow = engine.tyresFuelEnabled() ? 22 : 0;
    QRect podRect(20, h - 148 - tyreRow, 276, 124 + tyreRow);
    QLinearGradient podGrad(podRect.topLeft(), podRect.bottomRight());
    podGrad.setColorAt(0.0, QColor(16, 18, 24, 225));
    podGrad.setColorAt(1.0, QColor(8, 10, 14, 240));
    p.setBrush(podGrad);
    p.setPen(QPen(QColor(218, 175, 92, 185), 1.8));
    p.drawRoundedRect(podRect, 12, 12);

    // 1. Circular Tachometer Ring on Left Side of Pod
    QPointF dialCenter(podRect.left() + 66, podRect.top() + 64);
    qreal dialR = 48.0;
    p.setBrush(QColor(10, 12, 16, 230));
    p.setPen(QPen(QColor(72, 78, 90), 2));
    p.drawEllipse(dialCenter, dialR, dialR);

    // Active RPM Neon Arc Sweep
    qreal rpmRatio = qBound(0.0, (player.rpm - 800.0) / 7200.0, 1.0);
    QRectF arcRect(dialCenter.x() - dialR + 6, dialCenter.y() - dialR + 6, (dialR - 6) * 2, (dialR - 6) * 2);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(40, 46, 56), 5.0, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(arcRect, 225 * 16, -270 * 16);

    QColor rpmCol = (rpmRatio > 0.82) ? QColor(255, 50, 55)
                                      : (rpmRatio > 0.58 ? QColor(245, 188, 65) : QColor(0, 230, 255));
    p.setPen(QPen(rpmCol, 5.0, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(arcRect, 225 * 16, qRound(-rpmRatio * 270.0 * 16.0));

    // Gear Indicator in Center of Tachometer Ring
    QString gearStr = (player.gear == -1) ? "R" : (player.gear == 0 ? "N" : QString("D%1").arg(player.gear));
    p.setFont(QFont("Arial", 16, QFont::Bold));
    p.setPen(QColor(245, 205, 115));
    p.drawText(QRectF(dialCenter.x() - 28, dialCenter.y() - 18, 56, 26), Qt::AlignCenter, gearStr);
    p.setFont(QFont("Arial", 6, QFont::Bold));
    p.setPen(QColor(160, 172, 190));
    p.drawText(QRectF(dialCenter.x() - 32, dialCenter.y() + 8, 64, 14), Qt::AlignCenter,
               QString("%1 RPM").arg((int)player.rpm));

    // 2. Large Digital Speed Readout & Turbo Boost Bar on Right Side of Pod
    int rightX = podRect.left() + 128;
    p.setFont(QFont("Arial", 30, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(QRect(rightX, podRect.top() + 14, 100, 44), Qt::AlignRight | Qt::AlignVCenter,
               QString::number(shownSpeed(player.speed)));
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(QColor(228, 182, 86));
    p.drawText(QRect(rightX + 104, podRect.top() + 30, 38, 20), Qt::AlignLeft | Qt::AlignVCenter, speedUnit());

    // 10-Stage LED Shift Light Bar
    for (int i = 0; i < 10; ++i) {
        QRect led(rightX + 6 + i * 13, podRect.top() + 64, 10, 6);
        bool lit = (i < qRound(rpmRatio * 10));
        QColor lc = (i < 5) ? QColor(40, 230, 110) : ((i < 8) ? QColor(255, 195, 40) : QColor(255, 45, 50));
        p.fillRect(led, lit ? lc : QColor(28, 32, 42));
    }

    // Turbo Boost Bar
    p.setFont(QFont("Arial", 6, QFont::Bold));
    p.setPen(QColor(165, 180, 200));
    p.drawText(rightX + 6, podRect.top() + 86,
               QString("TURBO BOOST  %1 BAR").arg(QString::number(player.boostBar * 1.6, 'f', 1)));
    QRect boostTrack(rightX + 6, podRect.top() + 92, 128, 8);
    p.fillRect(boostTrack, QColor(24, 28, 38));
    QLinearGradient bg(boostTrack.topLeft(), boostTrack.topRight());
    bg.setColorAt(0.0, QColor(0, 215, 255));
    bg.setColorAt(0.65, QColor(245, 190, 65));
    bg.setColorAt(1.0, QColor(255, 50, 55));
    p.fillRect(QRect(boostTrack.left(), boostTrack.top(), qRound(boostTrack.width() * player.boostBar), boostTrack.height()), bg);

    // Penalties: warnings so far and time added to the finish
    if (player.penaltySeconds > 0 || player.trackLimitWarnings % tuning::kWarningsPerPenalty > 0) {
        p.setPen(QColor(255, 120, 100));
        p.drawText(rightX + 6, podRect.top() + 150, QString("PEN +%1 S   WARN %2/%3").arg(int(player.penaltySeconds)).arg(player.trackLimitWarnings % tuning::kWarningsPerPenalty).arg(tuning::kWarningsPerPenalty));
    }

    // Damage diagram: six parts, green (new) to red (destroyed)
    {
        const char* labels[PlayerCar::PartCount] = {"F", "R", "L", "RT", "E", "S"};
        for (int i = 0; i < PlayerCar::PartCount; ++i) {
            const qreal d = player.damage[i];
            QRect cell(boostTrack.left() + i * 22, podRect.top() + 122, 20, 12);
            p.fillRect(cell, QColor(qRound(40 + 215 * d), qRound(200 - 160 * d), 60));
            p.setPen(QColor(10, 12, 18));
            p.drawText(cell, Qt::AlignCenter, labels[i]);
        }
    }

    // Endurance tyres and fuel (plan D8): a line under the damage cells
    if (engine.tyresFuelEnabled()) {
        p.setPen(tyrefuel::hudWarn(player.tyreWear, player.fuel, player.pitStopTimer) ? QColor(255, 90, 80) : QColor(165, 180, 200));
        p.drawText(boostTrack.left(), podRect.top() + 140, tyrefuel::hudLine(player.tyreCompound, player.tyreWear, player.fuel, player.pitStopTimer));
    }

    // Slipstream gauge and live drift score
    p.setPen(QColor(165, 180, 200));
    p.drawText(rightX + 6, podRect.top() + 112, player.driftScore > 1.0 ? QString("DRIFT +%1  x%2").arg(qRound(player.driftScore)).arg(1.0 + 0.5 * player.driftChain, 0, 'f', 1) : QString("SLIPSTREAM"));
    p.fillRect(QRect(boostTrack.left(), podRect.top() + 115, 128, 4), QColor(24, 28, 38));
    p.fillRect(QRect(boostTrack.left(), podRect.top() + 115, qRound(128 * player.slipstreamStrength), 4), QColor(0, 240, 255));

    p.restore();
}

// Centre banner and ticker (plan G7). Both sit in the sky above the horizon, so they never cover the road ahead, the
// speed readout or the dash; the ticker is centred under the banner, clear of the side panels.
void RasterRenderer::renderAnnouncements(QPainter& p, int w, int h) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (!m_hud.bannerText.isEmpty()) {
        const qreal fade = m_hud.reducedMotion ? 1.0 : qBound(0.0, m_hud.bannerAge / 0.15, 1.0);
        const bool finish = m_hud.bannerPrio >= 5;
        const int bw = qMin(qRound(w * 0.56), 640);
        const int bh = qMax(30, h / 17);
        const QRect r((w - bw) / 2, qRound(h * 0.16), bw, bh); // below the rear-view mirror, above the horizon
        const QColor accent = finish ? badColor() : (m_hud.bannerPrio >= 4 ? warnColor() : QColor(255, 210, 60));
        p.setOpacity(fade);
        p.setBrush(finish ? QColor(120, 16, 22, 235) : QColor(8, 14, 26, 225));
        p.setPen(QPen(accent, 2));
        p.drawRoundedRect(r, 6, 6);
        const QFont f("Arial", qMax(10, bh / 2 - 4), QFont::Black);
        p.setFont(f);
        p.setPen(finish ? Qt::white : accent);
        const QString shown = QFontMetrics(f).elidedText(m_hud.bannerText, Qt::ElideRight, r.width() - 24);
        p.drawText(r, Qt::AlignCenter | Qt::TextSingleLine, shown);
    }
    if (!m_hud.ticker.isEmpty()) {
        // Centred under the banner: the side panels (standings, track map) stay clear of it.
        const int tw = 320, rowH = 22, rowGap = 4;
        const int tx = (w - tw) / 2;
        const int ty = qRound(h * 0.16) + (m_hud.bannerText.isEmpty() ? 0 : qMax(30, h / 17) + 6);
        const QFont f("Arial", 8, QFont::Bold);
        p.setFont(f);
        int row = 0;
        for (const QString& text : m_hud.ticker) {
            // Slide in from the right and fade in, then fade out before the row is dropped (plan G7); reduced motion has neither.
            qreal rowAlpha = 1.0, slide = 0.0;
            if (row < m_hud.tickerAges.size() && !m_hud.reducedMotion) {
                const qreal age = m_hud.tickerAges[row];
                if (age < m_hud.tickerInSeconds) {
                    const qreal t = qBound(0.0, age / qMax(1e-6, m_hud.tickerInSeconds), 1.0);
                    const qreal e = t * t * (3.0 - 2.0 * t);
                    rowAlpha = e;
                    slide = (1.0 - e) * m_hud.tickerSlidePx;
                } else if (age > m_hud.tickerSeconds - m_hud.tickerOutSeconds) {
                    rowAlpha = qBound(0.0, (m_hud.tickerSeconds - age) / qMax(1e-6, m_hud.tickerOutSeconds), 1.0);
                }
            }
            const QRect r(tx + qRound(slide), ty + row * (rowH + rowGap), tw, rowH);
            p.setOpacity(rowAlpha);
            p.setBrush(QColor(8, 14, 26, 200));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(r, 4, 4);
            p.setBrush(QColor(0, 230, 255));
            p.drawRect(QRect(r.left(), r.top(), 3, r.height()));
            p.setPen(QColor(226, 234, 246));
            const QString shown = QFontMetrics(f).elidedText(text, Qt::ElideRight, r.width() - 16);
            p.drawText(r.adjusted(10, 0, -6, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, shown);
            ++row;
        }
    }
    p.restore();
}

// A kerb hit (plan G7): red and white stripes down the edge of the screen on the side the wheels touched. It fades with
// m_hud.kerbFlash, so the streaks last as long as the flash does (0.25 s).
void RasterRenderer::renderKerbStreaks(QPainter& p, int w, int h) {
    const qreal a = qBound(0.0, m_hud.kerbFlash, 1.0);
    const int band = qRound(w * 0.035);
    const int x0 = m_hud.kerbSide < 0 ? 0 : w - band;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    const int stripe = 26;
    for (int y = 0, i = 0; y < h; y += stripe, ++i) {
        p.setBrush(i % 2 == 0 ? QColor(230, 40, 40, qRound(170 * a)) : QColor(245, 245, 245, qRound(170 * a)));
        p.drawRect(QRect(x0, y, band, stripe));
    }
    p.restore();
}
