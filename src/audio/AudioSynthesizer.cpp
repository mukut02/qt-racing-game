#include "AudioSynthesizer.h"
#include <QDebug>
#include <QSettings>
#include <QMediaDevices>
#include <QtMath>
#include <QRandomGenerator>

AudioGenerator::AudioGenerator(QObject* parent)
    : QIODevice(parent) {
}

void AudioGenerator::start() {
    open(QIODevice::ReadOnly);
}

void AudioGenerator::stop() {
    close();
}

void AudioGenerator::setEngineParameters(qreal rpm, bool throttle, bool braking, qreal speed) {
    m_rpm = rpm;
    m_throttle = throttle;
    m_braking = braking;
    m_speed = speed;
}

void AudioGenerator::setEngineVoice(const EngineSound& v) {
    m_voice = v;
}

void AudioGenerator::setSurface(qreal slip, bool kerb) {
    m_slip = float(qBound(0.0, slip, 1.0));
    m_kerb = kerb;
}

void AudioGenerator::setRivals(const RivalVoice* voices, int count) {
    for (int i = 0; i < 3; ++i) {
        const bool on = voices && i < count;
        m_rivalPan[i] = on ? voices[i].pan : 0.f;
        m_rivalGain[i] = on ? voices[i].gain : 0.f;
        m_rivalPitch[i] = on ? voices[i].pitch : 1.f;
    }
}

void AudioGenerator::playBeep(qreal freq, qreal seconds) {
    m_beepFreq = float(freq);
    m_beepSeconds = float(seconds); // picked up by the audio thread on its next buffer
}

void AudioGenerator::triggerCrash(qreal severity) {
    const qreal hit = qBound(0.0, severity * 2.0, 1.0); // severity 0.5 (100 km/h closing) is already the full hit
    m_crashLength = 0.30 + 0.30 * hit;
    m_crashGain = 0.40 + 0.45 * hit;
    m_crashTimer = m_crashLength;
}

void AudioGenerator::setHorn(bool active) {
    m_horn = active;
}

void AudioGenerator::setMusic(int track, bool playing, qreal volume) {
    m_musicTrack = track;
    m_musicPlaying = playing;
    m_musicVolume = qBound(0.0, volume, 1.0);
}

void AudioGenerator::getVisualizer(qreal* levels, int count) {
    if (!levels) {
        return;
    }
    for (int i = 0; i < count && i < 16; ++i) {
        levels[i] = m_visualizer[i];
    }
}

