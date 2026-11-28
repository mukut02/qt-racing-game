#include <QtTest>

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
