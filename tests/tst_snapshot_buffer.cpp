#include <QRandomGenerator>
#include <QtTest>

#include "SnapshotBuffer.h"

// M3: remote cars are drawn from a short history, so latency jitter, packet loss and reordering must not make
// them stutter. A tiny simulated network (random delay, loss, reordering) feeds the buffer.
class TstSnapshotBuffer : public QObject {
    Q_OBJECT

    // The truth: a car at constant 150 km/h.
    static qreal truthZ(qint64 senderMs) {
        const qreal v = (150.0 / 3.6) * 62.0 + 240.0;
        return v * (senderMs / 1000.0);
    }

    struct Arrival {
        qint64 localMs;
        NetSnapshot snap;
        quint32 seq;
    };

    // Sender emits at 30 Hz; the "network" delays each packet by base + jitter, drops some and may reorder.
    static QVector<Arrival> simulate(int seconds, int baseDelay, int jitter, double loss, quint32 seed, qint64 clockOffset) {
        QRandomGenerator rng(seed);
        QVector<Arrival> out;
        quint32 seq = 0;
        for (qint64 t = 0; t < seconds * 1000; t += 33) {
            ++seq;
            if (rng.generateDouble() < loss) continue;
            NetSnapshot s;
            s.senderMs = t;
            s.z = truthZ(t);
            s.x = 0.25;
            s.speed = 150.0;
            out.append({t + clockOffset + baseDelay + qint64(rng.bounded(jitter + 1)), s, seq});
        }
        std::sort(out.begin(), out.end(), [](const Arrival& a, const Arrival& b) { return a.localMs < b.localMs; });
        return out;
    }

    // Plays arrivals into a buffer while sampling at 60 fps; returns worst error and worst frame-to-frame step.
    struct Result {
        double maxErr = 0, maxStep = 0;
        int samples = 0;
        NetStats stats;
    };
    static Result play(const QVector<Arrival>& arr, int seconds, qint64 clockOffset) {
        SnapshotBuffer buf;
        Result r;
        int next = 0;
        double lastZ = -1;
        for (qint64 now = clockOffset; now < clockOffset + seconds * 1000; now += 16) {
            while (next < arr.size() && arr[next].localMs <= now) {
                buf.push(arr[next].snap, arr[next].seq, arr[next].localMs);
                ++next;
            }
            NetSnapshot out;
            if (!buf.sample(now, out) || now < clockOffset + 1500) continue; // skip the warm-up
            // The car is drawn at (arrival-adjusted) now - 100 ms, plus the unknown one-way delay.
            const double err = std::fabs(out.z - truthZ(out.senderMs));
            r.maxErr = std::max(r.maxErr, err);
            if (lastZ >= 0) r.maxStep = std::max(r.maxStep, std::fabs(out.z - lastZ));
            lastZ = out.z;
            ++r.samples;
            r.stats = buf.stats(now);
        }
        return r;
    }

private slots:
    void cleanNetworkIsInterpolatedExactly() {
        const Result r = play(simulate(10, 40, 0, 0.0, 1, 5000), 10, 5000);
        QVERIFY(r.samples > 400);
        QVERIFY2(r.maxErr < 1.0, qPrintable(QString::number(r.maxErr)));
        // 150 km/h is about 2,830 world units per second, so a 16 ms frame moves about 45 units.
        QVERIFY2(r.maxStep < 60.0, qPrintable(QString::number(r.maxStep)));
    }

    void jitterAndReorderingStayMonotonicAndSmooth() {
        const Result r = play(simulate(20, 40, 60, 0.0, 2, 123456), 20, 123456);
        QVERIFY2(r.maxStep < 70.0, qPrintable(QString::number(r.maxStep)));
        QVERIFY(r.stats.jitterMs > 1.0);
    }

    void tenPercentLossDoesNotCauseJumps() {
        const Result r = play(simulate(30, 50, 30, 0.10, 3, 777), 30, 777);
        QVERIFY2(r.maxStep < 70.0, qPrintable(QString::number(r.maxStep)));
        QVERIFY2(r.stats.lossPercent > 4.0 && r.stats.lossPercent < 18.0, qPrintable(QString::number(r.stats.lossPercent)));
    }

    void clockOffsetBetweenMachinesDoesNotMatter() {
        const Result a = play(simulate(10, 40, 10, 0.0, 4, 0), 10, 0);
        const Result b = play(simulate(10, 40, 10, 0.0, 4, 987654321), 10, 987654321);
        QVERIFY(std::fabs(a.maxStep - b.maxStep) < 1.0);
    }

    void extrapolationStopsAfter250Ms() {
        SnapshotBuffer buf;
        for (qint64 t = 0; t <= 1000; t += 33) buf.push({t, truthZ(t), 0.0, 150.0}, 0, t + 20);
        NetSnapshot early, late, muchLater;
        QVERIFY(buf.sample(1020 + 100 + 100, early));      // 100 ms past the newest snapshot
        QVERIFY(buf.sample(1020 + 100 + 250, late));       // at the limit
        QVERIFY(buf.sample(1020 + 100 + 5000, muchLater)); // the sender went silent
        QCOMPARE(muchLater.z, late.z);                     // frozen at the cap, never runs away
        QVERIFY(late.z > early.z);
    }

    void emptyBufferHasNothingToDraw() {
        SnapshotBuffer buf;
        NetSnapshot out;
        QVERIFY(!buf.sample(100, out));
    }

    void duplicatesAndLateArrivalsAreHandled() {
        SnapshotBuffer buf;
        buf.push({100, 1000, 0, 100}, 1, 130);
        buf.push({100, 1000, 0, 100}, 1, 131); // the same update over TCP and UDP
        buf.push({200, 2000, 0, 100}, 3, 240);
        buf.push({150, 1500, 0, 100}, 2, 250); // late, out of order
        NetSnapshot out;
        QVERIFY(buf.sample(1000, out));
        QCOMPARE(buf.stats(1000).lossPercent, 0.0); // the late packet was not really lost
    }
};

QTEST_GUILESS_MAIN(TstSnapshotBuffer)
#include "tst_snapshot_buffer.moc"
