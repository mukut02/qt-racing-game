#include "RankedOnline.h"
#include "GameWindow.h"
#include "NetworkManager.h"
#include "Tuning.h"

#include <QFont>
#include <QRandomGenerator>
#include <QSettings>
#include <QTimer>

// See RankedOnline.h. The screens use the UI kit; the race flow drives the normal engine, with the start held by the
// server's clock and the other cars fed from the room's telemetry.

namespace {
const char* kTrackNames[] = {"Pacific Coast", "Alpine Summit", "Neo Metropolis", "Red Rock Canyon"};
constexpr int kTelemetryIntervalMs = 50; // 20 Hz
constexpr int kSeatCars = 4;

QString trackName(int theme) { return QString::fromLatin1(kTrackNames[qBound(0, theme, 3)]); }
} // namespace

RankedOnline::RankedOnline(GameWindow& window) : QObject(&window), m_w(window), m_room(this), m_account(this) {
    const QSettings s;
    setServer(s.value("net/rankedServer", s.value("net/relayServer", "127.0.0.1:7779")).toString());
    connect(&m_room, &ServerRoomClient::rosterChanged, this, &RankedOnline::rebuildSoon);
    connect(&m_room, &ServerRoomClient::readyCheckStarted, this, &RankedOnline::rebuildSoon);
    connect(&m_room, &ServerRoomClient::hostChanged, this, &RankedOnline::rebuildSoon);
    connect(&m_room, &ServerRoomClient::stateChanged, this, &RankedOnline::rebuildSoon);
    connect(&m_room, &ServerRoomClient::countdown, this, &RankedOnline::onCountdown);
    connect(&m_room, &ServerRoomClient::raceResult, this, &RankedOnline::onResult);
    connect(&m_room, &ServerRoomClient::kicked, this, &RankedOnline::onKicked);
    connect(&m_room, &ServerRoomClient::authFailed, this, [this](const QString& reason, const QString&) {
        setStatus(reason);
        showScreen(Screen::Browser);
    });
    connect(&m_room, &ServerRoomClient::reconnecting, this, [this](int left) { setStatus(QStringLiteral("CONNECTION LOST: RECONNECTING (%1 s)").arg(left)); });
    connect(&m_room, &ServerRoomClient::reconnected, this, [this] { setStatus(QStringLiteral("RECONNECTED")); });
    connect(&m_room, &ServerRoomClient::reconnectFailed, this, [this] {
        setStatus(QStringLiteral("THE SERVER RELEASED YOUR SEAT"));
        if (m_phase != Phase::Menus) endRace();
        showScreen(Screen::Browser);
    });
    connect(&m_room, &ServerRoomClient::notice, this, [this](const QString& t) { setStatus(t.toUpper()); });
    connect(&m_room, &ServerRoomClient::raceRefused, this, [this](const QString& reason, qint64) {
        setStatus(reason == QLatin1String("not_everyone_ready") ? QStringLiteral("NOT EVERYONE IS READY YET") : QStringLiteral("RACE REFUSED: %1").arg(reason.toUpper()));
    });
    connect(&m_room, &ServerRoomClient::chatReceived, this, [this](int, const QString& who, const QString& text) {
        m_chat.append(who + QStringLiteral(": ") + text); // shown as plain text: the UI kit never interprets markup
        while (m_chat.size() > 3) m_chat.removeFirst();
        rebuildSoon();
    });
    connect(&m_room, &ServerRoomClient::peerTelemetry, this, [this](const PeerTelemetry& t) { m_peers[t.id] = t; });
    connect(&m_room, &ServerRoomClient::peerState, this, [this](int id, bool connected, int) { m_peerConnected[id] = connected; });
    connect(&m_account, &ServerAccount::roomsFetched, this, &RankedOnline::onRoomsFetched);
    connect(&m_account, &ServerAccount::roomsFailed, this, [this](const QString& r) { setStatus(r.toUpper()); });
    connect(&m_account, &ServerAccount::leaderboardFetched, this, &RankedOnline::onBoardFetched);
    connect(&m_account, &ServerAccount::leaderboardFailed, this, [this](const QString& r) { setStatus(r.toUpper()); });
    connect(&m_account, &ServerAccount::signedInOk, this, [this](const QString& name) {
        m_room.setAccountToken(m_account.token());
        adoptServerProfile(); // one store: once signed in, the server's coins and unlocks are the player's
        setStatus(QStringLiteral("SIGNED IN AS %1: RACES HERE ARE RATED").arg(name.toUpper()));
        m_account.fetchRooms();
        rebuildSoon();
    });
    connect(&m_account, &ServerAccount::signInFailed, this, [this](const QString& r) { setStatus(r.toUpper()); });
    connect(&m_account, &ServerAccount::claimed, this, [this](int gained, int total, const QString&) {
        m_payout = gained;
        m_claimDone = true;
        Q_UNUSED(gained);
        Q_UNUSED(total);
        adoptServerProfile(); // the local coins become the server's, not the local coins plus the prize
        fetchMyRating();
    });
    connect(&m_account, &ServerAccount::claimFailed, this, [this](const QString& r) {
        setStatus(r.toUpper());
        m_claimDone = true;
    });
}

