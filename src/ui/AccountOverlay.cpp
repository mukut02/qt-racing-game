#include "GameWindow.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QFont>
#include <QRandomGenerator>
#include <QInputDialog>
#include <QtMath>

void GameWindow::submitAccountLoginOrRegister() {
    PlayerProfile& prof = m_engine.getProfileMutable();
    QString err;
    bool ok = false;
    if (m_loginRegisterMode) {
        ok = prof.registerAccount(m_loginUsername, m_loginPassword, err);
    } else {
        ok = prof.loginAccount(m_loginUsername, m_loginPassword, err);
    }

    if (!ok) {
        m_loginStatusMsg = err;
        m_loginStatusIsError = true;
        return;
    }

    // Account authenticated! Sync equipped car, engine, callsign, and online server
    m_showAccountModal = false;
    m_loginPassword.clear();
    m_loginStatusMsg.clear();
    m_loginStatusIsError = false;

    m_engine.syncGarageFromProfile();
    m_engine.setSelectedCar(prof.selectedCar);
    m_engine.setSelectedEngine(prof.selectedEngine);
    m_previewCarIdx = prof.selectedCar;
    m_previewEngineIdx = prof.selectedEngine;

    NetworkManager& net = NetworkManager::instance();
    net.setLocalPlayerName(prof.username);
    net.notifyCarChange(prof.selectedCar);
    if (!prof.relayServer.isEmpty()) {
        net.setRelayServerEndpoint(prof.relayServer);
    }

    m_garageBannerText = QString("WELCOME BACK, %1!   •   %2 COINS AVAILABLE   •   %3 CAREER WINS")
                             .arg(prof.username.toUpper())
                             .arg(prof.coins)
                             .arg(prof.wins);
    m_garageBannerIsError = false;
    m_garageBannerTimer = 5.0;
    if (m_menuTab != 2) {
        showMenuTab(m_menuTab); // the menu screen comes back once the overlay closes
    }
}

