#include "ReplayViewer.h"
#include "ReplayStore.h"

#include <QFont>
#include <QtMath>

namespace {
const char* kTrackNames[] = {"Pacific Coast", "Alpine Summit", "Neo Metropolis", "Red Rock Canyon"};
const char* kStyleNames[] = {"standing start", "rolling start", "qualifying grid"};
const char* kCameraNames[] = {"CHASE", "COCKPIT", "TV"};
constexpr qreal kSeekSeconds = 5.0;
constexpr qreal kTvCellUnits = 5000.0; // the TV camera cuts every this many world units
constexpr qreal kTvBehindUnits = 900.0; // and sits this far behind the car when it cuts in
constexpr int kVisibleRows = 8;
} // namespace

QString ReplayViewer::clock(qreal seconds) {
    const qreal s = qMax(0.0, seconds);
    const int m = int(s) / 60;
    return QStringLiteral("%1:%2").arg(m).arg(s - m * 60, 4, 'f', 1, QLatin1Char('0'));
}

qreal ReplayViewer::nextSpeed(qreal current, int dir) {
    static const qreal steps[] = {0.25, 0.5, 1.0, 2.0, 4.0};
    int idx = 2;
    for (int i = 0; i < 5; ++i) {
        if (qAbs(steps[i] - current) < 1e-6) {
            idx = i;
        }
    }
    return steps[qBound(0, idx + (dir > 0 ? 1 : -1), 4)];
}

QString ReplayViewer::describe(const Replay& r) {
    const ReplaySetup& s = r.setup;
    const QString track = QString::fromLatin1(kTrackNames[qBound(0, int(s.theme), 3)]);
    const QString mode = RaceRules::make(static_cast<RaceMode>(qBound(0, int(s.mode), kRaceModeCount - 1)))->name();
    QString text = s.laps > 1 ? QStringLiteral("%1 · %2 LAPS").arg(track).arg(s.laps) : track; // early, so short rows keep it
    text += QStringLiteral(" · %1 · %2").arg(mode, QString::fromLatin1(kStyleNames[qBound(0, int(s.startStyle), 2)]));
    for (int i = 0; i < s.upgrades.size(); ++i) {
        if (s.upgrades[i] != 0 && i / kUpgradePartCount == s.car) {
            text += QStringLiteral(" · upgraded");
            break;
        }
    }
    return text;
}

void ReplayViewer::open(GameEngine& e, const Replay* last) {
    m_entries.clear();
    m_exit = false;
    if (last && last->isValid()) {
        m_entries.append({QStringLiteral("LAST RACE  ") + last->describe(), describe(*last), *last});
    }
    for (const ReplayStore::StoredReplay& s : ReplayStore::listAll()) {
        m_entries.append({QStringLiteral("BEST RUN  ") + s.replay.describe(), describe(s.replay), s.replay});
    }
    m_selected = 0;
    m_phase = Phase::Browsing;
    m_replay.reset();
    m_playback.reset();
    m_backup.valid = false;
    Q_UNUSED(e);
}

void ReplayViewer::close(GameEngine& e) {
    if (m_phase == Phase::Watching) {
        stopWatching(e);
    }
    m_phase = Phase::Closed;
    m_exit = false;
}

void ReplayViewer::startWatching(GameEngine& e, int index) {
    if (index < 0 || index >= m_entries.size()) {
        return;
    }
    if (!m_backup.valid) {
        m_backup.valid = true;
        m_backup.theme = e.getCurrentTheme();
        m_backup.timeOfDay = e.getTimeOfDay();
        m_backup.weather = e.weather();
        m_backup.mode = e.raceMode();
        m_backup.style = e.startStyle();
        m_backup.qualifyingLap = e.qualifyingLap();
        m_backup.difficulty = e.getDifficulty();
        m_backup.car = e.getPlayer().selectedCar;
        m_backup.engine = e.getPlayer().selectedEngine;
        m_backup.laps = e.laps();
        m_backup.thirdPerson = e.getPlayer().thirdPersonView;
    }
    m_replay = std::make_unique<Replay>(m_entries[index].replay);
    m_playback = std::make_unique<ReplayPlayback>(*m_replay);
    m_playback->start(e);
    m_playback->play();
    m_phase = Phase::Watching;
    applyCamera(e);
}

