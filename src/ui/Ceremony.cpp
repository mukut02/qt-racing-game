#include "GameWindow.h"
#include "CeremonyMath.h"
#include "ReplayStore.h"
#include <QFileInfo>
#include <QFont>
#include <QPainter>
#include <QSettings>
#include <QtMath>

// Race-flow ceremony (plan G6): the time scale after the finish line, sector splits with their pop-ups, and the
// FINAL SECTOR banner. Everything here is presentation: the simulation still steps in fixed kSimDt units, and the
// split code only reads the state the engine has already produced, so replays, state hashes and the golden traces
// are unaffected.

namespace {
// The same good / bad colours the HUD uses (RasterRenderer::goodColor / badColor), which stay apart under colour blindness.
QColor splitGood(bool colorBlind) { return colorBlind ? QColor(0, 114, 178) : QColor(40, 225, 90); }
QColor splitBad(bool colorBlind) { return colorBlind ? QColor(213, 94, 0) : QColor(255, 45, 45); }

// m:ss.cc, the format the results screen uses for race time without the minutes spelt out.
QString clockText(qreal seconds) {
    const int cs = qRound(qMax(0.0, seconds) * 100.0);
    return QString("%1:%2.%3").arg(cs / 6000).arg((cs / 100) % 60, 2, 10, QChar('0')).arg(cs % 100, 2, 10, QChar('0'));
}

// Where the best times live: one key per track, mode, difficulty and car, the same identity as the best replay.
QString splitGroup(const ReplaySetup& setup) {
    return QFileInfo(ReplayStore::fileFor(setup)).completeBaseName();
}

// The best single lap of a lap race: the same identity without the lap count, so 2 and 5 lap races share it.
QString bestLapKey(ReplaySetup setup) {
    setup.laps = 1;
    return QStringLiteral("bestlap/%1").arg(splitGroup(setup));
}

constexpr qreal kToastSeconds = 6.0; // long enough to read two lines after the finish
} // namespace

// Runs once per frame before the fixed steps, so the scale comes from the state the last step left behind.
void GameWindow::updateCeremonyClock(qreal rawDt) {
    const PlayerCar& p = m_engine.getPlayer();
    if (p.raceFinished) {
        m_sinceFinish = m_sinceFinish < 0.0 ? 0.0 : m_sinceFinish + rawDt;
    } else {
        m_sinceFinish = -1.0;
    }
    m_timeScale = slowMotionAllowed() ? ceremony::timeScale(m_sinceFinish, feel().ceremony) : 1.0;

    // Hit-stop (plan G7): a short slow-down after a heavy hit, real time. It stops at once when it is not allowed (pause,
    // fly-by, reduced motion), so it can never carry into the next moment. Its cooldown counts down the same way.
    m_hitStopCool = qMax(0.0, m_hitStopCool - rawDt);
    if (!hitStopAllowed()) {
        m_hitStopLeft = 0.0;
    }
    if (m_hitStopLeft > 0.0) {
        m_hitStopLeft -= rawDt;
        m_timeScale = qMin(m_timeScale, feel().juice.hitStopScale);
    }

    // A race that has not started its clock yet (grid, lights) is a fresh race: its splits start again.
    if (p.raceTime <= 0.0 && !p.raceFinished) {
        resetSplits();
        m_toasts.clear();
    }
    for (int i = m_toasts.size() - 1; i >= 0; --i) {
        m_toasts[i].age += rawDt;
        if (m_toasts[i].age >= kToastSeconds) {
            m_toasts.removeAt(i);
        }
    }

    if (m_splitPop.live) {
        m_splitPop.age += rawDt;
        if (m_splitPop.age >= feel().ceremony.splitPopSeconds) {
            m_splitPop.live = false;
        }
    }
}

