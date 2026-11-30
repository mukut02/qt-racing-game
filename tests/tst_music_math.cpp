#include <QtTest>

#include "AudioSynthesizer.h"
#include "MusicMath.h"

// Plan AU5: the menu has its own music, and music ducks under announcements.
class TstMusicMath : public QObject {
    Q_OBJECT

private slots:
    void menuAndRaceUseDifferentTracks() {
        for (int radio = 0; radio < 4; ++radio) {
            QCOMPARE(musicmath::trackFor(true, radio), radio);
            QCOMPARE(musicmath::trackFor(false, radio), musicmath::kMenuTrack);
        }
        QCOMPARE(musicmath::trackFor(true, 99), 3); // a bad radio value never selects the menu loop
        QVERIFY(musicmath::volumeFor(false, 1.0) < musicmath::volumeFor(true, 1.0));
    }

    void duckFallsAndRecoversOnItsTimes() {
        double g = 1.0;
        const double dt = 1.0 / 1000.0;
        int fall = 0;
        while (g > musicmath::kDuckedGain) { g = musicmath::stepDuck(g, true, dt); ++fall; }
        QVERIFY(qAbs(fall * dt - musicmath::kAttackSeconds) < 0.005);
        QCOMPARE(musicmath::stepDuck(g, true, dt), musicmath::kDuckedGain); // holds at the floor
        int rise = 0;
        while (g < 1.0) { g = musicmath::stepDuck(g, false, dt); ++rise; }
        QVERIFY(qAbs(rise * dt - musicmath::kReleaseSeconds) < 0.005);
        QCOMPARE(musicmath::stepDuck(g, false, dt), 1.0);
    }

    static double rms(AudioGenerator& g) {
        QByteArray buf(16384, 0);
        const qint64 n = g.readData(buf.data(), buf.size());
        const qint16* s = reinterpret_cast<const qint16*>(buf.constData());
        double sum = 0;
        for (qint64 i = 0; i < n / 2; ++i) sum += double(s[i]) * s[i];
        return std::sqrt(sum / double(n / 2));
    }

    void generatorIsQuieterWhileDucked() {
        auto level = [](bool duck) {
            AudioGenerator g;
            g.start();
            g.setEngineParameters(0, false, false, 0);
            g.setBusGains(1, 1, 0, 0, false); // music only
            g.setMusic(0, true, 1.0);
            g.setMusicDuck(duck);
            for (int i = 0; i < 12; ++i) rms(g); // let the duck settle (about 0.7 s of audio)
            return rms(g);
        };
        QVERIFY(level(true) < level(false) * 0.7);
        QVERIFY(level(false) > 0.0);
    }

    void menuTrackProducesSound() {
        AudioGenerator g;
        g.start();
        g.setBusGains(1, 1, 0, 0, false);
        g.setMusic(musicmath::kMenuTrack, true, 1.0);
        double best = 0;
        for (int i = 0; i < 6; ++i) best = qMax(best, rms(g));
        QVERIFY(best > 0.0);
    }
};

QTEST_MAIN(TstMusicMath)
#include "tst_music_math.moc"