qint64 AudioGenerator::readData(char* data, qint64 maxlen) {
    // Generate 16-bit PCM Stereo @ 44100 Hz
    const int sampleRate = 44100;
    int samplesToGenerate = maxlen / 4; // 2 channels * 2 bytes
    qint16* out = reinterpret_cast<qint16*>(data);

    // Pitch follows RPM through the firing rate of this engine (4-stroke: cylinders / 2 firings per revolution).
    const qreal engineFreq = (m_rpm / 60.0) * (m_voice.cylinders / 2.0);
    const qreal rpmNorm = qBound(0.0, (m_rpm - m_voice.idleRpm) / qMax(1.0, m_voice.redlineRpm - m_voice.idleRpm), 1.0);
    // Load: under throttle the upper harmonics and the exhaust note build; off throttle it settles to a duller idle.
    const qreal load = m_throttle ? 1.0 : 0.25;
    const qreal engineVol = (m_throttle ? 0.30 : 0.16) + 0.08 * rpmNorm;
    const qreal h2 = 0.25 + 0.35 * m_voice.harmonicMix * load;
    const qreal h3 = 0.10 + 0.30 * m_voice.harmonicMix * load * (0.5 + 0.5 * m_voice.exhaustMix);
    const bool atLimiter = m_throttle && m_rpm >= m_voice.redlineRpm * 0.985;
    // A sharp RPM drop under throttle is a gear change: a short thump.
    if (m_prevRpm - m_rpm > m_voice.redlineRpm * 0.08 && m_throttle) {
        m_shiftTimer = 0.09;
    }
    m_prevRpm = m_rpm;
    const bool crackle = !m_throttle && rpmNorm > 0.55;

    const int stepSamples = 5292; // ~125 BPM 16th-note step

    // Melodic pitch tables for 4 distinct synthwave tracks
    static const qreal leadNotesTrack0[8] = {293.66, 349.23, 440.00, 523.25, 440.00, 349.23, 391.99, 440.00}; // D minor
    static const qreal leadNotesTrack1[8] = {440.00, 523.25, 659.25, 587.33, 523.25, 440.00, 392.00, 440.00}; // A minor Outrun
    static const qreal leadNotesTrack2[8] = {349.23, 440.00, 523.25, 587.33, 698.46, 587.33, 523.25, 440.00}; // F major Sunset
    static const qreal leadNotesTrack3[8] = {329.63, 392.00, 493.88, 587.33, 659.25, 587.33, 493.88, 392.00}; // E minor Overdrive

    static const qreal leadNotesMenu[8] = {261.63, 329.63, 392.00, 329.63, 293.66, 349.23, 440.00, 349.23}; // C major, slow and soft
    static const qreal bassNotesMenu[4] = {65.41, 87.31, 98.00, 73.42};

    static const qreal bassNotesTrack0[4] = {73.42, 87.31, 98.00, 110.00};
    static const qreal bassNotesTrack1[4] = {55.00, 65.41, 73.42, 82.41};
    static const qreal bassNotesTrack2[4] = {87.31, 116.54, 130.81, 73.42};
    static const qreal bassNotesTrack3[4] = {82.41, 98.00, 110.00, 123.47};

    qreal curBassEnergy = 0;
    qreal curLeadEnergy = 0;
    qreal curHihatEnergy = 0;

    for (int i = 0; i < samplesToGenerate; ++i) {
        // 1. Engine sound synthesis (fundamental + harmonics + rumble)
        m_phaseEngine += (2.0 * M_PI * engineFreq) / sampleRate;
        if (m_phaseEngine > 2.0 * M_PI) {
            m_phaseEngine -= 2.0 * M_PI;
        }

        qreal sampleEngine = qSin(m_phaseEngine) * 0.6 + qSin(m_phaseEngine * 2.0) * h2 + qSin(m_phaseEngine * 3.0) * h3;

        // Subtle exhaust rumble
        qreal noise = ((m_rng.generate() % 1000) / 1000.0 - 0.5) * 0.08;
        qreal engineBus = (sampleEngine + noise) * engineVol;
        if (atLimiter) { // rev limiter: the fuel cut chops the note about 17 times a second
            m_limiterPhase += 17.0 / sampleRate;
            if (m_limiterPhase >= 1.0) {
                m_limiterPhase -= 1.0;
            }
            if (m_limiterPhase > 0.55) {
                engineBus *= 0.15;
            }
        }
        if (m_shiftTimer > 0) {
            engineBus += qSin(m_phaseEngine * 0.5) * 0.35 * (m_shiftTimer / 0.09);
            m_shiftTimer -= 1.0 / sampleRate;
        }
        if (crackle) { // off-throttle exhaust pops at high RPM
            if (m_popTimer > 0) {
                engineBus += ((m_rng.generate() % 1000) / 1000.0 - 0.5) * 0.9 * (m_popTimer / 0.02);
                m_popTimer -= 1.0 / sampleRate;
            } else if (m_rng.generate() % 9000 == 0) {
                m_popTimer = 0.02;
            }
        }
        qreal sfxBus = 0;
        qreal musicBus = 0;

        // 2. Tire screech sound on heavy braking at speed
        if (m_braking && m_speed > 40) {
            qreal screechNoise = ((m_rng.generate() % 1000) / 1000.0 - 0.5) * 0.25;
            sfxBus += screechNoise;
        }

        // Nitro roar: a hiss with a low rising-and-falling rumble under it, only while it burns.
        if (m_nitro.load()) {
            m_nitroPhase += (2.0 * M_PI * (110.0 + 30.0 * qSin(m_nitroPhase * 0.01))) / sampleRate;
            if (m_nitroPhase > 2.0 * M_PI * 100.0) {
                m_nitroPhase -= 2.0 * M_PI * 100.0;
            }
            sfxBus += ((m_rng.generate() % 1000) / 1000.0 - 0.5) * 0.20 + qSin(m_nitroPhase) * 0.10;
        }

        // 3. Horn sound (400 Hz + 500 Hz dual-tone)
        if (m_horn) {
            m_phaseHorn1 += (2.0 * M_PI * 415.0) / sampleRate;
            m_phaseHorn2 += (2.0 * M_PI * 520.0) / sampleRate;
            if (m_phaseHorn1 > 2.0 * M_PI) {
                m_phaseHorn1 -= 2.0 * M_PI;
            }
            if (m_phaseHorn2 > 2.0 * M_PI) {
                m_phaseHorn2 -= 2.0 * M_PI;
            }
            sfxBus += (qSin(m_phaseHorn1) + qSin(m_phaseHorn2)) * 0.22;
        }

        // Wind noise rising with speed (one-pole low-pass of white noise)
        {
            const qreal white = (m_rng.generate() % 2000) / 1000.0 - 1.0;
            m_windState += (white - m_windState) * (0.02 + 0.10 * qBound(0.0, m_speed / 250.0, 1.0));
            sfxBus += m_windState * 0.55 * qBound(0.0, (m_speed - 20.0) / 230.0, 1.0);
        }
        // Tyre squeal from slip: a thin, wavering high tone plus hiss
        if (m_slip.load() > 0.05f && m_speed > 30) {
            m_squealPhase += (2.0 * M_PI * (1500.0 + 500.0 * m_slip.load())) / sampleRate;
            if (m_squealPhase > 2.0 * M_PI) {
                m_squealPhase -= 2.0 * M_PI;
            }
            sfxBus += (qSin(m_squealPhase) * 0.6 + ((m_rng.generate() % 1000) / 1000.0 - 0.5) * 0.4) * 0.12 * m_slip.load();
        }
        // Kerb / off-road rumble: low pulsing thump
        if (m_kerb.load()) {
            m_kerbPhase += (2.0 * M_PI * 24.0) / sampleRate;
            if (m_kerbPhase > 2.0 * M_PI) {
                m_kerbPhase -= 2.0 * M_PI;
            }
            sfxBus += qSin(m_kerbPhase) * qSin(m_kerbPhase * 3.1) * 0.35;
        }

        // One-shot beep (start lights, countdown)
        if (m_beepSeconds.load() > 0.0f) {
            m_beepLeft = m_beepSeconds.exchange(0.0f);
            m_beepPhase = 0;
        }
        if (m_beepLeft > 0) {
            m_beepPhase += (2.0 * M_PI * m_beepFreq.load()) / sampleRate;
            if (m_beepPhase > 2.0 * M_PI) {
                m_beepPhase -= 2.0 * M_PI;
            }
            sfxBus += qSin(m_beepPhase) * 0.35 * qMin(1.0, m_beepLeft / 0.02);
            m_beepLeft -= 1.0 / sampleRate;
        }

        // 4. Crash impact sound
        if (m_crashTimer > 0) {
            qreal crashNoise = ((m_rng.generate() % 1000) / 1000.0 - 0.5) * (m_crashTimer / m_crashLength) * m_crashGain;
            sfxBus += crashNoise;
            m_crashTimer -= (1.0 / sampleRate);
        }

        // 5. Procedural 80s Synthwave Music Radio
        if (m_musicPlaying && m_musicVolume > 0.01) {
            int step = (m_musicSampleCount / stepSamples) % 32;
            qreal stepProgress = (m_musicSampleCount % stepSamples) / (qreal)stepSamples;

            int chordIdx = (step / 8) % 4;
            int melodyIdx = step % 8;

            int trackIdx = qBound(0, m_musicTrack, musicmath::kMenuTrack);
            m_duckGain = musicmath::stepDuck(m_duckGain, m_duckTarget.load(), 1.0 / sampleRate);
            qreal bassFreq = (trackIdx == musicmath::kMenuTrack) ? bassNotesMenu[chordIdx] : (trackIdx == 0) ? bassNotesTrack0[chordIdx] : ((trackIdx == 1) ? bassNotesTrack1[chordIdx] : ((trackIdx == 2) ? bassNotesTrack2[chordIdx] : bassNotesTrack3[chordIdx]));
            qreal leadFreq = (trackIdx == musicmath::kMenuTrack) ? leadNotesMenu[melodyIdx] : (trackIdx == 0) ? leadNotesTrack0[melodyIdx] : ((trackIdx == 1) ? leadNotesTrack1[melodyIdx] : ((trackIdx == 2) ? leadNotesTrack2[melodyIdx] : leadNotesTrack3[melodyIdx]));

            // Pumping 16th-note sawtooth bassline
            m_musicPhaseBass += (2.0 * M_PI * bassFreq) / sampleRate;
            if (m_musicPhaseBass > 2.0 * M_PI) {
                m_musicPhaseBass -= 2.0 * M_PI;
            }
            qreal bassWave = (m_musicPhaseBass / M_PI) - 1.0;
            qreal bassEnv = qMax(0.0, 1.0 - stepProgress * 1.6);
            qreal bassSample = bassWave * bassEnv * 0.40;
            curBassEnergy += qAbs(bassSample);

            // Singing melody lead synth with chorus harmonic
            m_musicPhaseLead += (2.0 * M_PI * leadFreq) / sampleRate;
            if (m_musicPhaseLead > 2.0 * M_PI) {
                m_musicPhaseLead -= 2.0 * M_PI;
            }
            qreal leadWave = (qSin(m_musicPhaseLead) > 0 ? 0.35 : -0.35) + qSin(m_musicPhaseLead * 2.003) * 0.22;
            qreal leadEnv = qMax(0.0, 1.0 - stepProgress * 0.85);
            qreal leadSample = leadWave * leadEnv * 0.32;
            curLeadEnergy += qAbs(leadSample);

            // Punchy kick drum on beats 0, 4, 8, 12...
            qreal kickSample = 0;
            if (step % 4 == 0) {
                qreal kickFreq = 42.0 + 95.0 * qMax(0.0, 1.0 - stepProgress * 3.5);
                m_musicPhaseKick += (2.0 * M_PI * kickFreq) / sampleRate;
                if (m_musicPhaseKick > 2.0 * M_PI) {
                    m_musicPhaseKick -= 2.0 * M_PI;
                }
                kickSample = qSin(m_musicPhaseKick) * qMax(0.0, 1.0 - stepProgress * 2.2) * 0.50;
                curBassEnergy += qAbs(kickSample);
            }

            // Crisp 16th-note hi-hat tick
            qreal hihat = ((m_rng.generate() % 1000) / 1000.0 - 0.5) * qMax(0.0, 1.0 - stepProgress * 5.0) * 0.12;
            curHihatEnergy += qAbs(hihat);

            qreal musicSample = (bassSample + leadSample + kickSample + hihat) * m_musicVolume * m_duckGain;
            musicBus += musicSample;
            m_musicSampleCount++;
        }

        // Mixer: per-bus gains, then master (all set from the GUI thread, read here without locks)
        const qreal master = m_muted.load() ? 0.0 : m_gainMaster.load();
        qreal totalSample = (engineBus * m_gainEngine.load() + sfxBus * m_gainSfx.load() + musicBus * m_gainMusic.load()) * master;

        // Clamp to 16-bit range
        totalSample = qBound(-1.0, totalSample, 1.0);

        // Rivals: panned, distance-attenuated, Doppler-shifted engine drones (on the effects bus)
        qreal left = totalSample, right = totalSample;
        for (int v = 0; v < 3; ++v) {
            const qreal g = m_rivalGain[v].load();
            if (g <= 0.001) {
                continue;
            }
            m_rivalPhase[v] += (2.0 * M_PI * 96.0 * m_rivalPitch[v].load()) / sampleRate;
            if (m_rivalPhase[v] > 2.0 * M_PI) {
                m_rivalPhase[v] -= 2.0 * M_PI;
            }
            const qreal tone = (qSin(m_rivalPhase[v]) * 0.6 + qSin(m_rivalPhase[v] * 2.0) * 0.3) * g * 0.35 * m_gainSfx.load() * master;
            const qreal pan = qBound(-1.0, qreal(m_rivalPan[v].load()), 1.0);
            left += tone * qSqrt(0.5 * (1.0 - pan));
            right += tone * qSqrt(0.5 * (1.0 + pan));
        }
        left = qBound(-1.0, left, 1.0);
        right = qBound(-1.0, right, 1.0);

        // Stereo out
        *out++ = static_cast<qint16>(left * 32767);
        *out++ = static_cast<qint16>(right * 32767);
    }

    // Update 16-band visualizer spectrum smoothly
    if (samplesToGenerate > 0) {
        qreal bLvl = qMin(1.0, (curBassEnergy / samplesToGenerate) * 4.2);
        qreal lLvl = qMin(1.0, (curLeadEnergy / samplesToGenerate) * 5.5);
        qreal hLvl = qMin(1.0, (curHihatEnergy / samplesToGenerate) * 8.0);

        for (int k = 0; k < 16; ++k) {
            qreal target = 0;
            if (k < 4) {
                target = bLvl * (0.8 + 0.2 * (k % 2));
            } else if (k < 11) {
                target = lLvl * (0.75 + 0.25 * ((k * 3) % 4) / 4.0);
            } else {
                target = hLvl * (0.7 + 0.3 * (k % 3) / 3.0);
            }

            if (!m_musicPlaying) {
                target = 0;
            }
            m_visualizer[k] = m_visualizer[k] * 0.65 + target * 0.35;
        }
    }

    return samplesToGenerate * 4;
}

