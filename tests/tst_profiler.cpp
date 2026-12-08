#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include "FrameProfiler.h"

class TstProfiler : public QObject {
    Q_OBJECT
private slots:
    void rollingHistoryAndStatistics() {
        FrameProfiler& p = FrameProfiler::instance();
        for (int i = 0; i < 300; ++i) p.endFrame(10.0); // steady 100 fps
        QCOMPARE(p.historyCount(), FrameProfiler::kHistory);
        QVERIFY(qAbs(p.averageFrameMs() - 10.0) < 1e-9);
        QVERIFY(qAbs(p.onePercentLowFps() - 100.0) < 1e-6);
        for (int i = 0; i < 5; ++i) p.endFrame(50.0); // a few stutters
        QVERIFY(p.onePercentLowFps() < 30.0);         // the 1% low sees them even though the average barely moves
        QVERIFY(p.averageFrameMs() < 14.0);
        QCOMPARE(p.historyFrameMs(FrameProfiler::kHistory - 1), 50.0); // newest last
    }

    void scopedTimersAccumulatePerSection() {
        FrameProfiler& p = FrameProfiler::instance();
        {
            FrameProfiler::Scope s(FrameProfiler::Road);
            QElapsedTimer busy; // not qSleep: a sleep can return early on Windows, a busy wait cannot
            busy.start();
            while (busy.elapsed() < 15) {
            }
        }
        p.endFrame(16.0);
        QVERIFY(p.average(FrameProfiler::Road) > 0.3); // 5% smoothing of ~15 ms
        QCOMPARE(p.average(FrameProfiler::Hud) >= 0.0, true);
    }

    void percentilesOfARecording() {
        std::vector<double> v;
        for (int i = 1; i <= 100; ++i) v.push_back(i);
        QCOMPARE(FrameProfiler::percentile(v, 0.50), 51.0);
        QCOMPARE(FrameProfiler::percentile(v, 0.99), 100.0);
        QCOMPARE(FrameProfiler::percentile({}, 0.5), 0.0);
    }

    void benchmarkFlagWritesASummaryAndExits() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString csv = dir.filePath("bench.csv");
        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("QT_QPA_PLATFORM", "offscreen");
        env.insert("APEX_DB_PATH", dir.filePath("b.db"));
        proc.setProcessEnvironment(env);
        proc.start(APEX_GAME_EXE, {"--benchmark", "2", csv});
        QVERIFY(proc.waitForStarted(10000));
        QVERIFY2(proc.waitForFinished(60000), "the game did not exit after the benchmark");
        QCOMPARE(proc.exitCode(), 0);
        QFile f(csv);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString text = QString::fromUtf8(f.readAll());
        for (const char* key : {"frames,", "avg_frame_ms,", "p95_frame_ms,", "p99_frame_ms,", "avg_road_ms,", "avg_hud_ms,", "avg_sim_ms,"}) {
            QVERIFY2(text.contains(key), key);
        }
        QVERIFY(text.contains("seconds,2"));
    }
};

QTEST_GUILESS_MAIN(TstProfiler)
#include "tst_profiler.moc"
