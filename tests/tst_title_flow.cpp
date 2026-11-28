#include <QFile>
#include <QPixmap>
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

private slots:
    void initTestCase() { QFile::remove(PlayerProfile::databaseFilePath()); } // a fresh install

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

    void twoEnterPressesThenGasMeansDriving() {
        GameWindow w;
        w.resize(1280, 720);
        w.show();
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // 1: title -> menu
        pump(200);
        QTest::keyClick(&w, Qt::Key_Return); // 2: Quick Race
        pump(1200);                          // the ignition transition finishes
        QTest::keyPress(&w, Qt::Key_W);
        pump(1500);
        QTest::keyRelease(&w, Qt::Key_W);
        QVERIFY2(w.getEngine().getPlayer().speed > 20.0, qPrintable(QString::number(w.getEngine().getPlayer().speed)));
        QVERIFY(w.getEngine().getPlayer().worldZ > 100.0);
    }
};

QTEST_MAIN(TstTitleFlow)
#include "tst_title_flow.moc"
