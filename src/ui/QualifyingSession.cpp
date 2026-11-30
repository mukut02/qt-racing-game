#include "QualifyingSession.h"
#include "Qualifying.h"

#include <QFont>
#include <algorithm>

qreal QualifyingSession::poleSeconds() const {
    qreal best = m_lap > 0.0 ? m_lap : 1e9;
    for (qreal t : m_field) {
        best = qMin(best, t);
    }
    return best >= 1e9 ? 0.0 : best;
}

int QualifyingSession::slotFor(const QVector<qreal>& field, qreal lap) {
    return qualifying::fasterCount(field, lap) + 1;
}

void QualifyingSession::begin(GameEngine& e) {
    if (m_state == State::Off) { // a retry keeps the mode and the field saved by the first lap
        m_mode = e.raceMode();
        m_laps = e.laps();
        m_field = e.qualifyingField(e.rivalCount());
        m_seed = e.seed(); // the field's laps come from the seed, so the race must be built with the same one
    }
    m_lap = 0.0;
    m_slot = 1;
    m_state = State::Lap;
    e.setStartStyle(StartStyle::Standing);
    e.setQualifyingLap(0.0);
    e.setRewardsEnabled(false);
    e.setLaps(1); // before the seed: a change rebuilds the grid and would use it up
    e.setSeed(m_seed);
    e.setRaceMode(RaceMode::TimeTrial); // no rivals; rebuilds the grid
    e.setSeed(m_seed);                  // and the start sequence's own reset uses it too
}

void QualifyingSession::update(GameEngine& e) {
    if (m_state != State::Lap) {
        return;
    }
    const PlayerCar& p = e.getPlayer();
    if (!p.raceFinished) {
        return;
    }
    m_lap = p.finishTime; // penalties count against the lap, as in a race
    m_slot = slotFor(m_field, m_lap);
    m_state = State::Done;
}

void QualifyingSession::restoreMode(GameEngine& e) {
    e.setRewardsEnabled(true);
    e.setLaps(m_laps);
    e.setRaceMode(m_mode);
}

bool QualifyingSession::confirm(GameEngine& e) {
    if (m_state != State::Done) {
        return false;
    }
    const qreal lap = m_lap;
    e.setSeed(m_seed);
    restoreMode(e);
    e.setSeed(m_seed); // the race is built from the seed the field's laps came from
    e.setStartStyle(StartStyle::Qualifying);
    e.setQualifyingLap(lap); // places the player on the grid when the next start sequence builds it
    m_state = State::Off;
    return true;
}

void QualifyingSession::retry(GameEngine& e) {
    if (m_state != State::Done) {
        return;
    }
    begin(e);
}

void QualifyingSession::cancel(GameEngine& e) {
    if (m_state == State::Off) {
        return;
    }
    restoreMode(e);
    e.setStartStyle(StartStyle::Qualifying); // the menu choice stays; the next start qualifies again
    e.setQualifyingLap(0.0);
    m_state = State::Off;
}

QualifyingSession::Action QualifyingSession::handleKey(int key) const {
    if (m_state != State::Done) {
        return Action::None;
    }
    switch (key) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space: return Action::StartRace;
        case Qt::Key_R: return Action::Retry;
        case Qt::Key_Escape: return Action::Cancel;
        default: return Action::None;
    }
}

namespace {
QString lapText(qreal s) {
    const int m = int(s) / 60;
    return QStringLiteral("%1:%2").arg(m).arg(s - m * 60, 6, 'f', 3, QLatin1Char('0'));
}
} // namespace

void QualifyingSession::paint(QPainter& p, const QRect& area, const GameEngine& e) const {
    if (m_state == State::Off) {
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const int w = area.width(), h = area.height();
    if (m_state == State::Lap) {
        const QRect pill(w / 2 - 190, 16, 380, 46);
        p.setBrush(QColor(4, 8, 16, 215));
        p.setPen(QPen(QColor(255, 205, 55), 1.5));
        p.drawRoundedRect(pill, 8, 8);
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(255, 225, 75));
        p.drawText(QRect(pill.left(), pill.top() + 3, pill.width(), 14), Qt::AlignCenter,
                   QStringLiteral("QUALIFYING LAP  •  POLE %1").arg(poleSeconds() > 0 ? lapText(poleSeconds()) : QStringLiteral("--")));
        p.setFont(QFont("Arial", 15, QFont::Black));
        p.setPen(Qt::white);
        p.drawText(QRect(pill.left(), pill.top() + 17, pill.width(), 26), Qt::AlignCenter, lapText(qMax(0.0, e.getPlayer().raceTime)));
    } else {
        p.fillRect(area, QColor(4, 8, 16, 150));
        const QRect card(w / 2 - 280, h / 2 - 170, 560, 340);
        p.setBrush(QColor(10, 15, 24, 245));
        p.setPen(QPen(QColor(255, 205, 55), 2));
        p.drawRoundedRect(card, 10, 10);
        p.setFont(QFont("Arial", 9, QFont::Bold));
        p.setPen(QColor(255, 225, 75));
        p.drawText(QRect(card.left(), card.top() + 16, card.width(), 18), Qt::AlignCenter, QStringLiteral("QUALIFYING COMPLETE"));
        p.setFont(QFont("Arial", 34, QFont::Black));
        p.setPen(Qt::white);
        p.drawText(QRect(card.left(), card.top() + 40, card.width(), 60), Qt::AlignCenter, lapText(m_lap));
        p.setFont(QFont("Arial", 22, QFont::Black));
        p.setPen(m_slot == 1 ? QColor(255, 215, 70) : QColor(0, 235, 255));
        p.drawText(QRect(card.left(), card.top() + 112, card.width(), 40), Qt::AlignCenter,
                   m_slot == 1 ? QStringLiteral("POLE POSITION") : QStringLiteral("GRID SLOT P%1 OF %2").arg(m_slot).arg(fieldSize()));
        p.setFont(QFont("Arial", 11));
        p.setPen(QColor(170, 190, 215));
        const qreal pole = poleSeconds();
        p.drawText(QRect(card.left(), card.top() + 160, card.width(), 24), Qt::AlignCenter,
                   m_slot == 1 ? QStringLiteral("You beat the field's best of %1").arg(lapText(m_field.isEmpty() ? m_lap : *std::min_element(m_field.begin(), m_field.end())))
                               : QStringLiteral("%1 s off pole (%2)").arg(m_lap - pole, 0, 'f', 3).arg(lapText(pole)));
        p.setFont(QFont("Arial", 10, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(QRect(card.left(), card.bottom() - 100, card.width(), 24), Qt::AlignCenter, QStringLiteral("ENTER   start the race from this slot"));
        p.drawText(QRect(card.left(), card.bottom() - 72, card.width(), 24), Qt::AlignCenter, QStringLiteral("R   drive the lap again"));
        p.setPen(QColor(135, 155, 182));
        p.drawText(QRect(card.left(), card.bottom() - 44, card.width(), 24), Qt::AlignCenter, QStringLiteral("ESC   back to the menu"));
    }
    p.restore();
}
