#include "GameWindow.h"
#include <QFont>
#include <QPainter>
#include <QSettings>

// First-race coaching (plan G9). Three prompts appear one after another and each goes away once the player does the
// thing it asks for. When all three are done, or the first race ends, `onboardingDone` is stored and nothing shows again.

namespace {
}

// The prompt text names the keys the player has bound now, so it follows rebinding (Settings).
static QString promptKeys(const KeyBindings& kb, const char* id, const QString& alt) {
    const int i = kb.indexOf(QString::fromLatin1(id));
    if (i < 0) {
        return alt;
    }
    const QString k = KeyBindings::keyName(kb.actions()[i].primary).toUpper();
    return alt.isEmpty() || alt.toUpper() == k ? k : k + QStringLiteral(" or ") + alt;
}

bool GameWindow::onboardingActive() const {
    return !m_onboardingDone && !m_showMainMenu && !m_showTitle && !m_pauseOpen && !m_resultsOpen;
}

void GameWindow::prepareFirstRace() {
    // The first race is Rookie on the first (gentlest) circuit, offline only.
    if (m_onboardingDone || m_onboardingPrepared || NetworkManager::instance().isConnected()) {
        return;
    }
    m_onboardingPrepared = true;
    m_engine.setTrackTheme(THEME_SUNSET_COAST);
    m_engine.setDifficulty(DIFFICULTY_EASY);
}

void GameWindow::finishOnboarding() {
    m_onboardingDone = true;
    QSettings().setValue("onboardingDone", true);
}

void GameWindow::noteOnboardingKey(int key) {
    if (m_onboardingDone) {
        return;
    }
    bool dropped = false;
    const int k = m_keys.canonicalKey(key, &dropped); // the default key of the action this key is bound to now
    if (dropped) {
        return;
    }
    if (k == Qt::Key_S || k == Qt::Key_Down) {
        m_obBraked = true;
    }
    if (k == Qt::Key_C || k == Qt::Key_V) {
        m_obCamera = true;
    }
}

void GameWindow::updateOnboarding() {
    if (m_onboardingDone) {
        return;
    }
    const PlayerCar& p = m_engine.getPlayer();
    if (!m_showMainMenu && !m_showTitle && p.raceFinished) {
        finishOnboarding(); // the first race is over: the lessons were offered
        return;
    }
    if (!onboardingActive() || p.startActive) {
        return;
    }
    if (m_obStep == 0 && p.speed > 8.0) {
        m_obStep = 1;
    }
    if (m_obStep == 1 && m_obBraked) {
        m_obStep = 2;
    }
    if (m_obStep == 2 && m_obCamera) {
        m_obStep = 3;
        finishOnboarding();
    }
}

void GameWindow::renderOnboarding(QPainter& p) {
    if (!onboardingActive() || m_engine.getPlayer().startActive || m_obStep > 2 || m_flybyActive) {
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setFont(QFont("Arial", qMax(12, height() / 40), QFont::Bold));
    const QString texts[3] = {QStringLiteral("Hold %1 to accelerate").arg(promptKeys(m_keys, "throttle", QStringLiteral("UP"))),
                              QStringLiteral("Brake before corners: %1").arg(promptKeys(m_keys, "brake", QStringLiteral("DOWN"))),
                              QStringLiteral("Press %1 to change the camera").arg(promptKeys(m_keys, "camera", QString()))};
    const QString text = texts[m_obStep];
    const int tw = p.fontMetrics().horizontalAdvance(text) + 48;
    const QRect r((width() - tw) / 2, 58, tw, qMax(32, height() / 20)); // under the top bar, clear of the road ahead
    p.setBrush(QColor(8, 14, 26, 220));
    p.setPen(QPen(QColor(0, 235, 255), 1.6));
    p.drawRoundedRect(r, 10, 10);
    p.setPen(Qt::white);
    p.drawText(r, Qt::AlignCenter, text);
    p.restore();
}
