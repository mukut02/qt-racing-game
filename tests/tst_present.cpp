#include <QtTest>

#include "PresentMath.h"

// Integer-scale letterbox fit (plan R4): the largest whole factor that fits, centred, clipped to k=1 when smaller.
class TstPresent : public QObject {
    Q_OBJECT
private slots:
    void integerFitCases() {
        QCOMPARE(integerFitRect(QSize(1280, 720), QSize(640, 360)), QRect(0, 0, 1280, 720));
        QCOMPARE(integerFitRect(QSize(1366, 768), QSize(640, 360)), QRect(43, 24, 1280, 720));
        QCOMPARE(integerFitRect(QSize(1280, 720), QSize(426, 240)), QRect(1, 0, 1278, 720));
        QCOMPARE(integerFitRect(QSize(1000, 700), QSize(320, 180)), QRect(20, 80, 960, 540));
        // Window smaller than 2x the internal size: k=1, centred, and it runs past the window edge.
        QCOMPARE(integerFitRect(QSize(300, 200), QSize(320, 180)), QRect(-10, 10, 320, 180));
    }

    void fitNeverExceedsWindowWhenItFits() {
        for (int w = 320; w <= 1920; w += 37) {
            for (int h = 180; h <= 1080; h += 23) {
                const QRect r = integerFitRect(QSize(w, h), QSize(320, 180));
                QVERIFY(r.width() % 320 == 0);
                QVERIFY(r.height() % 180 == 0);
                QVERIFY(r.left() >= 0 && r.top() >= 0);
                QVERIFY(r.right() < w && r.bottom() < h);
            }
        }
    }
};

QTEST_GUILESS_MAIN(TstPresent)
#include "tst_present.moc"
