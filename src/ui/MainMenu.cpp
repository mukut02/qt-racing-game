#include "GameWindow.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QFont>
#include <QRandomGenerator>
#include <QInputDialog>
#include <QtMath>

void GameWindow::renderMainMenuOverlay(QPainter& p) {
    int w = width();
    int h = height();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 1. Luxury Obsidian-Glass Showroom Backdrop
    QLinearGradient bgGrad(0, 0, 0, h);
    bgGrad.setColorAt(0.0, QColor(5, 9, 17, 236));
    bgGrad.setColorAt(0.45, QColor(9, 14, 26, 216));
    bgGrad.setColorAt(1.0, QColor(4, 7, 14, 242));
    p.fillRect(0, 0, w, h, bgGrad);

    // Subtle animated diagonal showroom light beams
    int gridShift = qRound(m_menuAnimTime * 18.0) % 64;
    p.setPen(QPen(QColor(0, 215, 255, 9), 1));
    for (int gx = -h + gridShift; gx < w + h; gx += 64) {
        p.drawLine(gx, 0, gx + h, h);
    }

    // Dual warm-gold & cyan ambient studio spotlights
    qreal pulse = 0.5 + 0.5 * qSin(m_menuAnimTime * 2.4);
    QRadialGradient spotGrad(w * 0.5, h * 0.14, w * 0.48);
    spotGrad.setColorAt(0.0, QColor(0, 210, 255, qRound(24 + 8 * pulse)));
    spotGrad.setColorAt(0.55, QColor(255, 195, 55, qRound(10 + 4 * pulse)));
    spotGrad.setColorAt(1.0, QColor(0, 210, 255, 0));
    p.fillRect(0, 0, w, h, spotGrad);

    // Floating Golden & Cyan Showroom Bokeh Motes
    p.setPen(Qt::NoPen);
    for (int m = 0; m < 14; ++m) {
        qreal mx = fmod((m * 137.0) + m_menuAnimTime * (12.0 + (m % 4) * 5.0), (qreal)w);
        qreal my = fmod((m * 89.0) - m_menuAnimTime * (10.0 + (m % 3) * 4.0) + h * 4.0, (qreal)h);
        qreal mRad = 1.6 + (m % 3) * 1.1;
        QColor mc = (m % 2 == 0) ? QColor(255, 215, 90, 38) : QColor(80, 230, 255, 34);
        p.setBrush(mc);
        p.drawEllipse(QPointF(mx, my), mRad, mRad);
    }

    // Top & Bottom Accent Horizon Laser Lines
    QLinearGradient topBarGrad(0, 0, w, 0);
    topBarGrad.setColorAt(0.0, QColor(0, 210, 255, 0));
    topBarGrad.setColorAt(0.25, QColor(0, 210, 255, 220));
    topBarGrad.setColorAt(0.5, QColor(255, 215, 70, 255));
    topBarGrad.setColorAt(0.75, QColor(0, 210, 255, 220));
    topBarGrad.setColorAt(1.0, QColor(0, 210, 255, 0));
    p.fillRect(0, 0, w, 3, topBarGrad);
    p.fillRect(0, h - 2, w, 2, topBarGrad);

    // Top Motorsport Header Bar
    int contentW = qMin(1160, w - 48);
    int contentX = (w - contentW) / 2;
    const PlayerProfile& prof = m_engine.getProfile();
    const PlayerCar& player = m_engine.getPlayer();

    // Left Driver License & Career Record Card (Click to Switch Driver / Sign Out)
    m_accountBadgeRect = QRect(contentX, 8, 308, 40);
    bool accHov = m_accountBadgeRect.contains(m_mousePos);
    QLinearGradient accGrad(m_accountBadgeRect.topLeft(), m_accountBadgeRect.bottomRight());
    accGrad.setColorAt(0.0, accHov ? QColor(20, 34, 52, 242) : QColor(13, 21, 34, 235));
    accGrad.setColorAt(1.0, QColor(10, 16, 26, 235));
    p.setBrush(accGrad);
    p.setPen(QPen(prof.isLoggedIn ? QColor(45, 240, 135, 180) : QColor(255, 205, 55, 180), accHov ? 1.8 : 1.2));
    p.drawRoundedRect(m_accountBadgeRect, 7, 7);

    // Driver Crest Circle
    QRect drvCircle(m_accountBadgeRect.x() + 9, m_accountBadgeRect.y() + 8, 24, 24);
    p.setBrush(prof.isLoggedIn ? QColor(20, 68, 46) : QColor(58, 44, 14));
    p.setPen(QPen(prof.isLoggedIn ? QColor(55, 245, 145) : QColor(255, 210, 65), 1.2));
    p.drawEllipse(drvCircle);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(Qt::white);
    QString initial = (!prof.username.isEmpty()) ? prof.username.left(1).toUpper() : QStringLiteral("D");
    p.drawText(drvCircle, Qt::AlignCenter, initial);

    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(prof.isLoggedIn ? QColor(85, 250, 160) : QColor(255, 220, 75));
    QString accHeader = prof.isLoggedIn
                            ? QString("DRIVER: %1   •   SWITCH").arg(prof.username.toUpper())
                            : QString("GUEST DRIVER   •   SIGN IN");
    p.drawText(m_accountBadgeRect.adjusted(40, 4, -8, -20), Qt::AlignLeft | Qt::AlignVCenter, accHeader);
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(185, 220, 250));
    p.drawText(m_accountBadgeRect.adjusted(40, 21, -8, -3), Qt::AlignLeft | Qt::AlignVCenter,
               QString("CAREER: %1 WINS  •  %2 PODIUMS  •  %3 RACES")
                   .arg(prof.wins)
                   .arg(prof.podiums)
                   .arg(prof.racesCompleted));

    // Center Main Championship Title
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(255, 212, 75));
    p.drawText(QRect(0, 7, w, 14), Qt::AlignCenter, "WORLD SERIES CHAMPIONSHIP   •   GRAND PRIX EDITION");

    p.setFont(QFont("Arial", 16, QFont::Black));
    p.setPen(Qt::white);
    p.drawText(QRect(0, 21, w, 26), Qt::AlignCenter, "A P E X   V E L O C I T Y");

    // Right Golden Coin Vault & Active Build Card
    QRect walletBadge(contentX + contentW - 312, 8, 312, 40);
    QLinearGradient wg(walletBadge.topLeft(), walletBadge.bottomRight());
    wg.setColorAt(0.0, QColor(46, 35, 10, 238));
    wg.setColorAt(0.55, QColor(18, 25, 38, 238));
    wg.setColorAt(1.0, QColor(12, 18, 28, 238));
    p.setBrush(wg);
    p.setPen(QPen(QColor(255, 208, 60, 205), 1.5));
    p.drawRoundedRect(walletBadge, 7, 7);
    p.fillRect(QRect(walletBadge.right() - 3, walletBadge.y() + 6, 3, 28), QColor(255, 210, 55));

    // Golden Coin Emblem
    QRect coinCircle(walletBadge.x() + 10, walletBadge.y() + 8, 24, 24);
    QRadialGradient cg(coinCircle.center(), 12);
    cg.setColorAt(0.0, QColor(255, 245, 150));
    cg.setColorAt(0.6, QColor(245, 185, 30));
    cg.setColorAt(1.0, QColor(175, 110, 10));
    p.setBrush(cg);
    p.setPen(QPen(QColor(255, 235, 120), 1.2));
    p.drawEllipse(coinCircle);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(45, 28, 4));
    p.drawText(coinCircle, Qt::AlignCenter, "$");

    p.setFont(QFont("Arial", 9, QFont::Black));
    p.setPen(QColor(255, 225, 80));
    QString coinStr = prof.isLoggedIn
                          ? QString("%1  •  %2 COINS").arg(prof.username.toUpper()).arg(prof.coins)
                          : QString("VAULT: %1 COINS").arg(prof.coins);
    if (player.lastRaceCoinsEarned > 0) {
        coinStr += QString("  (+%1)").arg(player.lastRaceCoinsEarned);
    }
    p.drawText(walletBadge.adjusted(40, 4, -12, -20), Qt::AlignLeft | Qt::AlignVCenter, coinStr);

    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(175, 230, 255));
    p.drawText(walletBadge.adjusted(40, 21, -12, -3), Qt::AlignLeft | Qt::AlignVCenter,
               QString("%1  •  %2 (%3 HP)").arg(player.carModelName).arg(player.engineModelName).arg(player.horsepower));

    // =============================================================
    // 3-TAB NAVIGATION BAR: [ CIRCUITS & RACE ] | [ GARAGE & ENGINES ] | [ ONLINE MULTIPLAYER ]
    // =============================================================
    int tabW = 286;
    int tabH = 28;
    int tabGap = 10;
    int totalTabsW = 3 * tabW + 2 * tabGap;
    int tabsStartX = (w - totalTabsW) / 2;
    m_soloTabBtn = QRect(tabsStartX, 53, tabW, tabH);
    m_garageTabBtn = QRect(tabsStartX + tabW + tabGap, 53, tabW, tabH);
    m_mpTabBtn = QRect(tabsStartX + 2 * (tabW + tabGap), 53, tabW, tabH);

    // Tab 0: Solo / Circuits
    bool soloActive = (m_menuTab == 0 && !m_showMultiplayerTab);
    bool soloHover = m_soloTabBtn.contains(m_mousePos);
    p.setBrush(soloActive ? QColor(0, 200, 245, 56) : (soloHover ? QColor(22, 32, 48, 230) : QColor(14, 20, 30, 215)));
    p.setPen(QPen(soloActive ? QColor(0, 235, 255) : (soloHover ? QColor(0, 195, 240) : QColor(44, 58, 78)), soloActive ? 1.8 : 1.2));
    p.drawRoundedRect(m_soloTabBtn, 6, 6);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(soloActive ? QColor(110, 245, 255) : (soloHover ? Qt::white : QColor(160, 180, 205)));
    p.drawText(m_soloTabBtn, Qt::AlignCenter, "01  •  WORLD TOUR CIRCUITS");

    // Tab 1: Garage (Cars & Engines Unlock / Upgrade Shop)
    bool garActive = (m_menuTab == 1 && !m_showMultiplayerTab);
    bool garHover = m_garageTabBtn.contains(m_mousePos);
    p.setBrush(garActive ? QColor(255, 195, 40, 58) : (garHover ? QColor(36, 30, 18, 230) : QColor(14, 20, 30, 215)));
    p.setPen(QPen(garActive ? QColor(255, 215, 65) : (garHover ? QColor(255, 195, 45) : QColor(44, 58, 78)), garActive ? 1.8 : 1.2));
    p.drawRoundedRect(m_garageTabBtn, 6, 6);
    p.setPen(garActive ? QColor(255, 228, 90) : (garHover ? Qt::white : QColor(215, 195, 145)));
    p.drawText(m_garageTabBtn, Qt::AlignCenter, "02  •  GARAGE: CARS & ENGINES 🪙");

    // Tab 2: Multiplayer
    bool hasPeer = NetworkManager::instance().isConnected();
    bool mpActive = (m_menuTab == 2 || m_showMultiplayerTab);
    bool mpHover = m_mpTabBtn.contains(m_mousePos);
    QColor mpAccent = hasPeer ? QColor(40, 230, 115) : QColor(0, 225, 255);
    p.setBrush(mpActive ? QColor(mpAccent.red(), mpAccent.green(), mpAccent.blue(), 52)
                        : (mpHover ? QColor(26, 34, 48, 230) : QColor(14, 20, 30, 215)));
    p.setPen(QPen(mpActive ? mpAccent : (mpHover ? mpAccent : QColor(44, 58, 78)), mpActive ? 1.8 : 1.2));
    p.drawRoundedRect(m_mpTabBtn, 6, 6);
    p.setPen(mpActive ? mpAccent : (hasPeer ? QColor(40, 230, 115) : (mpHover ? Qt::white : QColor(160, 180, 205))));
    p.drawText(m_mpTabBtn, Qt::AlignCenter, hasPeer ? "03  •  MULTIPLAYER [LIVE]" : "03  •  ONLINE MULTIPLAYER [O]");

    // Render Driver Account Login & Registration Lounge if not signed in or switching profile
    if (m_showAccountModal || !prof.isLoggedIn) {
        renderAccountLoginOverlay(p, w, h);
        p.restore();
        return;
    }

    // Render Garage Tab if selected
    if (m_menuTab == 1 && !m_showMultiplayerTab) {
        renderGarageTab(p, contentX, contentW, 86, h);
        int bottomY = h - 24;
        p.setPen(QColor(145, 168, 195));
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.drawText(QRect(0, bottomY, w, 18), Qt::AlignCenter,
                   "SHOWROOM:  Click any Supercar or Engine to Equip or Unlock with Coins   •   Win races on higher tiers for up to 2.5x Coin rewards!");
        p.restore();
        return;
    }

    if (m_showMultiplayerTab || m_menuTab == 2) {
        NetworkManager& net = NetworkManager::instance();
        m_discoveredRoomChips.clear();

        int paneW = qMin(1080, w - 56);
        int paneX = (w - paneW) / 2;
        int paneY = 86;

        // 1. Driver Profile & Online Server Bar
        QRect idCard(paneX, paneY, paneW, 50);
        p.setBrush(QColor(12, 18, 28, 238));
        p.setPen(QPen(QColor(40, 56, 80), 1.2));
        p.drawRoundedRect(idCard, 6, 6);
        p.fillRect(QRect(paneX, paneY + 8, 3, 34), QColor(0, 220, 255));

        // Driver Callsign (clickable to edit)
        m_editNameBtn = QRect(paneX + 10, paneY + 7, 210, 36);
        bool nameHover = m_editNameBtn.contains(m_mousePos);
        p.setBrush(nameHover ? QColor(24, 36, 54) : QColor(18, 26, 38));
        p.setPen(QPen(nameHover ? QColor(0, 235, 255) : QColor(0, 200, 240, 120), 1.2));
        p.drawRoundedRect(m_editNameBtn, 4, 4);
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(0, 220, 255));
        p.drawText(m_editNameBtn.adjusted(8, 3, -8, -19), Qt::AlignLeft, "DRIVER CALLSIGN [CLICK TO EDIT]");
        p.setFont(QFont("Arial", 9, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(m_editNameBtn.adjusted(8, 17, -8, -2), Qt::AlignLeft, net.getLocalPlayerName());

        // Online Global Server Button (connects players across any two different networks!)
        m_relayServerBtn = QRect(paneX + 228, paneY + 7, 285, 36);
        bool relHover = m_relayServerBtn.contains(m_mousePos);
        bool relOnline = net.isRelayConnected();
        p.setBrush(relHover ? QColor(24, 38, 56) : QColor(16, 24, 36));
        p.setPen(QPen(relOnline ? QColor(45, 240, 130) : (relHover ? QColor(255, 210, 65) : QColor(65, 95, 130)), 1.2));
        p.drawRoundedRect(m_relayServerBtn, 4, 4);
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(relOnline ? QColor(50, 245, 135) : QColor(255, 210, 65));
        p.drawText(m_relayServerBtn.adjusted(8, 3, -8, -19), Qt::AlignLeft,
                   relOnline ? "ONLINE SERVER [CONNECTED • CLICK TO CHANGE]" : "ONLINE SERVER [CLICK TO SET ADDRESS]");
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(Qt::white);
        QString relayDisp = net.getRelayServerEndpoint().isEmpty()
                                ? "LOCAL NETWORK (CLICK FOR GLOBAL ONLINE)"
                                : net.getRelayServerEndpoint();
        p.drawText(m_relayServerBtn.adjusted(8, 17, -8, -2), Qt::AlignLeft, relayDisp);

        // Direct Host Address Button
        m_remoteHostBtn = QRect(paneX + 521, paneY + 7, 265, 36);
        bool remHover = m_remoteHostBtn.contains(m_mousePos);
        p.setBrush(remHover ? QColor(24, 38, 56) : QColor(16, 24, 36));
        p.setPen(QPen(remHover ? QColor(0, 230, 255) : QColor(65, 95, 130), 1.2));
        p.drawRoundedRect(m_remoteHostBtn, 4, 4);
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(0, 220, 255));
        p.drawText(m_remoteHostBtn.adjusted(8, 3, -8, -19), Qt::AlignLeft, "DIRECT HOST ADDRESS [CLICK TO SET]");
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(Qt::white);
        QString remDisp = (net.getRemoteHostEndpoint().isEmpty() || net.getRemoteHostEndpoint() == "AUTO")
                              ? QString("AUTO-DETECT (%1)").arg(net.getLocalIpAddress())
                              : net.getRemoteHostEndpoint();
        p.drawText(m_remoteHostBtn.adjusted(8, 17, -8, -2), Qt::AlignLeft, remDisp);

        // Right Status Indicator
        QRect statusBox(paneX + paneW - 280, paneY + 7, 270, 36);
        p.setBrush(QColor(16, 23, 34));
        p.setPen(QPen(hasPeer ? QColor(40, 230, 115, 160) : QColor(45, 62, 86), 1.2));
        p.drawRoundedRect(statusBox, 4, 4);
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(hasPeer ? QColor(40, 230, 115) : QColor(0, 220, 255));
        p.drawText(statusBox.adjusted(10, 4, -10, -16), Qt::AlignRight,
                   hasPeer ? QString("ROOM ACTIVE: %1").arg(net.getRoomId()) : "MULTIPLAYER LOBBY READY");
        p.setFont(QFont("Arial", 7, QFont::Normal));
        p.setPen(QColor(145, 165, 190));
        int discCount = net.getDiscoveredHosts().size();
        p.drawText(statusBox.adjusted(10, 20, -10, -2), Qt::AlignRight,
                   hasPeer ? QString("CONNECTED DRIVERS: %1 / 8").arg(net.getConnectedPlayerCount())
                           : (discCount > 0 ? QString("%1 LIVE ROOM(S) AVAILABLE").arg(discCount) : "CREATE OR JOIN AN 8-CAR LOBBY"));

        int currentY = paneY + 56;

        // 1b. Interactive Multiplayer Loadout Selector (4 Supercars + 4 Circuits)
        QRect loadoutBar(paneX, currentY, paneW, 42);
        p.setBrush(QColor(11, 16, 25, 235));
        p.setPen(QPen(QColor(36, 50, 72), 1));
        p.drawRoundedRect(loadoutBar, 5, 5);

        int curCar = m_engine.getPlayer().selectedCar;
        int halfW = (paneW - 28) / 2;
        int mpCarBtnW = (halfW - 3 * 6) / 4;
        for (int c = 0; c < 4; ++c) {
            const CarSpec& cs = kCars[c];
            QColor col(cs.accentRgb);
            bool owned = prof.ownsCar(c);
            m_mpCarButtons[c] = QRect(paneX + 8 + c * (mpCarBtnW + 6), currentY + 6, mpCarBtnW, 30);
            bool isSel = (curCar == c);
            bool isHov = m_mpCarButtons[c].contains(m_mousePos);
            p.setBrush(isSel ? QColor(20, 30, 46) : (isHov ? QColor(22, 30, 44) : QColor(15, 21, 32)));
            p.setPen(QPen(isSel ? col : (isHov ? col.darker(120) : QColor(42, 54, 72)), isSel ? 1.6 : 1.0));
            p.drawRoundedRect(m_mpCarButtons[c], 4, 4);

            const QImage& vImg = RasterAssets::instance().getVehicle(cs.sprite, true, false, false, false);
            QRect iconR(m_mpCarButtons[c].x() + 4, m_mpCarButtons[c].y() + 4, 26, 20);
            p.drawImage(iconR, vImg);

            p.setFont(QFont("Arial", 6, QFont::Bold));
            p.setPen(isSel ? col : (owned ? Qt::white : QColor(255, 205, 65)));
            QString label = owned ? QString::fromLatin1(cs.name) : QString("🔒 %1").arg(cs.name);
            p.drawText(m_mpCarButtons[c].adjusted(32, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
        }

        const char* mpTrackNames[4] = {"PACIFIC COAST", "ALPINE SUMMIT", "NEO CITY", "RED ROCK"};
        QColor mpTrackCols[4] = {QColor(255, 145, 45), QColor(75, 180, 255), QColor(245, 65, 165), QColor(240, 105, 55)};
        int trackStartX = paneX + 18 + halfW;
        int mpTrkBtnW = (halfW - 3 * 6) / 4;
        int curTrk = static_cast<int>(m_engine.getCurrentTheme());
        bool canPickTrack = (!net.isConnected() || net.isHost());
        for (int t = 0; t < 4; ++t) {
            m_mpTrackButtons[t] = QRect(trackStartX + t * (mpTrkBtnW + 6), currentY + 6, mpTrkBtnW, 30);
            bool isSel = (curTrk == t);
            bool isHov = canPickTrack && m_mpTrackButtons[t].contains(m_mousePos);
            p.setBrush(isSel ? QColor(22, 32, 48) : (isHov ? QColor(22, 30, 44) : QColor(15, 21, 32)));
            p.setPen(QPen(isSel ? mpTrackCols[t] : (isHov ? mpTrackCols[t].darker(120) : QColor(42, 54, 72)), isSel ? 1.6 : 1.0));
            p.drawRoundedRect(m_mpTrackButtons[t], 4, 4);
            p.setFont(QFont("Arial", 6, QFont::Bold));
            p.setPen(isSel ? mpTrackCols[t] : (canPickTrack ? QColor(195, 210, 230) : QColor(110, 125, 145)));
            p.drawText(m_mpTrackButtons[t], Qt::AlignCenter, mpTrackNames[t]);
        }

        currentY += 48;

        // 2. Authentication Error or Connecting Banner
        if (m_authErrorTimer > 0.0 && !m_lastAuthError.isEmpty()) {
            QRect errRect(paneX, currentY, paneW, 32);
            p.setBrush(QColor(150, 22, 32, 235));
            p.setPen(QPen(QColor(255, 80, 90), 1.5));
            p.drawRoundedRect(errRect, 5, 5);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(errRect, Qt::AlignCenter, QString("UNABLE TO JOIN ROOM: %1").arg(m_lastAuthError));
            currentY += 38;
        } else if (net.isSearchingRoom()) {
            QRect searchRect(paneX, currentY, paneW, 32);
            p.setBrush(QColor(16, 48, 72, 235));
            p.setPen(QPen(QColor(0, 220, 255), 1.5));
            p.drawRoundedRect(searchRect, 5, 5);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(QColor(0, 235, 255));
            p.drawText(searchRect, Qt::AlignCenter, QString("CONNECTING TO ROOM [%1]...").arg(m_joinRoomId));
            currentY += 38;
        }

        // 3. Room Creation & Join Panels (when not connected)
        if (!net.isConnected()) {
            int cardGap = 16;
            int cardW = (paneW - cardGap) / 2;
            int cardH = qMin(256, h - currentY - 82);

            // --- LEFT CARD: CREATE & HOST ROOM ---
            QRect hostCard(paneX, currentY, cardW, cardH);
            p.setBrush(QColor(13, 19, 29, 238));
            p.setPen(QPen(QColor(42, 58, 82), 1.5));
            p.drawRoundedRect(hostCard, 7, 7);
            p.fillRect(QRect(hostCard.x(), hostCard.y(), cardW, 3), QColor(0, 220, 255));

            p.setFont(QFont("Arial", 11, QFont::Bold));
            p.setPen(QColor(0, 225, 255));
            p.drawText(hostCard.x() + 18, currentY + 24, "01  •  HOST MULTIPLAYER ROOM");
            p.setFont(QFont("Arial", 8, QFont::Normal));
            p.setPen(QColor(145, 165, 190));
            p.drawText(hostCard.x() + 18, currentY + 41, "Create an 8-driver championship lobby with Room ID & Passkey.");

            // Host Room ID Field
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(175, 195, 220));
            p.drawText(hostCard.x() + 18, currentY + 62, "ROOM ID  (CLICK TO EDIT)");
            int idBtnW = 110;
            m_hostRoomIdBox = QRect(hostCard.x() + 18, currentY + 68, cardW - 36 - idBtnW - 8, 30);
            p.setBrush(m_hostRoomIdBox.contains(m_mousePos) ? QColor(24, 34, 50) : QColor(19, 27, 40));
            p.setPen(QPen(QColor(0, 200, 240, 160), 1));
            p.drawRoundedRect(m_hostRoomIdBox, 4, 4);
            p.setFont(QFont("Arial", 10, QFont::Bold));
            p.setPen(QColor(0, 235, 255));
            p.drawText(m_hostRoomIdBox.adjusted(12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, m_hostRoomId);

            // Generate Random Room ID Button
            m_hostRandomIdBtn = QRect(hostCard.x() + cardW - 18 - idBtnW, currentY + 68, idBtnW, 30);
            p.setBrush(m_hostRandomIdBtn.contains(m_mousePos) ? QColor(32, 48, 72) : QColor(24, 36, 54));
            p.setPen(QPen(QColor(65, 100, 145), 1));
            p.drawRoundedRect(m_hostRandomIdBtn, 4, 4);
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(195, 225, 255));
            p.drawText(m_hostRandomIdBtn, Qt::AlignCenter, "NEW CODE");

            // Host Room Password Field
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(175, 195, 220));
            p.drawText(hostCard.x() + 18, currentY + 114, "ROOM PASSKEY  (CLICK TO EDIT  |  BLANK = OPEN LOBBY)");
            m_hostPassBox = QRect(hostCard.x() + 18, currentY + 120, cardW - 36, 30);
            p.setBrush(m_hostPassBox.contains(m_mousePos) ? QColor(24, 34, 50) : QColor(19, 27, 40));
            p.setPen(QPen(QColor(0, 200, 240, 160), 1));
            p.drawRoundedRect(m_hostPassBox, 4, 4);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(m_hostRoomPassword.isEmpty() ? QColor(110, 135, 165) : QColor(255, 205, 55));
            p.drawText(m_hostPassBox.adjusted(12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       m_hostRoomPassword.isEmpty() ? "OPEN LOBBY (NO PASSKEY)" : QString("PASSKEY: %1").arg(m_hostRoomPassword));

            // Info Box
            QRect infoBox(hostCard.x() + 18, currentY + 158, cardW - 36, 32);
            p.setBrush(QColor(10, 15, 24, 190));
            p.setPen(QPen(QColor(30, 42, 60), 1));
            p.drawRoundedRect(infoBox, 4, 4);
            p.setFont(QFont("Arial", 7, QFont::Normal));
            p.setPen(QColor(135, 160, 190));
            p.drawText(infoBox.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       QString("Share Room ID [%1] with friends to race together on local or online networks.").arg(m_hostRoomId));

            // Create & Host Button
            m_createRoomBtn = QRect(hostCard.x() + 18, currentY + cardH - 44, cardW - 36, 34);
            bool hostBtnHov = m_createRoomBtn.contains(m_mousePos);
            QLinearGradient hostGrad(m_createRoomBtn.topLeft(), m_createRoomBtn.bottomRight());
            hostGrad.setColorAt(0.0, hostBtnHov ? QColor(20, 210, 255) : QColor(0, 185, 230));
            hostGrad.setColorAt(1.0, hostBtnHov ? QColor(0, 145, 215) : QColor(0, 120, 185));
            p.setBrush(hostGrad);
            p.setPen(QPen(QColor(110, 245, 255), hostBtnHov ? 1.8 : 1.2));
            p.drawRoundedRect(m_createRoomBtn, 5, 5);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(m_createRoomBtn, Qt::AlignCenter, "CREATE & HOST ROOM");

            // --- RIGHT CARD: JOIN ROOM BY ID & PASSWORD ---
            QRect joinCard(paneX + cardW + cardGap, currentY, cardW, cardH);
            p.setBrush(QColor(13, 19, 29, 238));
            p.setPen(QPen(QColor(42, 58, 82), 1.5));
            p.drawRoundedRect(joinCard, 7, 7);
            p.fillRect(QRect(joinCard.x(), joinCard.y(), cardW, 3), QColor(255, 195, 40));

            p.setFont(QFont("Arial", 11, QFont::Bold));
            p.setPen(QColor(255, 205, 55));
            p.drawText(joinCard.x() + 18, currentY + 24, "02  •  JOIN MULTIPLAYER ROOM");
            p.setFont(QFont("Arial", 8, QFont::Normal));
            p.setPen(QColor(145, 165, 190));
            p.drawText(joinCard.x() + 18, currentY + 41, "Enter a Room ID & Passkey or click any active lobby below.");

            // Target Room ID Input
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(175, 195, 220));
            p.drawText(joinCard.x() + 18, currentY + 62, "ROOM ID  (CLICK TO EDIT)");
            m_joinRoomIdBox = QRect(joinCard.x() + 18, currentY + 68, cardW - 36, 30);
            p.setBrush(m_joinRoomIdBox.contains(m_mousePos) ? QColor(24, 34, 50) : QColor(19, 27, 40));
            p.setPen(QPen(QColor(255, 195, 40, 160), 1));
            p.drawRoundedRect(m_joinRoomIdBox, 4, 4);
            p.setFont(QFont("Arial", 10, QFont::Bold));
            p.setPen(QColor(255, 210, 65));
            p.drawText(m_joinRoomIdBox.adjusted(12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, m_joinRoomId);

            // Target Room Password Input
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(175, 195, 220));
            p.drawText(joinCard.x() + 18, currentY + 114, "ROOM PASSKEY  (CLICK TO EDIT)");
            m_joinPassBox = QRect(joinCard.x() + 18, currentY + 120, cardW - 36, 30);
            p.setBrush(m_joinPassBox.contains(m_mousePos) ? QColor(24, 34, 50) : QColor(19, 27, 40));
            p.setPen(QPen(QColor(255, 195, 40, 160), 1));
            p.drawRoundedRect(m_joinPassBox, 4, 4);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(m_joinRoomPassword.isEmpty() ? QColor(110, 135, 165) : QColor(255, 210, 65));
            p.drawText(m_joinPassBox.adjusted(12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       m_joinRoomPassword.isEmpty() ? "NO PASSKEY" : QString("PASSKEY: %1").arg(m_joinRoomPassword));

            // Active Rooms Detected Bar
            QRect discBox(joinCard.x() + 18, currentY + 158, cardW - 36, 32);
            p.setBrush(QColor(10, 15, 24, 190));
            p.setPen(QPen(QColor(30, 42, 60), 1));
            p.drawRoundedRect(discBox, 4, 4);

            const auto& hosts = net.getDiscoveredHosts();
            if (hosts.isEmpty()) {
                p.setFont(QFont("Arial", 7, QFont::Normal));
                p.setPen(QColor(135, 160, 190));
                p.drawText(discBox.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           "Automatically discovers active rooms on your network and online server.");
            } else {
                p.setFont(QFont("Arial", 7, QFont::Bold));
                p.setPen(QColor(40, 230, 115));
                p.drawText(discBox.x() + 10, discBox.y() + 20, "LIVE ROOMS:");
                int chipX = discBox.x() + 86;
                for (int hi = 0; hi < qMin(3, (int)hosts.size()); ++hi) {
                    QString rId = hosts[hi].roomId;
                    QString dispChip = hosts[hi].isWanRelay ? QString("%1 [ONLINE]").arg(rId) : rId;
                    int cw = qMax(76, dispChip.length() * 7 + 18);
                    if (chipX + cw > discBox.right() - 6) break;
                    QRect chipRect(chipX, discBox.y() + 4, cw, 24);
                    bool isSelectedRoom = (m_joinRoomId.compare(rId, Qt::CaseInsensitive) == 0);
                    p.setBrush(isSelectedRoom ? QColor(40, 230, 115, 55) : QColor(24, 36, 52));
                    p.setPen(QPen(isSelectedRoom ? QColor(40, 230, 115) : QColor(65, 95, 130), 1));
                    p.drawRoundedRect(chipRect, 3, 3);
                    p.setPen(Qt::white);
                    p.drawText(chipRect, Qt::AlignCenter, dispChip);
                    m_discoveredRoomChips.append(qMakePair(chipRect, rId));
                    chipX += cw + 6;
                }
            }

            // Enter & Join Button
            m_enterRoomBtn = QRect(joinCard.x() + 18, currentY + cardH - 44, cardW - 36, 34);
            bool joinBtnHov = m_enterRoomBtn.contains(m_mousePos);
            QLinearGradient joinGrad(m_enterRoomBtn.topLeft(), m_enterRoomBtn.bottomRight());
            joinGrad.setColorAt(0.0, joinBtnHov ? QColor(255, 175, 35) : QColor(235, 155, 20));
            joinGrad.setColorAt(1.0, joinBtnHov ? QColor(205, 120, 15) : QColor(180, 100, 10));
            p.setBrush(joinGrad);
            p.setPen(QPen(QColor(255, 220, 85), joinBtnHov ? 1.8 : 1.2));
            p.drawRoundedRect(m_enterRoomBtn, 5, 5);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(m_enterRoomBtn, Qt::AlignCenter, net.isSearchingRoom() ? "CONNECTING..." : "JOIN ROOM");

            currentY += cardH + 10;

            // Guide Footer Banner
            QRect tipCard(paneX, currentY, paneW, 28);
            p.setBrush(QColor(12, 16, 24, 210));
            p.setPen(QPen(QColor(32, 44, 60), 1));
            p.drawRoundedRect(tipCard, 5, 5);
            p.setFont(QFont("Arial", 7, QFont::Normal));
            p.setPen(QColor(155, 185, 215));
            p.drawText(tipCard, Qt::AlignCenter,
                       "ONLINE PLAY: Connect across different networks by setting the same [ONLINE SERVER] address, or race instantly on local Wi-Fi/LAN!");

            currentY += 36;
        } else {
            // 4. ACTIVE ROOM LOBBY ROSTER & CONTROLS (when connected)
            int lobbyH = 248;
            QRect lobbyCard(paneX, currentY, paneW, lobbyH);
            p.setBrush(QColor(12, 17, 26, 245));
            p.setPen(QPen(QColor(40, 230, 115, 170), 1.5));
            p.drawRoundedRect(lobbyCard, 6, 6);
            p.fillRect(QRect(paneX, currentY, paneW, 3), QColor(40, 230, 115));

            // Room Info Header Banner inside lobby
            QRect roomBadge(paneX + 16, currentY + 12, 210, 26);
            p.setBrush(QColor(18, 44, 28));
            p.setPen(QPen(QColor(40, 230, 115), 1.2));
            p.drawRoundedRect(roomBadge, 4, 4);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(QColor(40, 230, 115));
            p.drawText(roomBadge, Qt::AlignCenter, QString("ROOM ID: %1").arg(net.getRoomId().isEmpty() ? m_hostRoomId : net.getRoomId()));

            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(Qt::white);
            int totalConnected = net.getConnectedPlayerCount();
            p.drawText(paneX + 240, currentY + 29, QString("GRID: %1 / 8 DRIVERS   •   ROLE: %2   •   1.25x MULTIPLAYER COIN BONUS").arg(totalConnected).arg(net.isHost() ? "ROOM HOST" : QString("DRIVER P%1").arg(net.getMyPeerId() + 1)));

            p.setFont(QFont("Arial", 8, QFont::Bold));
            p.setPen(QColor(0, 220, 255));
            p.drawText(QRect(paneX + paneW - 310, currentY + 16, 294, 18), Qt::AlignRight,
                       QString("PING: %1 MS   •   SYNC: LIVE").arg(net.getAveragePingMs()));

            // 8-Player Slot Grid (2 rows x 4 columns) with Supercar Thumbnails
            int slotCols = 4;
            int slotGap = 8;
            int slotW = (paneW - 32 - (slotCols - 1) * slotGap) / slotCols;
            int slotH = 54;
            const auto& peers = net.getPeers();

            for (int slot = 0; slot < 8; ++slot) {
                int col = slot % slotCols;
                int row = slot / slotCols;
                int sx = paneX + 16 + col * (slotW + slotGap);
                int sy = currentY + 46 + row * (slotH + 8);
                QRect sRect(sx, sy, slotW, slotH);

                if (slot == net.getMyPeerId()) {
                    p.setBrush(QColor(18, 34, 52));
                    p.setPen(QPen(QColor(0, 230, 255), 1.5));
                    p.drawRoundedRect(sRect, 5, 5);
                    p.fillRect(QRect(sx, sy + 6, 3, slotH - 12), QColor(0, 230, 255));

                    int myCarIdx = qBound(0, m_engine.getPlayer().selectedCar, 3);
                    const QImage& carImg = RasterAssets::instance().getVehicle(kCars[myCarIdx].sprite, true, false, false, false);
                    p.drawImage(QRect(sx + 8, sy + 8, 44, 34), carImg);

                    p.setFont(QFont("Arial", 8, QFont::Bold));
                    p.setPen(QColor(0, 235, 255));
                    p.drawText(sx + 58, sy + 20, QString("[P%1] %2 (YOU)").arg(slot + 1).arg(net.getLocalPlayerName()));
                    p.setFont(QFont("Arial", 7, QFont::Normal));
                    p.setPen(QColor(175, 200, 225));
                    QString readyStr = (net.isHost() || net.isLocalReady()) ? "READY" : "STANDBY";
                    p.drawText(sx + 58, sy + 38, QString("%1  |  %2").arg(m_engine.getPlayer().carModelName).arg(readyStr));
                } else if (peers.contains(slot)) {
                    const auto& pr = peers[slot];
                    p.setBrush(QColor(20, 28, 40));
                    p.setPen(QPen(QColor(255, 200, 50), 1.2));
                    p.drawRoundedRect(sRect, 5, 5);
                    p.fillRect(QRect(sx, sy + 6, 3, slotH - 12), QColor(255, 200, 50));

                    int peerCarIdx = qBound(0, pr.carModel, 3);
                    const QImage& carImg = RasterAssets::instance().getVehicle(kCars[peerCarIdx].sprite, true, false, false, false);
                    p.drawImage(QRect(sx + 8, sy + 8, 44, 34), carImg);

                    p.setFont(QFont("Arial", 8, QFont::Bold));
                    p.setPen(QColor(255, 210, 65));
                    p.drawText(sx + 58, sy + 20, QString("[P%1] %2").arg(slot + 1).arg(pr.name));
                    p.setFont(QFont("Arial", 7, QFont::Normal));
                    p.setPen(QColor(165, 185, 210));
                    QString cName = kCars[peerCarIdx].name;
                    QString statusStr = (slot == 0) ? "HOST" : (pr.isReady ? "READY" : "STANDBY");
                    p.drawText(sx + 58, sy + 38, QString("%1  |  %2 ms  |  %3").arg(cName).arg(pr.pingMs).arg(statusStr));
                } else {
                    p.setBrush(QColor(14, 18, 25, 150));
                    p.setPen(QPen(QColor(34, 44, 60), 1));
                    p.drawRoundedRect(sRect, 5, 5);
                    p.setFont(QFont("Arial", 7, QFont::Bold));
                    p.setPen(QColor(75, 95, 120));
                    p.drawText(sRect, Qt::AlignCenter, QString("GRID SLOT P%1  •  OPEN").arg(slot + 1));
                }
            }

            // Action Controls Bar
            int actY = currentY + lobbyH - 46;
            int actH = 34;

            m_readyBtn = QRect(paneX + 16, actY, 150, actH);
            bool locReady = net.isLocalReady();
            p.setBrush(locReady ? QColor(20, 55, 38) : QColor(22, 34, 50));
            p.setPen(QPen(locReady ? QColor(40, 230, 115) : QColor(0, 220, 255), 1.2));
            p.drawRoundedRect(m_readyBtn, 5, 5);
            p.setFont(QFont("Arial", 8, QFont::Bold));
            p.setPen(locReady ? QColor(40, 230, 115) : QColor(0, 235, 255));
            p.drawText(m_readyBtn, Qt::AlignCenter, locReady ? "STATUS: READY" : "SET READY");

            int startW = 380;
            m_startMpBtn = QRect(paneX + (paneW - startW) / 2, actY, startW, actH);
            bool canStart = (net.isHost() && totalConnected >= 2);
            QLinearGradient sGrad(m_startMpBtn.topLeft(), m_startMpBtn.bottomRight());
            if (canStart) {
                sGrad.setColorAt(0.0, QColor(0, 220, 120));
                sGrad.setColorAt(1.0, QColor(0, 160, 80));
            } else if (net.isHost()) {
                sGrad.setColorAt(0.0, QColor(0, 155, 205));
                sGrad.setColorAt(1.0, QColor(0, 100, 155));
            } else {
                sGrad.setColorAt(0.0, QColor(26, 38, 54));
                sGrad.setColorAt(1.0, QColor(18, 28, 42));
            }
            p.setBrush(sGrad);
            p.setPen(QPen(canStart ? QColor(110, 255, 180) : (net.isHost() ? QColor(0, 220, 255) : QColor(50, 70, 95)), 1.5));
            p.drawRoundedRect(m_startMpBtn, 5, 5);
            p.setFont(QFont("Arial", 9, QFont::Bold));
            p.setPen(canStart ? QColor(8, 20, 12) : Qt::white);
            QString startText = net.isHost()
                                    ? (totalConnected >= 2 ? QString("LAUNCH MULTIPLAYER RACE  (%1 DRIVERS)").arg(totalConnected) : "LAUNCH PRACTICE OR WAIT FOR DRIVERS")
                                    : "WAITING FOR HOST TO LAUNCH RACE";
            p.drawText(m_startMpBtn, Qt::AlignCenter, startText);

            int discW = 160;
            m_disconnectBtn = QRect(paneX + paneW - 16 - discW, actY, discW, actH);
            p.setBrush(QColor(75, 22, 28));
            p.setPen(QPen(QColor(215, 60, 65), 1.2));
            p.drawRoundedRect(m_disconnectBtn, 5, 5);
            p.setFont(QFont("Arial", 8, QFont::Bold));
            p.setPen(QColor(255, 185, 185));
            p.drawText(m_disconnectBtn, Qt::AlignCenter, net.isHost() ? "CLOSE ROOM" : "LEAVE ROOM");

            currentY += lobbyH + 12;
        }

        // Return button at bottom of multiplayer tab
        m_resumeBtn = QRect(paneX + paneW / 2 - 140, currentY, 280, 34);
        bool retHov = m_resumeBtn.contains(m_mousePos);
        p.setBrush(retHov ? QColor(30, 44, 64) : QColor(22, 32, 46));
        p.setPen(QPen(retHov ? QColor(0, 220, 255) : QColor(60, 85, 115), 1.2));
        p.drawRoundedRect(m_resumeBtn, 5, 5);
        p.setFont(QFont("Arial", 9, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(m_resumeBtn, Qt::AlignCenter, "ENTER COCKPIT VIEW  [ESC / M]");

        p.restore();
        return;
    }

    // -------------------------------------------------------------
    // 1. AI GRID DIFFICULTY & COIN MULTIPLIER SELECTION ROW
    // -------------------------------------------------------------
    int diffGap = 14;
    int diffW = (contentW - 2 * diffGap) / 3;
    int diffH = 44;
    int diffY = 86;

    struct DiffData {
        GameDifficulty diff;
        QString title;
        QString desc;
        QColor accent;
    } diffs[] = {
        {DIFFICULTY_EASY, "TIER 1  •  ROOKIE SERIES", "6-Car Grid   |   1.0x Coin Rewards (1st: 500 🪙)", QColor(40, 225, 110)},
        {DIFFICULTY_NORMAL, "TIER 2  •  PRO CIRCUIT", "10-Car Grid  |   1.5x Coin Rewards (1st: 750 🪙)", QColor(255, 195, 40)},
        {DIFFICULTY_PRO, "TIER 3  •  WORLD CHAMPIONSHIP", "16-Car Grid  |   2.5x Coin Rewards (1st: 1,250 🪙)", QColor(255, 60, 80)}};

    GameDifficulty curDiff = m_engine.getDifficulty();

    for (int i = 0; i < 3; ++i) {
        m_diffButtons[i] = QRect(contentX + i * (diffW + diffGap), diffY, diffW, diffH);
        bool isCur = (curDiff == diffs[i].diff);
        bool isHov = m_diffButtons[i].contains(m_mousePos);

        p.setBrush(isCur ? QColor(18, 27, 42, 240) : (isHov ? QColor(18, 25, 38, 230) : QColor(12, 17, 26, 225)));
        p.setPen(QPen(isCur ? diffs[i].accent : (isHov ? diffs[i].accent.darker(125) : QColor(38, 50, 68)), isCur ? 1.8 : 1.1));
        p.drawRoundedRect(m_diffButtons[i], 6, 6);
        p.fillRect(QRect(m_diffButtons[i].x(), m_diffButtons[i].y() + 6, 3, diffH - 12),
                   isCur ? diffs[i].accent : QColor(50, 62, 80));

        p.setFont(QFont("Arial", 9, QFont::Bold));
        p.setPen(isCur ? diffs[i].accent : Qt::white);
        p.drawText(QRect(m_diffButtons[i].x() + 12, m_diffButtons[i].y() + 5, m_diffButtons[i].width() - 24, 16), Qt::AlignLeft, diffs[i].title);

        if (isCur) {
            QRect activeBadge(m_diffButtons[i].right() - 68, m_diffButtons[i].y() + 6, 58, 15);
            p.setBrush(QColor(diffs[i].accent.red(), diffs[i].accent.green(), diffs[i].accent.blue(), 40));
            p.setPen(QPen(diffs[i].accent, 1));
            p.drawRoundedRect(activeBadge, 3, 3);
            p.setFont(QFont("Arial", 6, QFont::Bold));
            p.setPen(diffs[i].accent);
            p.drawText(activeBadge, Qt::AlignCenter, "ACTIVE");
        }

        p.setFont(QFont("Arial", 7, QFont::Normal));
        p.setPen(QColor(165, 185, 210));
        p.drawText(QRect(m_diffButtons[i].x() + 12, m_diffButtons[i].y() + 23, m_diffButtons[i].width() - 24, 16), Qt::AlignLeft, diffs[i].desc);
    }

    // -------------------------------------------------------------
    // 2. ENVIRONMENT LIGHTING, SUPERCAR QUICK-SELECT & ENGINE TUNING BUTTON
    // -------------------------------------------------------------
    int todY = 136;
    int todH = 38;
    int todW = 74;
    TimeOfDay currentTod = m_engine.getTimeOfDay();

    struct TodData {
        TimeOfDay tod;
        QString label;
        QColor activeCol;
    } tods[] = {
        {TIME_DAY, "DAYLIGHT", QColor(30, 150, 245)},
        {TIME_SUNSET, "SUNSET", QColor(240, 120, 35)},
        {TIME_NIGHT, "MIDNIGHT", QColor(140, 60, 240)}};

    for (int i = 0; i < 3; ++i) {
        m_todButtons[i] = QRect(contentX + i * (todW + 6), todY, todW, todH);
        bool isCur = (currentTod == tods[i].tod);
        bool isHov = m_todButtons[i].contains(m_mousePos);

        p.setBrush(isCur ? tods[i].activeCol : (isHov ? QColor(22, 30, 44) : QColor(14, 19, 28, 225)));
        p.setPen(QPen(isCur ? Qt::white : (isHov ? tods[i].activeCol : QColor(40, 52, 70)), isCur ? 1.5 : 1.0));
        p.drawRoundedRect(m_todButtons[i], 5, 5);

        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(isCur ? Qt::white : QColor(175, 195, 215));
        p.drawText(m_todButtons[i], Qt::AlignCenter, tods[i].label);
    }

    int garageQuickW = 178;
    m_openGarageQuickBtn = QRect(contentX + contentW - garageQuickW, todY, garageQuickW, todH);
    bool gqHov = m_openGarageQuickBtn.contains(m_mousePos);
    QLinearGradient gqGrad(m_openGarageQuickBtn.topLeft(), m_openGarageQuickBtn.bottomRight());
    gqGrad.setColorAt(0.0, gqHov ? QColor(75, 58, 16, 245) : QColor(46, 36, 12, 235));
    gqGrad.setColorAt(1.0, QColor(22, 28, 42, 235));
    p.setBrush(gqGrad);
    p.setPen(QPen(QColor(255, 210, 60), gqHov ? 1.8 : 1.3));
    p.drawRoundedRect(m_openGarageQuickBtn, 5, 5);
    p.setFont(QFont("Arial", 7, QFont::Black));
    p.setPen(QColor(255, 225, 80));
    p.drawText(m_openGarageQuickBtn.adjusted(8, 3, -8, -18), Qt::AlignCenter, "⚙ TUNE ENGINE & GARAGE");
    p.setFont(QFont("Arial", 6, QFont::Bold));
    p.setPen(QColor(185, 225, 255));
    p.drawText(m_openGarageQuickBtn.adjusted(6, 18, -6, -3), Qt::AlignCenter,
               QString("%1 (%2 HP)").arg(player.engineModelName).arg(player.horsepower));

    int carStartX = m_todButtons[2].right() + 12;
    int remW = m_openGarageQuickBtn.left() - 12 - carStartX;
    int carBtnW = (remW - 3 * 8) / 4;
    int curCar = m_engine.getPlayer().selectedCar;
    for (int i = 0; i < 4; ++i) {
        int cIdx = kCarDisplayOrder[i];
        const CarSpec& cs = kCars[cIdx];
        QColor col(cs.accentRgb);
        bool owned = prof.ownsCar(cIdx);
        m_carButtons[i] = QRect(carStartX + i * (carBtnW + 8), todY, carBtnW, todH);
        bool isSel = (curCar == cIdx);
        bool isHov = m_carButtons[i].contains(m_mousePos);
        p.setBrush(isSel ? QColor(20, 30, 46, 245) : (isHov ? QColor(20, 28, 42, 235) : QColor(13, 18, 28, 225)));
        p.setPen(QPen(isSel ? col : (isHov ? col.darker(115) : QColor(40, 52, 70)), isSel ? 1.8 : 1.0));
        p.drawRoundedRect(m_carButtons[i], 5, 5);
        if (isSel) {
            p.fillRect(QRect(m_carButtons[i].x() + 8, m_carButtons[i].bottom() - 3, carBtnW - 16, 2), col);
        }

        const QImage& carSprite = RasterAssets::instance().getVehicle(cs.sprite, true, false, false, false);
        QRect spriteRect(m_carButtons[i].x() + 5, m_carButtons[i].y() + 5, 36, 27);
        p.drawImage(spriteRect, carSprite);

        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(isSel ? col : (owned ? Qt::white : QColor(255, 210, 65)));
        p.drawText(m_carButtons[i].adjusted(44, 3, -4, -18), Qt::AlignLeft | Qt::AlignVCenter, cs.name);

        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(owned ? QColor(145, 170, 195) : QColor(255, 195, 55));
        QString subInfo = owned
                              ? QString("%1 KM/H • OWNED").arg((int)(cs.maxSpeed + kEngines[player.selectedEngine].topSpeedBonus))
                              : QString("🔒 UNLOCK: %1 🪙").arg(cs.price);
        p.drawText(m_carButtons[i].adjusted(44, 19, -4, -3), Qt::AlignLeft | Qt::AlignVCenter, subInfo);
    }

    // -------------------------------------------------------------
    // 3. 4 GRAND PRIX CIRCUIT SELECTION CARDS
    // -------------------------------------------------------------
    int cardGap = 14;
    int cardW = (contentW - 3 * cardGap) / 4;
    int cardH = qMin(312, h - 256);
    int cardY = 182;

    struct CardData {
        TrackTheme theme;
        QString title;
        QString subtitle;
        QString tag;
        int hills;
        int traffic;
        int difficulty;
        QColor accent;
    } cards[] = {
        {THEME_SUNSET_COAST, "Pacific Coast", "Coastal Highway  •  Ocean Sweeps", "COASTAL GP", 2, 3, 2, QColor(255, 145, 45)},
        {THEME_ALPINE_CLIMB, "Alpine Summit", "Mountain Pass  •  High Elevation", "ALPINE PASS", 5, 2, 5, QColor(75, 180, 255)},
        {THEME_NEON_METROPOLIS, "Neo Metropolis", "Night Expressway  •  High Speed", "METRO CIRCUIT", 1, 5, 4, QColor(245, 65, 165)},
        {THEME_RED_ROCK, "Red Rock Canyon", "Desert Speedway  •  Canyon Crests", "CANYON RUN", 3, 3, 3, QColor(240, 105, 55)}};

    TrackTheme currentTheme = m_engine.getCurrentTheme();
    int p1Purse = qRound(500 * difficultyCoinMultiplier(static_cast<int>(curDiff)));

    for (int i = 0; i < 4; ++i) {
        int cx = contentX + i * (cardW + cardGap);
        m_trackCards[i] = QRect(cx, cardY, cardW, cardH);

        bool isSelected = (cards[i].theme == currentTheme);
        bool isHovered = m_trackCards[i].contains(m_mousePos);

        p.setBrush(isSelected ? QColor(20, 29, 44, 246) : (isHovered ? QColor(18, 25, 38, 240) : QColor(12, 17, 26, 232)));
        p.setPen(QPen(isSelected ? cards[i].accent : (isHovered ? cards[i].accent.lighter(115) : QColor(38, 50, 68)),
                      isSelected ? 2.2 : (isHovered ? 1.6 : 1.0)));
        p.drawRoundedRect(m_trackCards[i], 7, 7);

        // Preview thumbnail with bottom gradient vignette
        const QImage& bgImg = RasterAssets::instance().getBackdrop(cards[i].theme, currentTod);
        QRect thumbRect(cx + 6, cardY + 6, cardW - 12, qMin(104, cardH / 3));
        p.drawImage(thumbRect, bgImg);

        QLinearGradient thumbVig(0, thumbRect.top(), 0, thumbRect.bottom());
        thumbVig.setColorAt(0.0, QColor(0, 0, 0, 35));
        thumbVig.setColorAt(0.65, QColor(0, 0, 0, 0));
        thumbVig.setColorAt(1.0, QColor(8, 12, 20, 185));
        p.fillRect(thumbRect, thumbVig);

        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(isSelected ? cards[i].accent : QColor(0, 0, 0, 140), 1));
        p.drawRect(thumbRect);

        // Category Tag Badge
        p.setBrush(QColor(8, 12, 20, 225));
        p.setPen(QPen(cards[i].accent, 1));
        QRect tagRect(cx + 12, cardY + 12, 88, 18);
        p.drawRoundedRect(tagRect, 3, 3);
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(cards[i].accent);
        p.drawText(tagRect, Qt::AlignCenter, cards[i].tag);

        // Coin Purse Badge on Top-Right of Thumbnail
        QRect purseRect(cx + cardW - 102, cardY + 12, 90, 18);
        p.setBrush(QColor(28, 22, 6, 230));
        p.setPen(QPen(QColor(255, 205, 55), 1));
        p.drawRoundedRect(purseRect, 3, 3);
        p.setFont(QFont("Arial", 6, QFont::Black));
        p.setPen(QColor(255, 225, 75));
        p.drawText(purseRect, Qt::AlignCenter, QString("1ST: +%1 🪙").arg(p1Purse));

        // Card Title & Subtitle
        int textStartY = cardY + thumbRect.height() + 12;
        p.setFont(QFont("Arial", 11, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(QRect(cx + 12, textStartY, cardW - 24, 20), Qt::AlignLeft, cards[i].title);

        p.setFont(QFont("Arial", 7, QFont::Normal));
        p.setPen(QColor(150, 170, 195));
        p.drawText(QRect(cx + 12, textStartY + 19, cardW - 24, 18), Qt::AlignLeft, cards[i].subtitle);

        // Track Rating Bars (Elevation, Density, Challenge)
        auto drawRating = [&](int ry, const QString& label, int rating, const QColor& col) {
            p.setFont(QFont("Arial", 7, QFont::Bold));
            p.setPen(QColor(135, 155, 180));
            p.drawText(cx + 12, ry + 9, label);
            int barStartX = cx + cardW - 82;
            for (int seg = 0; seg < 5; ++seg) {
                p.setBrush((seg < rating) ? col : QColor(26, 34, 46));
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(barStartX + seg * 14, ry + 2, 11, 6, 1, 1);
            }
        };

        int ratingBaseY = textStartY + 43;
        drawRating(ratingBaseY, "ELEVATION", cards[i].hills, QColor(0, 215, 255));
        drawRating(ratingBaseY + 18, "TRAFFIC", cards[i].traffic, QColor(255, 185, 40));
        drawRating(ratingBaseY + 36, "CHALLENGE", cards[i].difficulty, cards[i].accent);

        // Launch / Active Circuit Button inside card
        int btnH = 30;
        QRect btnRect(cx + 12, cardY + cardH - btnH - 10, cardW - 24, btnH);
        p.setBrush(isSelected ? cards[i].accent : (isHovered ? QColor(34, 46, 66) : QColor(22, 30, 44)));
        p.setPen(QPen(isSelected ? cards[i].accent.lighter(125) : (isHovered ? cards[i].accent : QColor(48, 62, 82)), 1.2));
        p.drawRoundedRect(btnRect, 5, 5);
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(isSelected ? QColor(8, 12, 18) : Qt::white);
        p.drawText(btnRect, Qt::AlignCenter, isSelected ? "SELECTED CIRCUIT  •  RACE ▶" : (isHovered ? "LAUNCH CIRCUIT ▶" : "SELECT CIRCUIT"));
    }

    // -------------------------------------------------------------
    // 4. COMMAND DOCK (Prominent Start Race CTA, Repair, Cycle Lighting)
    // -------------------------------------------------------------
    int primaryW = 310;
    int secondaryW = 215;
    int actH = 40;
    int actGap = 14;
    int actTotalW = primaryW + 2 * secondaryW + 2 * actGap;
    int actStartX = (w - actTotalW) / 2;
    int actY = cardY + cardH + 12;

    // Primary Start / Resume Race CTA Button with animated glow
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
    p.drawText(m_resumeBtn, Qt::AlignCenter,
               (m_engine.getPlayer().speed > 1.0) ? "▶  RESUME RACE  [ESC]" : "▶  START RACE  [ENTER / CLICK]");

    // Repair & Reset Grid Button
    m_repairBtn = QRect(actStartX + primaryW + actGap, actY, secondaryW, actH);
    bool repHov = m_repairBtn.contains(m_mousePos);
    p.setBrush(repHov ? QColor(42, 54, 74) : QColor(26, 36, 52));
    p.setPen(QPen(QColor(255, 165, 50), repHov ? 1.8 : 1.2));
    p.drawRoundedRect(m_repairBtn, 6, 6);
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(QColor(255, 200, 105));
    p.drawText(m_repairBtn, Qt::AlignCenter, "FRESH GRID START  [KEY R]");

    // Cycle Lighting Button
    m_lightsBtn = QRect(actStartX + primaryW + secondaryW + 2 * actGap, actY, secondaryW, actH);
    bool lgtHov = m_lightsBtn.contains(m_mousePos);
    p.setBrush(lgtHov ? QColor(32, 48, 72) : QColor(22, 34, 52));
    p.setPen(QPen(QColor(0, 210, 255), lgtHov ? 1.8 : 1.2));
    p.drawRoundedRect(m_lightsBtn, 6, 6);
    p.setPen(QColor(165, 230, 255));
    p.drawText(m_lightsBtn, Qt::AlignCenter, "TIME OF DAY  [KEY N]");

    // -------------------------------------------------------------
    // 5. BOTTOM CONTROLS FOOTER
    // -------------------------------------------------------------
    int bottomY = h - 24;
    p.setPen(QColor(135, 155, 182));
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.drawText(QRect(0, bottomY, w, 18), Qt::AlignCenter,
               "CONTROLS:  [W/S] THROTTLE & BRAKE   •   [A/D] STEER   •   [C] CAMERA VIEW   •   [F1-F4] SUPERCAR   •   [O] MULTIPLAYER   •   [M/ESC] MENU");

    p.restore();
}