// Signed in, the server's account is the one store for coins and unlocked cars and engines: the local profile takes its
// values (a car or engine owned on either side stays owned here, and the server clamps what it accepts back). Garage
// upgrades and liveries follow once that branch is merged with this one.
void RankedOnline::adoptServerProfile() {
    if (!m_account.signedIn()) return;
    PlayerProfile& prof = m_w.m_engine.getProfileMutable();
    prof.coins = m_account.serverCoins();
    prof.ownedCars |= m_account.serverOwnedCars();
    prof.ownedEngines |= m_account.serverOwnedEngines();
    prof.save();
    m_w.update();
}

void RankedOnline::setServer(const QString& hostPort) {
    m_server = hostPort.trimmed();
    m_room.setEndpoint(m_server);
    m_account.setEndpoint(m_server);
    QSettings().setValue("net/rankedServer", m_server);
}

void RankedOnline::setStatus(const QString& s) {
    m_status = s;
    rebuildSoon();
    m_w.update();
}

QString RankedOnline::countdownText(qint64 msToGreen) {
    if (msToGreen > 2000) return QStringLiteral("3");
    if (msToGreen > 1000) return QStringLiteral("2");
    if (msToGreen > 0) return QStringLiteral("1");
    if (msToGreen > -900) return QStringLiteral("GO");
    return QString();
}

QString RankedOnline::roomRow(const ServerRoomInfo& r) {
    QString flag;
    if (r.locked) flag = QStringLiteral("  RACING");
    else if (r.protectedRoom) flag = QStringLiteral("  PASSWORD");
    const QString ping = r.pingMs >= 0 ? QStringLiteral("%1 ms").arg(r.pingMs) : QStringLiteral("-- ms");
    return QStringLiteral("%1  %2/%3  %4  %5%6").arg(r.name.left(14)).arg(r.players).arg(r.max).arg(trackName(r.track).left(10), ping, flag);
}

// ---- screens -------------------------------------------------------------------------------------------------------
void RankedOnline::open() {
    m_w.m_homeOpen = true;
    m_screen = Screen::Browser;
    rebuild();
    m_account.fetchRooms();
}

// Screens are replaced after the key or click that asked for it has finished: a button may not destroy the screen it
// is running in.
void RankedOnline::showScreen(Screen s) {
    m_screen = s;
    rebuildSoon();
}

void RankedOnline::leaveSoon() {
    QTimer::singleShot(0, this, [this] { leave(); });
}

void RankedOnline::rebuildSoon() {
    if (m_rebuildQueued || m_screen == Screen::None) return;
    m_rebuildQueued = true;
    QTimer::singleShot(0, this, [this] {
        m_rebuildQueued = false;
        rebuild();
    });
}

void RankedOnline::rebuild() {
    if (m_screen == Screen::None || m_phase != Phase::Menus) return;
    UiStack& stack = m_w.m_ui;
    const int focus = stack.top() ? stack.top()->focusIndex() : -1;
    const bool ours = stack.top() && stack.top()->title.startsWith(QLatin1String("RANKED"));
    // A message or a roster change rebuilds the screen: whoever is typing keeps typing.
    const auto* typing = ours ? dynamic_cast<UiTextField*>(stack.top()->focused()) : nullptr;
    const QString typingIn = typing && typing->editing ? typing->label : QString();
    std::unique_ptr<UiScreen> next;
    if (m_screen == Screen::Browser) next = buildBrowser();
    else if (m_screen == Screen::Lobby) next = buildLobby();
    else next = buildBoard();
    if (ours) stack.pop();
    UiScreen* pushed = stack.push(std::move(next));
    if (ours && focus >= 0 && focus < pushed->count() && pushed->widget(focus)->focusable()) pushed->setFocus(focus);
    if (!typingIn.isEmpty()) {
        for (int i = 0; i < pushed->count(); ++i) {
            auto* field = dynamic_cast<UiTextField*>(pushed->widget(i));
            if (field && field->label == typingIn) {
                pushed->setFocus(i);
                field->editing = true;
            }
        }
    }
    m_w.update();
}

