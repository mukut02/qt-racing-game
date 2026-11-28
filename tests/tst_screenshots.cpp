#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QtTest>

// Headless smoke test (plan T6): runs tools/capture_screenshots offscreen and checks that every expected
// image was written and is not a single flat colour (which would mean the renderer drew nothing).
class TstScreenshots : public QObject {
    Q_OBJECT

private slots:
    void everyScreenshotIsWrittenAndNotBlank() {
        QTemporaryDir out;
        QVERIFY(out.isValid());

        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("QT_QPA_PLATFORM", "offscreen");
        env.insert("APEX_SCREENSHOT_DIR", out.path());
        p.setProcessEnvironment(env);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(CAPTURE_EXE_PATH, {});
        QVERIFY2(p.waitForStarted(10000), "capture_screenshots did not start");
        QVERIFY2(p.waitForFinished(120000), "capture_screenshots timed out");
        QCOMPARE(p.exitStatus(), QProcess::NormalExit);
        QVERIFY2(p.exitCode() == 0, qPrintable(QString::fromLocal8Bit(p.readAll())));

        const QStringList expected = {
            "dashboard_gps_nav_view.png",         "dashboard_music_player_view.png", "dashboard_weather_radar_view.png",
            "dashboard_web_browser_view.png",     "main_menu_difficulty_view.png",   "neon_hoarding_front_view.png",
            "realistic_crash_impact_view.png",    "side_mirrors_and_pedals_view.png", "sideways_poles_hoardings_view.png",
            "third_person_chase_view.png",
        };
        for (const QString& name : expected) {
            const QString path = out.filePath(name);
            QVERIFY2(QFileInfo::exists(path), qPrintable("missing: " + name));
            const QImage img(path);
            QVERIFY2(!img.isNull(), qPrintable("unreadable: " + name));
            QVERIFY2(img.width() >= 640 && img.height() >= 360, qPrintable("too small: " + name));

            QSet<QRgb> colours;
            for (int y = 0; y < img.height() && colours.size() < 16; y += 7) {
                for (int x = 0; x < img.width() && colours.size() < 16; x += 7) colours.insert(img.pixel(x, y));
            }
            QVERIFY2(colours.size() >= 8, qPrintable(name + " looks blank (only " + QString::number(colours.size()) + " sampled colours)"));
        }
    }
};

QTEST_MAIN(TstScreenshots)
#include "tst_screenshots.moc"