void GameWindow::renderAccountLoginOverlay(QPainter& p, int w, int h) {
    m_savedUserChips.clear();

    // 1. Velvet Obsidian Showroom Backdrop with Dual Studio Spotlights
    QLinearGradient veil(0, 0, 0, h);
    veil.setColorAt(0.0, QColor(4, 7, 14, 228));
    veil.setColorAt(0.5, QColor(7, 11, 22, 215));
    veil.setColorAt(1.0, QColor(3, 5, 10, 238));
    p.fillRect(0, 0, w, h, veil);

    qreal pulse = 0.5 + 0.5 * qSin(m_menuAnimTime * 2.2);
    QRadialGradient goldGlow(w * 0.38, h * 0.28, w * 0.42);
    goldGlow.setColorAt(0.0, QColor(255, 195, 55, qRound(26 + 10 * pulse)));
    goldGlow.setColorAt(1.0, QColor(255, 195, 55, 0));
    p.fillRect(0, 0, w, h, goldGlow);

    QRadialGradient cyanGlow(w * 0.62, h * 0.72, w * 0.42);
    cyanGlow.setColorAt(0.0, QColor(0, 215, 255, qRound(24 + 8 * pulse)));
    cyanGlow.setColorAt(1.0, QColor(0, 215, 255, 0));
    p.fillRect(0, 0, w, h, cyanGlow);

    int cardW = qMin(590, w - 56);
    int cardH = 466;
    int cx = (w - cardW) / 2;
    int cy = (h - cardH) / 2;
    QRect card(cx, cy, cardW, cardH);

    // Soft Outer Drop Halo
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 130));
    p.drawRoundedRect(card.adjusted(-6, -4, 6, 8), 16, 16);

    // Main Frosted Glass Card Body
    QLinearGradient bg(card.topLeft(), card.bottomRight());
    bg.setColorAt(0.0, QColor(15, 23, 38, 250));
    bg.setColorAt(0.45, QColor(10, 16, 28, 252));
    bg.setColorAt(1.0, QColor(7, 11, 20, 254));
    p.setBrush(bg);
    p.setPen(QPen(QColor(255, 210, 75, 175), 1.8));
    p.drawRoundedRect(card, 14, 14);

    // Inner Glass Rim Frame
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 28), 1.0));
    p.drawRoundedRect(card.adjusted(2, 2, -2, -2), 12, 12);

    // Top Champagne-Gold & Cyan Horizon Ribbon
    QLinearGradient topRibbon(cx + 16, cy, cx + cardW - 16, cy);
    topRibbon.setColorAt(0.0, QColor(0, 215, 255, 0));
    topRibbon.setColorAt(0.25, QColor(0, 225, 255, 220));
    topRibbon.setColorAt(0.5, QColor(255, 215, 75, 255));
    topRibbon.setColorAt(0.75, QColor(0, 225, 255, 220));
    topRibbon.setColorAt(1.0, QColor(0, 215, 255, 0));
    p.fillRect(QRect(cx + 16, cy + 1, cardW - 32, 3), topRibbon);

    // 2. Hero Supercar Showroom Banner inside Login Card
    QRect heroBanner(cx + 18, cy + 14, cardW - 36, 78);
    QLinearGradient heroGrad(heroBanner.topLeft(), heroBanner.bottomRight());
    heroGrad.setColorAt(0.0, QColor(22, 34, 54, 230));
    heroGrad.setColorAt(0.5, QColor(14, 22, 36, 235));
    heroGrad.setColorAt(1.0, QColor(26, 22, 16, 230));
    p.setBrush(heroGrad);
    p.setPen(QPen(QColor(55, 78, 110, 160), 1.0));
    p.drawRoundedRect(heroBanner, 9, 9);

    // Left & Right Hero Supercars flanking the Apex Crest
    const QImage& leftCar = RasterAssets::instance().getVehicleSide(VEHICLE_SPORTS_RED, false);
    const QImage& rightCar = RasterAssets::instance().getVehicle(VEHICLE_SEDAN_SILVER, true, true, false, false);
    p.drawImage(QRect(heroBanner.x() + 10, heroBanner.y() + 14, 138, 52), leftCar);
    p.drawImage(QRect(heroBanner.right() - 104, heroBanner.y() + 8, 92, 62), rightCar);

    // Center Championship Title inside Hero Banner
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(255, 210, 75));
    p.drawText(QRect(heroBanner.x(), heroBanner.y() + 10, heroBanner.width(), 14), Qt::AlignCenter,
               "APEX VELOCITY   •   WORLD TOUR");

    p.setFont(QFont("Arial", 15, QFont::Black));
    p.setPen(Qt::white);
    p.drawText(QRect(heroBanner.x(), heroBanner.y() + 26, heroBanner.width(), 24), Qt::AlignCenter,
               "DRIVER VIP LOUNGE");

    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(135, 225, 255));
    p.drawText(QRect(heroBanner.x(), heroBanner.y() + 52, heroBanner.width(), 16), Qt::AlignCenter,
               "PERSONAL GARAGE   •   COIN VAULT   •   CAREER LICENSE");

    if (m_engine.getProfile().isLoggedIn) {
        m_loginCloseBtnRect = QRect(heroBanner.right() - 74, heroBanner.y() + 6, 66, 22);
        p.setBrush(QColor(24, 34, 50, 230));
        p.setPen(QPen(QColor(130, 160, 195), 1.0));
        p.drawRoundedRect(m_loginCloseBtnRect, 4, 4);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(m_loginCloseBtnRect, Qt::AlignCenter, "✕ BACK");
    } else {
        m_loginCloseBtnRect = QRect();
    }

    // 3. Mode Switcher Pills: [ SIGN IN ] | [ NEW DRIVER (+500 COINS) ]
    int tabY = heroBanner.bottom() + 12;
    int tabW = (cardW - 46) / 2;
    m_loginSignInTabRect = QRect(cx + 18, tabY, tabW, 32);
    m_loginRegisterTabRect = QRect(cx + 28 + tabW, tabY, tabW, 32);

    bool signAct = !m_loginRegisterMode;
    QLinearGradient sgGrad(m_loginSignInTabRect.topLeft(), m_loginSignInTabRect.bottomLeft());
    sgGrad.setColorAt(0.0, signAct ? QColor(0, 195, 245, 75) : QColor(18, 26, 40));
    sgGrad.setColorAt(1.0, signAct ? QColor(0, 120, 180, 45) : QColor(13, 19, 30));
    p.setBrush(sgGrad);
    p.setPen(QPen(signAct ? QColor(0, 235, 255) : QColor(45, 62, 86), signAct ? 1.8 : 1.0));
    p.drawRoundedRect(m_loginSignInTabRect, 6, 6);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(signAct ? QColor(120, 248, 255) : QColor(155, 175, 200));
    p.drawText(m_loginSignInTabRect, Qt::AlignCenter, "SIGN IN TO LICENSE");

    bool regAct = m_loginRegisterMode;
    QLinearGradient rgGrad(m_loginRegisterTabRect.topLeft(), m_loginRegisterTabRect.bottomLeft());
    rgGrad.setColorAt(0.0, regAct ? QColor(255, 195, 45, 80) : QColor(18, 26, 40));
    rgGrad.setColorAt(1.0, regAct ? QColor(195, 125, 15, 45) : QColor(13, 19, 30));
    p.setBrush(rgGrad);
    p.setPen(QPen(regAct ? QColor(255, 215, 65) : QColor(45, 62, 86), regAct ? 1.8 : 1.0));
    p.drawRoundedRect(m_loginRegisterTabRect, 6, 6);
    p.setPen(regAct ? QColor(255, 230, 100) : QColor(155, 175, 200));
    p.drawText(m_loginRegisterTabRect, Qt::AlignCenter, "NEW DRIVER  (+500 COINS 🪙)");

    // 4. Status / Welcome Banner
    int formY = tabY + 40;
    QRect statusRect(cx + 18, formY, cardW - 36, 28);
    if (!m_loginStatusMsg.isEmpty()) {
        p.setBrush(m_loginStatusIsError ? QColor(115, 20, 32, 235) : QColor(14, 52, 72, 235));
        p.setPen(QPen(m_loginStatusIsError ? QColor(255, 95, 105) : QColor(0, 225, 255), 1.3));
        p.drawRoundedRect(statusRect, 5, 5);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(statusRect, Qt::AlignCenter, m_loginStatusMsg);
    } else {
        p.setBrush(QColor(14, 21, 34, 210));
        p.setPen(QPen(QColor(38, 54, 76), 1.0));
        p.drawRoundedRect(statusRect, 5, 5);
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(m_loginRegisterMode ? QColor(255, 220, 95) : QColor(175, 205, 235));
        p.drawText(statusRect, Qt::AlignCenter,
                   m_loginRegisterMode
                       ? "Create your Driver License — receive 500 Starting Coins & the APEX GT-R!"
                       : "Sign in to access your accumulated Coins, Supercars, and Custom Engines.");
    }

    bool cursorOn = (qSin(m_menuAnimTime * 6.5) >= 0.0);

    // 5. Driver Name Input Field with Emblem Badge
    int uY = formY + 34;
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(175, 200, 228));
    p.drawText(cx + 20, uY + 11, "DRIVER CALLSIGN");
    m_loginUserBoxRect = QRect(cx + 18, uY + 16, cardW - 36, 38);
    bool uFocus = (m_loginFocusField == 0);
    p.setBrush(uFocus ? QColor(20, 32, 50) : QColor(13, 20, 32));
    p.setPen(QPen(uFocus ? QColor(0, 235, 255) : QColor(52, 72, 98), uFocus ? 1.8 : 1.1));
    p.drawRoundedRect(m_loginUserBoxRect, 6, 6);

    // Left Icon Pill inside Username Box
    QRect uIcon(m_loginUserBoxRect.x() + 6, m_loginUserBoxRect.y() + 6, 26, 26);
    p.setBrush(uFocus ? QColor(0, 210, 255, 55) : QColor(22, 34, 52));
    p.setPen(QPen(uFocus ? QColor(0, 235, 255) : QColor(65, 90, 120), 1.0));
    p.drawRoundedRect(uIcon, 4, 4);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(uFocus ? QColor(110, 245, 255) : QColor(145, 170, 200));
    p.drawText(uIcon, Qt::AlignCenter, "ID");

    p.setFont(QFont("Arial", 10, QFont::Bold));
    p.setPen(m_loginUsername.isEmpty() ? QColor(95, 118, 145) : Qt::white);
    QString uCursor = (uFocus && cursorOn) ? " ▋" : "";
    QString uDisp = m_loginUsername.isEmpty()
                        ? (uFocus ? "Type your driver name..." : "Click or type driver name...")
                        : (m_loginUsername + uCursor);
    p.drawText(m_loginUserBoxRect.adjusted(40, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, uDisp);

    // 6. Password Input Field with Key Emblem & [VIEW / HIDE] Button
    int pY = uY + 60;
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(175, 200, 228));
    p.drawText(cx + 20, pY + 11, "SECURITY PASSKEY");
    int showBtnW = 78;
    m_loginPassBoxRect = QRect(cx + 18, pY + 16, cardW - 36 - showBtnW - 8, 38);
    m_loginShowPassRect = QRect(card.right() - 18 - showBtnW, pY + 16, showBtnW, 38);

    bool pFocus = (m_loginFocusField == 1);
    p.setBrush(pFocus ? QColor(20, 32, 50) : QColor(13, 20, 32));
    p.setPen(QPen(pFocus ? QColor(255, 210, 60) : QColor(52, 72, 98), pFocus ? 1.8 : 1.1));
    p.drawRoundedRect(m_loginPassBoxRect, 6, 6);

    QRect pIcon(m_loginPassBoxRect.x() + 6, m_loginPassBoxRect.y() + 6, 26, 26);
    p.setBrush(pFocus ? QColor(255, 195, 45, 55) : QColor(22, 34, 52));
    p.setPen(QPen(pFocus ? QColor(255, 215, 65) : QColor(65, 90, 120), 1.0));
    p.drawRoundedRect(pIcon, 4, 4);
    p.setFont(QFont("Arial", 7, QFont::Black));
    p.setPen(pFocus ? QColor(255, 225, 90) : QColor(145, 170, 200));
    p.drawText(pIcon, Qt::AlignCenter, "KEY");

    QString maskedPass = m_showPasswordPlain ? m_loginPassword : QString(m_loginPassword.length(), QChar(0x2022));
    p.setFont(QFont("Arial", 10, QFont::Bold));
    p.setPen(m_loginPassword.isEmpty() ? QColor(95, 118, 145) : QColor(255, 225, 90));
    QString pCursor = (pFocus && cursorOn) ? " ▋" : "";
    QString pDisp = m_loginPassword.isEmpty()
                        ? (pFocus ? "Type your passkey..." : "Click or type passkey...")
                        : (maskedPass + pCursor);
    p.drawText(m_loginPassBoxRect.adjusted(40, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, pDisp);

    bool showHov = m_loginShowPassRect.contains(m_mousePos);
    p.setBrush(m_showPasswordPlain ? QColor(36, 54, 78) : (showHov ? QColor(26, 38, 56) : QColor(18, 26, 40)));
    p.setPen(QPen(m_showPasswordPlain ? QColor(0, 225, 255) : QColor(68, 92, 124), 1.1));
    p.drawRoundedRect(m_loginShowPassRect, 6, 6);
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(205, 225, 248));
    p.drawText(m_loginShowPassRect, Qt::AlignCenter, m_showPasswordPlain ? "HIDE KEY" : "VIEW KEY");

    // 7. Login and register buttons, side by side
    int subY = pY + 64;
    int btnGap = 12;
    int halfBtnW = (cardW - 36 - btnGap) / 2;
    m_loginSubmitBtnRect = QRect(cx + 18, subY, halfBtnW, 42);
    m_registerDirectBtnRect = QRect(cx + 18 + halfBtnW + btnGap, subY, halfBtnW, 42);

    // Button 1: LOGIN
    bool logHov = m_loginSubmitBtnRect.contains(m_mousePos);
    QLinearGradient logGrad(m_loginSubmitBtnRect.topLeft(), m_loginSubmitBtnRect.bottomRight());
    logGrad.setColorAt(0.0, logHov ? QColor(35, 245, 150) : QColor(10, 215, 125));
    logGrad.setColorAt(1.0, logHov ? QColor(0, 180, 95) : QColor(0, 145, 75));
    p.setBrush(logGrad);
    p.setPen(QPen(!m_loginRegisterMode ? Qt::white : QColor(110, 255, 185), (!m_loginRegisterMode || logHov) ? 2.0 : 1.2));
    p.drawRoundedRect(m_loginSubmitBtnRect, 7, 7);
    p.setFont(QFont("Arial", 9, QFont::Black));
    p.setPen(QColor(5, 18, 10));
    p.drawText(m_loginSubmitBtnRect, Qt::AlignCenter, "▶  SIGN IN & ENTER");

    // Button 2: REGISTER
    bool regHov = m_registerDirectBtnRect.contains(m_mousePos);
    QLinearGradient regGrad(m_registerDirectBtnRect.topLeft(), m_registerDirectBtnRect.bottomRight());
    regGrad.setColorAt(0.0, regHov ? QColor(255, 225, 85) : QColor(245, 192, 42));
    regGrad.setColorAt(1.0, regHov ? QColor(220, 150, 18) : QColor(185, 120, 10));
    p.setBrush(regGrad);
    p.setPen(QPen(m_loginRegisterMode ? Qt::white : QColor(255, 235, 140), (m_loginRegisterMode || regHov) ? 2.0 : 1.2));
    p.drawRoundedRect(m_registerDirectBtnRect, 7, 7);
    p.setFont(QFont("Arial", 9, QFont::Black));
    p.setPen(QColor(24, 14, 4));
    p.drawText(m_registerDirectBtnRect, Qt::AlignCenter, "✚  REGISTER (+500 🪙)");

    // 8. Saved Driver Profiles Bar at Bottom
    int chipY = subY + 52;
    QRect chipBar(cx + 18, chipY, cardW - 36, 46);
    p.setBrush(QColor(10, 15, 25, 225));
    p.setPen(QPen(QColor(36, 52, 74), 1.0));
    p.drawRoundedRect(chipBar, 6, 6);

    QStringList savedUsers = m_engine.getProfile().listRegisteredUsernames();
    p.setFont(QFont("Arial", 6, QFont::Bold));
    p.setPen(QColor(150, 178, 208));
    if (savedUsers.isEmpty()) {
        p.drawText(chipBar, Qt::AlignCenter,
                   "NEW DRIVER BONUS: Register your Driver Callsign above to claim 500 Starting Coins!");
    } else {
        p.drawText(QRect(chipBar.x() + 12, chipBar.y() + 4, chipBar.width() - 24, 13), Qt::AlignLeft,
                   "REGISTERED DRIVERS  (CLICK TO SELECT PROFILE):");
        int curChipX = chipBar.x() + 12;
        for (const QString& uName : savedUsers) {
            int cw = qMax(74, int(uName.length()) * 7 + 26);
            if (curChipX + cw > chipBar.right() - 8) {
                break;
            }
            QRect cr(curChipX, chipBar.y() + 20, cw, 21);
            bool sel = (m_loginUsername.compare(uName, Qt::CaseInsensitive) == 0);
            bool chHov = cr.contains(m_mousePos);
            p.setBrush(sel ? QColor(0, 215, 255, 60) : (chHov ? QColor(28, 42, 62) : QColor(18, 28, 44)));
            p.setPen(QPen(sel ? QColor(0, 235, 255) : QColor(62, 88, 120), 1.1));
            p.drawRoundedRect(cr, 4, 4);
            p.setPen(sel ? QColor(130, 248, 255) : Qt::white);
            p.drawText(cr, Qt::AlignCenter, uName);
            m_savedUserChips.append(qMakePair(cr, uName));
            curChipX += cw + 6;
        }
    }
}