std::unique_ptr<UiScreen> RankedOnline::buildBrowser() {
    auto s = std::make_unique<UiScreen>();
    s->title = "RANKED ONLINE";
    s->onBack = [this] { leaveSoon(); };
    const int w = m_w.width();
    const int lx = qMax(24, w / 2 - 620), lw = 440, rx = lx + lw + 30, rw = qMin(760, w - rx - 24);

    auto* server = s->add<UiTextField>(QStringLiteral("SERVER  (host:port)"), m_server, 64);
    server->rect = QRect(lx, 130, lw, 44);
    server->onChange = [this](const QString& v) { m_server = v; };
    server->onSubmit = [this] { setServer(m_server); m_account.fetchRooms(); };

    if (m_user.isEmpty()) m_user = m_w.m_engine.getProfile().isGuest() ? QString() : m_w.m_engine.getProfile().username;
    auto* user = s->add<UiTextField>(QStringLiteral("ACCOUNT NAME"), m_user, 20);
    user->rect = QRect(lx, 192, lw, 44);
    user->onChange = [this](const QString& v) { m_user = v; };
    auto* pass = s->add<UiTextField>(QStringLiteral("PASSWORD"), m_pass, 128, true);
    pass->rect = QRect(lx, 254, lw, 44);
    pass->onChange = [this](const QString& v) { m_pass = v; };

    const int half = (lw - 10) / 2;
    auto* signIn = s->add<UiButton>(m_account.signedIn() ? QStringLiteral("SIGNED IN: %1").arg(m_account.username().toUpper()) : QStringLiteral("SIGN IN"),
                                    [this] {
                                        setServer(m_server);
                                        setStatus(QStringLiteral("SIGNING IN..."));
                                        m_account.signIn(m_user, m_pass);
                                    });
    signIn->rect = QRect(lx, 312, half, 40);
    auto* create = s->add<UiButton>(QStringLiteral("CREATE ACCOUNT"), [this] {
        setServer(m_server);
        setStatus(QStringLiteral("CREATING ACCOUNT..."));
        m_account.registerAccount(m_user, m_pass);
    });
    create->rect = QRect(lx + half + 10, 312, half, 40);

    auto* roomPass = s->add<UiTextField>(QStringLiteral("ROOM PASSWORD (if the room has one)"), m_roomPass, 28, true);
    roomPass->rect = QRect(lx, 372, lw, 44);
    roomPass->onChange = [this](const QString& v) { m_roomPass = v; };

    auto* host = s->add<UiButton>(QStringLiteral("HOST A ROOM"), [this] {
        setServer(m_server);
        const QString name = m_account.signedIn() ? m_account.username() : m_w.m_engine.getProfile().username;
        const QString id = QStringLiteral("R%1").arg(QRandomGenerator::global()->bounded(10000, 99999));
        m_room.setAccountToken(m_account.token());
        m_room.hostRoom(id, m_roomPass, name.isEmpty() ? QStringLiteral("Driver") : name, m_w.m_engine.getPlayer().selectedCar,
                        int(m_w.m_engine.getCurrentTheme()), int(m_w.m_engine.getTimeOfDay()), name + QStringLiteral("'s race"));
        setStatus(QStringLiteral("OPENING ROOM %1...").arg(id));
        showScreen(Screen::Lobby);
    });
    host->rect = QRect(lx, 434, half, 40);
    auto* board = s->add<UiButton>(QStringLiteral("LEADERBOARD"), [this] {
        setServer(m_server);
        showBoard(-1);
    });
    board->rect = QRect(lx + half + 10, 434, half, 40);
    auto* back = s->add<UiButton>(QStringLiteral("BACK"), [this] { leaveSoon(); });
    back->rect = QRect(lx, 492, lw, 40);

    // The room list: one row per room with its players, track, ping and lock. Left and Right choose, Enter joins.
    QStringList rows;
    for (const ServerRoomInfo& r : m_rooms) rows << roomRow(r);
    const int rowH = 38;
    auto* list = s->add<UiList>(rows.isEmpty() ? QStringList{QStringLiteral("NO ROOMS YET: HOST ONE")} : rows, qBound(0, m_roomSel, qMax(0, int(rows.size()) - 1)));
    list->rect = QRect(rx, 130, rw, rowH * qMax(1, int(list->items.size())));
    list->onSelect = [this](int i) { m_roomSel = i; };
    list->onActivate = [this] { joinListedRoom(false); };
    auto* watch = s->add<UiButton>(QStringLiteral("WATCH SELECTED ROOM"), [this] { joinListedRoom(true); });
    watch->rect = QRect(rx + 230, 130 + rowH * qMax(1, int(list->items.size())) + 12, 240, 38);
    auto* refresh = s->add<UiButton>(QStringLiteral("REFRESH LIST"), [this] {
        setServer(m_server);
        m_account.fetchRooms();
        setStatus(QStringLiteral("REFRESHING..."));
    });
    refresh->rect = QRect(rx, 130 + rowH * qMax(1, int(list->items.size())) + 12, 220, 38);

    auto* statusLine = s->add<UiCustom>(false, [this](QPainter& p, const QRect& r, bool) {
        p.save();
        p.setFont(QFont("Arial", 10, QFont::Bold));
        p.setPen(m_account.signedIn() ? QColor(80, 240, 150) : QColor(255, 215, 80));
        const QString line = m_status.isEmpty() ? (m_account.signedIn() ? QStringLiteral("SIGNED IN: RACES HERE ARE RATED") : QStringLiteral("NOT SIGNED IN: YOU CAN RACE, BUT IT WILL NOT BE RATED")) : m_status;
        p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, line);
        p.restore();
    });
    statusLine->rect = QRect(lx, 556, w - lx * 2, 26);
    return s;
}

void RankedOnline::joinListedRoom(bool spectator) {
    if (m_rooms.isEmpty()) return;
    const ServerRoomInfo& r = m_rooms[qBound(0, m_roomSel, int(m_rooms.size()) - 1)];
    if (r.locked && !spectator) {
        setStatus(QStringLiteral("THAT RACE IS RUNNING: WAIT FOR IT TO END"));
        return;
    }
    setServer(m_server);
    m_room.setAccountToken(m_account.token());
    const QString name = m_account.signedIn() ? m_account.username() : m_w.m_engine.getProfile().username;
    m_room.joinRoom(r.roomId, m_roomPass, name.isEmpty() ? QStringLiteral("Driver") : name, m_w.m_engine.getPlayer().selectedCar, spectator);
    setStatus(spectator ? QStringLiteral("JOINING %1 TO WATCH (FROM THE NEXT START)...").arg(r.roomId) : QStringLiteral("JOINING %1...").arg(r.roomId));
    showScreen(Screen::Lobby);
}

bool RankedOnline::watching() const {
    for (const ServerRosterEntry& e : m_room.roster())
        if (e.id == m_room.myId()) return e.role == QLatin1String("spectator");
    return false;
}

