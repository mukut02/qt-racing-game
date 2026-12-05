#ifndef AUDIOSYNTHESIZER_H
#define AUDIOSYNTHESIZER_H

#include <QObject>
#include <QIODevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>
#include <QByteArray>
#include <atomic>
#include "GameData.h"
#include "MusicMath.h"
#include <QRandomGenerator>

// A nearby rival heard through the speakers: pan -1 (left) to +1 (right), gain 0..1, pitch scale (Doppler).
struct RivalVoice {
    float pan = 0;
    float gain = 0;
    float pitch = 1;
};
constexpr int kRivalVoices = 3;

class AudioGenerator : public QIODevice {
    Q_OBJECT
public:
    explicit AudioGenerator(QObject* parent = nullptr);

    void start();
    void stop();

    qint64 readData(char* data, qint64 maxlen) override;
    qint64 writeData(const char* data, qint64 len) override {
        Q_UNUSED(data);
        Q_UNUSED(len);
        return 0;
    }
    qint64 bytesAvailable() const override { return 4096 + QIODevice::bytesAvailable(); }

    void setEngineParameters(qreal rpm, bool throttle, bool braking, qreal speed);
    void triggerCrash(qreal severity = 0.25);
    void playBeep(qreal freq, qreal seconds);
    void setHorn(bool active);
    void setMusic(int track, bool playing, qreal volume);
    void setMusicDuck(bool duck) { m_duckTarget = duck; } // an announcement is on screen: lower the music
    void getVisualizer(qreal* levels, int count);
    // Mixer buses (0..1 each). Set from the GUI thread; the audio thread only reads them.
    void setEngineVoice(const EngineSound& v);
    void setSurface(qreal slip, bool kerb);
    void setNitro(bool on) { m_nitro = on; }
    void setRivals(const RivalVoice* voices, int count);
    void setBusGains(qreal master, qreal music, qreal engine, qreal sfx, bool muted);

private:
    std::atomic<qreal> m_gainMaster{1.0}, m_gainMusic{1.0}, m_gainEngine{1.0}, m_gainSfx{1.0};
    std::atomic<bool> m_muted{false};
    EngineSound m_voice;
    std::atomic<float> m_slip{0};
    std::atomic<bool> m_nitro{false};
    qreal m_nitroPhase = 0;
    std::atomic<bool> m_kerb{false};
    // Every element needs a value: a default-constructed std::atomic holds whatever bytes were there (C++17).
    std::atomic<float> m_rivalPan[3] = {0.f, 0.f, 0.f};
    std::atomic<float> m_rivalGain[3] = {0.f, 0.f, 0.f};
    std::atomic<float> m_rivalPitch[3] = {1.f, 1.f, 1.f};
    qreal m_rivalPhase[3] = {0, 0, 0};
    qreal m_windState = 0;
    qreal m_squealPhase = 0;
    qreal m_kerbPhase = 0;
    qreal m_prevRpm = 900;
    qreal m_shiftTimer = 0;
    qreal m_popTimer = 0;
    qreal m_limiterPhase = 0;
    qreal m_rpm = 900;
    bool m_throttle = false;
    bool m_braking = false;
    qreal m_speed = 0;
    bool m_horn = false;

    qreal m_phaseEngine = 0;
    qreal m_phaseHorn1 = 0;
    qreal m_phaseHorn2 = 0;
    qreal m_crashTimer = 0;
    qreal m_crashLength = 0.45; // seconds and loudness of the crash noise, set per impact
    qreal m_crashGain = 0.6;
    std::atomic<float> m_beepFreq{0};
    std::atomic<float> m_beepSeconds{0};
    qreal m_beepLeft = 0;
    qreal m_beepPhase = 0;
    QRandomGenerator m_rng{QRandomGenerator::system()->generate()}; // noise for the audio thread only

    // Procedural Synth Music Engine
    int m_musicTrack = 0;
    bool m_musicPlaying = true;
    qreal m_musicVolume = 0.50;
    qreal m_musicPhaseLead = 0;
    qreal m_musicPhaseBass = 0;
    qreal m_musicPhaseKick = 0;
    qint64 m_musicSampleCount = 0;
    qreal m_visualizer[16] = {0};
    std::atomic<bool> m_duckTarget{false};
    qreal m_duckGain = 1.0; // audio thread only
};

struct MixerSettings {
    qreal master = 1.0;
    qreal music = 1.0;
    qreal engine = 1.0;
    qreal sfx = 1.0;
    bool muted = false;
};

class AudioSynthesizer : public QObject {
    Q_OBJECT
public:
    explicit AudioSynthesizer(QObject* parent = nullptr);
    ~AudioSynthesizer() override;

    // Opens the default output device. With no device (or APEX_AUDIO=null, or a sink that fails to open) the
    // synthesizer switches to a silent null backend: every call below becomes a no-op and the game runs on.
    // It logs that once, and tries again when audio devices are plugged in or removed.
    void initialize();
    bool isNull() const { return !m_generator; }
    // Master / music / engine / effects volumes and mute, saved in QSettings ("audio/*") and restored at initialize().
    const MixerSettings& volumes() const { return m_mixer; }
    void setVolumes(const MixerSettings& m, bool save = true);
    void toggleMute();
    // Picks the engine voice (cylinders, redline, timbre) from data/engines.json.
    void setEngineVoice(int engineIndex);
    // Tyre squeal (slip 0..1) and kerb/off-road rumble.
    void setSurface(qreal slip, bool kerb);
    void setNitro(bool on);
    // Up to three nearby rivals, positioned and Doppler-shifted by the caller.
    void setRivals(const RivalVoice* voices, int count);
    void updateEngine(qreal rpm, bool throttle, bool braking, qreal speed);
    // severity: the Collision event's 0..1 closing speed. A tap is short and soft, a 100 km/h hit long and loud.
    void playCrash(qreal severity = 0.25);
    void playBeep(qreal freq, qreal seconds);
    void setHorn(bool active);
    // raceLive picks the radio track, anything else the menu loop; duck lowers the music under an announcement (plan AU5).
    void updateMusic(int track, bool playing, qreal volume, bool raceLive = true, bool duck = false);
    void getVisualizer(qreal* levels, int count);

private:
    void loadVolumes();
    void applyMixer();
    MixerSettings m_mixer;
    void openOutput();
    void closeOutput();
    void onAudioOutputsChanged();

    QAudioSink* m_audioSink = nullptr;
    AudioGenerator* m_generator = nullptr;
    QMediaDevices* m_devices = nullptr;
    QByteArray m_openDeviceId;
    bool m_initialized = false;
    bool m_loggedNull = false;
};

#endif // AUDIOSYNTHESIZER_H
