#include "Replay.h"
#include "GameEngine.h"

#include <QDataStream>
#include <QIODevice>

namespace {
constexpr quint32 kMagic = 0x41505852; // "APXR"
constexpr quint16 kVersion = 3; // 2 adds the start style, qualifying lap and upgrades; 3 the lap count. Older files still load
} // namespace

QByteArray Replay::toBytes() const {
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setVersion(QDataStream::Qt_6_0);
    s << kMagic << kVersion << setup.seed << setup.theme << setup.timeOfDay << setup.difficulty << setup.mode << setup.weather << setup.car
      << setup.engine << setup.startSequence << ticks << finalHash << finishTime << position << finished;
    s << setup.startStyle << setup.qualifyingLap << setup.upgrades;
    s << setup.laps;
    s << quint32(changes.size());
    for (const ReplayInputChange& c : changes) {
        s << c.tick << c.buttons << c.steer;
    }
    s << quint32(ghost.size());
    for (const GhostSample& g : ghost) {
        s << g.z << g.x;
    }
    return out;
}

bool Replay::fromBytes(const QByteArray& data, Replay& out) {
    QDataStream s(data);
    s.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0;
    quint16 version = 0;
    s >> magic >> version;
    if (s.status() != QDataStream::Ok || magic != kMagic || version < 1 || version > kVersion) {
        return false;
    }
    Replay r;
    s >> r.setup.seed >> r.setup.theme >> r.setup.timeOfDay >> r.setup.difficulty >> r.setup.mode >> r.setup.weather >> r.setup.car >> r.setup.engine >>
        r.setup.startSequence >> r.ticks >> r.finalHash >> r.finishTime >> r.position >> r.finished;
    if (version >= 2) {
        s >> r.setup.startStyle >> r.setup.qualifyingLap >> r.setup.upgrades;
        if (s.status() != QDataStream::Ok || r.setup.upgrades.size() > 64) {
            return false;
        }
    }
    if (version >= 3) {
        s >> r.setup.laps;
        if (s.status() != QDataStream::Ok || r.setup.laps < 1 || r.setup.laps > kMaxLaps) {
            return false;
        }
    }
    quint32 n = 0;
    s >> n;
    if (s.status() != QDataStream::Ok || n > 4000000) {
        return false; // a damaged or hostile file must not allocate gigabytes
    }
    r.changes.reserve(int(n));
    for (quint32 i = 0; i < n; ++i) {
        ReplayInputChange c;
        s >> c.tick >> c.buttons >> c.steer;
        r.changes.append(c);
    }
    s >> n;
    if (s.status() != QDataStream::Ok || n > 4000000) {
        return false;
    }
    r.ghost.reserve(int(n));
    for (quint32 i = 0; i < n; ++i) {
        GhostSample g;
        s >> g.z >> g.x;
        r.ghost.append(g);
    }
    if (s.status() != QDataStream::Ok) {
        return false;
    }
    out = r;
    return true;
}

void Replay::configure(GameEngine& e, const ReplaySetup& s) {
    e.setTrackTheme(static_cast<TrackTheme>(s.theme));
    e.setTimeOfDay(static_cast<TimeOfDay>(s.timeOfDay));
    e.setWeather(static_cast<Weather>(s.weather));
    const int style = qBound(0, s.startStyle, kStartStyleCount - 1);
    e.setStartStyle(static_cast<StartStyle>(style));
    e.setQualifyingLap(s.qualifyingLap);
    for (int car = 0; car < kCarCount; ++car) { // the garage as it was: every car's levels, stock when none were recorded
        CarUpgrades u;
        for (int part = 0; part < kUpgradePartCount; ++part) {
            const int idx = car * kUpgradePartCount + part;
            u.levels[part] = idx < s.upgrades.size() ? int(s.upgrades[idx]) : 0;
        }
        e.setCarUpgrades(car, u);
    }
    if (s.laps > 1) {
        e.clearDaily(); // a daily is one lap, so a longer recording is never one
    }
    e.setLaps(s.laps);
    e.setRaceMode(static_cast<RaceMode>(s.mode));
    e.setDifficulty(static_cast<GameDifficulty>(s.difficulty));
    e.getPlayerMutable().selectedCar = s.car;
    e.getPlayerMutable().selectedEngine = s.engine;
    e.setSelectedCar(s.car);
    e.setSelectedEngine(s.engine);
    e.setSeed(s.seed); // the next reset uses exactly this seed
    if (s.startSequence) {
        e.beginStartSequence();
    } else {
        e.resetPlayer();
    }
}

bool Replay::verify() const {
    if (!isValid()) {
        return false;
    }
    GameEngine e;
    configure(e, setup);
    ReplayPlayer player(*this);
    for (quint32 i = 0; i < ticks; ++i) {
        e.setInput(player.next());
        e.update(GameEngine::kSimDt);
    }
    return e.stateHash() == finalHash;
}

void ReplayPlayback::start(GameEngine& e) {
    if (!m_hasSaved) {
        m_savedUpgrades.clear();
        for (int car = 0; car < kCarCount; ++car) {
            for (int part = 0; part < kUpgradePartCount; ++part) {
                m_savedUpgrades.append(char(e.carUpgrades(car).levels[part]));
            }
        }
        m_hasSaved = true;
    }
    Replay::configure(e, m_replay.setup);
    e.cancelRecording(); // a playback is not a new recording
    e.setPlaybackMode(true);
    m_player.rewind();
    m_playing = false;
    m_owed = 0.0;
}

void ReplayPlayback::stop(GameEngine& e) {
    m_playing = false;
    e.setPlaybackMode(false);
    if (!m_hasSaved) {
        return;
    }
    for (int car = 0; car < kCarCount; ++car) {
        CarUpgrades u;
        for (int part = 0; part < kUpgradePartCount; ++part) {
            u.levels[part] = int(m_savedUpgrades[car * kUpgradePartCount + part]);
        }
        e.setCarUpgrades(car, u);
    }
    m_hasSaved = false;
}

qreal ReplayPlayback::durationSeconds() const {
    return m_replay.ticks * GameEngine::kSimDt;
}

void ReplayPlayback::seek(GameEngine& e, qreal fraction) {
    const bool wasPlaying = m_playing;
    const quint32 target = quint32(qBound(0.0, fraction, 1.0) * m_replay.ticks);
    start(e);
    while (m_player.tick() < target && !finished()) {
        e.setInput(m_player.next());
        e.update(GameEngine::kSimDt);
    }
    m_playing = wasPlaying && !finished();
}

void ReplayPlayback::advance(GameEngine& e, qreal realDt) {
    if (!m_playing) {
        return;
    }
    m_owed += realDt * m_speed;
    while (m_owed >= GameEngine::kSimDt && !finished()) {
        e.setInput(m_player.next());
        e.update(GameEngine::kSimDt);
        m_owed -= GameEngine::kSimDt;
    }
    if (finished()) {
        m_playing = false;
    }
}

QString Replay::describe() const {
    return QString("%1 s, P%2").arg(finishTime, 0, 'f', 2).arg(position);
}

InputFrame ReplayPlayer::next() {
    while (m_index < m_replay.changes.size() && m_replay.changes[m_index].tick <= m_tick) {
        m_current.buttons = m_replay.changes[m_index].buttons;
        m_current.steer = m_replay.changes[m_index].steer;
        ++m_index;
    }
    ++m_tick;
    return m_current;
}