// Announcements (plan G7): every frame, push the engine's new announcement into the queue and age the queue. A text
// counts as new when it differs from the last frame's, or its timer was set again (the same text re-announced).
void GameWindow::syncAnnouncements(qreal rawDt) {
    const PlayerCar& p = m_engine.getPlayer();
    const bool attract = m_showTitle || (m_showMainMenu && !m_isTransitioningToRace);
    if (attract) { // the title and the menus are not race events: start the next race with an empty queue
        m_banners.clear();
        m_seenAnn = p.lastAnnouncement;
        m_seenAnnTimer = p.announcementTimer;
    } else {
        const bool newText = p.lastAnnouncement != m_seenAnn;
        const bool reSet = !p.lastAnnouncement.isEmpty() && p.announcementTimer > m_seenAnnTimer + 0.05;
        if ((newText || reSet) && !p.lastAnnouncement.isEmpty()) {
            m_banners.push(p.lastAnnouncement, juice::classify(p.lastAnnouncement), p.announcementTimer);
        }
        m_seenAnn = p.lastAnnouncement;
        m_seenAnnTimer = p.announcementTimer;
    }
    m_banners.tick(rawDt);
}

// Slow motion is offline only: an online race has a network clock that must not be slowed, and the benchmark runs at
// real speed by design.
bool GameWindow::slowMotionAllowed() const {
    return m_ceremonyOn && !NetworkManager::instance().isConnected() && !m_benchActive;
}

// Hit-stop (plan G7): offline only (slowMotionAllowed excludes online play), never with reduced motion, during the
// fly-by, with the pause menu open, or when no race is on screen.
bool GameWindow::hitStopAllowed() const {
    return slowMotionAllowed() && !m_reducedMotion && !m_flybyActive && !m_pauseOpen && raceLive();
}

// Splits are offline, and only during a live race: not on the title screen (its attract race), not in the menus.
bool GameWindow::splitsLive() const {
    if (NetworkManager::instance().isConnected() || m_benchActive || m_showTitle) {
        return false;
    }
    return !m_showMainMenu || m_isTransitioningToRace;
}

void GameWindow::resetSplits() {
    m_splitNext = 1;
    for (qreal& t : m_splitTimes) {
        t = 0.0;
    }
    m_splitBestLoaded = false;
    m_splitPop.live = false;
    m_lapsSeen = 0;
    m_lapBest = 0.0;
    m_lapBestLoaded = false;
}

// A pop for each completed lap, compared with the stored best, which it replaces when faster.
void GameWindow::checkLapCompleted() {
    const QVector<qreal>& laps = m_engine.lapTimes();
    if (laps.size() <= m_lapsSeen) {
        return;
    }
    const QString key = bestLapKey(m_engine.currentSetup());
    QSettings settings;
    if (!m_lapBestLoaded) {
        m_lapBest = settings.value(key, 0.0).toDouble();
        m_lapBestLoaded = true;
    }
    for (; m_lapsSeen < laps.size(); ++m_lapsSeen) {
        const qreal t = laps[m_lapsSeen];
        const qreal best = settings.value(key, 0.0).toDouble();
        SplitPop pop;
        pop.text = QStringLiteral("LAP %1   %2").arg(m_lapsSeen + 1).arg(clockText(t));
        if (best > 0.0) {
            const qreal delta = t - best;
            pop.kind = delta <= 0.0 ? 1 : 2;
            pop.text += QStringLiteral("   %1%2").arg(delta < 0.0 ? QStringLiteral("-") : QStringLiteral("+")).arg(qAbs(delta), 0, 'f', 2);
        }
        pop.live = true;
        m_splitPop = pop;
        if (best <= 0.0 || t < best) {
            settings.setValue(key, t);
        }
    }
}

void GameWindow::loadSplitBests() {
    const QString group = splitGroup(m_engine.currentSetup());
    QSettings settings;
    for (int k = 1; k <= 3; ++k) {
        m_splitBest[k - 1] = settings.value(QStringLiteral("splits/%1/%2").arg(group).arg(k), 0.0).toDouble();
    }
    m_splitBestLoaded = true;
}