void ReplayViewer::stopWatching(GameEngine& e) {
    if (m_playback) {
        m_playback->stop(e);
    }
    m_playback.reset();
    m_replay.reset();
    restoreSetup(e);
    m_phase = Phase::Browsing;
}

void ReplayViewer::restoreSetup(GameEngine& e) {
    if (!m_backup.valid) {
        return;
    }
    e.setTrackTheme(m_backup.theme);
    e.setTimeOfDay(m_backup.timeOfDay);
    e.setWeather(m_backup.weather);
    e.setStartStyle(m_backup.style);
    e.setQualifyingLap(m_backup.qualifyingLap);
    e.setDifficulty(m_backup.difficulty);
    e.setLaps(m_backup.laps);
    e.getPlayerMutable().selectedCar = m_backup.car;
    e.getPlayerMutable().selectedEngine = m_backup.engine;
    e.setSelectedCar(m_backup.car);
    e.setSelectedEngine(m_backup.engine);
    e.setRaceMode(m_backup.mode); // last: it rebuilds the grid from everything above
    e.getPlayerMutable().thirdPersonView = m_backup.thirdPerson;
    m_backup.valid = false;
}

void ReplayViewer::applyCamera(GameEngine& e) const {
    e.getPlayerMutable().thirdPersonView = m_camera != Camera::Cockpit;
}

bool ReplayViewer::handleKey(int key, GameEngine& e) {
    if (m_phase == Phase::Closed) {
        return false;
    }
    if (m_phase == Phase::Browsing) {
        switch (key) {
            case Qt::Key_Up: m_selected = qMax(0, m_selected - 1); return true;
            case Qt::Key_Down: m_selected = qMin(qMax(0, m_entries.size() - 1), m_selected + 1); return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
            case Qt::Key_Space: startWatching(e, m_selected); return true;
            case Qt::Key_Escape: m_exit = true; return true;
            default: return true; // the list swallows every key: nothing behind it may drive the car
        }
    }
    ReplayPlayback& pb = *m_playback;
    switch (key) {
        case Qt::Key_Space:
        case Qt::Key_P:
            if (pb.playing()) {
                pb.pause();
            } else if (pb.finished()) {
                pb.seek(e, 0.0);
                pb.play();
            } else {
                pb.play();
            }
            return true;
        case Qt::Key_Left: pb.seek(e, pb.progress() - kSeekSeconds / qMax(1.0, pb.durationSeconds())); return true;
        case Qt::Key_Right: pb.seek(e, pb.progress() + kSeekSeconds / qMax(1.0, pb.durationSeconds())); return true;
        case Qt::Key_BracketLeft:
        case Qt::Key_Minus:
        case Qt::Key_Down: pb.setSpeed(nextSpeed(pb.speed(), -1)); return true;
        case Qt::Key_BracketRight:
        case Qt::Key_Plus:
        case Qt::Key_Equal:
        case Qt::Key_Up: pb.setSpeed(nextSpeed(pb.speed(), +1)); return true;
        case Qt::Key_C:
        case Qt::Key_V:
            m_camera = static_cast<Camera>((int(m_camera) + 1) % kCameraCount);
            applyCamera(e);
            return true;
        case Qt::Key_R: pb.seek(e, 0.0); pb.play(); return true;
        case Qt::Key_Escape:
        case Qt::Key_Backspace: stopWatching(e); return true;
        default: return true;
    }
}

void ReplayViewer::update(GameEngine& e, qreal realDt) {
    if (m_phase == Phase::Watching && m_playback) {
        m_playback->advance(e, realDt);
    }
}

RasterRenderer::CameraRig ReplayViewer::cameraRig(const GameEngine& e) const {
    RasterRenderer::CameraRig rig;
    if (m_phase != Phase::Watching || m_camera != Camera::Tv) {
        return rig;
    }
    // A fixed camera: it stays at one point on the road while the car passes and drives away, then cuts to a new point
    // just behind the car. Alternating sides and heights keep the cuts from looking the same.
    const qreal z = e.getRenderPlayer().worldZ;
    const qreal cell = std::floor((z + kTvBehindUnits) / kTvCellUnits);
    const qreal cameraZ = cell * kTvCellUnits - kTvBehindUnits;
    const int k = int(cell);
    rig.active = true;
    rig.zOffset = cameraZ - z;
    rig.xOffsetNorm = (k % 2 == 0) ? 0.55 : -0.55;
    rig.heightOffset = 350.0 + 250.0 * (k % 3);
    return rig;
}

