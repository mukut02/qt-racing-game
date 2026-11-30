#include "GameWindow.h"
#include "FrameProfiler.h"
#include "RasterAssets.h"
#include <QCoreApplication>
#include <QFile>
#include <QTextStream>

// --benchmark <seconds> <file.csv>: drives a fixed, seeded race with the autopilot, records frame times, writes a
// summary CSV and quits (plan R1). The same scenario every run makes numbers comparable between builds.
void GameWindow::startBenchmark(double seconds, const QString& csvPath) {
    m_benchActive = true;
    m_benchSeconds = seconds;
    m_benchElapsed = 0;
    m_benchPath = csvPath;
    m_showTitle = false;
    m_showMainMenu = false;
    m_menuOpacity = 0.0;
    m_engine.setSeed(20260101);
    m_engine.setDifficulty(DIFFICULTY_NORMAL);
    m_engine.resetPlayer();
    FrameProfiler::instance().startRecording();
}

void GameWindow::benchmarkTick(double frameSeconds) {
    FrameProfiler& prof = FrameProfiler::instance();
    driveAttractMode(); // the same autopilot as the title screen
    m_benchElapsed += frameSeconds;
    if (m_benchElapsed < m_benchSeconds) {
        return;
    }

    m_benchActive = false;
    const std::vector<double>& frames = prof.recorded();
    double sum = 0;
    for (double f : frames) {
        sum += f;
    }
    const double avg = frames.empty() ? 0.0 : sum / double(frames.size());

    QFile out(m_benchPath);
    if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&out);
        ts << "metric,value\n";
        ts << "seconds," << m_benchElapsed << "\n";
        ts << "frames," << frames.size() << "\n";
        ts << "avg_frame_ms," << avg << "\n";
        ts << "avg_fps," << (avg > 0 ? 1000.0 / avg : 0.0) << "\n";
        ts << "p50_frame_ms," << FrameProfiler::percentile(frames, 0.50) << "\n";
        ts << "p95_frame_ms," << FrameProfiler::percentile(frames, 0.95) << "\n";
        ts << "p99_frame_ms," << FrameProfiler::percentile(frames, 0.99) << "\n";
        ts << "max_frame_ms," << FrameProfiler::percentile(frames, 1.0) << "\n";
        ts << "asset_init_ms," << RasterAssets::lastInitMs() << "\n";
        for (int s = 0; s < FrameProfiler::SectionCount; ++s) {
            ts << "avg_" << FrameProfiler::name(static_cast<FrameProfiler::Section>(s)) << "_ms," << prof.meanSection(static_cast<FrameProfiler::Section>(s)) << "\n";
        }
    }
    QCoreApplication::quit();
}
