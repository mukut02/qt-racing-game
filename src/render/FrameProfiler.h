#ifndef FRAMEPROFILER_H
#define FRAMEPROFILER_H

#include <QElapsedTimer>
#include <algorithm>
#include <array>
#include <vector>

// Frame-time profiler (plan R1): scoped timers around the main stages, a rolling 120-frame history for the developer
// overlay, and the numbers --benchmark writes to CSV.
class FrameProfiler {
public:
    enum Section { Sim,
                   Backdrop,
                   Road,
                   Scenery,
                   Cars,
                   Cockpit,
                   Mirrors,
                   Hud,
                   PostFx,
                   Paint,
                   SectionCount };
    static constexpr int kHistory = 120;

    static FrameProfiler& instance() {
        static FrameProfiler p;
        return p;
    }
    static const char* name(Section s) {
        static const char* n[SectionCount] = {"sim", "backdrop", "road", "scenery", "cars", "cockpit", "mirrors", "hud", "postfx", "paint"};
        return n[s];
    }

    void add(Section s, double ms) { m_current[s] += ms; }

    // Called once per displayed frame with the real time since the previous frame.
    void endFrame(double frameMs) {
        m_frames[m_head] = frameMs;
        m_paint[m_head] = m_current[Paint];
        m_head = (m_head + 1) % kHistory;
        m_count = std::min(m_count + 1, kHistory);
        for (int i = 0; i < SectionCount; ++i) {
            m_avg[i] += (m_current[i] - m_avg[i]) * 0.05;
            m_total[i] += m_current[i];
            m_current[i] = 0;
        }
        if (m_recording) m_recorded.push_back(frameMs);
        ++m_frameCount;
    }

    double average(Section s) const { return m_avg[s]; }
    double meanSection(Section s) const { return m_frameCount ? m_total[s] / m_frameCount : 0.0; }
    int historyCount() const { return m_count; }
    // i = 0 is the oldest frame in the rolling history.
    double historyFrameMs(int i) const { return m_frames[(m_head - m_count + i + kHistory * 2) % kHistory]; }

    // Statistics over the rolling history: average frame time and the "1% low" (average of the slowest 1% of frames).
    double averageFrameMs() const { return mean(snapshot()); }
    double onePercentLowFps() const {
        std::vector<double> v = snapshot();
        if (v.empty()) return 0;
        std::sort(v.begin(), v.end(), std::greater<double>());
        const size_t n = std::max<size_t>(1, v.size() / 100);
        double sum = 0;
        for (size_t i = 0; i < n; ++i) sum += v[i];
        const double avg = sum / double(n);
        return avg > 0 ? 1000.0 / avg : 0.0;
    }

    // Recording for --benchmark
    void startRecording() {
        m_recording = true;
        m_recorded.clear();
        m_total.fill(0);
        m_frameCount = 0;
    }
    const std::vector<double>& recorded() const { return m_recorded; }
    static double percentile(std::vector<double> v, double p) {
        if (v.empty()) return 0;
        std::sort(v.begin(), v.end());
        return v[std::min(v.size() - 1, size_t(p * double(v.size())))];
    }

    class Scope {
    public:
        explicit Scope(Section s) : m_s(s) { m_t.start(); }
        ~Scope() { FrameProfiler::instance().add(m_s, m_t.nsecsElapsed() / 1.0e6); }

    private:
        Section m_s;
        QElapsedTimer m_t;
    };

private:
    std::vector<double> snapshot() const {
        std::vector<double> v;
        for (int i = 0; i < m_count; ++i) v.push_back(historyFrameMs(i));
        return v;
    }
    static double mean(const std::vector<double>& v) {
        if (v.empty()) return 0;
        double s = 0;
        for (double x : v) s += x;
        return s / double(v.size());
    }

    std::array<double, kHistory> m_frames{};
    std::array<double, kHistory> m_paint{};
    std::array<double, SectionCount> m_current{}, m_avg{}, m_total{};
    int m_head = 0, m_count = 0;
    long m_frameCount = 0;
    bool m_recording = false;
    std::vector<double> m_recorded;
};

#define APEX_PROFILE(section) FrameProfiler::Scope apexProfileScope_##section(FrameProfiler::section)

#endif // FRAMEPROFILER_H