AudioSynthesizer::AudioSynthesizer(QObject* parent)
    : QObject(parent) {
}

AudioSynthesizer::~AudioSynthesizer() {
    closeOutput();
}

void AudioSynthesizer::closeOutput() {
    if (m_audioSink) {
        m_audioSink->stop();
        delete m_audioSink;
        m_audioSink = nullptr;
    }
    if (m_generator) {
        m_generator->stop();
        delete m_generator;
        m_generator = nullptr;
    }
    m_openDeviceId.clear();
}

void AudioSynthesizer::initialize() {
    if (m_initialized) {
        return;
    }
    m_initialized = true;
    loadVolumes();
    if (!m_devices) {
        m_devices = new QMediaDevices(this);
        connect(m_devices, &QMediaDevices::audioOutputsChanged, this, &AudioSynthesizer::onAudioOutputsChanged);
    }
    openOutput();
}

// Tries to open the default output. Any failure leaves the null backend (m_generator == nullptr) in place.
void AudioSynthesizer::openOutput() {
    closeOutput();

    auto goSilent = [this](const char* why) {
        if (!m_loggedNull) {
            m_loggedNull = true;
            qInfo() << "[AUDIO] running silently:" << why;
        }
    };

    if (qEnvironmentVariable("APEX_AUDIO") == QLatin1String("null")) {
        goSilent("APEX_AUDIO=null");
        return;
    }

    QAudioFormat format;
    format.setSampleRate(44100);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Int16);

    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        goSilent("no audio output device");
        return;
    }
    if (!device.isFormatSupported(format)) {
        goSilent("the output device does not support 44.1 kHz stereo 16-bit");
        return;
    }

    auto* sink = new QAudioSink(device, format, this);
    auto* generator = new AudioGenerator(this);
    generator->start();
    sink->start(generator);
    if (sink->error() != QAudio::NoError || sink->state() == QAudio::StoppedState) {
        delete sink;
        delete generator;
        goSilent("the audio sink failed to open");
        return;
    }

    m_audioSink = sink;
    m_generator = generator;
    applyMixer();
    m_openDeviceId = device.id();
    m_loggedNull = false; // a later failure should be reported again
}

