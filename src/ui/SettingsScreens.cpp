#include "GameWindow.h"
#include <QFont>
#include <QKeyEvent>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <QTimer>

// Settings (plan G10): one root page with Controls, Audio, Graphics, Gameplay and Accessibility. Home and the pause menu
// open the same pages on the UI kit. Every change applies at once and is saved in QSettings.

namespace {
const char* const kWindowModeNames[] = {"WINDOWED", "BORDERLESS", "FULLSCREEN"};
const int kPixelSizes[] = {1, 2, 3, 4, 6}; // the renderer's pixel presets (GameEngine::setPixelSizePreset)
} // namespace

std::unique_ptr<UiScreen> GameWindow::buildSettingsRoot() {
    auto s = std::make_unique<UiScreen>();
    s->title = "SETTINGS";
    s->add<UiButton>("CONTROLS", [this] { m_ui.push(buildControlsScreen()); update(); });
    s->add<UiButton>("AUDIO", [this] { m_ui.push(buildAudioScreen()); update(); });
    s->add<UiButton>("GRAPHICS", [this] { m_ui.push(buildGraphicsScreen()); update(); });
    s->add<UiButton>("GAMEPLAY", [this] { m_ui.push(buildGameplayScreen()); update(); });
    s->add<UiButton>("ACCESSIBILITY", [this] { m_ui.push(buildAccessibilityScreen()); update(); });
    s->add<UiButton>("BACK", [this] { m_ui.popLater(); update(); });
    s->onBack = [this] {
        m_ui.popLater();
        update();
    };
    return s;
}

// Opened from the pause menu: the same root page, on a fresh stack so that Back returns to the pause menu.
void GameWindow::openPauseSettings() {
    m_ui = UiStack();
    m_ui.sound = [this](UiSound s) {
        switch (s) {
            case UiSound::Focus: m_audio.playBeep(900.0, 0.02); break;
            case UiSound::Activate: m_audio.playBeep(1300.0, 0.05); break;
            case UiSound::Back: m_audio.playBeep(600.0, 0.04); break;
        }
    };
    m_ui.push(buildSettingsRoot());
    m_pausePage = 2;
    update();
}

// ---------------- Controls

QString GameWindow::controlsRowLabel(int i) const {
    const KeyAction& a = m_keys.actions()[i];
    if (m_rebindIndex == i) return a.label + "   -   press a key";
    QString s = QStringLiteral("%1   -   %2").arg(a.label, KeyBindings::keyName(a.primary));
    if (a.primary != a.defaultPrimary) s += QStringLiteral("   (changed)");
    return s;
}

// Keeps the row labels in step with the bindings (they change while the page is open).
void GameWindow::syncControlsScreen(UiScreen* top) {
    int row = 0;
    for (int i = 0; i < m_keys.actions().size() && row < top->count(); ++i) {
        if (!m_keys.actions()[i].rebindable) continue;
        if (auto* b = dynamic_cast<UiButton*>(top->widget(row))) b->label = controlsRowLabel(i);
        ++row;
    }
}

std::unique_ptr<UiScreen> GameWindow::buildControlsScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "CONTROLS";
    for (int i = 0; i < m_keys.actions().size(); ++i) {
        if (!m_keys.actions()[i].rebindable) continue;
        s->add<UiButton>(controlsRowLabel(i), [this, i] {
            beginRebind(i);
            update();
        });
    }
    s->add<UiButton>("RESET TO DEFAULTS", [this] {
        m_keys.resetDefaults();
        m_rebindIndex = -1;
        m_rebindSwapIndex = -1;
        m_rebindNote = "Every key is back to its default.";
        update();
    });
    s->add<UiButton>("BACK", [this] {
        m_rebindIndex = -1;
        m_rebindSwapIndex = -1;
        m_rebindNote.clear();
        m_ui.popLater();
        update();
    });
    return s;
}

void GameWindow::beginRebind(int i) {
    m_rebindIndex = i;
    m_rebindSwapIndex = -1;
    m_rebindNote = QStringLiteral("Press the new key for %1. Esc cancels.").arg(m_keys.actions()[i].label);
}