// Called after every fixed step with the worldZ before and after it and the race time at the start of the step.
// A split counts only when the car moves forward across its line, and the splits are taken in order.
void GameWindow::checkSplitCrossing(qreal z0, qreal z1, qreal t0) {
    if (m_engine.lapRace()) {
        checkLapCompleted();
        return;
    }
    if (m_splitNext > 3 || z1 <= z0) {
        return;
    }
    const PlayerCar& p = m_engine.getPlayer();
    const int k = m_splitNext;
    const qreal splitZ = p.finishLineZ * k / 3.0; // k = 3 is the finish line itself
    if (z0 >= splitZ || z1 < splitZ) {
        return;
    }

    if (!m_splitBestLoaded) {
        loadSplitBests();
    }
    const qreal t = ceremony::splitCrossTime(z0, z1, t0, splitZ);
    m_splitTimes[k - 1] = t;
    m_splitNext = k + 1;

    SplitPop pop;
    pop.text = QStringLiteral("SECTOR %1   %2").arg(k).arg(clockText(t));
    const qreal best = m_splitBest[k - 1];
    if (best > 0.0) {
        const qreal delta = t - best;
        pop.kind = delta <= 0.0 ? 1 : 2;
        pop.text += QStringLiteral("   %1%2").arg(delta < 0.0 ? QStringLiteral("-") : QStringLiteral("+")).arg(qAbs(delta), 0, 'f', 2);
    }
    pop.age = 0;
    pop.live = true;
    m_splitPop = pop;

    if (k == 2) { // entering the last third of the lap: the centre banner at priority 3 (plan G6, "FINAL SECTOR" instead of FINAL LAP)
        m_banners.push(QStringLiteral("FINAL SECTOR"), 3, feel().ceremony.finalSectorBannerSeconds);
    }
    if (k == 3) { // the finish: keep each split that beat the stored best (min per split)
        const QString group = splitGroup(m_engine.currentSetup());
        QSettings settings;
        for (int i = 0; i < 3; ++i) {
            const qreal stored = m_splitBest[i];
            if (m_splitTimes[i] > 0.0 && (stored <= 0.0 || m_splitTimes[i] < stored)) {
                settings.setValue(QStringLiteral("splits/%1/%2").arg(group).arg(i + 1), m_splitTimes[i]);
            }
        }
        m_splitNext = 4;
    }
}

