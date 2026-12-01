#include <QDir>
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
            "dashboard_gps_nav_view.png",
            "dashboard_music_player_view.png",
            "dashboard_weather_radar_view.png",
            "dashboard_web_browser_view.png",
            "main_menu_difficulty_view.png",
            "neon_hoarding_front_view.png",
            "realistic_crash_impact_view.png",
            "side_mirrors_and_pedals_view.png",
            "sideways_poles_hoardings_view.png",
            "third_person_chase_view.png",
            "title_screen_view.png",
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

            // Optional golden-image check, opt in with APEX_GOLDEN_DIR=<folder of reference images>. Off by default because text
            // rendering differs between operating systems, so the same pixels are only expected on the same platform.
            const QString goldenDir = qEnvironmentVariable("APEX_GOLDEN_DIR");
            if (!goldenDir.isEmpty()) {
                const QImage golden(QDir(goldenDir).filePath(name));
                QVERIFY2(!golden.isNull(), qPrintable("no golden image for " + name));
                QCOMPARE(golden.size(), img.size());
                const QImage a = golden.convertToFormat(QImage::Format_RGB32);
                const QImage b = img.convertToFormat(QImage::Format_RGB32);
                qint64 differing = 0;
                for (int y = 0; y < a.height(); ++y) {
                    const QRgb* pa = reinterpret_cast<const QRgb*>(a.constScanLine(y));
                    const QRgb* pb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
                    for (int x = 0; x < a.width(); ++x) {
                        const int d = qMax(qAbs(qRed(pa[x]) - qRed(pb[x])), qMax(qAbs(qGreen(pa[x]) - qGreen(pb[x])), qAbs(qBlue(pa[x]) - qBlue(pb[x]))));
                        if (d > 6) ++differing; // per-channel tolerance of 6/255
                    }
                }
                const double fraction = double(differing) / (double(a.width()) * a.height());
                QVERIFY2(fraction <= 0.002, qPrintable(QString("%1 differs from the golden image in %2% of pixels").arg(name).arg(fraction * 100.0, 0, 'f', 2)));
            }
        }
    }
};

QTEST_MAIN(TstScreenshots)
#include "tst_screenshots.moc"