void RankedOnline::followNextDriver(int step) {
    QVector<int> ids;
    for (const ServerRosterEntry& e : m_room.roster())
        if (e.role != QLatin1String("spectator")) ids << e.id;
    if (ids.isEmpty()) {
        m_followId = -1;
        return;
    }
    const int at = qMax(0, int(ids.indexOf(m_followId)));
    m_followId = ids[((at + step) % ids.size() + ids.size()) % ids.size()];
    m_followJump = true;
}

std::unique_ptr<UiScreen> RankedOnline::buildLobby() {
    auto s = std::make_unique<UiScreen>();
    s->title = "RANKED ROOM";
    s->onBack = [this] {
        m_room.leaveRoom();
        showScreen(Screen::Browser);
        m_account.fetchRooms();
    };
    const int w = m_w.width();
    const int lx = qMax(24, w / 2 - 560), lw = qMin(1120, w - 48);

    auto* head = s->add<UiCustom>(false, [this](QPainter& p, const QRect& r, bool) {
        p.save();
        p.setFont(QFont("Arial", 12, QFont::Bold));
        p.setPen(QColor(0, 235, 255));
        QString text = QStringLiteral("ROOM %1   •   %2   •   %3").arg(m_room.roomId(), trackName(m_room.theme()), m_room.mode().toUpper());
        if (m_room.isHost()) text += QStringLiteral("   •   YOU ARE THE HOST");
        p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, text);
        p.restore();
    });
    head->rect = QRect(lx, 120, lw, 30);

    QStringList rows;
    const auto& roster = m_room.roster();
    for (int i = 0; i < roster.size(); ++i) rows << m_rosterRowText(i);
    if (rows.isEmpty()) rows << (m_room.state() == ServerRoomClient::State::Connecting ? QStringLiteral("CONNECTING...") : QStringLiteral("NOBODY HERE"));
    m_rosterSel = qBound(0, m_rosterSel, int(rows.size()) - 1);
    const int rowH = 36;
    auto* list = s->add<UiList>(rows, m_rosterSel);
    list->rect = QRect(lx, 158, lw, rowH * rows.size());
    list->onSelect = [this](int i) { m_rosterSel = i; };
    list->paintRow = [this](QPainter& p, const QRect& r, int row, bool sel, bool focused) {
        const auto& ros = m_room.roster();
        const bool ghost = row < ros.size() && !ros[row].connected;
        const bool ready = row < ros.size() && ros[row].ready;
        p.setBrush(sel ? QColor(0, 200, 235, focused ? 70 : 35) : QColor(20, 28, 42, 200));
        p.setPen(QPen(sel && focused ? QColor(0, 235, 255) : QColor(70, 86, 110), sel ? 1.8 : 1.0));
        p.drawRoundedRect(r, 6, 6);
        p.setFont(QFont("Arial", 11, QFont::Bold));
        p.setPen(ghost ? QColor(255, 170, 60) : (ready ? QColor(80, 240, 150) : Qt::white));
        p.drawText(r.adjusted(12, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, m_rosterRowText(row));
    };

    const int by = 158 + rowH * rows.size() + 16;
    int x = lx;
    const int bw = 210, gap = 10;
    const bool amReady = [&] {
        for (const ServerRosterEntry& e : roster)
            if (e.id == m_room.myId()) return e.ready;
        return false;
    }();
    auto addBtn = [&](const QString& text, std::function<void()> fn) {
        auto* b = s->add<UiButton>(text, std::move(fn));
        b->rect = QRect(x, by, bw, 40);
        x += bw + gap;
        return b;
    };
    if (!watching()) {
        addBtn(amReady ? QStringLiteral("NOT READY") : QStringLiteral("READY"), [this, amReady] { m_room.setReady(!amReady); rebuildSoon(); });
    }
    if (m_room.isHost()) {
        addBtn(QStringLiteral("READY CHECK (30 s)"), [this] { m_room.startReadyCheck(30); });
        addBtn(QStringLiteral("START NOW"), [this] { m_room.startRace(); });
        addBtn(QStringLiteral("KICK"), [this] {
            if (m_rosterSel < m_room.roster().size() && m_room.roster()[m_rosterSel].id != m_room.myId()) m_room.kick(m_room.roster()[m_rosterSel].id);
        });
        addBtn(QStringLiteral("BAN ACCOUNT"), [this] {
            if (m_rosterSel < m_room.roster().size() && m_room.roster()[m_rosterSel].id != m_room.myId()) m_room.ban(m_room.roster()[m_rosterSel].id);
        });
    }
    addBtn(QStringLiteral("LEAVE ROOM"), [this] {
        m_room.leaveRoom();
        showScreen(Screen::Browser);
        m_account.fetchRooms();
    });

    auto* say = s->add<UiTextField>(QStringLiteral("CHAT  (Enter sends)"), m_chatDraft, kChatMaxChars);
    say->rect = QRect(lx, by + 50, qMin(lw, 640), 44);
    say->onChange = [this](const QString& v) { m_chatDraft = v; };
    say->onSubmit = [this] {
        if (!m_chatDraft.trimmed().isEmpty()) m_room.sendChat(m_chatDraft.trimmed());
        m_chatDraft.clear();
        rebuildSoon();
    };

    auto* info = s->add<UiCustom>(false, [this](QPainter& p, const QRect& r, bool) {
        p.save();
        p.setFont(QFont("Arial", 10, QFont::Bold));
        QStringList lines;
        if (m_room.readyCheckActive()) {
            const qint64 left = (m_room.readyDeadlineMs() - m_room.serverNowMs()) / 1000;
            lines << QStringLiteral("READY CHECK: %1 s LEFT. THE RACE STARTS WHEN EVERYONE IS READY.").arg(qMax<qint64>(0, left));
        }
        if (!m_status.isEmpty()) lines << m_status;
        if (watching()) lines << QStringLiteral("YOU ARE WATCHING: THE VIEW OPENS WHEN THE HOST STARTS A RACE");
        else lines << (m_account.signedIn() ? QStringLiteral("THIS RACE IS RATED: THE SERVER DECIDES THE ORDER AND PAYS THE PRIZE") : QStringLiteral("NOT SIGNED IN: THIS RACE WILL NOT BE RATED"));
        for (const QString& c : m_chat) lines << c;
        p.setPen(QColor(255, 215, 80));
        // The page shrinks every row to fit the window; the chat lines may run below this last row.
        p.drawText(r, Qt::AlignLeft | Qt::AlignTop | Qt::TextDontClip, lines.join(QLatin1Char('\n')));
        p.restore();
    });
    info->rect = QRect(lx, by + 106, lw, 150);
    return s;
}

