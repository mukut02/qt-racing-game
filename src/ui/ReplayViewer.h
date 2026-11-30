#ifndef REPLAYVIEWER_H
#define REPLAYVIEWER_H

#include <QPainter>
#include <QString>
#include <QVector>
#include <memory>

#include "GameEngine.h"
#include "RasterRenderer.h"
#include "Replay.h"

// The replay viewer (plan D7): pick a saved run (or the race just driven), then watch it re-simulated through the
// engine with play, pause, 0.25x to 4x speed, seeking, and three cameras: chase, cockpit and a TV camera that sits at
// fixed points beside the track and cuts to the next one as the car pulls away. The viewer owns no window state: the
// window forwards keys, calls update() and paint(), and asks active() / exitRequested().
class ReplayViewer {
public:
    enum class Phase { Closed, Browsing, Watching };
    enum class Camera { Chase = 0, Cockpit = 1, Tv = 2 };
    static constexpr int kCameraCount = 3;

    struct Entry {
        QString title;
        QString subtitle;
        Replay replay;
    };

    bool active() const { return m_phase != Phase::Closed; }
    Phase phase() const { return m_phase; }
    bool exitRequested() const { return m_exit; }
    int entryCount() const { return m_entries.size(); }
    int selected() const { return m_selected; }
    Camera camera() const { return m_camera; }

    // Lists the saved runs (and `last`, the race just driven, when it is a finished replay) and shows the list.
    void open(GameEngine& e, const Replay* last);
    // Puts the engine back as it was before the viewer (track, mode, car, upgrades) and closes.
    void close(GameEngine& e);
    // Returns true when the key was used. Esc asks the window to leave via exitRequested().
    bool handleKey(int key, GameEngine& e);
    void update(GameEngine& e, qreal realDt);
    void paint(QPainter& p, const QRect& area, const GameEngine& e) const;
    // The TV camera's offsets from the chase camera; inactive for the other cameras.
    RasterRenderer::CameraRig cameraRig(const GameEngine& e) const;

    // Pure helpers, exposed for tests.
    static QString describe(const Replay& r);
    static QString clock(qreal seconds); // "1:03.4"
    static qreal nextSpeed(qreal current, int dir); // steps 0.25, 0.5, 1, 2, 4

private:
    void startWatching(GameEngine& e, int index);
    void stopWatching(GameEngine& e);
    void applyCamera(GameEngine& e) const;
    void restoreSetup(GameEngine& e);

    Phase m_phase = Phase::Closed;
    bool m_exit = false;
    QVector<Entry> m_entries;
    int m_selected = 0;
    std::unique_ptr<Replay> m_replay;
    std::unique_ptr<ReplayPlayback> m_playback;
    Camera m_camera = Camera::Chase;
    // What the engine looked like before the viewer, so closing it changes nothing.
    struct Backup {
        bool valid = false;
        TrackTheme theme = THEME_SUNSET_COAST;
        TimeOfDay timeOfDay = TIME_SUNSET;
        Weather weather = WEATHER_CLEAR;
        RaceMode mode = RaceMode::Classic;
        StartStyle style = StartStyle::Standing;
        qreal qualifyingLap = 0;
        GameDifficulty difficulty = DIFFICULTY_NORMAL;
        int car = 0, engine = 0;
        int laps = 1;
        bool thirdPerson = true;
    } m_backup;
};

#endif // REPLAYVIEWER_H
