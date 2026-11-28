#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QtTest>

#include "GameEngine.h"

// E9: writes (APEX_WRITE_GOLDEN=1) or checks the per-tick trace that web/js/physics.js is replayed against.
// With the committed files present, this test fails if the C++ physics drifts away from the trace, and
// `node --test tests/js` fails if the JavaScript port does.
class TstPhysicsGolden : public QObject {
    Q_OBJECT

    static constexpr int kTicks = 1200; // 10 s

    // A fixed input script: throttle most of the time, then a few seconds of steering, braking and handbrake.
    static void inputsAt(int t, bool& thr, bool& brk, bool& left, bool& right, bool& hand) {
        thr = t < 1000;
        brk = t >= 700 && t < 760;
        left = (t >= 200 && t < 280) || (t >= 600 && t < 640);
        right = (t >= 330 && t < 420);
        hand = t >= 900 && t < 960;
    }

    struct Row {
        int t;
        bool thr, brk, left, right, hand;
        double speed, x, z;
    };

    static QVector<Row> run(const Track& track, QString* paramsLine) {
        GameEngine e;
        e.setTrackTheme(THEME_SUNSET_COAST);
        e.setSeed(1);
        e.resetPlayer();
        e.getTrafficMutable().clear();
        PlayerCar& p = e.getPlayerMutable();
        p.adasEnabled = false;
        p.worldZ = 0.0;
        p.x = 0.0;
        p.speed = 0.0;
        if (paramsLine) {
            *paramsLine = QString("# params accelRate=%1 maxSpeed=%2 gripMultiplier=%3 lowSpeedTorqueBonus=%4 highSpeedBoostBonus=%5 brakeRate=%6 segLen=%7")
                              .arg(p.accelRate, 0, 'g', 17)
                              .arg(p.maxSpeed, 0, 'g', 17)
                              .arg(p.gripMultiplier, 0, 'g', 17)
                              .arg(p.lowSpeedTorqueBonus, 0, 'g', 17)
                              .arg(p.highSpeedBoostBonus, 0, 'g', 17)
                              .arg(p.brakeRate, 0, 'g', 17)
                              .arg(track.getInfo().segmentLength);
        }
        QVector<Row> rows;
        for (int t = 0; t < kTicks; ++t) {
            Row r{};
            r.t = t;
            inputsAt(t, r.thr, r.brk, r.left, r.right, r.hand);
            InputFrame f;
            f.set(InputFrame::Throttle, r.thr);
            f.set(InputFrame::Brake, r.brk);
            f.set(InputFrame::SteerLeft, r.left);
            f.set(InputFrame::SteerRight, r.right);
            f.set(InputFrame::Handbrake, r.hand);
            e.setInput(f);
            e.update(GameEngine::kSimDt);
            r.speed = e.getPlayer().speed;
            r.x = e.getPlayer().x;
            r.z = e.getPlayer().worldZ;
            rows.append(r);
        }
        return rows;
    }

private slots:
    void traceMatchesTheCommittedGolden() {
        Track track;
        track.buildTrack(THEME_SUNSET_COAST);
        QString params;
        const QVector<Row> rows = run(track, &params);
        const QString dir = QStringLiteral(GOLDEN_DIR);
        const QString tracePath = dir + "/physics_trace.csv";
        const QString segPath = dir + "/segments.csv";

        if (qEnvironmentVariableIsSet("APEX_WRITE_GOLDEN")) {
            QDir().mkpath(dir);
            QFile tf(tracePath);
            QVERIFY(tf.open(QIODevice::WriteOnly | QIODevice::Text));
            QTextStream ts(&tf);
            ts << params << "\n";
            ts << "tick,throttle,brake,left,right,handbrake,speed,x,z\n";
            for (const Row& r : rows) {
                ts << r.t << ',' << r.thr << ',' << r.brk << ',' << r.left << ',' << r.right << ',' << r.hand << ','
                   << QString::number(r.speed, 'g', 17) << ',' << QString::number(r.x, 'g', 17) << ',' << QString::number(r.z, 'g', 17) << "\n";
            }
            QFile sf(segPath);
            QVERIFY(sf.open(QIODevice::WriteOnly | QIODevice::Text));
            QTextStream ss(&sf);
            ss << "curve,elevation\n";
            for (const RoadSegment& s : track.getSegments()) ss << QString::number(s.curve, 'g', 17) << ',' << QString::number(s.elevation, 'g', 17) << "\n";
            QSKIP("golden files written");
        }

        QFile tf(tracePath);
        QVERIFY2(tf.open(QIODevice::ReadOnly | QIODevice::Text), "tests/golden/physics_trace.csv is missing: run with APEX_WRITE_GOLDEN=1");
        const QStringList lines = QString::fromUtf8(tf.readAll()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), kTicks + 2);
        for (int i = 0; i < kTicks; ++i) {
            const QStringList c = lines[i + 2].split(',');
            QCOMPARE(c.size(), 9);
            const double rel = 1e-9;
            QVERIFY2(qAbs(c[6].toDouble() - rows[i].speed) <= rel * qMax(1.0, qAbs(rows[i].speed)), qPrintable(QString("speed differs at tick %1").arg(i)));
            QVERIFY2(qAbs(c[7].toDouble() - rows[i].x) <= rel * qMax(1.0, qAbs(rows[i].x)), qPrintable(QString("x differs at tick %1").arg(i)));
            QVERIFY2(qAbs(c[8].toDouble() - rows[i].z) <= rel * qMax(1.0, qAbs(rows[i].z)), qPrintable(QString("z differs at tick %1").arg(i)));
        }
    }
};

QTEST_GUILESS_MAIN(TstPhysicsGolden)
#include "tst_physics_golden.moc"
