#include "GameWindow.h"
#include "RankedOnline.h"
#include "ReplayStore.h"
#include <QCoreApplication>
#include <QFont>
#include <QPainter>
#include <QSettings>

// Home menu (plan G3): Quick Race, Race Setup, Garage, Settings, Profile, Quit, built on the UI kit. Quick Race is the
// first and focused item, so a new player is two Enter presses from driving. Race Setup, Garage and the account
// overlay still use the older menu screens, which migrate one at a time.

namespace {
const char* weatherName(Weather w) {
    switch (w) {
        case WEATHER_RAIN: return "RAIN";
        case WEATHER_FOG: return "FOG";
        default: return "CLEAR";
    }
}
const char* startStyleName(StartStyle s) {
    switch (s) {
        case StartStyle::Rolling: return "ROLLING";
        case StartStyle::Qualifying: return "QUALIFYING";
        default: return "STANDING";
    }
}
} // namespace

void GameWindow::openHome() {
    endFlyby(); // Home open clears the ceremony (plan G6)
    m_menuUi = UiStack(); // the menu screens close when Home opens
    m_ui = UiStack();
    m_ui.sound = [this](UiSound s) {
        switch (s) {
            case UiSound::Focus: m_audio.playBeep(900.0, 0.02); break;
            case UiSound::Activate: m_audio.playBeep(1300.0, 0.05); break;
            case UiSound::Back: m_audio.playBeep(600.0, 0.04); break;
        }
    };
    auto home = std::make_unique<UiScreen>();
    home->title = "APEX VELOCITY";
    home->onBack = [] {}; // Esc at the top level does nothing
    home->add<UiButton>("QUICK RACE", [this] {
        m_engine.clearDaily();
        m_homeOpen = false;
        startTransitionToRace(false);
        update();
    });
    home->add<UiButton>("DAILY CHALLENGE", [this] {
        startDaily();
        update();
    });
    auto* modeBtn = home->add<UiButton>("MODE: " + m_engine.rules().name());
    modeBtn->onActivate = [this, modeBtn] {
        cycleRaceMode();
        modeBtn->label = "MODE: " + m_engine.rules().name();
        update();
    };
    home->add<UiButton>("LAN MULTIPLAYER", [this] {
        m_homeOpen = false;
        showMenuTab(2);
        update();
    });
    home->add<UiButton>("RANKED ONLINE", [this] {
        if (m_ranked) {
            m_ranked->open();
        }
        update();
    });
    auto* styleBtn = home->add<UiButton>(QString("START: ") + startStyleName(m_engine.startStyle()));
    styleBtn->onActivate = [this, styleBtn] {
        cycleStartStyle();
        styleBtn->label = QString("START: ") + startStyleName(m_engine.startStyle());
        update();
    };
    home->add<UiButton>("REPLAYS", [this] {
        openReplayViewer();
        update();
    });
    auto* weatherBtn = home->add<UiButton>(QString("WEATHER: ") + weatherName(m_engine.weather()));
    weatherBtn->onActivate = [this, weatherBtn] {
        cycleWeather();
        weatherBtn->label = QString("WEATHER: ") + weatherName(m_engine.weather());
        update();
    };
    home->add<UiButton>("RACE SETUP", [this] {
        m_engine.clearDaily(); // a race set up here is not the daily, so its lap choice applies
        m_homeOpen = false;
        showMenuTab(0);
        update();
    });
    home->add<UiButton>("GARAGE", [this] {
        m_homeOpen = false;
        showMenuTab(1);
        update();
    });
    home->add<UiButton>("SETTINGS", [this] {
        m_ui.push(buildSettingsRoot());
        update();
    });
    home->add<UiButton>("PROFILE", [this] {
        m_ui.push(buildProfileScreen());
        update();
    });
    home->add<UiButton>("QUIT", [] { QCoreApplication::quit(); });
    m_ui.push(std::move(home));
    m_homeOpen = true;
}

std::unique_ptr<UiScreen> GameWindow::buildProfileScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "PROFILE";
    s->add<UiButton>("SWITCH OR CREATE ACCOUNT", [this] {
        m_homeOpen = false;
        m_showAccountModal = true;
        m_loginPassword.clear();
        m_loginStatusMsg = "Sign into another account or create a new one.";
        m_loginStatusIsError = false;
        update();
    });
    s->add<UiButton>("BEST LAPS", [this] { m_ui.push(buildBestLapsScreen()); });
    s->add<UiButton>("BACK", [this] { m_ui.popLater(); });
    return s;
}

// Best laps (plan M8, D7): the fastest finished run kept for each track, mode, difficulty and car on this computer,
// fastest first. They are the replays the viewer lists, so each one can also be watched.
std::unique_ptr<UiScreen> GameWindow::buildBestLapsScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "BEST LAPS";
    QStringList rows;
    QVector<ReplayStore::StoredReplay> runs = ReplayStore::listAll(); // fastest first
    std::stable_sort(runs.begin(), runs.end(), [](const auto& a, const auto& b) { return a.replay.setup.laps < b.replay.setup.laps; });
    for (const ReplayStore::StoredReplay& r : runs) {
        if (rows.size() >= 8) {
            break;
        }
        rows << QStringLiteral("%1   %2").arg(r.replay.finishTime, 7, 'f', 2).arg(ReplayViewer::describe(r.replay).left(40));
    }
    if (rows.isEmpty()) {
        rows << QStringLiteral("NO FINISHED RACES YET");
    }
    s->add<UiList>(rows, 0);
    s->add<UiButton>("BACK", [this] { m_ui.popLater(); });
    return s;
}

void GameWindow::cycleWeather() {
    const int next = (static_cast<int>(m_engine.weather()) + 1) % kWeatherCount;
    m_engine.setWeather(static_cast<Weather>(next));
    QSettings().setValue("game/weather", next);
}