// Every key while a rebind is waiting goes here first. Enter swaps only after a swappable conflict was offered.
bool GameWindow::handleRebindKey(QKeyEvent* e) {
    const int k = e->key();
    if (k == Qt::Key_Escape) {
        m_rebindIndex = -1;
        m_rebindSwapIndex = -1;
        m_rebindNote = QStringLiteral("Cancelled.");
        return true;
    }
    if (k == Qt::Key_Shift || k == Qt::Key_Control || k == Qt::Key_Alt || k == Qt::Key_Meta || k == Qt::Key_AltGr) return true;
    const QString label = m_keys.actions()[m_rebindIndex].label;
    if (m_rebindSwapIndex >= 0 && (k == Qt::Key_Return || k == Qt::Key_Enter)) {
        const int taken = m_rebindSwapKey;
        m_keys.setPrimary(m_rebindIndex, taken, true);
        m_rebindNote = QStringLiteral("Swapped. %1 is now %2.").arg(label, KeyBindings::keyName(taken));
        m_rebindIndex = -1;
        m_rebindSwapIndex = -1;
        return true;
    }
    const KeyBindings::Conflict c = m_keys.conflictFor(m_rebindIndex, k);
    if (!c.any) {
        m_keys.setPrimary(m_rebindIndex, k);
        m_rebindNote = QStringLiteral("%1 is now %2.").arg(label, KeyBindings::keyName(k));
        m_rebindIndex = -1;
        m_rebindSwapIndex = -1;
        return true;
    }
    if (c.swappable) {
        m_rebindSwapIndex = c.actionIndex;
        m_rebindSwapKey = k;
        m_rebindNote = QStringLiteral("%1 is used by %2. Press Enter to swap them, or press another key.").arg(KeyBindings::keyName(k), c.label);
        return true;
    }
    m_rebindSwapIndex = -1;
    m_rebindNote = QStringLiteral("%1 is already used by %2. Press another key.").arg(KeyBindings::keyName(k), c.label);
    return true;
}

// ---------------- Audio: the four buses from AudioSynthesizer (saved as audio/* by setVolumes)

std::unique_ptr<UiScreen> GameWindow::buildAudioScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "AUDIO";
    const MixerSettings m = m_audio.volumes();
    auto bus = [this](qreal MixerSettings::*field) {
        return [this, field](qreal v) {
            MixerSettings cur = m_audio.volumes();
            cur.*field = qBound(0.0, v / 100.0, 1.0);
            m_audio.setVolumes(cur);
        };
    };
    auto slider = [&](const char* text, qreal v, qreal MixerSettings::*field) {
        auto* sl = s->add<UiSlider>(text, 0.0, 100.0, 5.0, v * 100.0, bus(field));
        sl->suffix = "%";
        sl->showValue = true;
    };
    slider("MASTER", m.master, &MixerSettings::master);
    slider("MUSIC", m.music, &MixerSettings::music);
    slider("ENGINE", m.engine, &MixerSettings::engine);
    slider("EFFECTS", m.sfx, &MixerSettings::sfx);
    s->add<UiToggle>("MUTE ALL", m.muted, [this](bool v) {
        MixerSettings cur = m_audio.volumes();
        cur.muted = v;
        m_audio.setVolumes(cur);
    });
    s->add<UiButton>("BACK", [this] { m_ui.popLater(); });
    return s;
}

// ---------------- Graphics

void GameWindow::applyWindowMode(int mode) {
    m_windowMode = qBound(0, mode, 2);
    QWidget* w = window();
    const bool frameless = (m_windowMode == 1);
    if (w->windowFlags().testFlag(Qt::FramelessWindowHint) != frameless) w->setWindowFlag(Qt::FramelessWindowHint, frameless);
    if (m_windowMode == 2) {
        w->showFullScreen();
    } else if (frameless) {
        w->setWindowState(Qt::WindowNoState);
        if (QScreen* s = w->screen()) w->setGeometry(s->geometry());
        w->show();
    } else {
        w->setWindowState(Qt::WindowNoState);
        w->showNormal();
    }
    QSettings().setValue("graphics/windowMode", m_windowMode);
}

// Applies the saved graphics choices at start-up. The pixel size is set directly, so no announcement pops up.
void GameWindow::applyGraphicsFromSettings() {
    QSettings q;
    const int px = q.value("graphics/pixelSize", 1).toInt();
    bool known = false;
    for (int v : kPixelSizes) known = known || (v == px);
    m_engine.getPlayerMutable().pixelSize = known ? px : 1;
    m_engine.getPlayerMutable().crtScanlines = q.value("graphics/crt", false).toBool();
    m_windowMode = qBound(0, q.value("graphics/windowMode", 0).toInt(), 2);
    if (m_windowMode != 0) QTimer::singleShot(0, this, [this] { applyWindowMode(m_windowMode); }); // once the window exists
}