// Headphones unplugged or a device added: reopen if we have no sound, or if the default device changed.
void AudioSynthesizer::onAudioOutputsChanged() {
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (!m_generator || device.id() != m_openDeviceId) {
        openOutput();
    }
}

void AudioGenerator::setBusGains(qreal master, qreal music, qreal engine, qreal sfx, bool muted) {
    m_gainMaster = qBound(0.0, master, 1.0);
    m_gainMusic = qBound(0.0, music, 1.0);
    m_gainEngine = qBound(0.0, engine, 1.0);
    m_gainSfx = qBound(0.0, sfx, 1.0);
    m_muted = muted;
}

void AudioSynthesizer::setVolumes(const MixerSettings& m, bool save) {
    m_mixer.master = qBound(0.0, m.master, 1.0);
    m_mixer.music = qBound(0.0, m.music, 1.0);
    m_mixer.engine = qBound(0.0, m.engine, 1.0);
    m_mixer.sfx = qBound(0.0, m.sfx, 1.0);
    m_mixer.muted = m.muted;
    applyMixer();
    if (save) {
        QSettings q;
        q.setValue("audio/master", m_mixer.master);
        q.setValue("audio/music", m_mixer.music);
        q.setValue("audio/engine", m_mixer.engine);
        q.setValue("audio/sfx", m_mixer.sfx);
        q.setValue("audio/muted", m_mixer.muted);
    }
}