// Today's challenge: the same track, conditions and seed for everybody on this UTC date.
void GameWindow::startDaily() {
    const DailyChallenge c = todaysChallenge();
    m_engine.setTrackTheme(c.theme);
    m_engine.setTimeOfDay(c.timeOfDay);
    m_engine.setWeather(c.weather);
    m_engine.setRaceMode(c.mode);
    m_engine.setDifficulty(DIFFICULTY_NORMAL);
    m_engine.setDaily(c);
    m_engine.setSeed(c.seed); // last, so nothing above consumes the pinned seed
    m_onboardingPrepared = true; // the first-race setup must not overwrite the challenge
    m_homeOpen = false;
    startTransitionToRace(false);
}

void GameWindow::cycleRaceMode() {
    const int next = (static_cast<int>(m_engine.raceMode()) + 1) % kRaceModeCount;
    m_engine.setRaceMode(static_cast<RaceMode>(next)); // rebuilds the grid; fine while a menu is up
    QSettings().setValue("game/raceMode", next);
}

void GameWindow::renderHome(QPainter& p) {
    UiScreen* top = m_ui.top();
    if (!top) {
        return;
    }
    const int w = width(), h = height();
    p.save();
    p.fillRect(rect(), QColor(4, 8, 16, 235));
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setFont(QFont("Arial", qMax(26, h / 16), QFont::Black));
    p.setPen(QColor(0, 235, 255));
    p.drawText(QRect(0, h / 14, w, h / 8), Qt::AlignCenter, top->title);

    // The network badge (plan G12): top right, from state only; no call is made to draw it.
    {
        QColor badgeColor;
        const QString badge = networkBadgeText(&badgeColor);
        const QRect pill(w - 312, 12, 300, 26);
        p.setBrush(QColor(4, 8, 16, 230));
        p.setPen(QPen(badgeColor.darker(140), 1.2));
        p.drawRoundedRect(pill, 6, 6);
        p.setFont(QFont("Arial", 10, QFont::Bold));
        p.setPen(badgeColor);
        p.drawText(pill.adjusted(10, 0, -10, 0), Qt::AlignCenter, badge);
    }

    const int itemH = paintUiPage(p, top, h / 4);

    // The profile page lists the career numbers above its buttons.
    if (top->title == "PROFILE") {
        const PlayerProfile& pr = m_engine.getProfile();
        p.setFont(QFont("Arial", 14, QFont::Bold));
        p.setPen(QColor(210, 222, 240));
        const QString who = pr.isGuest() ? QString("Playing as Guest (progress is saved on this device)") : QString("Signed in as %1").arg(pr.username);
        p.drawText(QRect(0, h / 4 + 2 * (itemH + itemH / 4), w, 30), Qt::AlignCenter, who);
        p.drawText(QRect(0, h / 4 + 2 * (itemH + itemH / 4) + 34, w, 30), Qt::AlignCenter,
                   QString("%1 coins   %2 races   %3 wins   %4 podiums").arg(pr.coins).arg(pr.racesCompleted).arg(pr.wins).arg(pr.podiums));
    }
    if (top->title == "APEX VELOCITY") { // a line under the buttons about the focused one
        p.setFont(QFont("Arial", 12));
        p.setPen(QColor(190, 205, 225));
        QString line = m_engine.rules().summary();
        if (homeFocusLabel().startsWith("DAILY")) {
            const DailyChallenge c = todaysChallenge();
            const bool done = dailyRewardClaimed(m_engine.getProfile().username, c.date);
            line = QString("%1 \u2014 %2 \u2014 %3").arg(c.title(), c.goal(), done ? QString("done today") : QString("+%1 coins").arg(c.rewardCoins));
        }
        p.drawText(QRect(0, h - 84, w, 26), Qt::AlignCenter, line);
    }
    p.setFont(QFont("Arial", 11));
    p.setPen(QColor(140, 160, 185));
    p.drawText(QRect(0, h - 50, w, 28), Qt::AlignCenter, "UP / DOWN choose   ENTER select   ESC back");
    p.restore();
}

// Standing, rolling or qualifying start (plan D12). Saved with the other menu choices.
void GameWindow::cycleStartStyle() {
    const int next = (static_cast<int>(m_engine.startStyle()) + 1) % kStartStyleCount;
    m_engine.setStartStyle(static_cast<StartStyle>(next));
    QSettings().setValue("game/startStyle", next);
}

void GameWindow::openReplayViewer() {
    m_homeOpen = false;
    m_showMainMenu = false; // the race view shows behind the list
    m_menuOpacity = 0.0;
    m_menuUi = UiStack();
    m_ui = UiStack();
    m_viewer.open(m_engine, &m_engine.lastReplay());
}

void GameWindow::closeReplayViewer() {
    m_viewer.close(m_engine);
    endFlyby();
    m_showMainMenu = true;
    m_menuOpacity = 1.0;
    openHome();
    update();
}

// The result card's choices after the timed lap.
void GameWindow::handleQualifyingAction(QualifyingSession::Action a) {
    switch (a) {
        case QualifyingSession::Action::StartRace:
            if (m_qualifying.confirm(m_engine)) {
                m_engine.beginStartSequence(); // the grid is built from the lap
                if (flybyAllowed()) {
                    beginFlyby();
                }
            }
            break;
        case QualifyingSession::Action::Retry:
            m_qualifying.retry(m_engine);
            m_engine.beginStartSequence();
            break;
        case QualifyingSession::Action::Cancel:
            m_qualifying.cancel(m_engine);
            m_engine.resetPlayer();
            m_showMainMenu = true;
            m_menuOpacity = 1.0;
            openHome();
            break;
        default: break;
    }
    update();
}