QString RankedOnline::m_rosterRowText(int row) const {
    const auto& ros = m_room.roster();
    if (row < 0 || row >= ros.size()) return m_room.state() == ServerRoomClient::State::Connecting ? QStringLiteral("CONNECTING...") : QStringLiteral("NOBODY HERE");
    const ServerRosterEntry& e = ros[row];
    QString state = e.role == QLatin1String("spectator") ? QStringLiteral("SPECTATING") : (e.ready ? QStringLiteral("READY") : QStringLiteral("NOT READY"));
    if (!e.connected) state = QStringLiteral("RECONNECTING...");
    QString mark;
    if (e.id == m_room.myId()) mark += QStringLiteral(" (YOU)");
    if (e.id == m_room.hostId()) mark += QStringLiteral(" [HOST]");
    return QStringLiteral("P%1   %2   %3").arg(e.id + 1).arg(e.name.left(20) + mark, -34).arg(state);
}

QString RankedOnline::lapText(qint64 ms) {
    return QStringLiteral("%1:%2").arg(ms / 60000).arg((ms % 60000) / 1000.0, 6, 'f', 3, QLatin1Char('0'));
}

void RankedOnline::showBoard(int track) {
    m_boardTrack = track;
    m_board.clear(); // the other board's rows must not show under this heading
    m_boardTotal = 0;
    m_account.fetchLeaderboard(QStringLiteral("classic"), track);
    showScreen(Screen::Board);
}

std::unique_ptr<UiScreen> RankedOnline::buildBoard() {
    auto s = std::make_unique<UiScreen>();
    s->title = "RANKED LEADERBOARD";
    s->onBack = [this] { showScreen(Screen::Browser); };
    const bool laps = m_boardTrack >= 0;
    QStringList rows;
    for (const LeaderboardRow& r : m_board) {
        rows << (laps ? QStringLiteral("#%1   %2   %3").arg(r.rank, -3).arg(r.username.left(20), -22).arg(lapText(r.lapMs))
                      : QStringLiteral("#%1   %2   %3   ±%4   %5 RACES").arg(r.rank, -3).arg(r.username.left(20), -22).arg(r.rating, 5).arg(r.rd).arg(r.races));
    }
    if (rows.isEmpty()) rows << (laps ? QStringLiteral("NO LAPS ON %1 YET").arg(trackName(m_boardTrack).toUpper()) : QStringLiteral("NO RATED RACES YET"));
    // One button steps through the boards: ratings, then the best laps of each track.
    const int next = m_boardTrack >= 3 ? -1 : m_boardTrack + 1;
    const QString current = laps ? QStringLiteral("BEST LAPS: %1").arg(trackName(m_boardTrack).toUpper()) : QStringLiteral("RATINGS");
    s->add<UiButton>(current + QStringLiteral("  (NEXT BOARD)"), [this, next] { showBoard(next); });
    s->add<UiButton>(QStringLiteral("BACK"), [this] { showScreen(Screen::Browser); });
    const int shown = qMin(10, int(rows.size())); // what fits under the two buttons
    s->add<UiList>(rows.mid(0, shown), 0);
    return s;
}

void RankedOnline::onRoomsFetched(const QVector<ServerRoomInfo>& rooms) {
    m_rooms = rooms;
    if (m_status.startsWith(QLatin1String("REFRESHING"))) m_status.clear();
    rebuildSoon();
}

void RankedOnline::onBoardFetched(const QVector<LeaderboardRow>& rows, int total, bool) {
    m_board = rows;
    m_boardTotal = total;
    if (m_phase == Phase::Result) {
        m_ratingAfter = myRatingFrom(rows);
        m_w.update();
        return;
    }
    rebuildSoon();
}

void RankedOnline::onKicked(const QString& reason) {
    setStatus(reason == QLatin1String("banned") ? QStringLiteral("YOU WERE BANNED FROM THAT ROOM") : QStringLiteral("YOU WERE KICKED FROM THE ROOM"));
    if (m_phase != Phase::Menus) endRace();
    showScreen(Screen::Browser);
}

// ---- the race ------------------------------------------------------------------------------------------------------
void RankedOnline::onCountdown(const ServerCountdown& c) {
    beginRace(c);
}

