#include "GameWindow.h"
#include "GameData.h"
#include <QFont>
#include <QPainter>

// Results screen (plan G6): position, time, penalties, then a coin count-up with a tick per step. Next race / Retry /
// Garage. Finishing in the top three promotes the player to the next tier, shown here instead of hiding behind R.

bool GameWindow::promotionEarned() const {
    const PlayerCar& p = m_engine.getPlayer();
    if (NetworkManager::instance().isConnected() || p.raceEndedEarly) {
        return false; // the host picks the tier for a network race, and a cut-off race promotes nobody
    }
    return p.raceFinished && p.currentPosition <= 3 && m_engine.getDifficulty() != DIFFICULTY_PRO;
}

void GameWindow::updateResults(qreal dt) {
    if (m_viewer.active()) {
        return; // a replay ending is not a race ending
    }
    if (m_qualifying.active()) { // the qualifying lap has its own result card, and pays and saves nothing
        if (m_showMainMenu && !m_isTransitioningToRace) {
            m_qualifying.cancel(m_engine);
        } else {
            m_qualifying.update(m_engine);
        }
        m_finishedFor = 0;
        m_resultsOpen = false;
        return;
    }
    const PlayerCar& p = m_engine.getPlayer();
    if (!p.raceFinished) {
        m_finishedFor = 0;
        m_resultsOpen = false;
        return;
    }
    m_finishedFor += dt;
    saveFinishedRun();
    if (!m_resultsOpen && m_finishedFor > 1.8 && !m_showMainMenu && !m_showTitle && !m_pauseOpen) { // let the finish breathe first
        m_resultsOpen = true;
        m_resultsT = 0;
        m_resultsTicks = 0;
        m_engine.setInput(InputFrame());
    }
    if (m_resultsOpen) {
        m_resultsT += dt;
        const qreal progress = qBound(0.0, (m_resultsT - 1.0) / 2.0, 1.0); // 1 s pause, then a 2 s count-up
        const int ticks = int(progress * 20.0);
        if (ticks > m_resultsTicks) {
            m_resultsTicks = ticks;
            m_audio.playBeep(700.0 + 25.0 * ticks, 0.03);
        }
    }
}

void GameWindow::resultsAction(int action) { // 0 next race, 1 retry, 2 garage
    if (!m_resultsOpen) {
        return;
    }
    const bool promoted = promotionEarned();
    m_resultsOpen = false;
    m_finishedFor = 0;
    endFlyby(); // a new race or the garage clears the ceremony state (plan G6)
    if (action != 2 && m_engine.getPlayer().raceEndedEarly) { // the room is gone: back to the multiplayer lobby
        m_engine.resetPlayer();
        m_showMainMenu = true;
        showMenuTab(2);
        m_menuOpacity = 1.0;
        update();
        return;
    }
    if (action == 0 && promoted) {
        m_engine.setDifficulty(m_engine.getDifficulty() == DIFFICULTY_EASY ? DIFFICULTY_NORMAL : DIFFICULTY_PRO);
    }
    if (action == 2) {
        m_engine.resetPlayer();
        m_showMainMenu = true;
        showMenuTab(1);
        m_menuOpacity = 1.0;
        update();
        return;
    }
    // A championship has no retries: Next and Retry both go to the season's next circuit, and a finished season goes to
    // the season screen (plan D6).
    if (m_engine.raceMode() == RaceMode::Championship && !NetworkManager::instance().isConnected()) {
        if (m_engine.championship().complete()) {
            m_engine.resetPlayer();
            m_showMainMenu = true;
            showMenuTab(0);
            m_menuOpacity = 1.0;
            update();
            return;
        }
        selectTrack(m_engine.championship().nextTrack());
    }
    if (NetworkManager::instance().isConnected()) {
        networkRematch();
    } else {
        prepareGhost();
        if (m_engine.dailyActive()) {
            m_engine.setSeed(m_engine.daily().seed); // a retry of the daily is the same race
        }
        m_engine.beginStartSequence();
        // Next race gets the fly-by; Retry (action 1) does not (plan G6).
        if (action == 0 && flybyAllowed()) {
            beginFlyby();
        }
    }
    update();
}

bool GameWindow::handleResultsKey(QKeyEvent* e) {
    switch (e->key()) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space:
            resultsAction(0);
            return true;
        case Qt::Key_R:
            resultsAction(1);
            return true;
        case Qt::Key_G:
        case Qt::Key_Escape:
            resultsAction(2);
            return true;
        default:
            return true; // the screen owns the keyboard
    }
}

