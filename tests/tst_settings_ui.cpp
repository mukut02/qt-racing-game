#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "AudioSynthesizer.h"
#include "GameWindow.h"
#include "KeyBindings.h"
#include "PlayerProfile.h"
#include "Widgets.h"

// G10 / G12: the Settings pages (controls, audio, graphics), key rebinding with conflicts and swap, persisted values,
// and the network status badge. Settings go to a temporary folder, never to the player's own configuration.
class TstSettingsUi : public QObject {
    Q_OBJECT

    static void pump(int ms) {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Moves the focus of the top screen (any page) to the first button whose label starts with `prefix`.
    static void focusLabel(GameWindow& w, const QString& prefix) {
        for (int i = 0; i < 40 && !w.homeFocusLabel().startsWith(prefix); ++i) QTest::keyClick(&w, Qt::Key_Down);
        QVERIFY2(w.homeFocusLabel().startsWith(prefix), qPrintable(w.homeFocusLabel()));
    }

    // Title, then Home, then Settings, then the named page (Home focus starts on Quick Race).
    static void openSettingsPage(GameWindow& w, const QString& page) {
        QTest::keyClick(&w, Qt::Key_Return); // leaves the title
        pump(50);
        focusLabel(w, "SETTINGS");
        QTest::keyClick(&w, Qt::Key_Return);
        focusLabel(w, page);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(50);
    }

private slots:
    void initTestCase() {
        static QTemporaryDir settingsDir;
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settingsDir.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
        QFile::remove(PlayerProfile::databaseFilePath());
    }

    void init() { QSettings().clear(); } // every test starts with default settings

    // ---- key bindings (no window)

    void defaultsMatchTheShippedBindings() {
        KeyBindings kb;
        QVERIFY(kb.isDefault());
        int rebindable = 0;
        for (const KeyAction& a : kb.actions()) {
            if (!a.rebindable) continue;
            ++rebindable;
            QCOMPARE(a.primary, a.defaultPrimary);
            QVERIFY2(a.defaultPrimary != 0, qPrintable(a.id));
        }
        QVERIFY(rebindable >= 18);
        QCOMPARE(kb.canonicalKey(Qt::Key_W), int(Qt::Key_W));
        QCOMPARE(kb.canonicalKey(Qt::Key_Up), int(Qt::Key_Up));
        QCOMPARE(kb.canonicalKey(Qt::Key_Escape), int(Qt::Key_Escape));
        QCOMPARE(KeyBindings::keyName(Qt::Key_Space), QString("Space"));
        QCOMPARE(KeyBindings::keyCode("F5"), int(Qt::Key_F5));
    }

    void rebindMovesTheActionAndFreesTheOldKey() {
        KeyBindings kb;
        const int throttle = kb.indexOf("throttle");
        QVERIFY(throttle >= 0);
        QVERIFY(kb.setPrimary(throttle, Qt::Key_Semicolon));
        QCOMPARE(kb.actions()[throttle].primary, int(Qt::Key_Semicolon));
        // The new key drives the throttle, the old default does nothing, and the secondary key still works.
        QCOMPARE(kb.canonicalKey(Qt::Key_Semicolon), int(Qt::Key_W));
        bool dropped = false;
        kb.canonicalKey(Qt::Key_W, &dropped);
        QVERIFY(dropped);
        QCOMPARE(kb.canonicalKey(Qt::Key_Up), int(Qt::Key_Up));
        QVERIFY(!kb.isDefault());
    }

    void conflictIsDetectedAndRefusedWithoutSwap() {
        KeyBindings kb;
        const int brake = kb.indexOf("brake");
        const int steerLeft = kb.indexOf("steer_left");
        const KeyBindings::Conflict c = kb.conflictFor(brake, Qt::Key_D); // D is Steer right
        QVERIFY(c.any);
        QVERIFY(c.swappable);
        QCOMPARE(c.label, QString("Steer right"));
        QVERIFY(!kb.setPrimary(brake, Qt::Key_D)); // refused without swap
        QCOMPARE(kb.actions()[brake].primary, int(Qt::Key_S));

        // Up is a fixed secondary key of Accelerate: it cannot be taken, even though it is not a primary.
        const KeyBindings::Conflict fixed = kb.conflictFor(steerLeft, Qt::Key_Up);
        QVERIFY(fixed.any);
        QVERIFY(!fixed.swappable);
        // Escape belongs to the menus.
        QVERIFY(kb.conflictFor(brake, Qt::Key_Escape).any);
        QVERIFY(!kb.setPrimary(brake, Qt::Key_Escape, true));
    }

    void swapTradesThePrimaryKeys() {
        KeyBindings kb;
        const int brake = kb.indexOf("brake");
        const int right = kb.indexOf("steer_right");
        QVERIFY(kb.setPrimary(brake, Qt::Key_D, true));
        QCOMPARE(kb.actions()[brake].primary, int(Qt::Key_D));
        QCOMPARE(kb.actions()[right].primary, int(Qt::Key_S));
        // Pressing S now steers right; pressing D brakes.
        QCOMPARE(kb.canonicalKey(Qt::Key_S), int(Qt::Key_D));
        QCOMPARE(kb.canonicalKey(Qt::Key_D), int(Qt::Key_S));
    }

    void resetRestoresDefaultsAndClearsTheSavedKeys() {
        KeyBindings kb;
        QVERIFY(kb.setPrimary(kb.indexOf("throttle"), Qt::Key_Semicolon));
        QVERIFY(QSettings().contains("keys/throttle"));
        kb.resetDefaults();
        QVERIFY(kb.isDefault());
        QVERIFY(!QSettings().contains("keys/throttle"));
    }

    void rebindPersistsAcrossInstances() {
        {
            KeyBindings kb;
            QVERIFY(kb.setPrimary(kb.indexOf("handbrake"), Qt::Key_Semicolon));
        }
        KeyBindings again; // a new session reads "keys/handbrake" back
        QCOMPARE(again.actions()[again.indexOf("handbrake")].primary, int(Qt::Key_Semicolon));
        QCOMPARE(QSettings().value("keys/handbrake").toString(), QString(";"));
    }

    // ---- audio (the mixer and its saved values)

    void audioVolumesRoundTrip() {
        MixerSettings m;
        m.master = 0.4;
        m.music = 0.25;
        m.engine = 0.8;
        m.sfx = 0.6;
        m.muted = true;
        {
            AudioSynthesizer a;
            a.initialize();
            a.setVolumes(m); // saves audio/* to QSettings
        }
        QCOMPARE(QSettings().value("audio/master").toDouble(), 0.4);
        AudioSynthesizer b;
        b.initialize();
        QCOMPARE(b.volumes().master, 0.4);
        QCOMPARE(b.volumes().music, 0.25);
        QCOMPARE(b.volumes().engine, 0.8);
        QCOMPARE(b.volumes().sfx, 0.6);
        QVERIFY(b.volumes().muted);
    }

    // ---- UI kit: deferred pop

    void popLaterRemovesTheScreenAfterItsCallbackReturns() {
        UiStack st;
        auto base = std::make_unique<UiScreen>();
        base->title = "BASE";
        st.push(std::move(base));
        auto page = std::make_unique<UiScreen>();
        page->title = "PAGE";
        page->add<UiButton>("BACK", [&st] { st.popLater(); });
        st.push(std::move(page));
        QCOMPARE(st.depth(), 2);
        st.handleKey(Qt::Key_Return); // the BACK button runs; the page is removed after it returns
        QCOMPARE(st.depth(), 1);
        QCOMPARE(st.top()->title, QString("BASE"));
    }

    // ---- the window: Home -> Settings -> pages (keys, as a player would press them)

    void controlsRebindWithConflictSwapAndReset() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(100);
        openSettingsPage(w, "CONTROLS");
        QVERIFY(w.homeFocusLabel().startsWith("Accelerate"));

        // Accelerate to ';': the row changes and the new key drives the throttle.
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.isRebinding());
        QTest::keyClick(&w, Qt::Key_Semicolon);
        QVERIFY(!w.isRebinding());
        QCOMPARE(w.keyBindings().actions()[w.keyBindings().indexOf("throttle")].primary, int(Qt::Key_Semicolon));
        QVERIFY(w.homeFocusLabel().contains(";"));