void RankedOnline::beginRace(const ServerCountdown& c) {
    GameEngine& e = m_w.m_engine;
    m_countdown = c;
    m_greenSent = m_finishSent = false;
    m_claimDone = false;
    m_payout = 0;
    m_ratingBefore = m_ratingAfter = 0;
    m_myPosition = 0;
    m_lastTelemMs = 0;
    m_peers.clear();
    m_peerConnected.clear();
    if (!m_saved.valid) {
        m_saved.valid = true;
        m_saved.mode = int(e.raceMode());
        m_saved.laps = e.laps();
        m_saved.car = e.getPlayer().selectedCar;
        m_saved.carName = e.getPlayer().carModelName;
        m_saved.chase = e.isThirdPersonView();
    }
    m_w.m_ui = UiStack();
    m_w.m_homeOpen = false;
    m_w.m_showMainMenu = false;
    m_w.m_menuOpacity = 0.0;
    m_w.m_isTransitioningToRace = false;
    m_w.endFlyby();

    e.clearAllRemotePlayers();
    e.setTrackTheme(static_cast<TrackTheme>(c.theme));
    e.setTimeOfDay(static_cast<TimeOfDay>(c.timeOfDay));
    e.setLaps(1); // the server judges a one-lap race
    e.setRaceMode(RaceMode::Classic);
    e.setSeed(c.seed); // the server's seed
    e.beginHeldStart(); // the server's clock gives the green
    e.removeRivals(); // a ranked race is people only
    qreal gx = 0, gz = 0;
    NetworkManager::getGridSlotPosition(m_room.myId(), gx, gz);
    PlayerCar& p = e.getPlayerMutable();
    p.x = gx;
    p.worldZ = qMax(0.0, gz);
    e.setSpectating(watching());
    if (watching()) {
        e.setThirdPersonView(true); // the chase view shows the driver being watched; C switches to their cockpit
        m_followId = -1;
        followNextDriver(0);
    }
    m_phase = Phase::Countdown;
    m_screen = Screen::Lobby;
    m_w.update();
}

void RankedOnline::endRace() {
    GameEngine& e = m_w.m_engine;
    e.clearAllRemotePlayers();
    if (e.heldStart()) e.resetPlayer(); // left during the countdown: nobody else will give this car a green
    if (e.spectating()) {
        e.setSpectating(false);
        e.getPlayerMutable().selectedCar = m_saved.car;
        e.getPlayerMutable().carModelName = m_saved.carName;
        e.setThirdPersonView(m_saved.chase);
        e.resetPlayer();
    }
    if (m_saved.valid) {
        e.setRaceMode(static_cast<RaceMode>(m_saved.mode));
        e.setLaps(m_saved.laps);
        m_saved.valid = false;
    }
    m_phase = Phase::Menus;
}

void RankedOnline::feedRemoteCars(qint64 nowLocalMs) {
    GameEngine& e = m_w.m_engine;
    if (e.spectating()) {
        bool stillThere = false;
        for (const ServerRosterEntry& r : m_room.roster()) stillThere = stillThere || (r.id == m_followId && r.role != QLatin1String("spectator"));
        if (!stillThere) followNextDriver(0); // they left: ride with someone else
    }
    NPCCar followed;
    int followedCar = 0, ahead = 0, racers = 0;
    bool haveFollowed = false;
    QVector<NPCCar> cars;
    for (const ServerRosterEntry& r : m_room.roster()) {
        if (r.id == m_room.myId() || r.role == QLatin1String("spectator")) continue;
        NPCCar car;
        const auto it = m_peers.constFind(r.id);
        qreal z = 0, x = 0, speed = 0;
        bool finished = false;
        qreal ft = 0;
        int carIdx = r.car;
        if (it != m_peers.constEnd()) {
            const qreal ageS = qMin<qint64>(250, nowLocalMs - it->receivedMs) / 1000.0; // extrapolate at most 250 ms
            const qreal unitsPerSec = (it->speed / 3.6) * tuning::kWorldUnitsPerMps;
            z = it->z + (it->finished ? 0.0 : unitsPerSec * ageS);
            x = it->x;
            speed = it->speed;
            finished = it->finished;
            ft = it->finishTime;
            carIdx = it->car;
        } else {
            NetworkManager::getGridSlotPosition(r.id, x, z);
            z = qMax(0.0, z);
        }
        car.worldZ = z;
        car.x = car.targetX = x;
        car.speed = speed;
        car.type = kCars[qBound(0, carIdx, kCarCount - 1)].sprite;
        car.racerName = r.name; // the standings add the [P number] themselves
        car.hasFinished = finished;
        car.finishTime = ft;
        car.hazardLights = !r.connected; // a car whose driver dropped sits there with its hazards on
        ++racers;
        if (e.spectating() && r.id == m_followId) { // this car is the camera: it is not drawn a second time
            followed = car;
            followed.racerName = QStringLiteral("[P%1] %2").arg(r.id + 1).arg(r.name);
            followedCar = qBound(0, carIdx, kCarCount - 1);
            haveFollowed = true;
            e.removeRemotePlayer(r.id);
            continue;
        }
        cars << car;
        e.setRemotePlayerCar(r.id, car);
    }
    if (!haveFollowed) return;
    for (const NPCCar& other : cars) { // ahead: finished sooner, or further down the road
        const bool finishedSooner = other.hasFinished && (!followed.hasFinished || other.finishTime < followed.finishTime);
        if (finishedSooner || (!followed.hasFinished && !other.hasFinished && other.worldZ > followed.worldZ)) ++ahead;
    }
    e.getPlayerMutable().selectedCar = followedCar;
    e.getPlayerMutable().carModelName = QString::fromLatin1(kCars[followedCar].name);
    e.followDriver(followed, ahead + 1, racers, m_followJump);
    m_followJump = false;
}