void GameWindow::renderCeremonyOverlays(QPainter& p) {
    if (m_showTitle || m_showMainMenu) {
        return;
    }
    const FeelData::Ceremony& c = feel().ceremony;
    // From the cockpit, the finish orbit is a change of camera: a short dip to black hides the cut (plan G6). Drawn under
    // the results screen. The same switches that allow the orbit allow the dip.
    if (m_ceremonyOn && !m_reducedMotion && !m_viewer.active() && !m_engine.getPlayer().thirdPersonView && m_sinceFinish >= 0.0) {
        const qreal dip = ceremony::cutDip(m_sinceFinish, c.finishSlowHoldSeconds + c.finishSlowEaseSeconds);
        if (dip > 0.0) {
            p.fillRect(rect(), QColor(0, 0, 0, qRound(255 * dip)));
        }
    }
    if (m_resultsOpen) {
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const int w = width(), h = height();
    if (m_flybyActive) {
        p.restore();
        renderFlybyCard(p);
        return;
    }

    if (m_splitPop.live) {
        const qreal fadeIn = qBound(0.0, m_splitPop.age / 0.15, 1.0);
        const qreal fadeOut = qBound(0.0, (c.splitPopSeconds - m_splitPop.age) / 0.5, 1.0);
        p.setOpacity(qMin(fadeIn, fadeOut));
        p.setFont(QFont("Arial", qMax(12, h / 40), QFont::Bold));
        const int tw = p.fontMetrics().horizontalAdvance(m_splitPop.text) + 36;
        const QRect r((w - tw) / 2, qRound(h * 0.22), tw, qMax(32, h / 18)); // top centre at 22 % height, clear of the side panels
        p.setBrush(QColor(8, 14, 26, 215));
        p.setPen(QPen(m_splitPop.kind == 1 ? splitGood(m_colorBlind) : (m_splitPop.kind == 2 ? splitBad(m_colorBlind) : QColor(230, 236, 246)), 1.6));
        p.drawRoundedRect(r, 8, 8);
        p.setPen(m_splitPop.kind == 0 ? QColor(255, 255, 255) : (m_splitPop.kind == 1 ? splitGood(m_colorBlind) : splitBad(m_colorBlind)));
        p.drawText(r, Qt::AlignCenter, m_splitPop.text);
        p.setOpacity(1.0);
    }

    p.restore(); // the FINAL SECTOR banner is drawn by the HUD from the announcement queue (plan G7)
}

// ---- Pre-race fly-by (plan G6) ----------------------------------------------------------------------------------------

// Offline only, never in attract mode, the benchmark, or with Home open. The online countdown is never gated by this.
bool GameWindow::flybyAllowed() const {
    return m_ceremonyOn && m_flybyEnabled && !NetworkManager::instance().isConnected() && !m_benchActive && !m_showTitle && !m_homeOpen;
}

void GameWindow::beginFlyby() {
    m_flybyActive = true;
    m_flybyT = 0.0;
    m_flybyDur = m_reducedMotion ? feel().ceremony.flybyReducedSeconds : feel().ceremony.flybySeconds;
    m_keyGas = false;
    m_keyBrake = false;
    m_stepper.reset();
}

void GameWindow::endFlyby() {
    if (!m_flybyActive) {
        return;
    }
    m_flybyActive = false;
    m_flybyT = 0.0;
    m_keyGas = false; // a key held through the skip must not carry into the race
    m_keyBrake = false;
    m_stepper.reset();
}

// The camera for this frame. Reduced motion keeps the static card and the normal camera.
RasterRenderer::CameraRig GameWindow::cameraRigNow() const {
    RasterRenderer::CameraRig rig;
    if (m_viewer.active()) {
        return m_viewer.cameraRig(m_engine); // the replay's TV camera; no fly-by or orbit over a replay
    }
    if (!m_ceremonyOn || m_reducedMotion) {
        return rig;
    }
    const FeelData::Ceremony& c = feel().ceremony;
    if (m_flybyActive && m_flybyDur > 0.0) {
        const ceremony::Rig g = ceremony::flybyRig(m_flybyT, m_flybyDur, c);
        rig.active = true;
        rig.xOffsetNorm = g.xOffsetNorm;
        rig.zOffset = g.zOffset;
        rig.heightOffset = g.heightOffset;
    } else if (m_sinceFinish >= c.finishSlowHoldSeconds + c.finishSlowEaseSeconds && !m_showMainMenu) {
        // The orbit starts when the slow motion has ended; its ramp counts from there, so there is no jump. It runs
        // behind the results screen and stops when the menu comes back or the next race starts.
        const ceremony::Rig g = ceremony::orbitRig(m_sinceFinish - (c.finishSlowHoldSeconds + c.finishSlowEaseSeconds), c);
        rig.active = true;
        rig.xOffsetNorm = g.xOffsetNorm;
        rig.zOffset = g.zOffset;
        rig.heightOffset = g.heightOffset;
    }
    return rig;
}

// The track card: name large, then the conditions. Fades in over 0.3 s and out over the last 0.4 s.
void GameWindow::renderFlybyCard(QPainter& p) {
    const qreal t = m_flybyT, total = m_flybyDur;
    const qreal alpha = qMin(qBound(0.0, t / 0.3, 1.0), qBound(0.0, (total - t) / 0.4, 1.0));
    if (alpha <= 0.0) {
        return;
    }
    static const char* kTime[] = {"DAY", "SUNSET", "NIGHT"};
    static const char* kWeather[] = {"CLEAR", "RAIN", "FOG"};
    const GameDifficulty diff = m_engine.getDifficulty();
    const QString diffName = diff == DIFFICULTY_EASY ? "ROOKIE" : (diff == DIFFICULTY_PRO ? "WORLD CHAMPIONSHIP" : "PRO CIRCUIT");
    const QString conditions = QStringLiteral("%1  \u00B7  %2  \u00B7  %3  \u00B7  %4")
                                   .arg(kTime[qBound(0, int(m_engine.getTimeOfDay()), 2)])
                                   .arg(kWeather[qBound(0, int(m_engine.weather()), 2)])
                                   .arg(diffName)
                                   .arg(m_engine.rules().name());
    const int w = width(), h = height();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setOpacity(alpha);
    const QRect band(0, h / 9, w, h / 4);
    p.fillRect(band, QColor(4, 8, 16, 170));
    p.setFont(QFont("Arial", qMax(22, h / 14), QFont::Black));
    p.setPen(Qt::white);
    p.drawText(QRect(0, h / 9 + h / 40, w, h / 9), Qt::AlignCenter, m_engine.getTrack().getInfo().name.toUpper());
    p.setFont(QFont("Arial", qMax(10, h / 46), QFont::Bold));
    p.setPen(QColor(0, 235, 255));
    p.drawText(QRect(0, h / 9 + h / 40 + h / 9, w, h / 18), Qt::AlignCenter, conditions);
    p.setFont(QFont("Arial", qMax(9, h / 60), QFont::Bold));
    const QRect hint(w / 2 - 130, h - h / 10, 260, h / 16);
    p.setBrush(QColor(4, 8, 16, 190));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(hint, 6, 6);
    p.setPen(QColor(210, 222, 240));
    p.drawText(hint, Qt::AlignCenter, "Press any key to skip");
    p.restore();
}

void GameWindow::renderToasts(QPainter& p) {
    if (m_toasts.isEmpty() || m_showTitle || m_showMainMenu) {
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const int cardW = 290, cardH = 50, gap = 8;
    int row = 0;
    for (const Toast& t : m_toasts) {
        if (row >= 4) {
            break; // the results screen lists every unlock
        }
        // Slide in from the right, fade out at the end; reduced motion does neither.
        const qreal in = m_reducedMotion ? 1.0 : qBound(0.0, t.age / 0.25, 1.0);
        const qreal out = m_reducedMotion ? 1.0 : qBound(0.0, (kToastSeconds - t.age) / 0.5, 1.0);
        const qreal ease = in * in * (3.0 - 2.0 * in);
        const QRect r(width() - cardW - 14 + qRound((1.0 - ease) * (cardW + 14)), 58 + row * (cardH + gap), cardW, cardH);
        p.setOpacity(out);
        p.setBrush(QColor(20, 18, 10, 238));
        p.setPen(QPen(QColor(255, 206, 70), 1.6));
        p.drawRoundedRect(r, 7, 7);
        QPolygonF star; // a five-point star
        const QPointF c(r.left() + 25, r.center().y() + 1);
        for (int k = 0; k < 10; ++k) {
            const qreal a = -M_PI / 2.0 + k * M_PI / 5.0, rad = (k % 2 == 0) ? 13.0 : 5.5;
            star << c + QPointF(qCos(a) * rad, qSin(a) * rad);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 206, 70));
        p.drawPolygon(star);
        const QRect text = r.adjusted(48, 5, -10, -5);
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(255, 206, 70));
        p.drawText(text, Qt::AlignLeft | Qt::AlignTop, "ACHIEVEMENT UNLOCKED");
        p.setFont(QFont("Arial", 10, QFont::Black));
        p.setPen(Qt::white);
        p.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(t.name.toUpper(), Qt::ElideRight, text.width()));
        p.setFont(QFont("Arial", 7));
        p.setPen(QColor(190, 198, 212));
        p.drawText(text, Qt::AlignLeft | Qt::AlignBottom, p.fontMetrics().elidedText(t.detail, Qt::ElideRight, text.width()));
        ++row;
    }
    p.restore();
}
