#include "GameWindow.h"
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QtMath>

// Attract mode (plan G2): a simple autopilot drives the real engine behind the title, so the first thing a player
// sees is a race in progress. It steers towards the clearest lane the radar found and brakes for traffic.
void GameWindow::driveAttractMode() {
    const PlayerCar& p = m_engine.getPlayer();
    if (p.raceFinished || p.isWrecked || p.health <= 15) {
        m_engine.resetPlayer(); // loop forever
        m_engine.setDifficulty(DIFFICULTY_NORMAL);
        return;
    }
    m_engine.getPlayerMutable().thirdPersonView = true;
    InputFrame f;
    f.set(InputFrame::Throttle, true);
    const qreal delta = p.adasBestLaneX - p.x;
    f.set(InputFrame::SteerLeft, delta < -0.12);
    f.set(InputFrame::SteerRight, delta > 0.12);
    f.set(InputFrame::Brake, p.adasRadarDistM < 8.0 && p.speed > 90.0);
    m_engine.setInput(f);
}

void GameWindow::renderTitleOverlay(QPainter& p) {
    const int w = width();
    const int h = height();
    p.save();

    // Dim the race behind the title so the text reads, darker towards the edges.
    QLinearGradient shade(0, 0, 0, h);
    shade.setColorAt(0.0, QColor(4, 8, 18, 190));
    shade.setColorAt(0.5, QColor(4, 8, 18, 120));
    shade.setColorAt(1.0, QColor(4, 8, 18, 200));
    p.fillRect(rect(), shade);

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // Logo
    QFont logo("Arial", qMax(28, h / 11), QFont::Black);
    logo.setLetterSpacing(QFont::AbsoluteSpacing, h / 90.0);
    p.setFont(logo);
    const QRect logoRect(0, h / 5, w, h / 6);
    p.setPen(QColor(0, 235, 255, 90));
    p.drawText(logoRect.translated(3, 3), Qt::AlignCenter, "APEX VELOCITY");
    p.setPen(QColor(255, 255, 255));
    p.drawText(logoRect, Qt::AlignCenter, "APEX VELOCITY");

    QFont sub("Arial", qMax(10, h / 48), QFont::Bold);
    sub.setLetterSpacing(QFont::AbsoluteSpacing, 4);
    p.setFont(sub);
    p.setPen(QColor(255, 195, 45));
    p.drawText(QRect(0, h / 5 + h / 6, w, h / 14), Qt::AlignCenter, "GRAND PRIX EDITION");

    // Prompt: blinks gently
    const qreal blink = 0.55 + 0.45 * qSin(m_titleTime * 3.2);
    QFont prompt("Arial", qMax(14, h / 32), QFont::Bold);
    p.setFont(prompt);
    p.setPen(QColor(255, 255, 255, int(255 * blink)));
    p.drawText(QRect(0, h * 11 / 20, w, h / 10), Qt::AlignCenter, "PRESS ENTER TO RACE");

    QFont small("Arial", qMax(9, h / 60));
    p.setFont(small);
    p.setPen(QColor(160, 180, 205));
    p.drawText(QRect(0, h - h / 8, w, h / 12), Qt::AlignCenter, "Guest play: no sign-in needed. You can create an account from the menu to save online.");
    p.restore();
}