std::unique_ptr<UiScreen> GameWindow::buildGraphicsScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "GRAPHICS";
    auto* win = s->add<UiButton>(QString("WINDOW: %1").arg(kWindowModeNames[m_windowMode]));
    win->onActivate = [this, win] {
        applyWindowMode((m_windowMode + 1) % 3);
        win->label = QString("WINDOW: %1").arg(kWindowModeNames[m_windowMode]);
        update();
    };
    auto* scale = s->add<UiButton>(QString("RENDER SCALE: %1 PX").arg(m_engine.getPlayer().pixelSize));
    scale->onActivate = [this, scale] {
        const int cur = m_engine.getPlayer().pixelSize;
        int idx = 0;
        for (int i = 0; i < 5; ++i)
            if (kPixelSizes[i] == cur) idx = i;
        const int next = kPixelSizes[(idx + 1) % 5];
        m_engine.getPlayerMutable().pixelSize = next;
        QSettings().setValue("graphics/pixelSize", next);
        scale->label = QString("RENDER SCALE: %1 PX").arg(next);
        update();
    };
    s->add<UiToggle>("CRT SCANLINES", m_engine.getPlayer().crtScanlines, [this](bool v) {
        m_engine.getPlayerMutable().crtScanlines = v;
        QSettings().setValue("graphics/crt", v);
    });
    s->add<UiToggle>("POST EFFECTS", m_postFx, [this](bool v) {
        m_postFx = v;
        QSettings().setValue("graphics/postfx", v);
    });
    s->add<UiButton>("BACK", [this] { m_ui.popLater(); });
    return s;
}

// ---------------- Gameplay

std::unique_ptr<UiScreen> GameWindow::buildGameplayScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "GAMEPLAY";
    s->add<UiToggle>("SPEED IN MPH", m_mph, [this](bool v) {
        m_mph = v;
        QSettings().setValue("gameplay/mph", v);
    });
    s->add<UiButton>("BACK", [this] { m_ui.popLater(); });
    return s;
}

// ---------------- Accessibility (plan G15): the same switches as before, now on their own page

std::unique_ptr<UiScreen> GameWindow::buildAccessibilityScreen() {
    auto s = std::make_unique<UiScreen>();
    s->title = "ACCESSIBILITY";
    auto* hud = s->add<UiSlider>("HUD SIZE", 75.0, 150.0, 25.0, m_hudScale * 100.0, [this](qreal v) {
        m_hudScale = v / 100.0;
        QSettings().setValue("access/hudScale", m_hudScale);
    });
    hud->suffix = "%";
    hud->showValue = true;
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
    s->add<UiButton>("BACK", [this] { m_ui.popLater(); });
    return s;
}

// ---------------- Shared page layout (Home and the pause menu)

// Lays the page out in one column from topY and paints it. Returns the row height so callers can place text below.
int GameWindow::paintUiPage(QPainter& p, UiScreen* top, int topY) {
    const int w = width(), h = height();
    if (top->title == "CONTROLS") syncControlsScreen(top);
    const int itemH = qBound(18, (h - topY - 70) * 4 / (5 * qMax(1, top->count())), 60); // long lists shrink to fit
    const int colW = qMin(420, w - 80);
    top->layoutColumn(QRect((w - colW) / 2, topY, colW, itemH), itemH, qMax(3, itemH / 4));
    top->paint(p);

    if (top->title == "CONTROLS") {
        p.setFont(QFont("Arial", 11, QFont::Bold));
        p.setPen(m_rebindNote.isEmpty() ? QColor(140, 160, 185) : QColor(255, 210, 65));
        const QString line = m_rebindNote.isEmpty()
                                 ? QStringLiteral("Fixed keys: Esc pauses, Enter confirms, arrows and W A S D move through menus. Changes save at once.")
                                 : m_rebindNote;
        p.drawText(QRect(0, topY - 34, w, 26), Qt::AlignCenter, line);
    }
    return itemH;
}
