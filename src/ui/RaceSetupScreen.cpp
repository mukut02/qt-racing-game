#include "GameWindow.h"
#include <QFont>
#include <QPainter>
#include <QtMath>

// Race Setup (plan G3, B1): the first menu screen on the UI kit. Difficulty, time of day, car, circuit and the actions
// are all reachable by keyboard and mouse. Every control calls the same function the old rect handler called.
// Esc goes back to Home (a change from the old menu, where Esc started the race).

namespace {
enum SetupItem { kTabs, kDiff, kTod, kLaps, kCar, kTrack, kStart, kRepair, kLights, kBack };

struct TrackCardInfo {
    TrackTheme theme;
    const char* title;
    const char* subtitle;
    const char* tag;
    int hills, traffic, difficulty;
    QColor accent;
};

const TrackCardInfo* trackCards() {
    static const TrackCardInfo cards[4] = {
        {THEME_SUNSET_COAST, "Pacific Coast", "Coastal Highway  •  Ocean Sweeps", "COASTAL GP", 2, 3, 2, QColor(255, 145, 45)},
        {THEME_ALPINE_CLIMB, "Alpine Summit", "Mountain Pass  •  High Elevation", "ALPINE PASS", 5, 2, 5, QColor(75, 180, 255)},
        {THEME_NEON_METROPOLIS, "Neo Metropolis", "Night Expressway  •  High Speed", "METRO CIRCUIT", 1, 5, 4, QColor(245, 65, 165)},
        {THEME_RED_ROCK, "Red Rock Canyon", "Desert Speedway  •  Canyon Crests", "CANYON RUN", 3, 3, 3, QColor(240, 105, 55)}};
    return cards;
}

constexpr int kTrackGap = 14;

QRect trackCardRect(const QRect& area, int i) {
    const int cw = (area.width() - 3 * kTrackGap) / 4;
    return QRect(area.left() + i * (cw + kTrackGap), area.top(), cw, area.height());
}

void paintTrackCard(QPainter& p, const QRect& r, const TrackCardInfo& c, bool current, bool hi, bool focused, int purse,
                    TimeOfDay tod) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool ring = hi && focused;
    p.setBrush(current ? QColor(20, 29, 44, 246) : QColor(12, 17, 26, 232));
    p.setPen(QPen(ring ? QColor(0, 235, 255) : (current ? c.accent : QColor(38, 50, 68)), ring ? 2.4 : (current ? 1.8 : 1.0)));
    p.drawRoundedRect(r, 7, 7);

    const QRect thumb(r.x() + 6, r.y() + 6, r.width() - 12, 104);
    p.drawImage(thumb, RasterAssets::instance().getBackdrop(c.theme, tod));
    QLinearGradient vig(0, thumb.top(), 0, thumb.bottom());
    vig.setColorAt(0.0, QColor(0, 0, 0, 35));
    vig.setColorAt(0.65, QColor(0, 0, 0, 0));
    vig.setColorAt(1.0, QColor(8, 12, 20, 185));
    p.fillRect(thumb, vig);

    const QRect tag(r.x() + 12, r.y() + 12, 98, 18);
    p.setBrush(QColor(8, 12, 20, 225));
    p.setPen(QPen(c.accent, 1));
    p.drawRoundedRect(tag, 3, 3);
    p.setFont(QFont("Arial", 6, QFont::Bold));
    p.setPen(c.accent);
    p.drawText(tag, Qt::AlignCenter, c.tag);

    const QRect purseBox(r.right() - 116, r.y() + 12, 104, 18);
    p.setBrush(QColor(28, 22, 6, 230));
    p.setPen(QPen(QColor(255, 205, 55), 1));
    p.drawRoundedRect(purseBox, 3, 3);
    p.setFont(QFont("Arial", 6, QFont::Black));
    p.setPen(QColor(255, 225, 75));
    p.drawText(purseBox, Qt::AlignCenter, QString("1ST: +%1 COINS").arg(purse));