void ReplayViewer::paint(QPainter& p, const QRect& area, const GameEngine& e) const {
    Q_UNUSED(e);
    if (m_phase == Phase::Closed) {
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const int w = area.width(), h = area.height();
    if (m_phase == Phase::Browsing) {
        p.fillRect(area, QColor(4, 8, 16, 235));
        p.setFont(QFont("Arial", qMax(22, h / 18), QFont::Black));
        p.setPen(QColor(0, 235, 255));
        p.drawText(QRect(0, h / 14, w, h / 9), Qt::AlignCenter, QStringLiteral("REPLAYS"));
        if (m_entries.isEmpty()) {
            p.setFont(QFont("Arial", 12));
            p.setPen(QColor(170, 190, 215));
            p.drawText(QRect(0, h / 3, w, 60), Qt::AlignCenter, QStringLiteral("No replays yet. Finish a race and it will be saved here."));
        }
        const int rowH = 46, listW = qMin(760, w - 40), x = (w - listW) / 2, y0 = h / 4;
        const int first = qBound(0, m_selected - kVisibleRows / 2, qMax(0, m_entries.size() - kVisibleRows));
        for (int i = first; i < qMin(m_entries.size(), first + kVisibleRows); ++i) {
            const QRect r(x, y0 + (i - first) * (rowH + 6), listW, rowH);
            const bool sel = i == m_selected;
            p.setBrush(sel ? QColor(20, 34, 54, 245) : QColor(12, 17, 26, 220));
            p.setPen(QPen(sel ? QColor(0, 235, 255) : QColor(38, 50, 68), sel ? 2.0 : 1.0));
            p.drawRoundedRect(r, 6, 6);
            p.setFont(QFont("Arial", 11, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(r.adjusted(14, 4, -10, -rowH / 2), Qt::AlignLeft | Qt::AlignVCenter, m_entries[i].title);
            p.setFont(QFont("Arial", 8));
            p.setPen(QColor(150, 170, 195));
            p.drawText(r.adjusted(14, rowH / 2 - 2, -10, -2), Qt::AlignLeft | Qt::AlignVCenter, m_entries[i].subtitle);
        }
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(135, 155, 182));
        p.drawText(QRect(0, h - 34, w, 20), Qt::AlignCenter, QStringLiteral("UP / DOWN choose   •   ENTER watch   •   ESC back"));
        p.restore();
        return;
    }
    // Watching: a bar along the bottom, over the race view.
    const ReplayPlayback& pb = *m_playback;
    const int barH = 86;
    const QRect bar(20, h - barH - 16, w - 40, barH);
    p.setBrush(QColor(4, 8, 16, 200));
    p.setPen(QPen(QColor(38, 50, 68), 1));
    p.drawRoundedRect(bar, 8, 8);
    const qreal total = pb.durationSeconds();
    const QRect track(bar.left() + 16, bar.top() + 14, bar.width() - 32, 8);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(30, 40, 56));
    p.drawRoundedRect(track, 4, 4);
    p.setBrush(QColor(0, 215, 255));
    p.drawRoundedRect(QRect(track.left(), track.top(), qRound(track.width() * pb.progress()), track.height()), 4, 4);
    p.setFont(QFont("Arial", 11, QFont::Bold));
    p.setPen(Qt::white);
    const QString state = pb.finished() ? QStringLiteral("FINISHED") : (pb.playing() ? QStringLiteral("PLAYING") : QStringLiteral("PAUSED"));
    p.drawText(QRect(bar.left() + 16, bar.top() + 28, bar.width() - 32, 24), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("%1   %2 / %3").arg(state, clock(pb.progress() * total), clock(total)));
    p.drawText(QRect(bar.left() + 16, bar.top() + 28, bar.width() - 32, 24), Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("SPEED %1x   CAMERA %2").arg(pb.speed()).arg(QString::fromLatin1(kCameraNames[int(m_camera)])));
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(QColor(135, 155, 182));
    p.drawText(QRect(bar.left() + 16, bar.top() + 56, bar.width() - 32, 20), Qt::AlignCenter,
               QStringLiteral("SPACE play/pause   •   LEFT/RIGHT seek 5 s   •   [ ] speed   •   C camera   •   R restart   •   ESC list"));
    p.restore();
}
