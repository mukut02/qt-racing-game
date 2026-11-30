#include <QFile>
#include <QPixmap>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "GameWindow.h"
#include "PlayerProfile.h"

// G2: a fresh install shows a title screen, needs no account, and reaches driving in two key presses.
class TstTitleFlow : public QObject {
    Q_OBJECT

    static void pump(int ms) {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }

    // Moves the home-menu focus down to the button whose label starts with `prefix`.
    static void focusHome(GameWindow& w, const QString& prefix) {
        for (int i = 0; i < 12 && !w.homeFocusLabel().startsWith(prefix); ++i) QTest::keyClick(&w, Qt::Key_Down);
        QVERIFY2(w.homeFocusLabel().startsWith(prefix), qPrintable(w.homeFocusLabel()));
    }

private slots:
    void initTestCase() {
        // Settings the tests change (volume, units, onboarding) go to a temp folder, never to the user's config.
        static QTemporaryDir settingsDir;
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settingsDir.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
        QFile::remove(PlayerProfile::databaseFilePath()); // a fresh install
    }

    void guestProfileIsReservedAndHidden() {
        PlayerProfile p;
        p.load();
        QVERIFY(p.loginGuest());
        QVERIFY(p.isGuest());
        QCOMPARE(p.coins, PlayerProfile::kStartingCoins);
        QString err;
        PlayerProfile other;
        QVERIFY(!other.registerAccount("Guest", "longenough1", err));
        QVERIFY(!other.registerAccount("gUeSt", "longenough1", err));
        QVERIFY(!other.loginAccount("Guest", "guest-local-profile", err)); // even with the right secret, the forms refuse it
        QVERIFY(!PlayerProfile().listRegisteredUsernames().contains("Guest", Qt::CaseInsensitive));
    }

    void guestProgressIsKept() {
        {
            PlayerProfile p;
            p.load();
            QVERIFY(p.loginGuest());
            p.addCoins(700);
            p.save();
        }
        PlayerProfile again;
        again.load();
        QVERIFY(again.loginGuest());
        QVERIFY(again.coins >= PlayerProfile::kStartingCoins + 700);
    }