void RankedOnline::sendTelemetryNow() {
    const PlayerCar& p = m_w.m_engine.getPlayer();
    m_room.sendTelemetry(qMax(0.0, p.worldZ), p.x, p.speed, p.selectedCar, p.raceFinished, p.raceFinished ? p.finishTime : 0.0);
}

void RankedOnline::update(qreal) {
    if (m_phase == Phase::Menus) return;
    GameEngine& e = m_w.m_engine;
    const qint64 serverNow = m_room.serverNowMs();
    PlayerCar& p = e.getPlayerMutable();
    if (m_phase == Phase::Countdown && serverNow >= m_countdown.startAtMs) { // the server's green light
        p.startActive = false;
        p.raceGo = true;
        p.startLights = 0;
        m_greenSent = true;
        m_phase = Phase::Racing;
    }
    const qint64 nowLocal = m_room.localMs();
    if (!e.spectating() && nowLocal - m_lastTelemMs >= kTelemetryIntervalMs) {
        m_lastTelemMs = nowLocal;
        if (m_phase == Phase::Racing || m_phase == Phase::Result || p.raceFinished) sendTelemetryNow();
        else m_room.sendTelemetry(0, p.x, 0, p.selectedCar, false, 0); // on the grid
    }
    feedRemoteCars(nowLocal);
}

void RankedOnline::onResult(const ServerRaceResult& r) {
    m_result = r;
    m_myPosition = r.positionOf(m_room.myId());
    m_phase = Phase::Result;
    // The server's order replaces the local projection on the finish board.
    claimPayout();
    submitBestLap();
    m_w.update();
}

void RankedOnline::claimPayout() {
    if (!m_account.signedIn() || m_result.raceId.isEmpty() || m_w.m_engine.spectating()) {
        m_claimDone = true;
        return;
    }
    m_ratingBefore = myRatingFrom(m_board); // what the last board said (0 when it was never fetched)
    m_account.claimRace(m_result.raceId, m_myPosition);
}

// A ranked race is one lap, so a finisher's server time is a lap for the track's board.
void RankedOnline::submitBestLap() {
    if (!m_account.signedIn()) return;
    for (const ServerResultRow& row : m_result.rows) {
        if (row.id == m_room.myId() && row.finished()) {
            m_account.submitBestLap(m_result.mode, m_result.track, m_w.m_engine.getPlayer().selectedCar, row.timeMs);
            return;
        }
    }
}

void RankedOnline::fetchMyRating() {
    m_account.fetchLeaderboard(QStringLiteral("classic"), -1, 1, 100);
}

int RankedOnline::myRatingFrom(const QVector<LeaderboardRow>& rows) const {
    for (const LeaderboardRow& r : rows)
        if (r.username.compare(m_account.username(), Qt::CaseInsensitive) == 0) return r.rating;
    return 0;
}

bool RankedOnline::handleKey(int key) {
    if (m_phase == Phase::Menus) return false;
    if (m_phase == Phase::Result) {
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) { // back to the room for another race
            endRace();
            m_w.m_showMainMenu = true;
            m_w.m_menuOpacity = 1.0;
            m_w.m_engine.resetPlayer();
            m_w.m_homeOpen = true;
            showScreen(Screen::Lobby);
            return true;
        }
        if (key == Qt::Key_Escape) {
            leave();
            return true;
        }
        return true;
    }
    if (key == Qt::Key_Escape) { // leaving mid-race is a DNF for this player
        leave();
        return true;
    }
    if (m_w.m_engine.spectating() && (key == Qt::Key_Left || key == Qt::Key_Right)) {
        followNextDriver(key == Qt::Key_Right ? 1 : -1);
        return true;
    }
    return false; // driving keys go to the car
}

void RankedOnline::leave() {
    m_room.leaveRoom();
    if (m_phase != Phase::Menus) endRace();
    m_screen = Screen::None;
    m_w.m_engine.resetPlayer();
    m_w.m_showMainMenu = true;
    m_w.m_menuOpacity = 1.0;
    m_w.openHome();
    m_w.update();
}