void AudioSynthesizer::toggleMute() {
    MixerSettings m = m_mixer;
    m.muted = !m.muted;
    setVolumes(m);
}

void AudioSynthesizer::loadVolumes() {
    QSettings q;
    MixerSettings m;
    m.master = q.value("audio/master", 1.0).toDouble();
    m.music = q.value("audio/music", 1.0).toDouble();
    m.engine = q.value("audio/engine", 1.0).toDouble();
    m.sfx = q.value("audio/sfx", 1.0).toDouble();
    m.muted = q.value("audio/muted", false).toBool();
    setVolumes(m, false);
}

void AudioSynthesizer::applyMixer() {
    if (m_generator) {
        m_generator->setBusGains(m_mixer.master, m_mixer.music, m_mixer.engine, m_mixer.sfx, m_mixer.muted);
    }
}

void AudioSynthesizer::setNitro(bool on) {
    if (m_generator) {
        m_generator->setNitro(on);
    }
}

void AudioSynthesizer::setSurface(qreal slip, bool kerb) {
    if (m_generator) {
        m_generator->setSurface(slip, kerb);
    }
}

void AudioSynthesizer::setRivals(const RivalVoice* voices, int count) {
    if (m_generator) {
        m_generator->setRivals(voices, count);
    }
}

void AudioSynthesizer::setEngineVoice(int engineIndex) {
    if (m_generator) {
        m_generator->setEngineVoice(kEngines[qBound(0, engineIndex, kEngineCount - 1)].sound);
    }
}

