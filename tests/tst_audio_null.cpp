#include <QSettings>
#include <QtTest>
#include <cstring>
#include <new>

#include "AudioSynthesizer.h"
#include "GameEngine.h"

// AU1: the game must run with no audio device. APEX_AUDIO=null (set below, as on a headless CI machine)
// forces the silent backend, so this test behaves the same whether or not the machine has sound.
class TstAudioNull : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { qputenv("APEX_AUDIO", "null"); }

    void initializeSelectsTheNullBackend() {
        AudioSynthesizer audio;
        audio.initialize();
        QVERIFY(audio.isNull());
        audio.initialize(); // calling it twice is harmless
        QVERIFY(audio.isNull());
    }

    void everyCallIsANoOp() {
        AudioSynthesizer audio;
        audio.initialize();
        audio.updateEngine(6000, true, false, 120.0);
        audio.playCrash();
        audio.setHorn(true);
        audio.setHorn(false);
        audio.updateMusic(2, true, 0.5);
        QVERIFY(audio.isNull());
    }

    void visualizerIsFlatZeroNotGarbage() {
        AudioSynthesizer audio;
        audio.initialize();
        qreal levels[16];
        for (qreal& l : levels) l = 12345.0; // poison: the call must overwrite every entry
        audio.getVisualizer(levels, 16);
        for (qreal l : levels) QCOMPARE(l, 0.0);
    }

    static double rms(AudioGenerator& g) {
        // Average over many buffers: the voices' phases drift between measurements, and a single short window can make two
        // sounds together read quieter than one of them (seen on macOS arm64).
        QByteArray buf(8192, 0);
        double sum = 0;
        qint64 samples = 0;
        for (int pass = 0; pass < 24; ++pass) {
            const qint64 n = g.readData(buf.data(), buf.size());
            const qint16* s = reinterpret_cast<const qint16*>(buf.constData());
            for (qint64 i = 0; i < n / 2; ++i) sum += double(s[i]) * s[i];
            samples += n / 2;
        }
        return std::sqrt(sum / double(samples));
    }

    void mixerBusesScaleTheirOwnSoundOnly() {
        AudioGenerator g;
        g.start();
        g.setEngineParameters(4000, true, false, 100);
        g.setMusic(0, false, 0.0);
        g.setHorn(true);
        g.setBusGains(1, 1, 1, 1, false);
        const double both = rms(g);
        g.setBusGains(1, 1, 0, 1, false); // engine bus off: only the horn remains
        const double hornOnly = rms(g);
        g.setBusGains(1, 1, 1, 0, false); // effects bus off: only the engine remains
        const double engineOnly = rms(g);
        QVERIFY(both > 0 && hornOnly > 0 && engineOnly > 0);
        QVERIFY(hornOnly < both && engineOnly < both);
        g.setBusGains(0.5, 1, 1, 1, false);
        QVERIFY(rms(g) < both * 0.7);
        g.setBusGains(1, 1, 1, 1, true); // muted
        QCOMPARE(rms(g), 0.0);
    }

    void engineVoiceFollowsRpmAndCylinders() {
        // Count rising zero crossings: pitch must rise with RPM and with cylinder count.
        auto crossings = [](double rpm, int cylinders, bool throttle) {
            AudioGenerator g;
            g.start();
            EngineSound v;
            v.cylinders = cylinders;
            g.setEngineVoice(v);
            g.setBusGains(1, 0, 1, 0, false);
            g.setMusic(0, false, 0);
            g.setEngineParameters(rpm, throttle, false, 50);
            QByteArray buf(4 * 44100 / 4, 0); // 0.25 s
            g.readData(buf.data(), buf.size());
            const qint16* s = reinterpret_cast<const qint16*>(buf.constData());
            int n = 0;
            bool high = false; // hysteresis, so noise around zero is not counted as extra cycles
            for (int i = 0; i < buf.size() / 4; ++i) {
                const int v = s[i * 2];
                if (!high && v > 1500) {
                    high = true;
                    ++n;
                } else if (high && v < -1500) {
                    high = false;
                }
            }
            return n;
        };
        QVERIFY(crossings(6000, 4, true) > crossings(3000, 4, true) * 1.5);
        QVERIFY(crossings(3000, 8, true) > crossings(3000, 4, true) * 1.5);
    }

    void revLimiterChopsTheNote() {
        auto energyVariance = [](double rpm) {
            AudioGenerator g;
            g.start();
            EngineSound v;
            v.redlineRpm = 7000;
            g.setEngineVoice(v);
            g.setBusGains(1, 0, 1, 0, false);
            g.setMusic(0, false, 0);
            g.setEngineParameters(rpm, true, false, 50);
            QByteArray buf(4 * 44100, 0); // one second
            g.readData(buf.data(), buf.size());
            const qint16* s = reinterpret_cast<const qint16*>(buf.constData());
            double lo = 1e9, hi = 0;
            for (int w = 0; w < 100; ++w) {
                double e = 0;
                for (int i = 0; i < 441; ++i) e += qAbs(double(s[(w * 441 + i) * 2]));
                lo = qMin(lo, e);
                hi = qMax(hi, e);
            }
            return hi / qMax(lo, 1.0);
        };
        QVERIFY(energyVariance(6990) > energyVariance(4000) * 3.0); // at the limiter the loudness pumps
    }

    void aRivalOnTheRightIsLouderInTheRightChannel() {
        AudioGenerator g;
        g.start();
        g.setBusGains(1, 0, 0, 1, false);
        g.setMusic(0, false, 0);
        g.setEngineParameters(900, false, false, 0);
        RivalVoice v;
        v.pan = 1.0f;
        v.gain = 1.0f;
        g.setRivals(&v, 1);
        QByteArray buf(4 * 4410, 0);
        g.readData(buf.data(), buf.size());
        const qint16* s = reinterpret_cast<const qint16*>(buf.constData());
        double l = 0, r = 0;
        for (int i = 0; i < 4410; ++i) {
            l += qAbs(double(s[i * 2]));
            r += qAbs(double(s[i * 2 + 1]));
        }
        QVERIFY(r > l * 3.0);
    }

    void windAndSquealAddSoundOnTheEffectsBusOnly() {
        auto level = [](double speed, double slip, int engineBusOn) {
            AudioGenerator g;
            g.start();
            g.setBusGains(1, 0, engineBusOn, 1, false);
            g.setMusic(0, false, 0);
            g.setEngineParameters(900, false, false, speed);
            g.setSurface(slip, false);
            QByteArray buf(4 * 8820, 0);
            g.readData(buf.data(), buf.size());
            const qint16* s = reinterpret_cast<const qint16*>(buf.constData());
            double e = 0;
            for (int i = 0; i < 8820; ++i) e += qAbs(double(s[i * 2]));
            return e;
        };
        QVERIFY(level(200, 0, 0) > level(0, 0, 0) * 5.0);     // wind grows with speed (engine bus muted)
        QVERIFY(level(100, 1.0, 0) > level(100, 0, 0) * 1.3); // squeal adds to it
    }

    void aNewGeneratorHasNoRivalSoundWhateverWasInItsMemory() {
        alignas(AudioGenerator) static unsigned char storage[sizeof(AudioGenerator)];
        std::memset(storage, 0x3f, sizeof storage); // as floats this reads 0.747: a loud rival if nothing initialises it
        AudioGenerator* g = new (storage) AudioGenerator;
        g->start();
        g->setMusic(0, false, 0.0);
        g->setBusGains(1, 0, 0, 1, false); // only the effects bus, and no effect is playing
        g->setEngineParameters(900, false, false, 0.0);
        const double level = rms(*g);
        g->~AudioGenerator();
        QCOMPARE(level, 0.0);
    }

    void volumesPersistInSettings() {
        QCoreApplication::setOrganizationName("ApexTest");
        QCoreApplication::setApplicationName("tst_audio_mixer");
        QSettings().clear();
        {
            AudioSynthesizer a;
            a.initialize();
            MixerSettings m;
            m.master = 0.4;
            m.music = 0.3;
            m.engine = 0.8;
            m.sfx = 0.6;
            m.muted = true;
            a.setVolumes(m);
        }
        AudioSynthesizer b;
        b.initialize();
        QCOMPARE(b.volumes().master, 0.4);
        QCOMPARE(b.volumes().sfx, 0.6);
        QVERIFY(b.volumes().muted);
        b.toggleMute();
        QVERIFY(!b.volumes().muted);
        QSettings().clear();
    }

    void aShortRaceRunsHeadlessWithTheNullBackend() {
        AudioSynthesizer audio;
        audio.initialize();
        GameEngine engine;
        engine.setSeed(5);
        engine.resetPlayer();
        engine.setThrottle(true);
        for (int i = 0; i < 1200; ++i) { // 10 s, feeding audio exactly like the window's game loop does
            engine.update(GameEngine::kSimDt);
            const PlayerCar& p = engine.getPlayer();
            audio.updateEngine(p.rpm, p.isAccelerating, p.isBraking, p.speed);
            audio.setHorn(p.hornActive);
            const InfotainmentState& info = engine.getInfotainment();
            audio.updateMusic(info.currentTrack, info.isPlaying, info.volume);
            qreal viz[16];
            audio.getVisualizer(viz, 16);
            engine.setVisualizerLevels(viz, 16);
        }
        QVERIFY(engine.getPlayer().speed > 20.0);
        QVERIFY(audio.isNull());
    }
};

QTEST_MAIN(TstAudioNull)
#include "tst_audio_null.moc"
