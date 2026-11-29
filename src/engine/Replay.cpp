#include "Replay.h"
#include "GameEngine.h"

#include <QDataStream>
#include <QIODevice>

namespace {
constexpr quint32 kMagic = 0x41505852; // "APXR"
constexpr quint16 kVersion = 1;
} // namespace

QByteArray Replay::toBytes() const {
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setVersion(QDataStream::Qt_6_0);
    s << kMagic << kVersion << setup.seed << setup.theme << setup.timeOfDay << setup.difficulty << setup.mode << setup.weather << setup.car
      << setup.engine << setup.startSequence << ticks << finalHash << finishTime << position << finished;
    s << quint32(changes.size());
    for (const ReplayInputChange& c : changes) s << c.tick << c.buttons << c.steer;
    s << quint32(ghost.size());
    for (const GhostSample& g : ghost) s << g.z << g.x;
    return out;
}

bool Replay::fromBytes(const QByteArray& data, Replay& out) {
    QDataStream s(data);
    s.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0;
    quint16 version = 0;
    s >> magic >> version;
    if (s.status() != QDataStream::Ok || magic != kMagic || version != kVersion) return false;
    Replay r;
    s >> r.setup.seed >> r.setup.theme >> r.setup.timeOfDay >> r.setup.difficulty >> r.setup.mode >> r.setup.weather >> r.setup.car >> r.setup.engine >>
        r.setup.startSequence >> r.ticks >> r.finalHash >> r.finishTime >> r.position >> r.finished;
    quint32 n = 0;
    s >> n;
    if (s.status() != QDataStream::Ok || n > 4000000) return false; // a damaged or hostile file must not allocate gigabytes
    r.changes.reserve(int(n));
    for (quint32 i = 0; i < n; ++i) {
        ReplayInputChange c;
        s >> c.tick >> c.buttons >> c.steer;
        r.changes.append(c);
    }
    s >> n;
    if (s.status() != QDataStream::Ok || n > 4000000) return false;
    r.ghost.reserve(int(n));
    for (quint32 i = 0; i < n; ++i) {
        GhostSample g;
        s >> g.z >> g.x;
        r.ghost.append(g);
    }
    if (s.status() != QDataStream::Ok) return false;
    out = r;
    return true;
}

void Replay::configure(GameEngine& e, const ReplaySetup& s) {
    e.setTrackTheme(static_cast<TrackTheme>(s.theme));
    e.setTimeOfDay(static_cast<TimeOfDay>(s.timeOfDay));
    e.setWeather(static_cast<Weather>(s.weather));
    e.setStartStyle(StartStyle::Standing); // replays are standing starts (grid and rolling starts are not recorded)
    e.setQualifyingLap(0);
    e.setRaceMode(static_cast<RaceMode>(s.mode));
    e.setDifficulty(static_cast<GameDifficulty>(s.difficulty));
    e.getPlayerMutable().selectedCar = s.car;
    e.getPlayerMutable().selectedEngine = s.engine;
    e.setSelectedCar(s.car);
    e.setSelectedEngine(s.engine);
    e.setSeed(s.seed); // the next reset uses exactly this seed
    if (s.startSequence) e.beginStartSequence();
    else e.resetPlayer();
}

bool Replay::verify() const {
    if (!isValid()) return false;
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
    Replay::configure(e, m_replay.setup);
    e.cancelRecording(); // a playback is not a new recording
    m_player.rewind();
    m_playing = false;
    m_owed = 0.0;
}

void ReplayPlayback::advance(GameEngine& e, qreal realDt) {
    if (!m_playing) return;
    m_owed += realDt * m_speed;
    while (m_owed >= GameEngine::kSimDt && !finished()) {
        e.setInput(m_player.next());
        e.update(GameEngine::kSimDt);
        m_owed -= GameEngine::kSimDt;
    }
    if (finished()) m_playing = false;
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
