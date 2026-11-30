#ifndef SNAPSHOTBUFFER_H
#define SNAPSHOTBUFFER_H

#include <QtGlobal>
#include <algorithm>
#include <cmath>
#include <deque>

// Remote-car interpolation buffer (plan M3). The sender stamps every update with its own clock (milliseconds).
// The receiver keeps a short history and draws the car about 100 ms in the past, blending between the two
// snapshots around that time. If the packets are late it extrapolates from the newest one for at most 250 ms.
// No Qt GUI or network types, so it is unit-testable with simulated latency and loss.
struct NetSnapshot {
    qint64 senderMs = 0;
    qreal z = 0;
    qreal x = 0;
    qreal speed = 0; // km/h
};

struct NetStats {
    int bufferDepth = 0;   // snapshots newer than the render time
    qreal jitterMs = 0;    // smoothed deviation of packet spacing
    qreal lossPercent = 0; // from gaps in the sequence numbers
    qreal latencyMs = 0;   // smallest observed (local arrival - sender stamp), an upper bound on one-way delay + clock offset
};

class SnapshotBuffer {
public:
    static constexpr qint64 kInterpDelayMs = 100;
    static constexpr qint64 kMaxExtrapolationMs = 250;
    static constexpr size_t kMaxSnapshots = 64;

    // `seq` is the sender's packet counter (0 = none). Out-of-order and duplicate snapshots are handled.
    void push(const NetSnapshot& s, quint32 seq, qint64 localMs) {
        // Clock offset: the smallest (arrival - stamp) seen recently is the least-delayed packet.
        const qint64 off = localMs - s.senderMs;
        m_offsets.push_back(off);
        if (m_offsets.size() > 120) {
            m_offsets.pop_front();
        }
        m_offset = *std::min_element(m_offsets.begin(), m_offsets.end());

        if (seq != 0) {
            if (m_haveSeq && seq > m_lastSeq) {
                m_received += 1;
                m_expected += seq - m_lastSeq;
                m_lastSeq = seq;
            } else if (!m_haveSeq) {
                m_haveSeq = true;
                m_lastSeq = seq;
                m_received = m_expected = 1;
            } else if (seq < m_lastSeq) {
                // A late packet we had already counted as lost: it was received after all.
                if (m_received < m_expected) {
                    m_received += 1;
                }
            }
        }
        if (m_haveArrival) {
            const qreal spacing = double(localMs - m_lastArrival);
            const qreal dev = std::fabs(spacing - m_meanSpacing);
            m_meanSpacing += (spacing - m_meanSpacing) * 0.1;
            m_jitter += (dev - m_jitter) * 0.1;
        }
        m_haveArrival = true;
        m_lastArrival = localMs;

        auto it = std::lower_bound(m_snaps.begin(), m_snaps.end(), s.senderMs, [](const NetSnapshot& a, qint64 t) { return a.senderMs < t; });
        if (it != m_snaps.end() && it->senderMs == s.senderMs) {
            return; // duplicate (e.g. the same update over TCP and UDP)
        }
        m_snaps.insert(it, s);
        while (m_snaps.size() > kMaxSnapshots) {
            m_snaps.pop_front();
        }
    }

    bool hasData() const { return !m_snaps.empty(); }

    // Where the car should be drawn at local time `localMs`.
    bool sample(qint64 localMs, NetSnapshot& out) const {
        if (m_snaps.empty()) {
            return false;
        }
        const qint64 t = localMs - m_offset - kInterpDelayMs; // render time on the sender's clock
        const NetSnapshot& first = m_snaps.front();
        const NetSnapshot& last = m_snaps.back();
        if (t <= first.senderMs) {
            out = first;
            return true;
        }
        if (t >= last.senderMs) {
            const qint64 ahead = std::min<qint64>(t - last.senderMs, kMaxExtrapolationMs);
            out = last;
            out.senderMs = last.senderMs + ahead;
            out.z = last.z + worldVelocity(last.speed) * (ahead / 1000.0);
            return true;
        }
        auto hi = std::lower_bound(m_snaps.begin(), m_snaps.end(), t, [](const NetSnapshot& a, qint64 v) { return a.senderMs < v; });
        auto lo = hi - 1;
        const qreal f = qreal(t - lo->senderMs) / qreal(hi->senderMs - lo->senderMs);
        out.senderMs = t;
        out.z = lo->z + (hi->z - lo->z) * f;
        out.x = lo->x + (hi->x - lo->x) * f;
        out.speed = lo->speed + (hi->speed - lo->speed) * f;
        return true;
    }

    NetStats stats(qint64 localMs) const {
        NetStats s;
        const qint64 t = localMs - m_offset - kInterpDelayMs;
        for (const NetSnapshot& n : m_snaps) {
            s.bufferDepth += (n.senderMs > t) ? 1 : 0;
        }
        s.jitterMs = m_jitter;
        s.lossPercent = (m_expected > 0) ? 100.0 * double(m_expected - std::min<quint32>(m_received, m_expected)) / double(m_expected) : 0.0;
        s.latencyMs = double(m_offset);
        return s;
    }

    void clear() { *this = SnapshotBuffer(); }

private:
    // Same road-speed formula as the simulation (Tuning.h), world units per second.
    static qreal worldVelocity(qreal speedKmh) {
        const qreal a = std::fabs(speedKmh);
        if (a <= 0.2) {
            return 0.0;
        }
        const qreal v = (a / 3.6) * 62.0 + 240.0 * std::min(1.0, a / 22.0);
        return speedKmh >= 0 ? v : -v;
    }

    std::deque<NetSnapshot> m_snaps; // sorted by sender time
    std::deque<qint64> m_offsets;
    qint64 m_offset = 0;
    bool m_haveSeq = false;
    quint32 m_lastSeq = 0, m_received = 0, m_expected = 0;
    bool m_haveArrival = false;
    qint64 m_lastArrival = 0;
    qreal m_meanSpacing = 33.0, m_jitter = 0;
};

#endif // SNAPSHOTBUFFER_H