    const int ty = thumb.bottom() + 10;
    p.setFont(QFont("Arial", 11, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(QRect(r.x() + 12, ty, r.width() - 24, 20), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(c.title));
    p.setFont(QFont("Arial", 7));
    p.setPen(QColor(150, 170, 195));
    p.drawText(QRect(r.x() + 12, ty + 20, r.width() - 24, 16), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(c.subtitle));

    auto rating = [&](int ry, const char* label, int value, QColor col) {
        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(QColor(135, 155, 180));
        p.drawText(QRect(r.x() + 12, ry, 120, 14), Qt::AlignLeft | Qt::AlignVCenter, label);
        const int bx = r.right() - 12 - 70;
        p.setPen(Qt::NoPen);
        for (int seg = 0; seg < 5; ++seg) {
            p.setBrush(seg < value ? col : QColor(26, 34, 46));
            p.drawRoundedRect(bx + seg * 14, ry + 4, 11, 6, 1, 1);
        }
    };
    rating(ty + 44, "ELEVATION", c.hills, QColor(0, 215, 255));
    rating(ty + 62, "TRAFFIC", c.traffic, QColor(255, 185, 40));
    rating(ty + 80, "CHALLENGE", c.difficulty, c.accent);

    const QRect foot(r.x() + 12, r.bottom() - 36, r.width() - 24, 26);
    p.setBrush(current ? c.accent : (ring ? QColor(34, 46, 66) : QColor(22, 30, 44)));
    p.setPen(QPen(current ? c.accent.lighter(125) : QColor(48, 62, 82), 1.0));
    p.drawRoundedRect(foot, 5, 5);
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(current ? QColor(8, 12, 18) : Qt::white);
    p.drawText(foot, Qt::AlignCenter, current ? "SELECTED CIRCUIT  •  ENTER TO RACE" : "SELECT CIRCUIT");
    p.restore();
}

// The season so far: one row per driver, most points first. The player's row is always shown, even from far down.
void paintSeasonTable(QPainter& p, const QRect& r, const ChampionshipSeries& series) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor(12, 17, 26, 232));
    p.setPen(QPen(QColor(38, 50, 68), 1.0));
    p.drawRoundedRect(r, 7, 7);
    p.setFont(QFont("Arial", 11, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(r.adjusted(14, 8, -14, 0), Qt::AlignLeft | Qt::AlignTop,
               series.complete() ? QStringLiteral("FINAL STANDINGS")
                                 : QString("STANDINGS AFTER %1 OF %2 ROUNDS").arg(series.round()).arg(ChampionshipSeries::kRounds));
    const QVector<ChampionshipEntry> table = series.table();
    if (table.isEmpty()) {
        p.setFont(QFont("Arial", 9));
        p.setPen(QColor(150, 170, 195));
        p.drawText(r.adjusted(14, 40, -14, -10), Qt::AlignCenter | Qt::TextWordWrap,
                   "No points yet.\nFour rounds, one on each circuit: 25-18-15-12-10-8-6-4-2-1.");
        p.restore();
        return;
    }
    const int rowH = 22, top = r.top() + 38, rows = qMax(1, (r.bottom() - 8 - top) / rowH);
    int me = 0;
    for (int i = 0; i < table.size(); ++i) {
        if (table[i].name == QLatin1String(ChampionshipSeries::kPlayerName)) {
            me = i;
        }
    }
    for (int row = 0; row < qMin(rows, int(table.size())); ++row) {
        const int i = (row == rows - 1 && me >= rows) ? me : row; // keep the player in view
        const bool mine = i == me;
        const QRect line(r.left() + 10, top + row * rowH, r.width() - 20, rowH - 3);
        if (mine) {
            p.fillRect(line, QColor(0, 150, 200, 70));
        }
        p.setFont(QFont("Arial", 9, mine || i == 0 ? QFont::Bold : QFont::Normal));
        p.setPen(i == 0 ? QColor(255, 206, 70) : (mine ? QColor(190, 245, 255) : QColor(205, 218, 235)));
        p.drawText(line.adjusted(8, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, QString("%1.  %2").arg(i + 1).arg(table[i].name));
        p.drawText(line.adjusted(0, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter,
                   QString("%1 WIN%2     %3 PTS").arg(table[i].wins).arg(table[i].wins == 1 ? "" : "S").arg(table[i].points));
    }
    p.restore();
}
} // namespace

// The tab bar shared by the menu screens. Switching tabs replaces the screen, so it is queued, not run in place.
void GameWindow::addMenuTabBar(UiScreen& s, const QRect& area) {
    auto* tabs = s.add<UiSegmented>(QString(), QStringList{"01  •  RACE SETUP", "02  •  GARAGE", "03  •  ONLINE MULTIPLAYER"},
                                    m_menuTab, [this](int i) {
                                        if (i == m_menuTab) {
                                            return;
                                        }
                                        m_menuDeferred = [this, i] { showMenuTab(i); };
                                    });
    const int tabW = qMin(area.width(), width() - 24); // never wider than the window
    tabs->rect = QRect((width() - tabW) / 2, area.y(), tabW, area.height());
}

std::unique_ptr<UiScreen> GameWindow::buildRaceSetupScreen(const QRect& area) {
    const int w = area.width(), h = area.height();
    auto s = std::make_unique<UiScreen>();
    s->title = "RACE SETUP";
    s->onBack = [this] { m_menuDeferred = [this] { openHome(); }; }; // Esc: back to Home (plan G3)
    const int contentW = qMin(1160, w - 48);
    const int contentX = (w - contentW) / 2;

    addMenuTabBar(*s, QRect((w - 878) / 2, 53, 878, 28));

    auto* diff = s->add<UiSegmented>("DIFFICULTY",
                                     QStringList{"ROOKIE  •  1.0x COINS", "PRO CIRCUIT  •  1.5x COINS", "WORLD CHAMPIONSHIP  •  2.5x COINS"},
                                     int(m_engine.getDifficulty()),
                                     [this](int i) { m_engine.setDifficulty(static_cast<GameDifficulty>(i)); });
    diff->rect = QRect(contentX, 110, contentW, 36);

    auto* tod = s->add<UiSegmented>("TIME OF DAY", QStringList{"DAYLIGHT", "SUNSET", "MIDNIGHT"}, int(m_engine.getTimeOfDay()),
                                    [this](int i) {
                                        m_engine.setTimeOfDay(static_cast<TimeOfDay>(i));
                                        NetworkManager::instance().notifyTrackChange(static_cast<int>(m_engine.getCurrentTheme()), i);
                                    });
    const int todW = contentW * 11 / 20, rowGap = 16;
    tod->rect = QRect(contentX, 170, todW, 36);

    auto* laps = s->add<UiSegmented>(m_engine.rules().supportsLaps() ? "LAPS" : "LAPS (TIMED RACE)", QStringList{"1", "2", "3", "4", "5"},
                                     m_engine.laps() - 1, [this](int i) { chooseLaps(i + 1); });
    laps->rect = QRect(contentX + todW + rowGap, 170, contentW - todW - rowGap, 36);

    // The car row shows the highlight only: Enter (or a click) equips or buys, as the old garage buttons did.
    const int curCar = m_engine.getPlayer().selectedCar;
    int carPos = 0;
    for (int i = 0; i < kCarCount; ++i) {
        if (kCarDisplayOrder[i] == curCar) {
            carPos = i;
        }
    }
    auto* car = s->add<UiSegmented>("CAR", QStringList(), carPos);
    car->rect = QRect(contentX, 230, contentW, 36);
    car->maxVisible = 4; // 14 cars: a sliding window of four, like the Garage row
    car->onActivate = [this, car] { handleCarSelectionOrPurchase(kCarDisplayOrder[car->index]); };

    // The four circuits are one widget with its own highlight: Left and Right move it, Enter races it.
    const int trackY = 290;
    const int trackH = qMax(220, qMin(300, h - trackY - 120));
    const QRect trackArea(contentX, trackY, contentW, trackH);
    auto area_ptr = std::make_shared<QRect>(trackArea);
    auto hi = std::make_shared<int>(0);
    for (int i = 0; i < 4; ++i) {
        if (trackCards()[i].theme == m_engine.getCurrentTheme()) {
            *hi = i;
        }
    }
    auto pickTrack = [this](int i) {
        selectTrack(trackCards()[i].theme);
        startTransitionToRace(false);
    };
    auto* track = s->add<UiCustom>(
        true,
        [this, hi](QPainter& p, const QRect& r, bool focused) {
            const int purse = qRound(500 * difficultyCoinMultiplier(static_cast<int>(m_engine.getDifficulty())));
            for (int i = 0; i < 4; ++i) {
                paintTrackCard(p, trackCardRect(r, i), trackCards()[i], m_engine.getCurrentTheme() == trackCards()[i].theme,
                               *hi == i, focused, purse, m_engine.getTimeOfDay());
            }
        },
        [hi, pickTrack](int k, const QString&) {
            if (k == Qt::Key_Left) {
                *hi = qMax(0, *hi - 1);
                return true;
            }
            if (k == Qt::Key_Right) {
                *hi = qMin(3, *hi + 1);
                return true;
            }
            if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
                pickTrack(*hi);
                return true;
            }
            return false;
        },
        [area_ptr, hi, pickTrack](const QPoint& pos) {
            for (int i = 0; i < 4; ++i) {
                if (trackCardRect(*area_ptr, i).contains(pos)) {
                    *hi = i;
                    pickTrack(i);
                    return true;
                }
            }
            return false;
        });
    track->label = QStringLiteral("CIRCUIT");
    track->rect = trackArea;

    // The action row: START RACE is focused when the screen opens, so Enter still starts a race.
    const int actY = trackArea.bottom() + 16, actH = 40, startW = 340, sideW = 230, backW = 160, gap = 14;
    const int actX = (w - (startW + 2 * sideW + backW + 3 * gap)) / 2;
    auto* start = s->add<UiButton>("START RACE", [this] { startTransitionToRace(false); });
    start->rect = QRect(actX, actY, startW, actH);
    auto* repair = s->add<UiButton>("FRESH GRID START", [this] { startTransitionToRace(true); });
    repair->rect = QRect(actX + startW + gap, actY, sideW, actH);
    auto* lights = s->add<UiButton>("NEXT LIGHTING  [N]", [this] {
        m_engine.cycleTimeOfDay();
        NetworkManager::instance().notifyTrackChange(static_cast<int>(m_engine.getCurrentTheme()), static_cast<int>(m_engine.getTimeOfDay()));
    });
    lights->rect = QRect(actX + startW + sideW + 2 * gap, actY, sideW, actH);
    auto* back = s->add<UiButton>("BACK", [this] { m_menuDeferred = [this] { openHome(); }; });
    back->rect = QRect(actX + startW + 2 * sideW + 3 * gap, actY, backW, actH);

    // The order above is the order of the SetupItem enum.
    Q_ASSERT(s->count() == kBack + 1);
    s->setFocus(kStart);
    return s;
}

// Race Setup in Championship mode (plan D6): the season picks the circuit, so there is no circuit choice, only the next
// round beside the standings.
std::unique_ptr<UiScreen> GameWindow::buildChampionshipScreen(const QRect& area) {
    const int w = area.width(), h = area.height();
    auto s = std::make_unique<UiScreen>();
    s->title = "CHAMPIONSHIP";
    s->onBack = [this] { m_menuDeferred = [this] { openHome(); }; };
    const int contentW = qMin(1160, w - 48);
    const int contentX = (w - contentW) / 2;

    // Between races the season's next circuit is already loaded, so the M shortcut starts the right round too.
    const PlayerCar& p = m_engine.getPlayer();
    if (!m_engine.championship().complete() && (p.raceFinished || p.raceTime <= 0.0) &&
        m_engine.getCurrentTheme() != m_engine.championship().nextTrack()) {
        selectTrack(m_engine.championship().nextTrack());
    }

    addMenuTabBar(*s, QRect((w - 878) / 2, 53, 878, 28));

    auto* diff = s->add<UiSegmented>("DIFFICULTY",
                                     QStringList{"ROOKIE  •  1.0x COINS", "PRO CIRCUIT  •  1.5x COINS", "WORLD CHAMPIONSHIP  •  2.5x COINS"},
                                     int(m_engine.getDifficulty()),
                                     [this](int i) { m_engine.setDifficulty(static_cast<GameDifficulty>(i)); });
    const int diffW = contentW * 7 / 10, rowGap = 16;
    diff->rect = QRect(contentX, 110, diffW, 36);

    auto* laps = s->add<UiSegmented>("LAPS", QStringList{"1", "2", "3", "4", "5"}, m_engine.laps() - 1, [this](int i) { chooseLaps(i + 1); });
    laps->rect = QRect(contentX + diffW + rowGap, 110, contentW - diffW - rowGap, 36);

    const int bodyY = 170, bodyH = qBound(90, h - bodyY - 110, 340); // a short window keeps the buttons on screen
    const int cardW = (contentW - kTrackGap) * 2 / 5;
    auto* body = s->add<UiCustom>(
        false,
        [this, cardW](QPainter& p, const QRect& r, bool) {
            const ChampionshipSeries& series = m_engine.championship();
            const TrackTheme next = series.nextTrack(); // the last circuit once the season is over
            const bool showCard = r.height() >= 200; // the card needs this height; a short window shows only the table
            for (int i = 0; i < 4; ++i) {
                if (showCard && trackCards()[i].theme == next) {
                    const int purse = qRound(500 * difficultyCoinMultiplier(static_cast<int>(m_engine.getDifficulty())));
                    paintTrackCard(p, QRect(r.left(), r.top(), cardW, r.height()), trackCards()[i], !series.complete(), false, false,
                                   purse, m_engine.getTimeOfDay());
                }
            }
            paintSeasonTable(p, r.adjusted(showCard ? cardW + kTrackGap : 0, 0, 0, 0), series);
        },
        [](int, const QString&) { return false; }, [](const QPoint&) { return false; });
    body->rect = QRect(contentX, bodyY, contentW, bodyH);

    const bool done = m_engine.championship().complete();
    const int actY = bodyY + bodyH + 16, actH = 40, gap = 14;
    const int buttons = qMin(760, contentW - 2 * gap); // the three buttons share the row, narrower on a narrow window
    const int mainW = buttons * 340 / 760, sideW = buttons * 260 / 760, backW = buttons - mainW - sideW;
    const int actX = (w - (buttons + 2 * gap)) / 2;
    auto* race = s->add<UiButton>(done ? QString("SEASON COMPLETE")
                                       : QString("RACE ROUND %1 OF %2").arg(m_engine.championship().round() + 1).arg(ChampionshipSeries::kRounds),
                                  [this] {
                                      if (m_engine.championship().complete()) {
                                          return;
                                      }
                                      selectTrack(m_engine.championship().nextTrack());
                                      startTransitionToRace(false);
                                  });
    race->rect = QRect(actX, actY, mainW, actH);
    // Resetting throws the season away, so it takes two presses.
    auto armed = std::make_shared<bool>(done);
    auto* fresh = s->add<UiButton>("NEW SEASON");
    fresh->onActivate = [this, fresh, armed] {
        if (!*armed) {
            *armed = true;
            fresh->label = "PRESS AGAIN TO RESET";
            return;
        }
        m_engine.resetChampionship();
        m_menuDeferred = [this] { showMenuTab(0); };
    };
    fresh->rect = QRect(actX + mainW + gap, actY, sideW, actH);
    auto* back = s->add<UiButton>("BACK", [this] { m_menuDeferred = [this] { openHome(); }; });
    back->rect = QRect(actX + mainW + sideW + 2 * gap, actY, backW, actH);

    s->setFocus(done ? 5 : 4); // widget order: tabs, difficulty, laps, panel, race, new season, back
    return s;
}

void GameWindow::showMenuTab(int tab) {
    m_menuTab = tab;
    m_tuningOpen = false; // a tab always opens its own first screen; openTuning() sets the flag after this
    m_showMultiplayerTab = (tab == 2);
    if (tab == 2) {
        m_menuUi = UiStack(); // the online tab keeps its own screen code
    } else {
        if (tab == 1) { // the garage opens on the car and engine the player has fitted
            m_previewCarIdx = m_engine.getPlayer().selectedCar;
            m_previewEngineIdx = m_engine.getPlayer().selectedEngine;
        }
        setMenuScreen(buildMenuScreen(QRect(0, 0, width(), height())), -1);
    }
    update();
}

std::unique_ptr<UiScreen> GameWindow::buildMenuScreen(const QRect& area) {
    if (m_menuTab == 1 && m_tuningOpen) {
        return buildTuningScreen(area);
    }
    if (m_menuTab == 1) {
        return buildGarageScreen(area);
    }
    const bool season = m_engine.raceMode() == RaceMode::Championship && !NetworkManager::instance().isConnected();
    return season ? buildChampionshipScreen(area) : buildRaceSetupScreen(area);
}

void GameWindow::setMenuScreen(std::unique_ptr<UiScreen> s, int focus) {
    if (focus >= 0) {
        s->setFocus(focus);
    }
    m_menuUi = UiStack();
    m_menuUi.sound = [this](UiSound x) {
        switch (x) {
            case UiSound::Focus: m_audio.playBeep(900.0, 0.02); break;
            case UiSound::Activate: m_audio.playBeep(1300.0, 0.05); break;
            case UiSound::Back: m_audio.playBeep(600.0, 0.04); break;
        }
    };
    m_menuUi.push(std::move(s));
    m_menuBuiltFor = size();
}

void GameWindow::flushMenuDeferred() {
    if (!m_menuDeferred) {
        return;
    }
    auto job = std::move(m_menuDeferred);
    m_menuDeferred = nullptr;
    job();
}

bool GameWindow::menuUiShown() const {
    return m_showMainMenu && !m_homeOpen && m_menuTab != 2 && !m_menuUi.empty() &&
           !(m_showAccountModal || !m_engine.getProfile().isLoggedIn);
}

QString GameWindow::menuFocusLabel() const {
    const UiScreen* t = m_menuUi.top();
    const UiWidget* f = t ? t->focused() : nullptr;
    if (const auto* b = dynamic_cast<const UiButton*>(f)) {
        return b->label;
    }
    if (const auto* g = dynamic_cast<const UiToggle*>(f)) {
        return g->label;
    }
    if (const auto* s = dynamic_cast<const UiSlider*>(f)) {
        return s->label;
    }
    if (const auto* c = dynamic_cast<const UiCustom*>(f)) {
        return c->label;
    }
    if (const auto* seg = dynamic_cast<const UiSegmented*>(f)) {
        return seg->label.isEmpty() ? seg->options.value(seg->index) : seg->label;
    }
    return QString();
}

void GameWindow::syncRaceSetup(UiScreen* top) {
    if (!top || top->title != "RACE SETUP") {
        return;
    }
    if (auto* diff = dynamic_cast<UiSegmented*>(top->widget(kDiff))) {
        diff->setIndex(int(m_engine.getDifficulty()));
    }
    if (auto* tod = dynamic_cast<UiSegmented*>(top->widget(kTod))) {
        tod->setIndex(int(m_engine.getTimeOfDay()));
    }
    if (auto* laps = dynamic_cast<UiSegmented*>(top->widget(kLaps))) {
        laps->setIndex(m_engine.laps() - 1);
    }
    if (auto* car = dynamic_cast<UiSegmented*>(top->widget(kCar))) {
        const PlayerProfile& prof = m_engine.getProfile();
        const int curCar = m_engine.getPlayer().selectedCar;
        QStringList labels;
        for (int i = 0; i < kCarCount; ++i) {
            const int c = kCarDisplayOrder[i];
            QString state;
            if (c == curCar) {
                state = QStringLiteral("EQUIPPED");
            } else if (prof.ownsCar(c)) {
                state = QStringLiteral("OWNED");
            } else if (prof.wins < kCars[c].unlockWins) {
                state = QStringLiteral("LOCKED  %1 WINS").arg(kCars[c].unlockWins);
            } else {
                state = QStringLiteral("LOCKED  %1 COINS").arg(kCars[c].price);
            }
            labels << QString::fromLatin1(kCars[c].name) + QStringLiteral("  •  ") + state;
        }
        car->options = labels;
    }
}

void GameWindow::renderMenuUi(QPainter& p) {
    if (m_menuBuiltFor != size() && m_menuTab != 2) {
        // The window changed size: rebuild the screen for the new layout and keep the focus where it was.
        const int f = m_menuUi.top() ? m_menuUi.top()->focusIndex() : -1;
        setMenuScreen(buildMenuScreen(QRect(0, 0, width(), height())), f);
    }
    UiScreen* top = m_menuUi.top();
    if (!top) {
        return;
    }
    syncRaceSetup(top);
    syncTuning(top);
    // A veil under the menu, so the attract-mode race does not show through the controls.
    p.fillRect(QRect(0, 50, width(), height() - 50), QColor(4, 8, 16, 214));
    m_menuUi.paint(p);
    p.save();
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(QColor(135, 155, 182));
    p.drawText(QRect(0, height() - 30, width(), 18), Qt::AlignCenter,
               "ARROWS choose   •   ENTER select   •   ESC back to Home   •   M starts the race at once");
    p.restore();
}