void GameWindow::renderResultsOverlay(QPainter& p) {
    const PlayerCar& pl = m_engine.getPlayer();
    p.save();
    p.fillRect(rect(), QColor(3, 6, 14, 215));
    p.setRenderHint(QPainter::Antialiasing, true);
    const int w = width(), h = height();
    const qreal slide = qBound(0.0, m_resultsT / 0.5, 1.0); // the panel eases in

    p.setPen(QColor(150, 170, 200));
    p.setFont(QFont("Arial", qMax(11, h / 48), QFont::Bold));
    p.drawText(QRect(0, h / 12, w, 30), Qt::AlignCenter, pl.raceEndedEarly ? "HOST LEFT, RACE ENDED" : "RACE RESULT");

    static const char* suffix[] = {"th", "st", "nd", "rd"};
    const int pos = pl.currentPosition;
    const char* suf = (pos >= 1 && pos <= 3) ? suffix[pos] : suffix[0];
    QFont big("Arial", qMax(40, h / 7), QFont::Black);
    p.setFont(big);
    p.setPen(pos == 1 ? QColor(255, 210, 60) : (pos <= 3 ? QColor(0, 235, 255) : Qt::white));
    p.drawText(QRect(0, int(h / 7 - 30 * (1.0 - slide)), w, h / 5), Qt::AlignCenter, QString("%1%2").arg(pos).arg(suf));
    p.setFont(QFont("Arial", qMax(11, h / 50)));
    p.setPen(QColor(190, 205, 225));
    p.drawText(QRect(0, h / 7 + h / 5, w, 26), Qt::AlignCenter, QString("of %1 drivers").arg(pl.totalRacers));

    // Best run (plan D7)
    if (m_newBest || m_previousBest > 0.0) {
        p.setFont(QFont("Arial", qMax(11, h / 50), QFont::Bold));
        p.setPen(m_newBest ? QColor(255, 210, 60) : QColor(170, 185, 210));
        p.drawText(QRect(0, h / 7 + h / 5 + 26, w, 24), Qt::AlignCenter,
                   m_newBest ? (m_previousBest > 0.0 ? QString("NEW BEST RUN!  (%1 s faster)").arg(m_previousBest - pl.finishTime, 0, 'f', 2) : QString("NEW BEST RUN!"))
                             : QString("Best on this track and car: %1 s").arg(m_previousBest, 0, 'f', 2));
    }

    // Time and penalties
    const qreal raw = pl.finishTime - pl.penaltySeconds;
    QString timeLine = QString("%1  %2 s").arg(pl.raceEndedEarly ? "STOPPED AT" : "RACE TIME").arg(pl.finishTime, 0, 'f', 2);
    if (m_engine.lapRace()) {
        timeLine = QString("%1 LAPS   %2").arg(m_engine.lapCount()).arg(timeLine);
    }
    if (pl.penaltySeconds > 0) {
        timeLine += QString("   (%1 s driven + %2 s penalties)").arg(raw, 0, 'f', 2).arg(int(pl.penaltySeconds));
    }
    p.setFont(QFont("Arial", qMax(12, h / 44), QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(QRect(0, h / 2 - 40, w, 28), Qt::AlignCenter, timeLine);

    // Lap times, in a column right of the coin breakdown
    const QVector<qreal>& laps = m_engine.lapTimes();
    if (!laps.isEmpty()) {
        const qreal best = m_engine.bestLapTime();
        const int lx = w / 2 + 220, rowH = 22;
        int ly = h / 2 + 4;
        p.setFont(QFont("Arial", qMax(10, h / 60), QFont::Bold));
        p.setPen(QColor(150, 170, 200));
        p.drawText(QRect(lx, ly, 200, rowH), Qt::AlignLeft | Qt::AlignVCenter, "LAP TIMES");
        for (int i = 0; i < laps.size(); ++i) {
            ly += rowH;
            const bool fastest = laps[i] == best;
            p.setPen(fastest ? QColor(255, 210, 60) : QColor(210, 222, 240));
            p.drawText(QRect(lx, ly, 70, rowH), Qt::AlignLeft | Qt::AlignVCenter, QString("Lap %1").arg(i + 1));
            p.drawText(QRect(lx + 70, ly, 90, rowH), Qt::AlignRight | Qt::AlignVCenter, QString("%1 s").arg(laps[i], 0, 'f', 2));
            if (fastest) {
                p.drawText(QRect(lx + 168, ly, 60, rowH), Qt::AlignLeft | Qt::AlignVCenter, "BEST");
            }
        }
        if (m_lapBestLoaded) {
            ly += rowH + 4;
            const bool record = m_lapBest <= 0.0 || best < m_lapBest;
            p.setPen(record ? QColor(90, 255, 170) : QColor(170, 185, 210));
            p.drawText(QRect(lx, ly, 260, rowH), Qt::AlignLeft | Qt::AlignVCenter,
                       record ? QString("NEW BEST LAP!") : QString("Your best lap: %1 s").arg(m_lapBest, 0, 'f', 2));
        }
    }

    // Coin breakdown with the count-up
    const qreal progress = qBound(0.0, (m_resultsT - 1.0) / 2.0, 1.0);
    const int shown = qRound(pl.lastRaceCoinsEarned * progress);
    p.setFont(QFont("Arial", qMax(11, h / 52)));
    p.setPen(QColor(190, 205, 225));
    const int cx = w / 2 - 190;
    int y = h / 2 + 4;
    auto line = [&](const QString& l, const QString& v) {
        p.drawText(QRect(cx, y, 230, 24), Qt::AlignLeft | Qt::AlignVCenter, l);
        p.drawText(QRect(cx + 230, y, 150, 24), Qt::AlignRight | Qt::AlignVCenter, v);
        y += 24;
    };
    if (pl.raceEndedEarly) {
        p.drawText(QRect(0, y, w, 26), Qt::AlignCenter, "The race was not finished, so it pays no coins and is not recorded.");
        y += 34;
    } else {
        line("Finishing position", QString("+%1").arg(pl.lastRaceBaseCoins));
        if (pl.lastRaceCleanBonus > 0) {
            line("Clean race bonus", QString("+%1").arg(pl.lastRaceCleanBonus));
        }
        line("Difficulty and multiplayer", QString("x%1").arg(pl.lastRaceCoinMult, 0, 'f', 2));
        p.setFont(QFont("Arial", qMax(16, h / 28), QFont::Black));
        p.setPen(QColor(255, 210, 60));
        p.drawText(QRect(0, y + 6, w, 44), Qt::AlignCenter, QString("+%1 COINS").arg(shown));
        y += 50;
    }

    // Daily bonus and anything unlocked (plan D15)
    if (m_engine.lastDailyBonus() > 0) {
        p.setFont(QFont("Arial", qMax(11, h / 50), QFont::Bold));
        p.setPen(QColor(90, 255, 170));
        p.drawText(QRect(0, y, w, 26), Qt::AlignCenter, QString("DAILY CHALLENGE COMPLETE  +%1 COINS").arg(m_engine.lastDailyBonus()));
        y += 28;
    }
    for (const AchievementDef& d : m_engine.lastUnlocked()) {
        p.setFont(QFont("Arial", qMax(11, h / 50), QFont::Bold));
        p.setPen(QColor(255, 210, 60));
        p.drawText(QRect(0, y, w, 26), Qt::AlignCenter, QString("ACHIEVEMENT UNLOCKED: %1 \u2014 %2").arg(d.name, d.description));
        y += 28;
    }

    // Hints once the count finishes
    if (progress >= 1.0) {
        const PlayerProfile& prof = m_engine.getProfile();
        int cheapest = 1 << 30;
        for (int i = 0; i < kCarCount; ++i) {
            if (!prof.ownsCar(i)) {
                cheapest = qMin(cheapest, kCars[i].price);
            }
        }
        for (int i = 0; i < kEngineCount; ++i) {
            if (!prof.ownsEngine(i)) {
                cheapest = qMin(cheapest, kEngines[i].price);
            }
        }
        p.setFont(QFont("Arial", qMax(11, h / 50), QFont::Bold));
        if (cheapest <= prof.coins) {
            p.setPen(QColor(90, 255, 170));
            p.drawText(QRect(0, y, w, 26), Qt::AlignCenter, "New car or engine affordable! Press G for the garage.");
            y += 28;
        }
        if (promotionEarned()) {
            p.setPen(QColor(0, 235, 255));
            p.drawText(QRect(0, y, w, 26), Qt::AlignCenter, "PROMOTED! Your next race is on a harder tier with a bigger grid and payout.");
        }
    }

    p.setFont(QFont("Arial", qMax(11, h / 48), QFont::Bold));
    p.setPen(QColor(210, 222, 240));
    const NetworkManager& net = NetworkManager::instance();
    const char* keys = pl.raceEndedEarly  ? "ENTER  Back to the multiplayer lobby        G  Garage"
                       : !net.isConnected() ? "ENTER  Next race        R  Retry        G  Garage"
                       : net.isHost()     ? "ENTER  Next race for everyone        G  Garage"
                                          : "ENTER  Back to the lobby (the host starts the next race)        G  Garage";
    p.drawText(QRect(0, h - h / 8, w, 30), Qt::AlignCenter, keys);
    p.restore();
}
