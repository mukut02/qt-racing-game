#include <QCryptographicHash>
#include <QtTest>

#include "GameEngine.h"
#include "Track.h"

class TstTrack : public QObject {
    Q_OBJECT

    static QByteArray digest(const Track& t) {
        QByteArray raw;
        for (const RoadSegment& s : t.getSegments()) {
            for (qreal v : {s.curve, s.elevation, s.roadBank}) raw.append(reinterpret_cast<const char*>(&v), sizeof(v));
            raw.append(QByteArray::number(s.sector)).append(s.hasSceneryLeft ? 'L' : '-').append(s.hasSceneryRight ? 'R' : '-');
        }
        return QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex();
    }

private slots:
    void everyThemeGenerates_data() {
        QTest::addColumn<int>("theme");
        QTest::newRow("sunset coast") << int(THEME_SUNSET_COAST);
        QTest::newRow("alpine climb") << int(THEME_ALPINE_CLIMB);
        QTest::newRow("neon metropolis") << int(THEME_NEON_METROPOLIS);
        QTest::newRow("red rock") << int(THEME_RED_ROCK);
    }

    void everyThemeGenerates() {
        QFETCH(int, theme);
        Track t;
        t.buildTrack(static_cast<TrackTheme>(theme));
        QVERIFY(t.segmentCount() > 0);
        QCOMPARE(t.getInfo().theme, static_cast<TrackTheme>(theme));
        QVERIFY(t.trackLength() == t.segmentCount() * t.getInfo().segmentLength);
        QVERIFY(!t.getInfo().name.isEmpty());
    }

    void curveValuesStayInTheExpectedRange_data() { everyThemeGenerates_data(); }
    void curveValuesStayInTheExpectedRange() {
        QFETCH(int, theme);
        Track t;
        t.buildTrack(static_cast<TrackTheme>(theme));
        for (const RoadSegment& s : t.getSegments()) {
            QVERIFY2(qIsFinite(s.curve) && qAbs(s.curve) <= 20.0, qPrintable(QString::number(s.curve)));
            QVERIFY(qIsFinite(s.elevation) && qIsFinite(s.roadBank));
        }
    }

    void sectorsAreNumberedAndNonEmpty_data() { everyThemeGenerates_data(); }
    void sectorsAreNumberedAndNonEmpty() {
        QFETCH(int, theme);
        Track t;
        t.buildTrack(static_cast<TrackTheme>(theme));
        int maxSector = 0;
        for (const RoadSegment& s : t.getSegments()) {
            QVERIFY(s.sector >= 1);
            maxSector = qMax(maxSector, s.sector);
        }
        QVERIFY(maxSector >= 2);
    }

    void finishLineIsInsideTheTrackForEveryThemeAndDifficulty_data() {
        QTest::addColumn<int>("theme");
        QTest::addColumn<int>("difficulty");
        for (int th = 0; th < 4; ++th) {
            for (int d = 0; d < 3; ++d) {
                QTest::newRow(qPrintable(QString("theme %1 / difficulty %2").arg(th).arg(d))) << th << d;
            }
        }
    }

    void finishLineIsInsideTheTrackForEveryThemeAndDifficulty() {
        QFETCH(int, theme);
        QFETCH(int, difficulty);
        GameEngine e;
        e.setTrackTheme(static_cast<TrackTheme>(theme));
        e.setDifficulty(static_cast<GameDifficulty>(difficulty));
        const qreal finish = e.getPlayer().finishLineZ;
        QVERIFY(finish > 0.0);
        QVERIFY2(finish < e.getTrack().trackLength(), qPrintable(QString("%1 vs %2").arg(finish).arg(e.getTrack().trackLength())));
    }

    void trackGenerationIsDeterministic_data() { everyThemeGenerates_data(); }
    void trackGenerationIsDeterministic() {
        QFETCH(int, theme);
        Track a, b;
        a.buildTrack(static_cast<TrackTheme>(theme));
        b.buildTrack(static_cast<TrackTheme>(theme));
        QCOMPARE(digest(a), digest(b));
    }

    void differentThemesDiffer() {
        Track a, b;
        a.buildTrack(THEME_SUNSET_COAST);
        b.buildTrack(THEME_RED_ROCK);
        QVERIFY(digest(a) != digest(b));
    }

    void findSegmentWrapsAround() {
        Track t;
        t.buildTrack(THEME_SUNSET_COAST);
        const int len = t.trackLength();
        QCOMPARE(t.findSegment(0).index, t.findSegment(len).index);
        const int segLen = t.getInfo().segmentLength;
        QCOMPARE(t.findSegment(-segLen).index, t.findSegment(len - segLen).index); // one full segment behind the start
    }
};

QTEST_MAIN(TstTrack)
#include "tst_track.moc"