void RankedOnline::paintOverlay(QPainter& p, const QRect& r) const {
    if (m_phase == Phase::Menus) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (m_phase == Phase::Countdown || (m_phase == Phase::Racing && m_room.serverNowMs() - m_countdown.startAtMs < 900)) {
        const QString t = countdownText(m_countdown.startAtMs - m_room.serverNowMs());
        if (!t.isEmpty()) {
            p.setFont(QFont("Arial", qMax(60, r.height() / 6), QFont::Black));
            p.setPen(t == QLatin1String("GO") ? QColor(60, 255, 140) : QColor(255, 215, 70));
            p.drawText(QRect(0, r.height() / 5, r.width(), r.height() / 4), Qt::AlignCenter, t);
        }
        p.setFont(QFont("Arial", 11, QFont::Bold));
        p.setPen(QColor(0, 235, 255));
        if (!m_w.m_engine.spectating()) { // a watcher gets its own line below
            p.drawText(QRect(0, 12, r.width(), 24), Qt::AlignCenter, m_account.signedIn() ? QStringLiteral("RANKED RACE") : QStringLiteral("UNRATED RACE (NOT SIGNED IN)"));
        }
    }
    if (m_w.m_engine.spectating() && m_phase != Phase::Result) {
        QString name = QStringLiteral("NOBODY");
        for (const ServerRosterEntry& e : m_room.roster())
            if (e.id == m_followId) name = QStringLiteral("[P%1] %2").arg(e.id + 1).arg(e.name);
        const QRect box(r.width() / 2 - 300, 60, 600, 30);
        p.setBrush(QColor(4, 8, 16, 210));
        p.setPen(QPen(QColor(0, 235, 255), 1.2));
        p.drawRoundedRect(box, 6, 6);
        p.setFont(QFont("Arial", 11, QFont::Bold));
        p.drawText(box, Qt::AlignCenter, QStringLiteral("WATCHING %1    LEFT / RIGHT: DRIVER    ESC: LEAVE").arg(name));
    }
    if (m_room.state() == ServerRoomClient::State::Reconnecting) {
        p.setBrush(QColor(4, 8, 16, 220));
        p.setPen(QPen(QColor(255, 170, 60), 2));
        const QRect box(r.width() / 2 - 260, r.height() / 2 - 40, 520, 80);
        p.drawRoundedRect(box, 10, 10);
        p.setFont(QFont("Arial", 14, QFont::Bold));
        p.setPen(QColor(255, 190, 80));
        p.drawText(box, Qt::AlignCenter, m_status.isEmpty() ? QStringLiteral("RECONNECTING...") : m_status);
    }
    if (m_phase == Phase::Result) {
        p.fillRect(r, QColor(4, 8, 16, 190));
        const QRect card(r.width() / 2 - 340, r.height() / 2 - 230, 680, 460);
        p.setBrush(QColor(10, 15, 24, 248));
        p.setPen(QPen(QColor(0, 235, 255), 2));
        p.drawRoundedRect(card, 12, 12);
        p.setFont(QFont("Arial", 11, QFont::Bold));
        p.setPen(QColor(255, 215, 80));
        p.drawText(QRect(card.x(), card.y() + 14, card.width(), 20), Qt::AlignCenter, m_account.signedIn() ? QStringLiteral("RANKED RESULT: DECIDED BY THE SERVER") : QStringLiteral("RESULT: DECIDED BY THE SERVER (UNRATED)"));
        p.setFont(QFont("Arial", 40, QFont::Black));
        p.setPen(m_myPosition == 1 ? QColor(255, 215, 70) : Qt::white);
        p.drawText(QRect(card.x(), card.y() + 40, card.width(), 64), Qt::AlignCenter, m_myPosition > 0 ? QStringLiteral("P%1").arg(m_myPosition) : (m_w.m_engine.spectating() ? QStringLiteral("WATCHED") : QStringLiteral("DNF")));
        p.setFont(QFont("Arial", 11, QFont::Bold));
        int y = card.y() + 116;
        for (const ServerResultRow& row : m_result.rows) {
            const bool me = row.id == m_room.myId();
            p.setPen(me ? QColor(0, 235, 255) : QColor(190, 205, 225));
            const QString time = row.finished() ? QStringLiteral("%1:%2").arg(row.timeMs / 60000).arg((row.timeMs % 60000) / 1000.0, 6, 'f', 3, QLatin1Char('0')) : QStringLiteral("DNF");
            p.drawText(QRect(card.x() + 40, y, card.width() - 80, 22), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("%1   %2").arg(row.position, 2).arg(row.name.left(22), -24));
            p.drawText(QRect(card.x() + 40, y, card.width() - 80, 22), Qt::AlignRight | Qt::AlignVCenter, time);
            y += 26;
            if (y > card.bottom() - 120) break;
        }
        p.setPen(QColor(80, 240, 150));
        QString pay;
        if (m_w.m_engine.spectating()) pay = QStringLiteral("You watched this race.");
        else if (!m_account.signedIn()) pay = QStringLiteral("Sign in to the server to be rated and paid for ranked races.");
        else if (!m_claimDone) pay = QStringLiteral("Claiming the server's prize...");
        else if (m_payout > 0) pay = QStringLiteral("SERVER PRIZE: +%1 COINS").arg(m_payout);
        else pay = QStringLiteral("No prize (already claimed, or no prize for this finish)");
        p.drawText(QRect(card.x(), card.bottom() - 100, card.width(), 24), Qt::AlignCenter, pay);
        if (m_account.signedIn() && m_ratingAfter > 0) {
            const int d = m_ratingBefore > 0 ? m_ratingAfter - m_ratingBefore : 0;
            p.setPen(d >= 0 ? QColor(80, 240, 150) : QColor(255, 120, 110));
            p.drawText(QRect(card.x(), card.bottom() - 74, card.width(), 24), Qt::AlignCenter,
                       m_ratingBefore > 0 ? QStringLiteral("RATING %1  (%2%3)").arg(m_ratingAfter).arg(d >= 0 ? "+" : "").arg(d) : QStringLiteral("RATING %1").arg(m_ratingAfter));
        }
        p.setFont(QFont("Arial", 10, QFont::Bold));
        p.setPen(QColor(135, 155, 182));
        p.drawText(QRect(card.x(), card.bottom() - 36, card.width(), 20), Qt::AlignCenter, QStringLiteral("ENTER back to the room   •   ESC leave"));
    }
    p.restore();
}