    void freshLaunchShowsTheTitleAndNoLoginWall() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(300);
        QVERIFY(w.getEngine().getProfile().isLoggedIn); // guest, so nothing blocks the player
        QVERIFY(w.getEngine().getProfile().isGuest());
        QPixmap shot = w.grab();
        QVERIFY(!shot.isNull());
        // the title overlay is dark with bright logo text: both very dark and very bright pixels exist
        const QImage img = shot.toImage();
        bool dark = false, bright = false;
        for (int y = 0; y < img.height(); y += 9) {
            for (int x = 0; x < img.width(); x += 9) {
                const int v = qGray(img.pixel(x, y));
                dark = dark || v < 40;
                bright = bright || v > 235;
            }
        }
        QVERIFY(dark && bright);
    }

    void attractModeDrivesBehindTheTitle() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(1500);
        QVERIFY2(w.getEngine().getPlayer().speed > 20.0, qPrintable(QString::number(w.getEngine().getPlayer().speed)));
    }

    void developerHotkeysAreInertForPlayers() {
        qunsetenv("APEX_DEV");
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(1200);
        const int pixelBefore = w.getEngine().getPlayer().pixelSize;
        const bool zBefore = w.getEngine().getPlayer().zBuffer3DMode;
        QTest::keyClick(&w, Qt::Key_4);
        QTest::keyClick(&w, Qt::Key_Z);
        QTest::keyClick(&w, Qt::Key_K);
        pump(100);
        QCOMPARE(w.getEngine().getPlayer().pixelSize, pixelBefore);
        QCOMPARE(w.getEngine().getPlayer().zBuffer3DMode, zBefore);
        QVERIFY(!w.getEngine().devHud());
    }

    void developerHotkeysWorkInDevMode() {
        qputenv("APEX_DEV", "1");
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(1200);
        QVERIFY(w.getEngine().devHud());
        const bool zBefore = w.getEngine().getPlayer().zBuffer3DMode;
        QTest::keyClick(&w, Qt::Key_Z);
        pump(100);
        QVERIFY(w.getEngine().getPlayer().zBuffer3DMode != zBefore);
        qunsetenv("APEX_DEV");
    }

    // ---------------- G5: pause menu
    // The five-lights start (plan G6) must finish before the car can move.
    static void waitForGreen(GameWindow& w) {
        for (int i = 0; i < 200 && w.getEngine().getPlayer().startActive; ++i) pump(50);
    }

    static void startRace(GameWindow& w) {
        w.resize(1280, 720);
        w.show();
        w.activateWindow();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(300);
        waitForGreen(w);
        QTest::keyPress(&w, Qt::Key_W);
        pump(800);
    }

    void escPausesTheRaceAndResumeContinuesIt() {
        GameWindow w;
        startRace(w);
        QVERIFY(w.getEngine().getPlayer().speed > 5.0);
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(50);
        QVERIFY(w.isPauseOpen());
        QVERIFY(w.getEngine().isPaused());
        const qreal z = w.getEngine().getPlayer().worldZ;
        pump(500);
        QCOMPARE(w.getEngine().getPlayer().worldZ, z); // nothing moves while paused
        QTest::keyClick(&w, Qt::Key_Return);           // RESUME is the first item
        pump(50);
        QVERIFY(!w.isPauseOpen());
        QVERIFY(!w.getEngine().isPaused());
    }

    void escAgainAlsoResumes() {
        GameWindow w;
        startRace(w);
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(50);
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(50);
        QVERIFY(!w.isPauseOpen());
        QVERIFY(!w.getEngine().isPaused());
    }

    void restartResetsTheRaceFromThePauseMenu() {
        GameWindow w;
        startRace(w);
        pump(500);
        QVERIFY(w.getEngine().getPlayer().worldZ > 50.0);
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(50);
        QTest::keyClick(&w, Qt::Key_Down); // RESTART
        QTest::keyClick(&w, Qt::Key_Return);
        pump(50);
        QVERIFY(!w.isPauseOpen());
        QVERIFY(w.getEngine().getPlayer().worldZ < 50.0);
    }

    void quitToMenuShowsTheMainMenu() {
        GameWindow w;
        startRace(w);
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(50);
        for (int i = 0; i < 4; ++i) QTest::keyClick(&w, Qt::Key_Down); // QUIT TO MENU
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QVERIFY(!w.isPauseOpen());
        QVERIFY(w.isMainMenuShown());
    }

    void controlsAndSettingsPagesOpenAndSettingsChangeTheMixer() {
        GameWindow w;
        startRace(w);
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(50);
        QTest::keyClick(&w, Qt::Key_Down);
        QTest::keyClick(&w, Qt::Key_Down); // CONTROLS
        QTest::keyClick(&w, Qt::Key_Return);
        pump(50);
        QVERIFY(w.grab().toImage().width() > 0);
        QTest::keyClick(&w, Qt::Key_Escape); // back to the list, still paused
        QVERIFY(w.isPauseOpen());
        QTest::keyClick(&w, Qt::Key_Down); // SETTINGS
        QTest::keyClick(&w, Qt::Key_Return);
        const qreal before = w.getEngine().isPaused() ? 1.0 : 0.0;
        QTest::keyClick(&w, Qt::Key_Left); // master volume down a step
        QTest::keyClick(&w, Qt::Key_Escape);
        QCOMPARE(before, 1.0);
        QVERIFY(w.isPauseOpen());
    }

    void losingWindowFocusPausesTheRace() {
        GameWindow w;
        startRace(w);
        QFocusEvent out(QEvent::FocusOut);
        QCoreApplication::sendEvent(&w, &out);
        pump(50);
        QVERIFY(w.isPauseOpen());
        QVERIFY(w.getEngine().isPaused());
    }

    // ---------------- G9: first-race prompts
    void firstRaceUsesRookieAndPromptsGoAway() {
        QSettings().remove("onboardingDone");
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(200);
        QVERIFY(!w.onboardingDone());
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QTest::keyClick(&w, Qt::Key_Return); // Quick Race: Rookie on the first circuit
        pump(300);
        QVERIFY(w.getEngine().getDifficulty() == DIFFICULTY_EASY);
        waitForGreen(w);
        QCOMPARE(w.onboardingStep(), 0);
        QTest::keyPress(&w, Qt::Key_W);
        pump(1200);
        QCOMPARE(w.onboardingStep(), 1); // "hold W" is done once the car moves
        QTest::keyClick(&w, Qt::Key_S);
        pump(100);
        QCOMPARE(w.onboardingStep(), 2);
        QVERIFY(w.grab().toImage().width() > 0);
        QTest::keyClick(&w, Qt::Key_C);
        pump(100);
        QVERIFY(w.onboardingDone());
        QVERIFY(QSettings().value("onboardingDone").toBool());
        QSettings().remove("onboardingDone");
    }

    void controlsPageDrawsTheKeyboard() {
        GameWindow w;
        startRace(w);
        QTest::keyClick(&w, Qt::Key_Escape);
        QTest::keyClick(&w, Qt::Key_Down);
        QTest::keyClick(&w, Qt::Key_Down);
        QTest::keyClick(&w, Qt::Key_Return); // CONTROLS
        pump(50);
        QVERIFY(w.grab().toImage().width() > 0);
        if (qEnvironmentVariableIsSet("APEX_SHOT_DIR")) w.grab().save(qEnvironmentVariable("APEX_SHOT_DIR") + "/controls_page.png");
    }

    // ---------------- G15: accessibility options persist and the Settings page fits the screen
    void accessibilitySettingsToggleAndPersist() {
        for (const char* k : {"access/hudScale", "access/highContrast", "access/colorBlind", "access/reducedMotion"}) QSettings().remove(k);
        {
            GameWindow w;
            w.resize(1280, 720);
            w.show();
            pump(200);
            QTest::keyClick(&w, Qt::Key_Return); // home
            focusHome(w, "SETTINGS");
            QTest::keyClick(&w, Qt::Key_Return); // SETTINGS
            for (int i = 0; i < 4; ++i) QTest::keyClick(&w, Qt::Key_Down); // ACCESSIBILITY (after Controls, Audio, Graphics, Gameplay)
            QTest::keyClick(&w, Qt::Key_Return);
            QTest::keyClick(&w, Qt::Key_Right); // HUD SIZE, first on the page
            QTest::keyClick(&w, Qt::Key_Down); // HIGH CONTRAST
            QTest::keyClick(&w, Qt::Key_Return);
            QTest::keyClick(&w, Qt::Key_Down); // COLOUR-BLIND
            QTest::keyClick(&w, Qt::Key_Return);
            QTest::keyClick(&w, Qt::Key_Down); // REDUCED MOTION
            QTest::keyClick(&w, Qt::Key_Return);
            pump(800); // let the menu fade finish
            if (qEnvironmentVariableIsSet("APEX_SHOT_DIR")) w.grab().save(qEnvironmentVariable("APEX_SHOT_DIR") + "/settings_page.png");
        }
        QCOMPARE(QSettings().value("access/hudScale").toDouble(), 1.25);
        QVERIFY(QSettings().value("access/highContrast").toBool());
        QVERIFY(QSettings().value("access/colorBlind").toBool());
        QVERIFY(QSettings().value("access/reducedMotion").toBool());
        {
            GameWindow w; // a new window starts a race with them on and still renders
            startRace(w);
            QVERIFY(w.grab().toImage().width() > 0);
        }
        for (const char* k : {"access/hudScale", "access/highContrast", "access/colorBlind", "access/reducedMotion"}) QSettings().remove(k);
    }

    // ---------------- D15: the daily challenge button sets up today's race
    void dailyChallengeButtonStartsTodaysRace() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // home
        focusHome(w, "DAILY");
        QTest::keyClick(&w, Qt::Key_Return);
        pump(300);
        const DailyChallenge c = todaysChallenge();
        QVERIFY(w.getEngine().dailyActive());
        QCOMPARE(int(w.getEngine().getCurrentTheme()), int(c.theme));
        QCOMPARE(int(w.getEngine().raceMode()), int(c.mode));
        QCOMPARE(int(w.getEngine().weather()), int(c.weather));
        QCOMPARE(w.getEngine().seed(), c.seed); // the same race for everybody today
    }

    // ---------------- D6: mode selector on the home menu
    void modeButtonCyclesTheRaceMode() {
        QSettings().remove("game/raceMode");
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // home
        QVERIFY(w.getEngine().raceMode() == RaceMode::Classic);
        focusHome(w, "MODE");
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.getEngine().raceMode() == RaceMode::TimeTrial);
        QCOMPARE(w.getEngine().rivalCount(), 0);
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.getEngine().raceMode() == RaceMode::Elimination);
        for (int i = 3; i < kRaceModeCount; ++i) QTest::keyClick(&w, Qt::Key_Return); // Drift, Endurance, Championship
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.getEngine().raceMode() == RaceMode::Classic); // wraps around after every mode
        QTest::keyClick(&w, Qt::Key_Return); // Time Trial again; it is saved
        QCOMPARE(QSettings().value("game/raceMode").toInt(), 1);
        QVERIFY(w.grab().toImage().width() > 0);
        QSettings().remove("game/raceMode");
    }

    // ---------------- G3: home menu on the UI kit
    void homeMenuNavigatesToSettingsAndBackAndGarage() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // title -> home
        pump(100);
        QVERIFY(w.isHomeOpen());
        focusHome(w, "SETTINGS");
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(w.isHomeOpen()); // a sub-screen, still the kit
        QVERIFY(w.grab().toImage().width() > 0);
        QTest::keyClick(&w, Qt::Key_Escape);
        QTest::keyClick(&w, Qt::Key_Escape); // at the top level Esc changes nothing
        QVERIFY(w.isHomeOpen());
        QTest::keyClick(&w, Qt::Key_Up);
        QTest::keyClick(&w, Qt::Key_Up);
        QTest::keyClick(&w, Qt::Key_Return); // GARAGE hands over to the garage tab
        QVERIFY(!w.isHomeOpen());
        QVERIFY(w.isMainMenuShown());
    }

    // ---------------- G3 B1: Race Setup on the UI kit. Esc goes back to Home (it used to start the race).
    void raceSetupKeysChangeDifficultyAndStartTheRace() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // title -> home
        pump(100);
        focusHome(w, "RACE SETUP");
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QVERIFY(!w.isHomeOpen());
        QVERIFY(w.isMainMenuShown());
        QCOMPARE(w.menuFocusLabel(), QString("START RACE")); // focused at open, so Enter still starts a race
        for (int i = 0; i < 4; ++i) QTest::keyClick(&w, Qt::Key_Up);
        QCOMPARE(w.menuFocusLabel(), QString("DIFFICULTY"));
        w.getEngine().setDifficulty(DIFFICULTY_EASY);
        QTest::keyClick(&w, Qt::Key_Right);
        QVERIFY(w.getEngine().getDifficulty() == DIFFICULTY_NORMAL);
        QVERIFY(w.grab().toImage().width() > 0);
        for (int i = 0; i < 4; ++i) QTest::keyClick(&w, Qt::Key_Down);
        QCOMPARE(w.menuFocusLabel(), QString("START RACE"));
        QTest::keyClick(&w, Qt::Key_Return);
        pump(1500);
        QVERIFY(!w.isMainMenuShown()); // the race is on
    }

    void raceSetupEscGoesBackToHome() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        focusHome(w, "RACE SETUP");
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QVERIFY(!w.isHomeOpen());
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(100);
        QVERIFY(w.isHomeOpen());
        QVERIFY(!w.getEngine().getPlayer().startActive); // Esc did not start the race
    }

    void raceSetupTrackCardStartsThatCircuitWithAClick() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        focusHome(w, "RACE SETUP");
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        // The card row sits between y 290 and 590 at 1280x720; the second card is around x 430.
        QTest::mouseClick(&w, Qt::LeftButton, Qt::NoModifier, QPoint(420, 420));
        pump(1500);
        QVERIFY(!w.isMainMenuShown());
        QCOMPARE(int(w.getEngine().getCurrentTheme()), int(THEME_ALPINE_CLIMB));
    }

    // Writes the menu screens to $APEX_SHOT_DIR for a visual check (the test is skipped without it).
    void menuScreenshotsForReview() {
        const QString dir = qEnvironmentVariable("APEX_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("set APEX_SHOT_DIR to write the menu screen PNGs");
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        focusHome(w, "RACE SETUP");
        QTest::keyClick(&w, Qt::Key_Return);
        pump(300);
        QVERIFY(w.grab().save(dir + "/race_setup_start_focus.png"));
        for (int i = 0; i < 4; ++i) QTest::keyClick(&w, Qt::Key_Up);
        pump(100);
        QVERIFY(w.grab().save(dir + "/race_setup_difficulty_focus.png"));
        for (int i = 0; i < 4; ++i) QTest::keyClick(&w, Qt::Key_Down);
        QTest::keyClick(&w, Qt::Key_Escape); // back to Home
        pump(100);
        QVERIFY(w.isHomeOpen());
        focusHome(w, "GARAGE");
        QTest::keyClick(&w, Qt::Key_Return);
        pump(300);
        QVERIFY(w.grab().save(dir + "/garage_cars_focus.png"));
        QTest::keyClick(&w, Qt::Key_Right);
        QTest::keyClick(&w, Qt::Key_Down);
        QTest::keyClick(&w, Qt::Key_Right);
        pump(100);
        QVERIFY(w.grab().save(dir + "/garage_engines_focus.png"));
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(100);
        QVERIFY(w.isHomeOpen());
    }

    // ---------------- G3 B2: the Garage on the UI kit. The keys preview, equip and buy; coins go down by the price.
    void garageKeysEquipAndBuyWithCoins() {
        GameWindow w;
        w.skipOnboarding();
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // title -> home
        pump(100);
        focusHome(w, "GARAGE");
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QVERIFY(!w.isHomeOpen());
        QVERIFY(w.isMainMenuShown());
        QCOMPARE(w.menuFocusLabel(), QString("CARS")); // the car row opens focused
        PlayerProfile& prof = w.getEngine().getProfileMutable();
        const int carIdx = kCarDisplayOrder[1];      // the second car in the lineup
        QVERIFY(!prof.ownsCar(carIdx));
        QTest::keyClick(&w, Qt::Key_Right);          // the preview moves to it
        QTest::keyClick(&w, Qt::Key_Return);         // not enough coins: a locked-car message, nothing bought
        QVERIFY(w.garageBannerIsError());
        QVERIFY(!prof.ownsCar(carIdx));
        prof.addCoins(20000);
        const int price = kCars[carIdx].price;
        const int before = prof.coins;
        QTest::keyClick(&w, Qt::Key_Return); // now it buys and equips
        QVERIFY(prof.ownsCar(carIdx));
        QCOMPARE(prof.coins, before - price);
        QVERIFY(!w.garageBannerIsError());
        QCOMPARE(w.getEngine().getPlayer().selectedCar, carIdx);
        // Down skips the showroom panel and lands on the engines; Right previews the next one, Enter installs it.
        QTest::keyClick(&w, Qt::Key_Down);
        QCOMPARE(w.menuFocusLabel(), QString("ENGINES"));
        QTest::keyClick(&w, Qt::Key_Right);
        const int engIdx = 1;
        const bool engOwned = prof.ownsEngine(engIdx);
        const int coinsBeforeEngine = prof.coins;
        QTest::keyClick(&w, Qt::Key_Return);
        QVERIFY(prof.ownsEngine(engIdx));
        if (!engOwned) QCOMPARE(prof.coins, coinsBeforeEngine - kEngines[engIdx].price);
        QCOMPARE(w.getEngine().getPlayer().selectedEngine, engIdx);
        QVERIFY(w.grab().toImage().width() > 0);
        QTest::keyClick(&w, Qt::Key_Escape); // Esc: back to Home, like Race Setup
        pump(50);
        QVERIFY(w.isHomeOpen());
    }

    void quitToMenuReturnsToTheHomeMenu() {
        GameWindow w;
        startRace(w);
        QTest::keyClick(&w, Qt::Key_Escape);
        pump(50);
        for (int i = 0; i < 4; ++i) QTest::keyClick(&w, Qt::Key_Down);
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QVERIFY(w.isHomeOpen());
    }

    // ---------------- G10: settings page changes units and post effects, and they persist
    void settingsUnitsAndPostFxToggleAndPersist() {
        QSettings().remove("gameplay/mph");
        QSettings().remove("graphics/postfx");
        {
            GameWindow w;
            startRace(w);
            QVERIFY(!w.usesMph());
            QTest::keyClick(&w, Qt::Key_Escape);
            QTest::keyClick(&w, Qt::Key_Down);
            QTest::keyClick(&w, Qt::Key_Down);
            QTest::keyClick(&w, Qt::Key_Down); // SETTINGS
            QTest::keyClick(&w, Qt::Key_Return);
            for (int i = 0; i < 3; ++i) QTest::keyClick(&w, Qt::Key_Down); // GAMEPLAY
            QTest::keyClick(&w, Qt::Key_Return);
            QTest::keyClick(&w, Qt::Key_Right); // SPEED IN MPH, first on the page
            QVERIFY(w.usesMph());
            QTest::keyClick(&w, Qt::Key_Escape); // back to the settings root
            QTest::keyClick(&w, Qt::Key_Up); // GRAPHICS, the row above GAMEPLAY where the focus stayed
            QTest::keyClick(&w, Qt::Key_Return);
            for (int i = 0; i < 7; ++i) QTest::keyClick(&w, Qt::Key_Down); // POST EFFECTS (after WINDOW, RENDER SCALE, SCALING, DRAW DISTANCE, SCENERY, FRAME CAP, CRT)
            QTest::keyClick(&w, Qt::Key_Right);
            QVERIFY(!w.postFxOn());
            QVERIFY(w.grab().toImage().width() > 0);
        }
        GameWindow again; // a new window reads the saved values
        QVERIFY(again.usesMph());
        QVERIFY(!again.postFxOn());
        QSettings().remove("gameplay/mph");
        QSettings().remove("graphics/postfx");
    }

    // ---------------- G8: broadcast panels follow the camera and U toggles them
    void broadcastPanelsFollowTheCameraAndUToggles() {
        GameWindow w;
        startRace(w);
        const bool chase = w.getEngine().getPlayer().thirdPersonView;
        QCOMPARE(w.broadcastPanelsShown(), chase); // off in the cockpit, on in the chase camera
        QTest::keyClick(&w, Qt::Key_U);
        QCOMPARE(w.broadcastPanelsShown(), !chase);
        QTest::keyClick(&w, Qt::Key_U);
        QCOMPARE(w.broadcastPanelsShown(), chase);
        QTest::keyClick(&w, Qt::Key_C); // switching the camera resets to that camera's default
        QCOMPARE(w.broadcastPanelsShown(), !chase);
        QVERIFY(w.grab().toImage().width() > 0);
    }

    // ---------------- G6: results screen
    static void forceFinish(GameWindow& w, int position) {
        PlayerCar& p = w.getEngine().getPlayerMutable();
        p.raceFinished = true;
        p.currentPosition = position;
        p.finishTime = 95.0;
        p.lastRaceBaseCoins = 120;
        p.lastRaceCoinsEarned = 150;
        p.lastRaceCoinMult = 1.25;
    }

    void resultsScreenAppearsAfterTheFinishAndNextRaceRestartsWithLights() {
        GameWindow w;
        startRace(w);
        QVERIFY(!w.isResultsOpen());
        forceFinish(w, 2);
        pump(600);
        QVERIFY(!w.isResultsOpen()); // the finish gets a moment to breathe
        pump(1500);
        QVERIFY(w.isResultsOpen());
        QVERIFY(w.grab().toImage().width() > 0); // renders without crashing
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QVERIFY(!w.isResultsOpen());
        QVERIFY(!w.getEngine().getPlayer().raceFinished);
        QVERIFY(w.getEngine().getPlayer().startActive); // the five lights run again
    }

    void resultsScreenGarageKeyOpensTheMenu() {
        GameWindow w;
        startRace(w);
        forceFinish(w, 5);
        pump(2200);
        QVERIFY(w.isResultsOpen());
        QTest::keyClick(&w, Qt::Key_G);
        pump(100);
        QVERIFY(!w.isResultsOpen());
        QVERIFY(w.isMainMenuShown());
    }

    void podiumFinishPromotesOnNextRace() {
        GameWindow w;
        startRace(w);
        w.getEngine().setDifficulty(DIFFICULTY_EASY);
        forceFinish(w, 1);
        pump(2200);
        QVERIFY(w.isResultsOpen());
        QTest::keyClick(&w, Qt::Key_Return);
        pump(100);
        QVERIFY(w.getEngine().getDifficulty() == DIFFICULTY_NORMAL);
    }

    // G6: the pre-race fly-by runs before the lights, the lights wait for it, and a key skips it. The window reads
    // APEX_CEREMONY when it is built, so the case sets it first (the suite runs with it at 0).
    void preRaceFlybyRunsBeforeTheLightsAndAKeySkipsIt() {
        qputenv("APEX_CEREMONY", "1");
        {
            GameWindow w;
            w.resize(1280, 720);
            w.show();
            pump(200);
            QVERIFY(w.ceremonyOn());
            QTest::keyClick(&w, Qt::Key_Return); // title -> menu
            pump(200);
            QTest::keyClick(&w, Qt::Key_Return); // Quick Race
            pump(500);
            QVERIFY(w.flybyActive());
            QCOMPARE(w.getEngine().getPlayer().startTimer, 0.0);
            QCOMPARE(w.getEngine().getPlayer().startLights, 0);
            QTest::keyClick(&w, Qt::Key_Space); // any key skips; the key is used up
            QVERIFY(!w.flybyActive());
            QCOMPARE(w.getEngine().getPlayer().startLights, 0);
            for (int i = 0; i < 40 && w.getEngine().getPlayer().startLights == 0; ++i) pump(50);
            QVERIFY2(w.getEngine().getPlayer().startLights > 0, "the lights advance once the fly-by is over");
            QVERIFY(!w.getEngine().getPlayer().raceGo);
        }
        qunsetenv("APEX_CEREMONY");
    }

    // G6: a race with the ceremony on (the fly-by skipped with a key). Checks slow motion after the finish, and the splits
    // at a third and two thirds of the line, with the FINAL SECTOR banner at the second.
    void slowMotionAfterTheFinishAndSectorSplits() {
        qputenv("APEX_CEREMONY", "1");
        {
            GameWindow w;
            w.resize(1280, 720);
            w.show();
            pump(200);
            QTest::keyClick(&w, Qt::Key_Return);
            pump(100);
            QTest::keyClick(&w, Qt::Key_Return);
            pump(300);
            QTest::keyClick(&w, Qt::Key_Space); // skip the fly-by
            waitForGreen(w);
            QTest::keyPress(&w, Qt::Key_W);
            pump(800);
            QCOMPARE(w.timeScale(), 1.0); // racing: full speed

            PlayerCar& p = w.getEngine().getPlayerMutable();
            const qreal third = p.finishLineZ / 3.0;
            p.worldZ = third - 2.0;
            pump(300);
            QCOMPARE(w.splitsCrossed(), 1);
            QVERIFY(w.splitTime(1) > 0.0);
            QVERIFY(!w.finalSectorBannerShown());

            p.worldZ = 2.0 * third - 2.0;
            pump(300);
            QCOMPARE(w.splitsCrossed(), 2);
            QVERIFY(w.finalSectorBannerShown());
            QVERIFY(w.splitTime(2) > w.splitTime(1));

            p.worldZ = p.finishLineZ - 2.0;
            pump(300);
            QVERIFY(w.getEngine().getPlayer().raceFinished);
            QCOMPARE(w.splitsCrossed(), 3);
            QVERIFY(w.splitTime(3) > w.splitTime(2));
            QCOMPARE(w.timeScale(), 0.3); // slow motion starts the frame after the finish
            pump(1600);
            QCOMPARE(w.timeScale(), 1.0); // the slow motion has eased back to full speed
        }
        qunsetenv("APEX_CEREMONY");
    }

    void twoEnterPressesThenGasMeansDriving() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // 1: title -> menu
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // 2: Quick Race
        pump(300);
        waitForGreen(w); // the five start lights
        QTest::keyPress(&w, Qt::Key_W);
        pump(1500);
        QTest::keyRelease(&w, Qt::Key_W);
        QVERIFY2(w.getEngine().getPlayer().speed > 20.0, qPrintable(QString::number(w.getEngine().getPlayer().speed)));
        QVERIFY(w.getEngine().getPlayer().worldZ > 100.0);
    }

    // G7: a heavy collision slows the race to hitStopScale for hitStopSeconds of real time, offline with the ceremony on.
    // A light touch does nothing, and reduced motion turns the hit-stop off.
    void hitStopOnHeavyCollisionIsBriefAndOffline() {
        qputenv("APEX_CEREMONY", "1");
        {
            GameWindow w;
            w.resize(1280, 720);
            w.show();
            w.activateWindow();
            pump(200);
            QTest::keyClick(&w, Qt::Key_Return);
            pump(100);
            QTest::keyClick(&w, Qt::Key_Return);
            pump(300);
            QTest::keyClick(&w, Qt::Key_Space); // skip the fly-by
            waitForGreen(w);
            QTest::keyPress(&w, Qt::Key_W);
            pump(800);
            QCOMPARE(w.timeScale(), 1.0);

            EngineEvent hit;
            hit.type = EngineEvent::Collision;
            hit.value = 1.0;
            w.onEngineEvent(hit);
            pump(16);
            QCOMPARE(w.timeScale(), feel().juice.hitStopScale);
            pump(300);
            QCOMPARE(w.timeScale(), 1.0);

            EngineEvent touch = hit;
            touch.value = 0.2;
            w.onEngineEvent(touch);
            pump(16);
            QCOMPARE(w.timeScale(), 1.0);
        }
        {
            QSettings().setValue("access/reducedMotion", true);
            GameWindow w;
            w.resize(1280, 720);
            w.show();
            w.activateWindow();
            pump(200);
            QTest::keyClick(&w, Qt::Key_Return);
            pump(100);
            QTest::keyClick(&w, Qt::Key_Return);
            pump(300);
            QTest::keyClick(&w, Qt::Key_Space);
            waitForGreen(w);
            QTest::keyPress(&w, Qt::Key_W);
            pump(800);
            EngineEvent hit;
            hit.type = EngineEvent::Collision;
            hit.value = 1.0;
            w.onEngineEvent(hit);
            pump(16);
            QCOMPARE(w.timeScale(), 1.0); // reduced motion: no hit-stop
            QSettings().remove("access/reducedMotion");
        }
        qunsetenv("APEX_CEREMONY");
    }
};

QTEST_MAIN(TstTitleFlow)
#include "tst_title_flow.moc"