void AudioSynthesizer::updateEngine(qreal rpm, bool throttle, bool braking, qreal speed) {
    if (m_generator) {
        m_generator->setEngineParameters(rpm, throttle, braking, speed);
    }
}

void AudioSynthesizer::playBeep(qreal freq, qreal seconds) {
    if (m_generator) {
        m_generator->playBeep(freq, seconds);
    }
}

void AudioSynthesizer::playCrash(qreal severity) {
    if (m_generator) {
        m_generator->triggerCrash(severity);
    }
}

void AudioSynthesizer::setHorn(bool active) {
    if (m_generator) {
        m_generator->setHorn(active);
    }
}

void AudioSynthesizer::updateMusic(int track, bool playing, qreal volume, bool raceLive, bool duck) {
    if (m_generator) {
        m_generator->setMusic(musicmath::trackFor(raceLive, track), playing, musicmath::volumeFor(raceLive, volume));
        m_generator->setMusicDuck(duck && raceLive);
    }
}

void AudioSynthesizer::getVisualizer(qreal* levels, int count) {
    if (m_generator) {
        m_generator->getVisualizer(levels, count);
    } else {
        for (int i = 0; i < count; ++i) {
            levels[i] = 0.0; // silent backend: flat visualizer, never uninitialised data
        }
    }
}