        // Brake to D: D is Steer right, so the player is offered a swap and nothing changes yet.
        focusLabel(w, "Brake");
        QTest::keyClick(&w, Qt::Key_Return);
        QTest::keyClick(&w, Qt::Key_D);
        QVERIFY(w.isRebinding());
        QVERIFY2(w.rebindNote().contains("Press Enter to swap"), qPrintable(w.rebindNote()));
        QCOMPARE(w.keyBindings().actions()[w.keyBindings().indexOf("brake")].primary, int(Qt::Key_S));
        QTest::keyClick(&w, Qt::Key_Return); // Enter accepts the swap
        QVERIFY(!w.isRebinding());
        QCOMPARE(w.keyBindings().actions()[w.keyBindings().indexOf("brake")].primary, int(Qt::Key_D));
        QCOMPARE(w.keyBindings().actions()[w.keyBindings().indexOf("steer_right")].primary, int(Qt::Key_S));

        // Esc while waiting for a key cancels it and does not leave the page.
        focusLabel(w, "Handbrake");
        QTest::keyClick(&w, Qt::Key_Return);
        QTest::keyClick(&w, Qt::Key_Escape);
        QVERIFY(!w.isRebinding());
        QCOMPARE(w.keyBindings().actions()[w.keyBindings().indexOf("handbrake")].primary, int(Qt::Key_Space));
        QVERIFY(w.homeFocusLabel().startsWith("Handbrake"));

