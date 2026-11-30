#ifndef RANKEDONLINE_H
#define RANKEDONLINE_H

#include <QHash>
#include <QObject>
#include <QPainter>
#include <QString>
#include <QVector>
#include <memory>

#include "ServerAccount.h"
#include "ServerRoomClient.h"

class GameWindow;
class UiScreen;

// Ranked online (plans M4 to M8): races in a room that the multiplayer server runs. The server picks the seed and the
// start time, decides the order, pays from its own result and rates the account, so these races count for the board.
// This class is the screens and the race flow on top of ServerRoomClient and ServerAccount:
//   Home > RANKED ONLINE: sign in, the room list (with ping and lock), host or join
//   the room: roster with ready and reconnect states, ready check, force start, kick and ban for the host
//   the race: the server's countdown, remote cars from telemetry, a finish report, the server's result card, the claim
//   afterwards: the payout, the rating change, and the leaderboard
class RankedOnline : public QObject {
    Q_OBJECT
public:
    enum class Screen { None, Browser, Lobby, Board };
    enum class Phase { Menus, Countdown, Racing, Result };

    explicit RankedOnline(GameWindow& window);

    void open();                                  // Home > RANKED ONLINE
    bool raceActive() const { return m_phase != Phase::Menus; }
    bool overlayActive() const { return m_phase != Phase::Menus; }
    Phase phase() const { return m_phase; }
    Screen screen() const { return m_screen; }
    void update(qreal dt);                        // every frame: remote cars, telemetry, finish, start light
    void paintOverlay(QPainter& p, const QRect& r) const;
    bool handleKey(int qtKey);                    // keys while the countdown or the result card shows
    void leave();                                 // leave the room and go back to Home
    void showLobbyForTest() { showScreen(Screen::Lobby); }

    ServerRoomClient& room() { return m_room; }
    ServerAccount& account() { return m_account; }
    const QString& status() const { return m_status; }
    const QStringList& chatLines() const { return m_chat; } // the newest three messages of the room
    bool watching() const;                                  // this seat is a spectator's
    int followedId() const { return m_followId; }           // the driver a spectator's view rides with (-1: none)
    const ServerRaceResult& lastResult() const { return m_result; }
    const QVector<LeaderboardRow>& board() const { return m_board; }
    int lastPayout() const { return m_payout; }
    int boardTrack() const { return m_boardTrack; }
    int ratingBefore() const { return m_ratingBefore; }
    int ratingAfter() const { return m_ratingAfter; }
    // Fixes the server endpoint for the next calls (also what the screens' text field shows).
    void setServer(const QString& hostPort);
    QString server() const { return m_server; }

    // Pure helpers, exposed for tests.
    static QString countdownText(qint64 msToGreen); // "3", "2", "1", "GO" (for a moment) or ""
    static QString roomRow(const ServerRoomInfo& r);
    static QString lapText(qint64 ms); // "1:02.345"

private slots:
    void onCountdown(const ServerCountdown& c);
    void onResult(const ServerRaceResult& r);
    void onRoomsFetched(const QVector<ServerRoomInfo>& rooms);
    void onBoardFetched(const QVector<LeaderboardRow>& rows, int total, bool bestLaps);
    void onKicked(const QString& reason);
    void rebuildSoon();

private:
    std::unique_ptr<UiScreen> buildBrowser();
    std::unique_ptr<UiScreen> buildLobby();
    std::unique_ptr<UiScreen> buildBoard();
    void showScreen(Screen s);
    void rebuild();
    void leaveSoon();
    void beginRace(const ServerCountdown& c);
    void endRace();
    void setStatus(const QString& s);
    void sendTelemetryNow();
    void feedRemoteCars(qint64 nowLocalMs);
    void joinListedRoom(bool spectator);
    void followNextDriver(int step);
    void claimPayout();
    void submitBestLap();
    void showBoard(int track); // -1: the rating ladder; 0 to 3: best laps on that track
    void fetchMyRating();
    void adoptServerProfile();
    int myRatingFrom(const QVector<LeaderboardRow>& rows) const;
    QString m_rosterRowText(int row) const;

    GameWindow& m_w;
    ServerRoomClient m_room;
    ServerAccount m_account;
    Screen m_screen = Screen::None;
    Phase m_phase = Phase::Menus;
    int m_focusKeep = -1;
    bool m_rebuildQueued = false;

    // Form state kept across rebuilds
    QString m_server, m_user, m_pass, m_roomPass, m_status;
    QVector<ServerRoomInfo> m_rooms;
    int m_roomSel = 0, m_rosterSel = 0;
    QVector<LeaderboardRow> m_board;
    int m_boardTotal = 0;
    int m_boardTrack = -1; // which board is on screen (see showBoard)
    QStringList m_chat;
    QString m_chatDraft; // survives the rebuilds that roster and chat changes cause

    // Race state
    ServerCountdown m_countdown;
    bool m_greenSent = false, m_finishSent = false;
    int m_followId = -1;
    bool m_followJump = true;
    qint64 m_lastTelemMs = 0;
    QHash<int, PeerTelemetry> m_peers;
    QHash<int, bool> m_peerConnected;
    ServerRaceResult m_result;
    int m_payout = 0, m_ratingBefore = 0, m_ratingAfter = 0;
    bool m_claimDone = false;
    int m_myPosition = 0;
    // What the engine looked like before the race, so leaving restores it
    struct Saved {
        bool valid = false;
        int mode = 0;
        int laps = 1;
        int car = 0; // a spectator's view borrows the watched driver's car
        QString carName;
        bool chase = true;
    } m_saved;
};

#endif // RANKEDONLINE_H
