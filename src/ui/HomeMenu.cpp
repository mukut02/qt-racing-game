#include "GameWindow.h"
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
} // namespace

void GameWindow::openHome() {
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
    auto* weatherBtn = home->add<UiButton>(QString("WEATHER: ") + weatherName(m_engine.weather()));
    weatherBtn->onActivate = [this, weatherBtn] {
        cycleWeather();
        weatherBtn->label = QString("WEATHER: ") + weatherName(m_engine.weather());
        update();
    };
    home->add<UiButton>("RACE SETUP", [this] {
        m_homeOpen = false;
        m_menuTab = 0;
        update();
    });
    home->add<UiButton>("GARAGE", [this] {
        m_homeOpen = false;
        m_menuTab = 1;
        update();
    });
    home->add<UiButton>("SETTINGS", [this] {
        m_ui.push(buildSettingsScreen());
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

std::unique_ptr<UiScreen> GameWindow::buildSettingsScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "SETTINGS";
    const MixerSettings m = m_audio.volumes();
    auto mixer = [this](qreal MixerSettings::*field) {
        return [this, field](qreal v) {
            MixerSettings cur = m_audio.volumes();
            cur.*field = v;
            m_audio.setVolumes(cur);
        };
    };
    s->add<UiSlider>("MASTER VOLUME", 0.0, 1.0, 0.1, m.master, mixer(&MixerSettings::master));
    s->add<UiSlider>("MUSIC", 0.0, 1.0, 0.1, m.music, mixer(&MixerSettings::music));
    s->add<UiSlider>("ENGINE", 0.0, 1.0, 0.1, m.engine, mixer(&MixerSettings::engine));
    s->add<UiSlider>("EFFECTS", 0.0, 1.0, 0.1, m.sfx, mixer(&MixerSettings::sfx));
    s->add<UiToggle>("MUTE ALL", m.muted, [this](bool v) {
        MixerSettings cur = m_audio.volumes();
        cur.muted = v;
        m_audio.setVolumes(cur);
    });
    s->add<UiToggle>("SPEED IN MPH", m_mph, [this](bool v) {
        m_mph = v;
        QSettings().setValue("gameplay/mph", v);
    });
    s->add<UiToggle>("POST EFFECTS", m_postFx, [this](bool v) {
        m_postFx = v;
        QSettings().setValue("graphics/postfx", v);
    });
    s->add<UiSlider>("HUD SIZE", 0.75, 1.5, 0.25, m_hudScale, [this](qreal v) {
        m_hudScale = v;
        QSettings().setValue("access/hudScale", v);
    });
    s->add<UiToggle>("HIGH CONTRAST HUD", m_highContrast, [this](bool v) {
        m_highContrast = v;
        QSettings().setValue("access/highContrast", v);
    });
    s->add<UiToggle>("COLOUR-BLIND COLOURS", m_colorBlind, [this](bool v) {
        m_colorBlind = v;
        QSettings().setValue("access/colorBlind", v);
    });
    s->add<UiToggle>("REDUCED MOTION AND FLASHING", m_reducedMotion, [this](bool v) {
        m_reducedMotion = v;
        QSettings().setValue("access/reducedMotion", v);
    });
    s->add<UiButton>("BACK", [this] { m_ui.pop(); });
    return s;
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
    s->add<UiButton>("BACK", [this] { m_ui.pop(); });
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
    if (!top) return;
    const int w = width(), h = height();
    p.save();
    p.fillRect(rect(), QColor(4, 8, 16, 235));
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setFont(QFont("Arial", qMax(26, h / 16), QFont::Black));
    p.setPen(QColor(0, 235, 255));
    p.drawText(QRect(0, h / 14, w, h / 8), Qt::AlignCenter, top->title);

    const int itemH = qBound(26, (h - h / 4 - 70) * 4 / (5 * qMax(1, top->count())), 60); // long lists (Settings) shrink to fit
    const int colW = qMin(420, w - 80);
    top->layoutColumn(QRect((w - colW) / 2, h / 4, colW, itemH), itemH, itemH / 4);
    top->paint(p);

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
