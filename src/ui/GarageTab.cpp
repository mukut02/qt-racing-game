#include "GameWindow.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QFont>
#include <QRandomGenerator>
#include <QInputDialog>
#include <QtMath>

void GameWindow::selectTrack(TrackTheme theme) {
    m_engine.setTrackTheme(theme);
    NetworkManager::instance().notifyTrackChange(
        static_cast<int>(theme),
        static_cast<int>(m_engine.getTimeOfDay()));
    if (NetworkManager::instance().isConnected()) {
        NetworkManager::instance().resetPeersToStartingGrid(m_engine);
    }
}

void GameWindow::handleCarSelectionOrPurchase(int carIdx) {
    carIdx = qBound(0, carIdx, kCarCount - 1);
    m_previewCarIdx = carIdx;
    PlayerProfile& prof = m_engine.getProfileMutable();
    const CarSpec& spec = kCars[carIdx];

    if (prof.ownsCar(carIdx)) {
        m_engine.setSelectedCar(carIdx);
        NetworkManager::instance().notifyCarChange(carIdx);
        m_garageBannerText = QString("CHASSIS EQUIPPED: %1  —  %2").arg(spec.name).arg(spec.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 4.0;
    } else if (prof.buyCar(carIdx)) {
        m_engine.setSelectedCar(carIdx);
        NetworkManager::instance().notifyCarChange(carIdx);
        m_garageBannerText = QString("UNLOCKED & EQUIPPED: %1 (-%2 COINS)!  %3")
                                 .arg(spec.name)
                                 .arg(spec.price)
                                 .arg(spec.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 5.0;
    } else {
        int needed = spec.price - prof.coins;
        m_garageBannerText = QString("LOCKED SUPERCAR: %1 REQUIRES %2 COINS (NEED %3 MORE COINS — RACE TO EARN!)")
                                 .arg(spec.name)
                                 .arg(spec.price)
                                 .arg(needed);
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.5;
    }
    update();
}

void GameWindow::handleEngineSelectionOrPurchase(int engineIdx) {
    engineIdx = qBound(0, engineIdx, kEngineCount - 1);
    m_previewEngineIdx = engineIdx;
    PlayerProfile& prof = m_engine.getProfileMutable();
    const EngineSpec& eng = kEngines[engineIdx];

    if (prof.ownsEngine(engineIdx)) {
        m_engine.setSelectedEngine(engineIdx);
        m_garageBannerText = QString("POWERTRAIN INSTALLED: %1 (%2 HP)  —  %3")
                                 .arg(eng.name)
                                 .arg(eng.horsepower)
                                 .arg(eng.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 4.0;
    } else if (prof.buyEngine(engineIdx)) {
        m_engine.setSelectedEngine(engineIdx);
        m_garageBannerText = QString("UNLOCKED & INSTALLED: %1 (%2 HP, -%3 COINS)!  %4")
                                 .arg(eng.name)
                                 .arg(eng.horsepower)
                                 .arg(eng.price)
                                 .arg(eng.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 5.0;
    } else {
        int needed = eng.price - prof.coins;
        m_garageBannerText = QString("LOCKED POWERTRAIN: %1 REQUIRES %2 COINS (NEED %3 MORE COINS!)")
                                 .arg(eng.name)
                                 .arg(eng.price)
                                 .arg(needed);
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.5;
    }
    update();
}

void GameWindow::renderGarageTab(QPainter& p, int contentX, int contentW, int topY, int h) {
    const PlayerProfile& prof = m_engine.getProfile();
    const PlayerCar& player = m_engine.getPlayer();

    int curY = topY;
    // Status / Purchase Feedback Banner
    QRect bannerRect(contentX, curY, contentW, 28);
    if (m_garageBannerTimer > 0.0 && !m_garageBannerText.isEmpty()) {
        p.setBrush(m_garageBannerIsError ? QColor(125, 22, 32, 235) : QColor(14, 58, 42, 235));
        p.setPen(QPen(m_garageBannerIsError ? QColor(255, 85, 95) : QColor(45, 240, 135), 1.5));
        p.drawRoundedRect(bannerRect, 6, 6);
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(bannerRect, Qt::AlignCenter, m_garageBannerText);
    } else {
        p.setBrush(QColor(13, 20, 32, 230));
        p.setPen(QPen(QColor(46, 64, 90), 1.0));
        p.drawRoundedRect(bannerRect, 6, 6);
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(255, 218, 85));
        p.drawText(bannerRect, Qt::AlignCenter,
                   "CUSTOMIZATION SHOWROOM: Select any Owned Car or Engine to Equip, or click any Locked item to Unlock with Coins!");
    }
    curY += 34;

    int colGap = 12;
    int leftW = qRound(contentW * 0.34);
    int rightW = qRound(contentW * 0.34);
    int centerW = contentW - leftW - rightW - 2 * colGap;
    int panelH = qMin(430, h - curY - 76);

    // =============================================================
    // LEFT COLUMN: 4 SUPERCAR CHASSIS CARDS (WITH LOCKS & FEATURES)
    // =============================================================
    QRect leftHdr(contentX, curY, leftW, 22);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(0, 230, 255));
    p.drawText(leftHdr, Qt::AlignLeft | Qt::AlignVCenter, "01  •  SUPERCAR LINEUP (4 CHASSIS)");

    int carCardY = curY + 24;
    int carGap = 7;
    int carCardH = (panelH - 24 - 3 * carGap) / 4;

    for (int i = 0; i < kCarCount; ++i) {
        int cIdx = kCarDisplayOrder[i];
        const CarSpec& cs = kCars[cIdx];
        QColor accent(cs.accentRgb);
        bool owned = prof.ownsCar(cIdx);
        bool equipped = (player.selectedCar == cIdx);
        bool previewed = (m_previewCarIdx == cIdx);
        bool canAfford = (prof.coins >= cs.price);

        QRect card(contentX, carCardY + i * (carCardH + carGap), leftW, carCardH);
        m_garageCarCards[i] = card;
        bool hov = card.contains(m_mousePos);

        QLinearGradient cg(card.topLeft(), card.bottomRight());
        if (equipped) {
            cg.setColorAt(0.0, QColor(22, 38, 60, 248));
            cg.setColorAt(1.0, QColor(12, 22, 36, 248));
        } else if (owned) {
            cg.setColorAt(0.0, hov ? QColor(22, 34, 52, 242) : QColor(14, 21, 32, 235));
            cg.setColorAt(1.0, QColor(10, 15, 24, 235));
        } else {
            cg.setColorAt(0.0, hov ? QColor(28, 24, 34, 242) : QColor(14, 15, 22, 230));
            cg.setColorAt(1.0, QColor(9, 10, 16, 235));
        }
        p.setBrush(cg);
        p.setPen(QPen(equipped ? accent : (previewed ? QColor(255, 215, 75) : (hov ? accent.lighter(115) : QColor(40, 56, 78))),
                      equipped ? 2.0 : 1.2));
        p.drawRoundedRect(card, 7, 7);
        p.fillRect(QRect(card.x(), card.y() + 6, 4, card.height() - 12), owned ? accent : QColor(110, 120, 138));

        // Car miniature sprite
        const QImage& spr = RasterAssets::instance().getVehicle(cs.sprite, true, false, false, false);
        QRect sprRect(card.x() + 10, card.y() + (card.height() - 44) / 2, 58, 44);
        p.drawImage(sprRect, spr);

        // Car Name & Tagline
        int tx = card.x() + 74;
        int tw = card.width() - 82;
        p.setFont(QFont("Arial", 9, QFont::Black));
        p.setPen(owned ? Qt::white : QColor(195, 205, 220));
        p.drawText(QRect(tx, card.y() + 5, tw - 92, 16), Qt::AlignLeft | Qt::AlignVCenter, cs.name);

        // Status / Price Pill on top-right of card
        QRect badge(card.right() - 94, card.y() + 5, 88, 17);
        if (equipped) {
            p.setBrush(QColor(40, 235, 130, 50));
            p.setPen(QPen(QColor(40, 235, 130), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Black));
            p.setPen(QColor(60, 250, 145));
            p.drawText(badge, Qt::AlignCenter, "✓ EQUIPPED");
        } else if (owned) {
            p.setBrush(QColor(0, 210, 255, 35));
            p.setPen(QPen(QColor(0, 215, 255, 160), 1.0));
            p.drawRoundedRect(badge, 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Bold));
            p.setPen(QColor(130, 235, 255));
            p.drawText(badge, Qt::AlignCenter, "OWNED • EQUIP");
        } else {
            p.setBrush(canAfford ? QColor(255, 195, 35, 55) : QColor(45, 30, 36, 180));
            p.setPen(QPen(canAfford ? QColor(255, 210, 60) : QColor(165, 75, 85), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Black));
            p.setPen(canAfford ? QColor(255, 225, 85) : QColor(255, 130, 135));
            p.drawText(badge, Qt::AlignCenter, QString("🔒 %1 🪙").arg(cs.price));
        }

        // Base specs row
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(accent);
        p.drawText(QRect(tx, card.y() + 22, tw, 14), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1 KM/H BASE  •  GRIP %2%  •  ARMOR %3%")
                       .arg((int)cs.maxSpeed)
                       .arg(qRound(cs.grip * 100))
                       .arg(qRound(cs.armor * 100)));

        // Unique Feature description
        p.setFont(QFont("Arial", 6, QFont::Normal));
        p.setPen(QColor(160, 180, 205));
        p.drawText(QRect(tx, card.y() + 37, tw, card.height() - 40), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   cs.feature);
    }

    // =============================================================
    // CENTER COLUMN: SHOWROOM TURNTABLE & COMBINED PERFORMANCE SPECS
    // =============================================================
    int centerX = contentX + leftW + colGap;
    QRect centerCard(centerX, curY, centerW, panelH);
    p.setBrush(QColor(11, 16, 26, 246));
    p.setPen(QPen(QColor(0, 220, 255, 150), 1.5));
    p.drawRoundedRect(centerCard, 8, 8);
    p.fillRect(QRect(centerX, curY, centerW, 3), QColor(255, 210, 65));

    int pCarIdx = qBound(0, m_previewCarIdx, kCarCount - 1);
    int pEngIdx = qBound(0, m_previewEngineIdx, kEngineCount - 1);
    const CarSpec& cSpec = kCars[pCarIdx];
    const EngineSpec& eSpec = kEngines[pEngIdx];
    QColor cAccent(cSpec.accentRgb);

    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(255, 220, 80));
    p.drawText(QRect(centerX + 12, curY + 8, centerW - 24, 16), Qt::AlignCenter, "SHOWROOM STAGE  •  LIVE DYNO SPECS");

    // Showroom Stage Pedestal & Dual Car Views
    QRect stageRect(centerX + 12, curY + 28, centerW - 24, 118);
    QRadialGradient stageGlow(stageRect.center().x(), stageRect.bottom() - 18, stageRect.width() * 0.54);
    stageGlow.setColorAt(0.0, QColor(cAccent.red(), cAccent.green(), cAccent.blue(), 82));
    stageGlow.setColorAt(0.6, QColor(0, 195, 255, 24));
    stageGlow.setColorAt(1.0, QColor(8, 12, 20, 0));
    p.setBrush(stageGlow);
    p.setPen(QPen(QColor(42, 60, 86), 1));
    p.drawRoundedRect(stageRect, 7, 7);

    // Overhead Studio Softbox Light Bars
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 38));
    p.drawRoundedRect(QRect(stageRect.x() + 24, stageRect.y() + 5, stageRect.width() - 48, 3), 1, 1);

    // Glowing Double-Ring Turntable Floor
    p.setBrush(QColor(14, 24, 38, 195));
    p.setPen(QPen(cAccent, 1.8));
    p.drawEllipse(QPointF(stageRect.center().x(), stageRect.bottom() - 18), stageRect.width() * 0.42, 15);
    p.setPen(QPen(QColor(255, 220, 85, 130), 1.0));
    p.drawEllipse(QPointF(stageRect.center().x(), stageRect.bottom() - 18), stageRect.width() * 0.34, 10);

    const QImage& sideImg = RasterAssets::instance().getVehicleSide(cSpec.sprite, true);
    const QImage& rearImg = RasterAssets::instance().getVehicle(cSpec.sprite, true, true, false, false);
    p.drawImage(QRect(stageRect.x() + 10, stageRect.y() + 18, stageRect.width() * 0.56, 76), sideImg);
    p.drawImage(QRect(stageRect.right() - int(stageRect.width() * 0.40) - 8, stageRect.y() + 14, int(stageRect.width() * 0.40), 82), rearImg);

    // Combined Title & Horsepower Badge
    int specY = stageRect.bottom() + 8;
    p.setFont(QFont("Arial", 10, QFont::Black));
    p.setPen(Qt::white);
    p.drawText(QRect(centerX + 12, specY, centerW - 24, 18), Qt::AlignCenter,
               QString("%1  +  %2").arg(cSpec.name).arg(eSpec.name));

    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(QColor(255, 215, 70));
    qreal combSpeed = cSpec.maxSpeed + eSpec.topSpeedBonus;
    qreal combAccel = cSpec.accel + eSpec.accelBonus + (eSpec.lowSpeedTorque + eSpec.highSpeedBoost) * 0.35;
    qreal combGrip = cSpec.grip * eSpec.gripMod;
    qreal combArmor = cSpec.armor * eSpec.armorMod;
    p.drawText(QRect(centerX + 12, specY + 18, centerW - 24, 16), Qt::AlignCenter,
               QString("POWER: %1 HP   •   MAX SPEED: %2 KM/H").arg(eSpec.horsepower).arg((int)combSpeed));

    // 4 Animated Dyno Telemetry Bars
    auto drawDynoBar = [&](int by, const QString& label, const QString& valText, qreal baseFrac, qreal totalFrac, const QColor& col) {
        int bx = centerX + 14;
        int bw = centerW - 28;
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(175, 195, 220));
        p.drawText(QRect(bx, by, bw, 14), Qt::AlignLeft | Qt::AlignVCenter, label);
        p.setPen(col);
        p.drawText(QRect(bx, by, bw, 14), Qt::AlignRight | Qt::AlignVCenter, valText);

        QRect track(bx, by + 15, bw, 8);
        p.fillRect(track, QColor(20, 28, 42));
        int baseW = qRound(bw * qBound(0.05, baseFrac, 1.0));
        int totW = qRound(bw * qBound(0.05, totalFrac, 1.0));
        p.fillRect(QRect(bx, by + 15, qMin(baseW, totW), 8), col);
        if (totW > baseW) {
            p.fillRect(QRect(bx + baseW, by + 15, totW - baseW, 8), QColor(45, 245, 135));
        }
    };

    int barY = specY + 38;
    drawDynoBar(barY, "TOP SPEED", QString("%1 KM/H (+%2)").arg((int)combSpeed).arg((int)eSpec.topSpeedBonus),
                (cSpec.maxSpeed - 180.0) / 60.0, (combSpeed - 180.0) / 60.0, QColor(0, 225, 255));
    drawDynoBar(barY + 28, "ACCELERATION", QString("%1 RATING (%2 HP)").arg(qRound(combAccel)).arg(eSpec.horsepower),
                (cSpec.accel - 75.0) / 65.0, (combAccel - 75.0) / 65.0, QColor(255, 195, 45));
    drawDynoBar(barY + 56, "CORNERING GRIP", QString("%1%").arg(qRound(combGrip * 100)),
                cSpec.grip / 1.40, combGrip / 1.40, QColor(175, 125, 255));
    drawDynoBar(barY + 84, "ARMOR DURABILITY", QString("%1%").arg(qRound(combArmor * 100)),
                cSpec.armor / 1.65, combArmor / 1.65, QColor(50, 235, 140));

    // Coin Prize Purse Guide Box at bottom of Center Card
    QRect earnBox(centerX + 12, centerCard.bottom() - 62, centerW - 24, 52);
    p.setBrush(QColor(16, 24, 36, 225));
    p.setPen(QPen(QColor(255, 205, 60, 145), 1));
    p.drawRoundedRect(earnBox, 6, 6);
    p.setFont(QFont("Arial", 7, QFont::Black));
    p.setPen(QColor(255, 220, 80));
    p.drawText(earnBox.adjusted(8, 4, -8, -28), Qt::AlignCenter, "CHAMPIONSHIP PRIZE PURSE");
    p.setFont(QFont("Arial", 6, QFont::Bold));
    p.setPen(QColor(195, 215, 235));
    p.drawText(earnBox.adjusted(8, 20, -8, -4), Qt::AlignCenter | Qt::TextWordWrap,
               "1st: 500 COINS  •  2nd: 350 COINS  •  3rd: 250 COINS  •  Clean Race: +100 COINS\n"
               "Difficulty Multiplier: Rookie 1.0x  |  Pro Circuit 1.5x  |  Championship 2.5x!");

    // =============================================================
    // RIGHT COLUMN: 5 ENGINE POWERTRAIN UPGRADES (WITH LOCKS & HP)
    // =============================================================
    int rightX = centerX + centerW + colGap;
    QRect rightHdr(rightX, curY, rightW, 22);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(255, 205, 55));
    p.drawText(rightHdr, Qt::AlignLeft | Qt::AlignVCenter, "02  •  ENGINE POWERTRAINS (5 BLOCKS)");

    int engCardY = curY + 24;
    int engGap = 6;
    int engCardH = (panelH - 24 - 4 * engGap) / 5;

    for (int e = 0; e < kEngineCount; ++e) {
        const EngineSpec& es = kEngines[e];
        QColor eCol(es.accentRgb);
        bool owned = prof.ownsEngine(e);
        bool equipped = (player.selectedEngine == e);
        bool previewed = (m_previewEngineIdx == e);
        bool canAfford = (prof.coins >= es.price);

        QRect card(rightX, engCardY + e * (engCardH + engGap), rightW, engCardH);
        m_garageEngineCards[e] = card;
        bool hov = card.contains(m_mousePos);

        p.setBrush(equipped ? QColor(22, 36, 54, 248) : (hov ? QColor(22, 30, 46, 240) : QColor(13, 19, 30, 235)));
        p.setPen(QPen(equipped ? eCol : (previewed ? QColor(255, 215, 75) : (hov ? eCol.lighter(115) : QColor(40, 56, 78))),
                      equipped ? 2.0 : 1.1));
        p.drawRoundedRect(card, 7, 7);
        p.fillRect(QRect(card.x(), card.y() + 5, 4, card.height() - 10), owned ? eCol : QColor(110, 120, 138));

        // Engine HP Icon Badge on Left
        QRect hpBox(card.x() + 10, card.y() + 7, 54, card.height() - 14);
        p.setBrush(QColor(18, 26, 40));
        p.setPen(QPen(eCol, 1.2));
        p.drawRoundedRect(hpBox, 4, 4);
        p.setFont(QFont("Arial", 9, QFont::Black));
        p.setPen(eCol);
        p.drawText(hpBox.adjusted(0, 4, 0, -16), Qt::AlignCenter, QString::number(es.horsepower));
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(185, 205, 225));
        p.drawText(hpBox.adjusted(0, 20, 0, -2), Qt::AlignCenter, "HP");

        int tx = card.x() + 72;
        int tw = card.width() - 80;
        p.setFont(QFont("Arial", 8, QFont::Black));
        p.setPen(owned ? Qt::white : QColor(195, 205, 220));
        p.drawText(QRect(tx, card.y() + 4, tw - 90, 15), Qt::AlignLeft | Qt::AlignVCenter, es.name);

        // Lock / Price / Equipped Pill on top-right
        QRect badge(card.right() - 92, card.y() + 4, 86, 16);
        if (equipped) {
            p.setBrush(QColor(40, 235, 130, 50));
            p.setPen(QPen(QColor(40, 235, 130), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Black));
            p.setPen(QColor(60, 250, 145));
            p.drawText(badge, Qt::AlignCenter, "✓ INSTALLED");
        } else if (owned) {
            p.setBrush(QColor(0, 210, 255, 35));
            p.setPen(QPen(QColor(0, 215, 255, 160), 1.0));
            p.drawRoundedRect(badge, 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Bold));
            p.setPen(QColor(130, 235, 255));
            p.drawText(badge, Qt::AlignCenter, "OWNED • INSTALL");
        } else {
            p.setBrush(canAfford ? QColor(255, 195, 35, 55) : QColor(45, 30, 36, 180));
            p.setPen(QPen(canAfford ? QColor(255, 210, 60) : QColor(165, 75, 85), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Black));
            p.setPen(canAfford ? QColor(255, 225, 85) : QColor(255, 130, 135));
            p.drawText(badge, Qt::AlignCenter, QString("🔒 %1 🪙").arg(es.price));
        }

        // Spec Bonus Line
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(eCol);
        p.drawText(QRect(tx, card.y() + 20, tw, 13), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1  •  +%2 KM/H  •  +%3 ACCEL")
                       .arg(es.layout)
                       .arg((int)es.topSpeedBonus)
                       .arg((int)es.accelBonus));

        // Unique Feature Line
        p.setFont(QFont("Arial", 6, QFont::Normal));
        p.setPen(QColor(155, 175, 200));
        p.drawText(QRect(tx, card.y() + 34, tw, card.height() - 36), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   es.feature);
    }

    // Bottom Command Dock for Garage Tab
    int actY = curY + panelH + 10;
    int primaryW = 310;
    int secondaryW = 225;
    int actH = 38;
    int actGap = 14;
    int actTotalW = primaryW + 2 * secondaryW + 2 * actGap;
    int actStartX = contentX + (contentW - actTotalW) / 2;

    m_resumeBtn = QRect(actStartX, actY, primaryW, actH);
    bool startHov = m_resumeBtn.contains(m_mousePos);
    QLinearGradient resumeGrad(m_resumeBtn.topLeft(), m_resumeBtn.bottomRight());
    resumeGrad.setColorAt(0.0, startHov ? QColor(20, 240, 140) : QColor(0, 215, 120));
    resumeGrad.setColorAt(1.0, startHov ? QColor(0, 185, 95) : QColor(0, 160, 80));
    p.setBrush(resumeGrad);
    p.setPen(QPen(QColor(130, 255, 195), startHov ? 2.2 : 1.6));
    p.drawRoundedRect(m_resumeBtn, 6, 6);
    p.setFont(QFont("Arial", 10, QFont::Black));
    p.setPen(QColor(6, 18, 10));
    p.drawText(m_resumeBtn, Qt::AlignCenter, "▶  RACE WITH THIS BUILD  [ENTER]");

    m_repairBtn = QRect(actStartX + primaryW + actGap, actY, secondaryW, actH);
    bool backHov = m_repairBtn.contains(m_mousePos);
    p.setBrush(backHov ? QColor(34, 48, 68) : QColor(22, 32, 48));
    p.setPen(QPen(QColor(0, 215, 255), 1.4));
    p.drawRoundedRect(m_repairBtn, 6, 6);
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(m_repairBtn, Qt::AlignCenter, "◀  BACK TO CIRCUITS");

    m_lightsBtn = QRect(actStartX + primaryW + secondaryW + 2 * actGap, actY, secondaryW, actH);
    bool lgtHov = m_lightsBtn.contains(m_mousePos);
    p.setBrush(lgtHov ? QColor(32, 48, 72) : QColor(22, 34, 52));
    p.setPen(QPen(QColor(255, 195, 55), 1.4));
    p.drawRoundedRect(m_lightsBtn, 6, 6);
    p.setPen(QColor(255, 220, 110));
    p.drawText(m_lightsBtn, Qt::AlignCenter, "SHOWROOM AMBIENCE [N]");
}