        // Reset to defaults: every row is back and nothing is saved.
        focusLabel(w, "RESET");
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.keyBindings().isDefault());
        QVERIFY(!QSettings().contains("keys/throttle"));
    }

    void graphicsPagesApply() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(100);
        openSettingsPage(w, "GRAPHICS");
        QCOMPARE(w.windowMode(), 0);

        // The window mode cycles WINDOWED -> BORDERLESS -> FULLSCREEN -> WINDOWED and is applied to the window.
        focusLabel(w, "WINDOW");
        QTest::keyClick(&w, Qt::Key_Return);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.windowMode(), 2);
        QVERIFY(w.windowState().testFlag(Qt::WindowFullScreen));
        QCOMPARE(QSettings().value("graphics/windowMode").toInt(), 2);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.windowMode(), 0);
        QVERIFY(!w.windowState().testFlag(Qt::WindowFullScreen));

        // Render scale steps through the pixel presets and drives the renderer.
        focusLabel(w, "RENDER SCALE");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.getEngine().getPlayer().pixelSize, 2);
        QCOMPARE(QSettings().value("graphics/pixelSize").toInt(), 2);

        // CRT scanlines and post effects are switches that save at once.
        focusLabel(w, "CRT SCANLINES");
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.getEngine().getPlayer().crtScanlines);
        QVERIFY(QSettings().value("graphics/crt").toBool());
        focusLabel(w, "POST EFFECTS");
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(!w.postFxOn());
        QVERIFY(!QSettings().value("graphics/postfx").toBool());

        // A new session starts with the saved pixel size and CRT state.
        GameWindow again;
        QCOMPARE(again.getEngine().getPlayer().pixelSize, 2);
        QVERIFY(again.getEngine().getPlayer().crtScanlines);
        QSettings().setValue("graphics/windowMode", 0);
    }

    // Plan R4: SCALING cycles INTEGER -> STRETCH (SMOOTH), saves at once, and a new session reads the saved mode.
    // Plan R6: F11 toggles full screen and returns to the last windowed mode; the mode is saved; F11 cannot be rebound.
    void f11TogglesFullScreenAndIsReserved() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(100);
        QCOMPARE(w.windowMode(), 0);
        QTest::keyClick(&w, Qt::Key_F11);
        QCOMPARE(w.windowMode(), 2);
        QVERIFY(w.windowState().testFlag(Qt::WindowFullScreen));
        QCOMPARE(QSettings().value("graphics/windowMode").toInt(), 2);
        QTest::keyClick(&w, Qt::Key_F11);
        QCOMPARE(w.windowMode(), 0);
        QVERIFY(!w.windowState().testFlag(Qt::WindowFullScreen));
        QCOMPARE(QSettings().value("graphics/windowMode").toInt(), 0);

        // From borderless (set on the Graphics page), F11 goes to full screen and back to borderless, not to windowed.
        openSettingsPage(w, "GRAPHICS");
        focusLabel(w, "WINDOW");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.windowMode(), 1);
        QTest::keyClick(&w, Qt::Key_F11);
        QCOMPARE(w.windowMode(), 2);
        QTest::keyClick(&w, Qt::Key_F11);
        QCOMPARE(w.windowMode(), 1);
        QCOMPARE(QSettings().value("graphics/windowMode").toInt(), 1);

        KeyBindings kb;
        const int throttle = kb.indexOf("throttle");
        QVERIFY(!kb.setPrimary(throttle, Qt::Key_F11, true));
        QVERIFY(kb.conflictFor(throttle, Qt::Key_F11).any);
        QCOMPARE(kb.actions()[throttle].primary, int(Qt::Key_W));
    }

    void scalingModeCyclesAndPersists() {
        {
            GameWindow w;
            w.resize(1280, 720);
            w.show();
            pump(100);
            openSettingsPage(w, "GRAPHICS");
            QCOMPARE(w.scaleMode(), 0);
            focusLabel(w, "SCALING");
            QTest::keyClick(&w, Qt::Key_Return);
            QCOMPARE(w.scaleMode(), 1);
            QCOMPARE(QSettings().value("graphics/scaleMode").toInt(), 1);
            QVERIFY2(w.homeFocusLabel().contains("STRETCH"), qPrintable(w.homeFocusLabel()));
            QTest::keyClick(&w, Qt::Key_Return);
            QCOMPARE(w.scaleMode(), 0);
            QCOMPARE(QSettings().value("graphics/scaleMode").toInt(), 0);
            QTest::keyClick(&w, Qt::Key_Return);
            QCOMPARE(w.scaleMode(), 1);
        }
        GameWindow again; // a new session starts in the saved mode
        QCOMPARE(again.scaleMode(), 1);
        QSettings().setValue("graphics/scaleMode", 7); // out-of-range values are clamped
        GameWindow clamped;
        QCOMPARE(clamped.scaleMode(), 1);
    }

    // Plan G10: the Gameplay page sets the default difficulty and the steering assist, and a new session starts there.
    void gameplayDefaultsApplyAndPersist() {
        {
            GameWindow w;
            w.resize(1280, 720);
            w.show();
            pump(100);
            QCOMPARE(int(w.getEngine().getDifficulty()), int(GameDifficulty(DIFFICULTY_NORMAL)));
            QVERIFY(!w.getEngine().getPlayer().adasEnabled);
            openSettingsPage(w, "GAMEPLAY");
            focusLabel(w, "STEERING ASSIST");
            QTest::keyClick(&w, Qt::Key_Return);
            QVERIFY(w.getEngine().getPlayer().adasEnabled);
            QCOMPARE(QSettings().value("gameplay/assist").toBool(), true);
        }
        QSettings().setValue("gameplay/difficulty", int(DIFFICULTY_PRO));
        GameWindow again; // a new session starts with both
        QCOMPARE(int(again.getEngine().getDifficulty()), int(DIFFICULTY_PRO));
        QVERIFY(again.getEngine().getPlayer().adasEnabled);
        QSettings().setValue("gameplay/difficulty", 9); // out of range is ignored
        GameWindow clamped;
        QVERIFY(int(clamped.getEngine().getDifficulty()) <= int(DIFFICULTY_PRO));
    }

    // Plan R5: under QT_SCALE_FACTOR=2 the pixel-preset frame is rendered at device pixels, and each low-res pixel is
    // pSize logical pixels (pSize x DPR device pixels) with no blur. Skipped at DPR 1, where the other tests cover it.
    void hidpiPixelBlocksAreDeviceAligned() {
        QSettings().setValue("graphics/pixelSize", 2);
        GameWindow w;
        w.resize(640, 360);
        w.show();
        pump(100);
        const qreal dpr = w.devicePixelRatioF();
        if (qFuzzyCompare(dpr, 1.0)) QSKIP("run with QT_SCALE_FACTOR=2 to check the HiDPI frame");
        QCOMPARE(dpr, 2.0);
        w.setShowMainMenu(false);
        QTest::keyClick(&w, Qt::Key_Return); // leaves the title
        pump(60);
        const QImage img = w.grab().toImage();
        QCOMPARE(img.size(), w.size() * 2);     // the window in device pixels
        QCOMPARE(img.devicePixelRatio(), 2.0); // a DPR-2 grab: img.size() is in device pixels
        // Pixel blocks: 2 logical px x DPR 2 = 4 device px, aligned at 0 (the fit is exact at 4x).
        long mismatches = 0;
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                if (img.pixel(x, y) != img.pixel(x - x % 4, y - y % 4)) ++mismatches;
            }
        }
        QVERIFY2(mismatches < img.width() * img.height() / 100, qPrintable(QString::number(mismatches)));
    }

    // Plan R9: the three presets write their values to QSettings, the engine, the renderer and the loop timer; the
    // draw distance and frame cap buttons cycle; a new session starts with the saved values; no saved value is the High default.
    void graphicsPresetsAndPerformanceKnobs() {
        {
            GameWindow w;
            QCOMPARE(w.drawSegments(), 80);
            QCOMPARE(w.frameCapFps(), 120);
            QCOMPARE(w.frameCapMs(), 8);
        }
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(100);
        openSettingsPage(w, "GRAPHICS");

        focusLabel(w, "PRESET: LOW");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.getEngine().getPlayer().pixelSize, 2);
        QCOMPARE(QSettings().value("graphics/pixelSize").toInt(), 2);
        QCOMPARE(w.drawSegments(), 50);
        QCOMPARE(QSettings().value("graphics/drawSegments").toInt(), 50);
        QCOMPARE(w.sceneryDensity(), 2);
        QCOMPARE(QSettings().value("graphics/sceneryDensity").toInt(), 2);
        QVERIFY(!w.postFxOn());
        QVERIFY(!QSettings().value("graphics/postfx").toBool());
        QCOMPARE(w.frameCapFps(), 60);
        QCOMPARE(w.frameCapMs(), 16);
        QCOMPARE(QSettings().value("graphics/frameCap").toInt(), 60);

        focusLabel(w, "PRESET: MEDIUM");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.getEngine().getPlayer().pixelSize, 1);
        QCOMPARE(w.drawSegments(), 65);
        QCOMPARE(w.sceneryDensity(), 1);
        QVERIFY(w.postFxOn());
        QVERIFY(QSettings().value("graphics/postfx").toBool());
        QCOMPARE(w.frameCapFps(), 60);
        QCOMPARE(QSettings().value("graphics/drawSegments").toInt(), 65);

        focusLabel(w, "PRESET: HIGH");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.getEngine().getPlayer().pixelSize, 1);
        QCOMPARE(w.drawSegments(), 80);
        QCOMPARE(w.sceneryDensity(), 0);
        QVERIFY(w.postFxOn());
        QCOMPARE(w.frameCapFps(), 120);
        QCOMPARE(w.frameCapMs(), 8);
        QCOMPARE(QSettings().value("graphics/frameCap").toInt(), 120);

        // The scenery button cycles FULL -> HALF -> SPARSE -> FULL and saves the level.
        focusLabel(w, "SCENERY");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.sceneryDensity(), 1);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.sceneryDensity(), 2);
        QCOMPARE(QSettings().value("graphics/sceneryDensity").toInt(), 2);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.sceneryDensity(), 0);

        // The draw distance and frame cap buttons cycle: 80 -> 50 -> 65 -> 80 and 120 -> 60 -> 30 -> 120.
        focusLabel(w, "DRAW DISTANCE");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.drawSegments(), 50);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.drawSegments(), 65);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.drawSegments(), 80);
        focusLabel(w, "FRAME CAP");
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.frameCapFps(), 60);
        QCOMPARE(w.frameCapMs(), 16);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.frameCapFps(), 30);
        QCOMPARE(w.frameCapMs(), 33);
        QCOMPARE(QSettings().value("graphics/frameCap").toInt(), 30);
        QTest::keyClick(&w, Qt::Key_Return);
        QCOMPARE(w.frameCapFps(), 120);

        // A new session starts with the saved values.
        focusLabel(w, "PRESET: LOW");
        QTest::keyClick(&w, Qt::Key_Return);
        GameWindow again;
        QCOMPARE(again.drawSegments(), 50);
        QCOMPARE(again.frameCapFps(), 60);
        QCOMPARE(again.frameCapMs(), 16);
        QCOMPARE(again.getEngine().getPlayer().pixelSize, 2);
    }

    void audioPageChangesTheBusesAndSavesThem() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(100);
        openSettingsPage(w, "AUDIO");
        // Master is the first row and has the focus: Left lowers it by one 5-point step and saves it at once.
        QCOMPARE(w.homeFocusLabel(), QString("MASTER"));
        QTest::keyClick(&w, Qt::Key_Left);
        QCOMPARE(QSettings().value("audio/master").toDouble(), 0.95);
        QVERIFY(w.homeFocusLabel().startsWith("MASTER"));
    }

    void networkBadgeReflectsTheServerWithoutCalling() {
        GameWindow w; // building the window must not call the network
        QVERIFY(!w.netCallActive());
        QVERIFY2(w.networkBadgeText().startsWith("NOT CHECKED"), qPrintable(w.networkBadgeText()));
        QVERIFY(!w.netCallFailed());
        // With no server configured the badge is offline, whatever the last call did.
        NetworkManager::instance().setRelayServerEndpoint(QString());
        NetworkManager::instance().setRemoteHostEndpoint(QString());
        QColor c;
        QVERIFY2(w.networkBadgeText(&c).startsWith("OFFLINE: no server"), qPrintable(w.networkBadgeText()));
        QCOMPARE(c, QColor(255, 170, 80));
    }

    // Writes one PNG per settings page to $APEX_SHOT_DIR for a visual check. Skipped unless that variable is set.
    void renderSettingsPagesWhenAsked() {
        const QString dir = qEnvironmentVariable("APEX_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("set APEX_SHOT_DIR to write the settings page PNGs");
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(100);
        auto shot = [&](const QString& name) {
            pump(40);
            QVERIFY(w.grab().save(dir + "/" + name + ".png"));
        };
        QTest::keyClick(&w, Qt::Key_Return);
        pump(50);
        shot("home");
        focusLabel(w, "SETTINGS");
        QTest::keyClick(&w, Qt::Key_Return);
        shot("settings_root");
        focusLabel(w, "CONTROLS");
        QTest::keyClick(&w, Qt::Key_Return);
        shot("controls");
        QTest::keyClick(&w, Qt::Key_Return); // Accelerate waits for a key
        QTest::keyClick(&w, Qt::Key_Escape);
        focusLabel(w, "Steer left");
        QTest::keyClick(&w, Qt::Key_Return);
        QTest::keyClick(&w, Qt::Key_D); // Steer right's key: a swap is offered
        shot("controls_conflict");
        QTest::keyClick(&w, Qt::Key_Escape);
        QTest::keyClick(&w, Qt::Key_Escape); // back to the root
        focusLabel(w, "AUDIO");
        QTest::keyClick(&w, Qt::Key_Return);
        shot("audio");
        QTest::keyClick(&w, Qt::Key_Escape);
        focusLabel(w, "GRAPHICS");
        QTest::keyClick(&w, Qt::Key_Return);
        shot("graphics");
        QTest::keyClick(&w, Qt::Key_Escape);
        focusLabel(w, "ACCESSIBILITY");
        QTest::keyClick(&w, Qt::Key_Return);
        shot("accessibility");

        // The same pages from the pause menu, during a race.
        GameWindow race;
        race.resize(1280, 720);
        race.show();
        pump(100);
        race.setShowMainMenu(false);
        QTest::keyClick(&race, Qt::Key_Escape);
        for (int i = 0; i < 3; ++i) QTest::keyClick(&race, Qt::Key_Down);
        QTest::keyClick(&race, Qt::Key_Return);
        pump(40);
        QVERIFY(race.grab().save(dir + "/pause_settings.png"));
    }

    // Writes the Graphics page and pixel-preset race frames in both scale modes to $APEX_SHOT_DIR. Skipped unless set.
    void renderScalingFramesWhenAsked() {
        const QString dir = qEnvironmentVariable("APEX_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("set APEX_SHOT_DIR to write the scaling frames");
        auto frame = [&](const QString& name, int w0, int h0, int pixel, int scaleMode) {
            QSettings().clear();
            QSettings().setValue("graphics/pixelSize", pixel);
            QSettings().setValue("graphics/scaleMode", scaleMode);
            GameWindow g;
            g.resize(w0, h0);
            g.show();
            pump(100);
            QTest::keyClick(&g, Qt::Key_Return); // leaves the title
            pump(50);
            g.setShowMainMenu(false);
            pump(200);
            QVERIFY(g.grab().save(dir + "/" + name + ".png"));
        };
        frame("race_p2_integer_1280x720", 1280, 720, 2, 0);
        frame("race_p2_stretch_1280x720", 1280, 720, 2, 1);
        frame("race_p3_integer_1100x700", 1100, 700, 3, 0);
        frame("race_p3_stretch_1100x700", 1100, 700, 3, 1);
        QSettings().clear();
        GameWindow g;
        g.resize(1280, 720);
        g.show();
        pump(100);
        openSettingsPage(g, "GRAPHICS");
        focusLabel(g, "SCALING");
        QTest::keyClick(&g, Qt::Key_Down); // keep the focus off the button that is about to change
        QTest::keyClick(&g, Qt::Key_Up);
        pump(40);
        QVERIFY(g.grab().save(dir + "/graphics_page.png"));
        QSettings().clear();
    }

    void pauseMenuReachesTheSettingsPages() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(100);
        w.setShowMainMenu(false); // driving, not in a menu
        QTest::keyClick(&w, Qt::Key_Escape);
        QVERIFY(w.isPauseOpen());
        for (int i = 0; i < 3; ++i) QTest::keyClick(&w, Qt::Key_Down); // Resume, Restart, Controls, Settings
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.isPauseSettingsShown());
        QTest::keyClick(&w, Qt::Key_Escape); // back from the root settings page
        QVERIFY(w.isPauseOpen());
        QVERIFY(!w.isPauseSettingsShown());
    }
};

QTEST_MAIN(TstSettingsUi)
#include "tst_settings_ui.moc"
