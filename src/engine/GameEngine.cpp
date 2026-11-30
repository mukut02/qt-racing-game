#include "GameEngine.h"
#include "Tuning.h"
#include "GameData.h"
#include <QtMath>
#include <QRandomGenerator>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include "Qualifying.h"
#include "TyreFuel.h"
#include <algorithm>

void GameEngine::seedGenerators() {
    m_rng.seed(m_seed);
    m_fxRng.seed(m_seed ^ 0x9E3779B9u);
}

void GameEngine::setSeed(quint32 seed) {
    m_seed = seed;
    m_seedPending = true;
    seedGenerators();
}

GameEngine::GameEngine(QObject* parent)
    : QObject(parent), m_rules(RaceRules::make(RaceMode::Classic)) {
    m_seed = QRandomGenerator::system()->generate();
    seedGenerators();
    m_profile.load();
    m_series = ChampionshipSeries::load(championshipPath());
    m_player.selectedCar = m_profile.selectedCar;
    m_player.selectedEngine = m_profile.selectedEngine;
    setTrackTheme(THEME_SUNSET_COAST);
    resetPlayer();
}

GameEngine::~GameEngine() = default; // here, where RaceRules is a complete type

ReplaySetup GameEngine::currentSetup(bool withStartSequence) const {
    ReplaySetup s;
    s.seed = m_seed;
    s.theme = static_cast<qint32>(m_track.getInfo().theme);
    s.timeOfDay = static_cast<qint32>(m_timeOfDay);
    s.difficulty = static_cast<qint32>(m_difficulty);
    s.mode = static_cast<qint32>(m_rules->mode());
    s.weather = static_cast<qint32>(m_weather);
    s.car = m_player.selectedCar;
    s.engine = m_player.selectedEngine;
    s.startSequence = withStartSequence;
    s.laps = lapCount();
    s.startStyle = static_cast<qint32>(m_startStyle);
    s.qualifyingLap = m_qualifyingLap;
    if (hasAnyUpgrades()) {
        for (int car = 0; car < kCarCount; ++car) {
            for (int part = 0; part < kUpgradePartCount; ++part) {
                s.upgrades.append(char(m_upgrades[car].levels[part]));
            }
        }
    }
    return s;
}

void GameEngine::beginRecording(bool withStartSequence) {
    m_replay = Replay();
    m_replay.setup = currentSetup(withStartSequence);
    m_recording = true;
    m_recTick = 0;
    m_recLast = InputFrame();
}

// Called at the start of every simulation step: note an input change, and sample the car's position for the ghost.
void GameEngine::recordTick() {
    if (m_recTick == 0 || m_input != m_recLast) {
        m_replay.changes.append({m_recTick, m_input.buttons, m_input.steer});
        m_recLast = m_input;
    }
    if (m_recTick % kGhostEvery == 0) {
        m_replay.ghost.append({float(m_player.worldZ), float(m_player.x)});
    }
    ++m_recTick;
}

// Places the ghost where the recorded car was at the current race time (samples are 12 ticks apart; positions in between
// are interpolated).
void GameEngine::updateGhost() {
    if (m_ghost.isEmpty()) {
        return;
    }
    const qreal t = qMax(0.0, m_player.raceTime) * 120.0 / kGhostEvery;
    const int i = qMin(int(t), int(m_ghost.size()) - 1);
    const int j = qMin(i + 1, int(m_ghost.size()) - 1);
    const qreal f = qBound(0.0, t - i, 1.0);
    m_ghostCar.isGhost = true;
    m_ghostCar.currentPosition = 0; // no position tag: the see-through car says what it is
    m_ghostCar.id = 9999;
    m_ghostCar.racerName = QStringLiteral("GHOST");
    m_ghostCar.type = VEHICLE_SPORTS_RED;
    m_ghostCar.worldZ = m_ghost[i].z + (m_ghost[j].z - m_ghost[i].z) * f;
    m_ghostCar.x = m_ghostCar.targetX = m_ghost[i].x + (m_ghost[j].x - m_ghost[i].x) * f;
    m_ghostCar.speed = qMax(0.0, (m_ghost[j].z - m_ghost[i].z) * 120.0 / kGhostEvery) / tuning::kWorldUnitsPerMps * 3.6;
}

void GameEngine::finishRecording() {
    m_recording = false;
    m_replay.ticks = m_recTick;
    m_replay.finalHash = stateHash();
    m_replay.finishTime = m_player.finishTime;
    m_replay.position = m_player.currentPosition;
    m_replay.finished = true;
}

void GameEngine::setRaceMode(RaceMode mode) {
    m_rules = RaceRules::make(mode);
    m_player.raceFinished = false; // a promotion earned under the old mode's rules is not carried into the new mode
    resetPlayer(); // rebuilds the grid, which calls the new rules' onStart
    m_player.lastAnnouncement = QString("MODE: %1").arg(m_rules->name());
    m_player.announcementTimer = 2.0;
}

int GameEngine::rivalCount() const {
    int n = 0;
    for (const NPCCar& c : m_traffic) {
        if (!c.racerName.isEmpty() && !c.isRemotePlayer) {
            ++n;
        }
    }
    return n;
}

void GameEngine::removeRivals() {
    for (int i = m_traffic.size() - 1; i >= 0; --i) {
        if (!m_traffic[i].racerName.isEmpty() && !m_traffic[i].isRemotePlayer) {
            m_traffic.removeAt(i);
        }
    }
    m_player.totalRacers = m_traffic.size() + 1;
    m_player.currentPosition = 1;
}

void GameEngine::eliminateLastRival() {
    int worst = -1;
    for (int i = 0; i < m_traffic.size(); ++i) {
        const NPCCar& c = m_traffic[i];
        if (c.racerName.isEmpty() || c.isRemotePlayer) {
            continue;
        }
        if (worst < 0 || c.currentPosition > m_traffic[worst].currentPosition) {
            worst = i;
        }
    }
    if (worst < 0) {
        return;
    }
    const QString name = m_traffic[worst].racerName;
    m_traffic.removeAt(worst);
    m_player.totalRacers = m_traffic.size() + 1;
    m_player.lastAnnouncement = QString("%1 ELIMINATED! %2 LEFT").arg(name.toUpper()).arg(m_player.totalRacers);
    m_player.announcementTimer = 2.5;
}

void GameEngine::setLaps(int laps) {
    laps = qBound(1, laps, kMaxLaps);
    if (laps == m_laps) {
        return;
    }
    m_laps = laps;
    m_player.raceFinished = false; // as for a mode change: no promotion carried over from the race before
    resetPlayer();
}

qreal GameEngine::bestLapTime() const {
    return m_lapTimes.isEmpty() ? 0.0 : *std::min_element(m_lapTimes.cbegin(), m_lapTimes.cend());
}

qreal GameEngine::raceFinishZ() const {
    if (lapRace()) {
        return lapCount() * static_cast<qreal>(m_track.trackLength()); // the finish is the start line
    }
    const qreal fullTrackZ = qMax(240000.0, static_cast<qreal>(m_track.trackLength()) - 16000.0);
    const qreal lenScale = (m_difficulty == DIFFICULTY_EASY) ? 0.65 : ((m_difficulty == DIFFICULTY_PRO) ? 1.0 : 0.82);
    return fullTrackZ * lenScale;
}

void GameEngine::recordLaps() {
    if (!lapRace() || m_player.raceFinished) {
        return;
    }
    const qreal lapLength = m_track.trackLength();
    const int total = lapCount();
    while (m_lapTimes.size() < total && m_player.worldZ >= (m_lapTimes.size() + 1) * lapLength) {
        const qreal now = qMax(0.1, m_player.raceTime);
        const qreal time = now - m_lapStart;
        m_lapStart = now;
        m_lapTimes.append(time);
        const int done = m_lapTimes.size();
        const bool finalNext = done == total - 1;
        if (done < total) {
            m_player.lastAnnouncement = QString("%1  \u2022  LAST LAP %2 s")
                                            .arg(finalNext ? QStringLiteral("FINAL LAP") : QString("LAP %1/%2").arg(done + 1).arg(total))
                                            .arg(time, 0, 'f', 2);
            m_player.announcementTimer = 3.5;
        }
        notify({EngineEvent::LapComplete, done, finalNext ? 1 : 0, time});
    }
}

void GameEngine::setTrackTheme(TrackTheme theme) {
    m_track.buildTrack(theme);
    m_traffic.clear();
    resetPlayer();
    spawnTraffic();
}

void GameEngine::setDifficulty(GameDifficulty diff) {
    m_difficulty = diff;
    m_traffic.clear();
    spawnTraffic();
    m_player.finishLineZ = raceFinishZ();
    spawnTraffic();
    QString diffName = (diff == DIFFICULTY_EASY) ? "LEVEL 1: EASY (6-CAR GRID)" : ((diff == DIFFICULTY_PRO) ? "LEVEL 3: PRO (16-CAR GRID • 2.5x)" : "LEVEL 2: NORMAL (10-CAR GRID • 1.5x)");
    m_player.lastAnnouncement = QString("DIFFICULTY: %1").arg(diffName);
    m_player.announcementTimer = 2.0;
}

void GameEngine::resetPlayer() {
    // A new race gets a new seed unless setSeed() pinned one. Logging it makes any race reproducible.
    if (m_seedPending) {
        m_seedPending = false;
    } else {
        m_seed = QRandomGenerator::system()->generate();
    }
    seedGenerators();
    qInfo() << "[RACE] seed" << m_seed;
    m_renderAlpha = -1.0; // snapshots are stale after a reset; render the live state until the next step
    m_kerbWas = m_boostWas = false;
    m_kerbQuiet = 0.0;
    m_player.worldZ = 0;
    m_player.x = 0;
    m_player.speed = 0;
    m_player.steerAngle = 0;
    m_player.steerTarget = 0;
    m_player.heading = 0;
    m_player.steerKey = 0;
    m_player.gear = 1;
    m_player.rpm = 900;
    m_player.targetRpm = 900;
    m_player.boostBar = 0;
    m_player.nitroBar = feel().nitro.startBar;
    m_player.nitroActive = false;
    m_player.nitroLocked = false;
    m_player.nitroOverCap = false;
    m_player.nitroEverUsed = false;
    m_player.pitchG = 0;
    m_player.rollG = 0;
    m_player.roadBanking = 0;
    m_player.vibration = 0;
    m_player.suspensionRebound = 0;
    m_player.verticalOffset = 0;
    m_player.verticalVelocity = 0;
    m_player.airborne = false;
    m_player.airHeight = 0;
    m_player.airVy = 0;
    m_player.airTime = 0;
    m_player.prevRoadVy = 0;
    m_player.roadVyKnown = false;
    m_player.landingShake = 0;
    m_player.lastLandVy = 0;
    m_player.prevRoadSlope = 0;
    m_player.lookingLeft = false;
    m_player.lookingRight = false;
    m_player.povPan = 0;
    m_player.wiperAngle = 0;
    m_player.wipersActive = (m_weather == WEATHER_RAIN);
    m_player.wiperDirection = 1.0;
    m_player.glassReflectionOffset = 0;
    m_player.sunGlareX = 0;
    m_player.isBraking = false;
    m_player.isAccelerating = false;
    m_player.isHandbraking = false;
    m_player.isOffroad = false;
    m_player.lookingBack = false;
    m_infoState.mode = m_infoDefault; // a new race opens on the default tab (GPS)

    // Reset health & damage
    m_player.health = 100;
    m_player.crashCount = 0;
    m_player.isWrecked = false;
    m_player.collisionCooldown = 0;
    m_player.damageFlashTimer = 0;

    m_player.score = 0;
    m_player.nearMissCombo = 1;
    m_player.comboTimer = 0;
    m_player.distanceTraveled = 0;
    m_player.currentSector = 1;
    m_player.lastSectorAnnounced = 1;
    m_player.x = 0.25;
    setSelectedCar(m_player.selectedCar);
    if (m_player.raceFinished && m_player.currentPosition <= 3 && m_rules->promotes() && !m_networkRace) {
        if (m_difficulty == DIFFICULTY_EASY) {
            m_difficulty = DIFFICULTY_NORMAL;
        } else if (m_difficulty == DIFFICULTY_NORMAL) {
            m_difficulty = DIFFICULTY_PRO;
        }
    }
    m_player.raceTime = 0.0;
    m_player.startActive = false;
    m_heldStart = false;
    m_player.raceGo = true;
    m_player.startLights = 0;
    m_player.jumpedStart = false;
    m_player.penaltySeconds = 0;
    m_player.trackLimitWarnings = 0;
    m_player.blameWarnings = 0;
    m_player.offTrackTimer = 0;
    m_player.warnedThisExcursion = false;
    for (qreal& d : m_player.damage) {
        d = 0.0;
    }
    m_player.slipAngle = 0;
    m_player.driftScore = 0;
    m_player.driftChain = 0;
    m_player.driftIdleTimer = 0;
    m_player.isDrifting = false;
    m_player.slipstreamStrength = 0;
    m_player.slipstreamActive = false;
    m_player.finishTime = 0.0;
    m_player.raceFinished = false;
    m_player.raceRewardClaimed = false;
    m_player.raceEndedEarly = false;
    m_lastDailyBonus = 0;
    m_lastUnlocked.clear();
    m_forceFinish = false;
    m_playerLaps = 0;
    m_player.lastRaceCoinsEarned = 0;
    // Endurance tyres and fuel (plan D8): the model runs only under the Endurance rules.
    m_tyresFuel = m_rules && m_rules->usesTyresAndFuel();
    m_player.tyreCompound = 1;
    m_player.tyreWear = 0.0;
    m_player.tyreGrip = 1.0;
    m_player.fuel = tyreFuel().fuelStart;
    m_player.inPitLane = false;
    m_player.pitSpeedPenalised = false;
    m_player.pitServed = false;
    m_player.fuelEmptyAnnounced = false;
    m_player.tyresWornAnnounced = false;
    m_player.pitSpeedTimer = 0.0;
    m_player.pitStopTimer = 0.0;
    m_player.pitStopZ = 0.0;
    m_player.pitFuelPending = 0.0;
    m_player.pitCompoundPending = 1;
    m_lapTimes.clear();
    m_lapStart = 0.0;
    // Fixed here for the whole race, so a flag that changes later cannot reshape a race that is already running.
    m_raceLaps = nextRaceLaps();
    m_player.finishLineZ = raceFinishZ();
    spawnTraffic();
    if (!m_remoteCars.isEmpty()) {
        int peerIdx = 0;
        for (auto it = m_remoteCars.begin(); it != m_remoteCars.end(); ++it) {
            int pid = it.key();
            NPCCar& rCar = it.value();
            rCar.id = 9000 + pid;
            rCar.isRemotePlayer = true;
            // Staggered grid slots beside/behind host player
            qreal gridZ = (peerIdx == 0) ? (m_player.worldZ + 25.0) : (m_player.worldZ - 25.0 * peerIdx);
            qreal gridX = (peerIdx % 2 == 0) ? -0.25 : 0.25;
            rCar.worldZ = gridZ;
            rCar.x = gridX;
            rCar.targetX = gridX;
            rCar.speed = 0.0;
            rCar.hasFinished = false;
            rCar.finishTime = 0.0;
            m_traffic.append(rCar);
            peerIdx++;
        }
        m_player.totalRacers = m_traffic.size() + 1;
    }
    m_player.lastAnnouncement = QString("STARTING GRID READY (%1 CARS • %2) — FLOOR THE THROTTLE!")
                                    .arg(m_player.totalRacers)
                                    .arg(m_player.carModelName);
    m_player.announcementTimer = 2.0;
    m_player.crashTimer = 0;
}

void GameEngine::applyCarAndEngineSpecs() {
    int cIdx = qBound(0, m_player.selectedCar, kCarCount - 1);
    int eIdx = qBound(0, m_player.selectedEngine, kEngineCount - 1);
    const CarSpec& car = kCars[cIdx];
    const EngineSpec& eng = kEngines[eIdx];

    m_player.carModelName = QString::fromLatin1(car.name);
    m_player.engineModelName = QString::fromLatin1(eng.name);
    m_player.horsepower = eng.horsepower;
    // Upgrade multipliers are exactly 1.0 at level 0, so stock cars keep their numbers bit for bit (plan D13).
    const CarUpgrades& up = m_upgrades[cIdx];
    m_player.maxSpeed = (car.maxSpeed + eng.topSpeedBonus) * upgradeMultiplier(cIdx, UpgradeAero, up.levels[UpgradeAero]);
    m_player.accelRate = (car.accel + eng.accelBonus) * upgradeMultiplier(cIdx, UpgradeEngine, up.levels[UpgradeEngine]);
    m_player.gripMultiplier = car.grip * eng.gripMod * upgradeMultiplier(cIdx, UpgradeTyres, up.levels[UpgradeTyres]);
    m_player.brakeRate = PlayerCar().brakeRate * upgradeMultiplier(cIdx, UpgradeBrakes, up.levels[UpgradeBrakes]);
    m_player.armorMultiplier = car.armor * eng.armorMod;
    m_player.lowSpeedTorqueBonus = eng.lowSpeedTorque;
    m_player.highSpeedBoostBonus = eng.highSpeedBoost;
}

void GameEngine::setSelectedCar(int carIdx) {
    m_player.selectedCar = qBound(0, carIdx, kCarCount - 1);
    if (m_profile.ownsCar(m_player.selectedCar)) {
        m_profile.selectedCar = m_player.selectedCar;
        m_profile.save();
    }
    applyCarAndEngineSpecs();
    m_player.lastAnnouncement = QString("CHASSIS: %1 + %2 (%3 HP • MAX %4 KM/H • %5% ARMOR)")
                                    .arg(m_player.carModelName)
                                    .arg(m_player.engineModelName)
                                    .arg(m_player.horsepower)
                                    .arg((int)m_player.maxSpeed)
                                    .arg(qRound(m_player.armorMultiplier * 100));
    m_player.announcementTimer = 2.4;
}

void GameEngine::setCarUpgrades(int car, const CarUpgrades& u) {
    CarUpgrades clean = u;
    for (int& lv : clean.levels) {
        lv = qBound(0, lv, kUpgradeLevels);
    }
    m_upgrades[qBound(0, car, kCarCount - 1)] = clean;
    applyCarAndEngineSpecs();
}

void GameEngine::syncGarageFromProfile() {
    for (int car = 0; car < kCarCount; ++car) {
        setCarUpgrades(car, m_profile.upgradesFor(car));
    }
}

void GameEngine::applyRaceSetup(const RaceSetup& s) {
    if (!s.isValid()) {
        return;
    }
    m_startStyle = s.start;
    m_timeOfDay = s.timeOfDay;
    setWeather(s.weather);
    m_laps = s.laps;
    setRaceMode(s.mode); // rebuilds the grid with the style above
}

RaceSetup GameEngine::raceSetup() const {
    RaceSetup s;
    s.mode = m_rules->mode();
    s.start = m_startStyle;
    s.timeOfDay = m_timeOfDay;
    s.weather = m_weather;
    s.laps = m_laps;
    return s;
}

QString GameEngine::championshipPath() const {
    QString who;
    for (const QChar c : m_profile.username) {
        if (c.isLetterOrNumber() || c == '_' || c == '-') {
            who.append(c);
        }
    }
    if (who.isEmpty()) {
        who = QStringLiteral("guest");
    }
    return QFileInfo(PlayerProfile::databaseFilePath()).absoluteDir().filePath(QStringLiteral("championship-%1.json").arg(who));
}

void GameEngine::resetChampionship() {
    m_series.reset();
    m_series.save(championshipPath());
}

void GameEngine::setSelectedEngine(int engineIdx) {
    m_player.selectedEngine = qBound(0, engineIdx, kEngineCount - 1);
    if (m_profile.ownsEngine(m_player.selectedEngine)) {
        m_profile.selectedEngine = m_player.selectedEngine;
        m_profile.save();
    }
    applyCarAndEngineSpecs();
    m_player.lastAnnouncement = QString("ENGINE INSTALLED: %1 (%2 HP • MAX %3 KM/H)")
                                    .arg(m_player.engineModelName)
                                    .arg(m_player.horsepower)
                                    .arg((int)m_player.maxSpeed);
    m_player.announcementTimer = 2.4;
}

void GameEngine::toggleAdas() {
    m_player.adasEnabled = !m_player.adasEnabled;
    m_player.lastAnnouncement = m_player.adasEnabled
                                    ? "ADAS STEERING ASSIST: ON (APEX COMPENSATION & LANE STABILITY)"
                                    : "ADAS STEERING ASSIST: OFF (100% MANUAL CENTRIFUGAL REALISM)";
    m_player.announcementTimer = 2.4;
}

void GameEngine::toggleArGuides() {
    m_player.arGuidesEnabled = !m_player.arGuidesEnabled;
    m_player.lastAnnouncement = m_player.arGuidesEnabled
                                    ? "3D AR PASSING-GAP TRAJECTORY RAILS & TARGET BRACKETS: ON"
                                    : "3D AR PASSING-GAP TRAJECTORY RAILS: OFF";
    m_player.announcementTimer = 2.4;
}

void GameEngine::toggleZBuffer3DMode() {
    m_player.zBuffer3DMode = !m_player.zBuffer3DMode;
    m_player.lastAnnouncement = m_player.zBuffer3DMode
                                    ? "FULL-DEPTH 3D Z-BUFFER & LAMBERTIAN SHADING PIPELINE: ON"
                                    : "CLASSIC 2.5D SCANLINE RASTER PIPELINE: ON";
    m_player.announcementTimer = 2.4;
}

void GameEngine::setPixelSizePreset(int presetIdx) {
    static const int kPresets[5] = {1, 2, 3, 4, 6};
    int idx = qBound(0, presetIdx, 4);
    m_player.pixelSize = kPresets[idx];
    m_player.lastAnnouncement = QString("RETRO PIXEL RASTERIZER: %1px (%2x%3 INTERNAL BUFFER)")
                                    .arg(m_player.pixelSize)
                                    .arg(1280 / m_player.pixelSize)
                                    .arg(720 / m_player.pixelSize);
    m_player.announcementTimer = 2.4;
}

void GameEngine::cyclePixelSize(int dir) {
    static const int kPresets[5] = {1, 2, 3, 4, 6};
    int curIdx = 0;
    for (int i = 0; i < 5; ++i) {
        if (kPresets[i] == m_player.pixelSize) {
            curIdx = i;
            break;
        }
    }
    int nextIdx = (curIdx + dir + 5) % 5;
    setPixelSizePreset(nextIdx);
}

void GameEngine::toggleCrtScanlines() {
    m_player.crtScanlines = !m_player.crtScanlines;
    m_player.lastAnnouncement = m_player.crtScanlines
                                    ? "RETRO CRT PHOSPHOR SCANLINES: ON"
                                    : "RETRO CRT PHOSPHOR SCANLINES: OFF";
    m_player.announcementTimer = 2.2;
}

// Spreads a collision over the parts by direction (plan D10). Hitting a car ahead damages the front, a rear hit the rear,
// and the side that scraped takes the sideswipe. Hard front hits reach the engine, side hits the steering.
void GameEngine::addCollisionDamage(qreal amount, qreal relZ, qreal lateralOffset) {
    PlayerCar& p = m_player;
    auto add = [&p](PlayerCar::Part part, qreal v) { p.damage[part] = qMin(1.0, p.damage[part] + v); };
    const bool sideways = qAbs(lateralOffset) > 0.09 && qAbs(relZ) < 200.0;
    if (relZ >= 0 && !sideways) {
        add(PlayerCar::PartFront, amount);
        add(PlayerCar::PartEngine, amount * 0.45);
    } else if (relZ < 0 && !sideways) {
        add(PlayerCar::PartRear, amount);
    } else {
        add(lateralOffset >= 0 ? PlayerCar::PartRight : PlayerCar::PartLeft, amount * 0.8); // player is right of the rival: our left side touched
        add(PlayerCar::PartSteering, amount * 0.35);
        add(PlayerCar::PartFront, amount * 0.2);
    }
}

// Smoke from a damaged engine and sparks from scraping bodywork. Uses the effects RNG, so it never changes the simulation.
void GameEngine::updateDamageEffects(qreal dt) {
    PlayerCar& p = m_player;
    if (p.damage[PlayerCar::PartEngine] > tuning::kEngineSmokeDamage && m_fxRng.generateDouble() < 25.0 * dt * p.damage[PlayerCar::PartEngine]) {
        CrashSpark puff;
        puff.worldZ = p.worldZ + 160.0;
        puff.x = p.x;
        puff.y = 60.0;
        puff.vy = 40.0 + m_fxRng.generateDouble() * 40.0;
        puff.life = puff.maxLife = 0.8 + m_fxRng.generateDouble() * 0.5;
        puff.type = 2;
        puff.size = 16.0;
        m_sparks.append(puff);
    }
    const qreal worstBody = qMax(qMax(p.damage[PlayerCar::PartFront], p.damage[PlayerCar::PartRear]), qMax(p.damage[PlayerCar::PartLeft], p.damage[PlayerCar::PartRight]));
    if (worstBody > 0.5 && p.speed > 80.0 && m_fxRng.generateDouble() < 10.0 * dt) {
        spawnCrashSparks(p.worldZ + 100.0, p.x, 3, false, 0.25);
    }
    if (m_sparks.size() > 400) {
        m_sparks.remove(0, m_sparks.size() - 400);
    }
}

void GameEngine::fieldRepair() {
    for (qreal& d : m_player.damage) {
        d = qMax(0.0, d - 0.5); // field repair restores half of every part
    }
    m_player.health = qMin(100, m_player.health + 50);
    m_player.isWrecked = false;
    m_player.crashTimer = 0;
    m_player.lastAnnouncement = QString("ON-SPOT FIELD REPAIR COMPLETE (+50% HEALTH -> %1%)").arg(m_player.health);
    m_player.announcementTimer = 2.4;

    m_player.announcementTimer = 2.0;
    m_player.crashTimer = 0;
}

void GameEngine::setThrottle(bool active) {
    m_input.set(InputFrame::Throttle, active);
}

void GameEngine::setBrake(bool active) {
    m_input.set(InputFrame::Brake, active);
}

void GameEngine::setSteerLeft(bool active) {
    m_input.set(InputFrame::SteerLeft, active);
}

void GameEngine::setSteerRight(bool active) {
    m_input.set(InputFrame::SteerRight, active);
}

void GameEngine::setHandbrake(bool active) {
    m_input.set(InputFrame::Handbrake, active);
}

void GameEngine::setLookBack(bool active) {
    m_input.set(InputFrame::LookBack, active);
}

void GameEngine::setLookLeft(bool active) {
    m_input.set(InputFrame::LookLeft, active);
}

void GameEngine::setLookRight(bool active) {
    m_input.set(InputFrame::LookRight, active);
}

void GameEngine::setNitro(bool active) {
    m_input.set(InputFrame::Nitro, active);
}

void GameEngine::setHorn(bool active) {
    m_input.set(InputFrame::Horn, active);
}

void GameEngine::updateRenderState(qreal alpha) {
    alpha = qBound<qreal>(0.0, alpha, 1.0);
    m_renderPlayer = m_player;
    m_renderTraffic = m_traffic;

    // A jump this large is a teleport (reset, respawn, recycled traffic): never blend across it.
    constexpr qreal kTeleportZ = 5000.0;
    auto lerp = [alpha](qreal prev, qreal cur) { return prev + (cur - prev) * alpha; };

    if (qAbs(m_player.worldZ - m_prevPlayer.worldZ) < kTeleportZ) {
        m_renderPlayer.worldZ = lerp(m_prevPlayer.worldZ, m_player.worldZ);
        m_renderPlayer.x = lerp(m_prevPlayer.x, m_player.x);
        m_renderPlayer.speed = lerp(m_prevPlayer.speed, m_player.speed);
        m_renderPlayer.steerAngle = lerp(m_prevPlayer.steerAngle, m_player.steerAngle);
        m_renderPlayer.heading = lerp(m_prevPlayer.heading, m_player.heading);
        m_renderPlayer.slipAngle = lerp(m_prevPlayer.slipAngle, m_player.slipAngle);
        m_renderPlayer.pitchG = lerp(m_prevPlayer.pitchG, m_player.pitchG);
        m_renderPlayer.rollG = lerp(m_prevPlayer.rollG, m_player.rollG);
        m_renderPlayer.verticalOffset = lerp(m_prevPlayer.verticalOffset, m_player.verticalOffset);
        m_renderPlayer.airHeight = lerp(m_prevPlayer.airHeight, m_player.airHeight);
        m_renderPlayer.landingShake = lerp(m_prevPlayer.landingShake, m_player.landingShake);
        m_renderPlayer.vibration = lerp(m_prevPlayer.vibration, m_player.vibration);
    }
    if (m_prevTraffic.size() == m_traffic.size()) {
        for (int i = 0; i < m_traffic.size(); ++i) {
            const NPCCar& prev = m_prevTraffic[i];
            const NPCCar& cur = m_traffic[i];
            if (prev.id != cur.id || qAbs(cur.worldZ - prev.worldZ) >= kTeleportZ) {
                continue;
            }
            m_renderTraffic[i].worldZ = lerp(prev.worldZ, cur.worldZ);
            m_renderTraffic[i].x = lerp(prev.x, cur.x);
        }
    }
    m_renderAlpha = alpha;
}

void GameEngine::update(qreal dt) {
    if (m_paused) {
        return;
    }
    if (m_recording) {
        recordTick();
    }

    // Keep the state before this step so the renderer can interpolate between steps.
    m_prevPlayer = m_player;
    m_prevTraffic = m_traffic;

    if (m_spectating) {
        if (m_player.raceGo) {
            m_player.raceTime += dt;
        }
        m_player.announcementTimer = qMax(0.0, m_player.announcementTimer - dt);
        updateGearAndRpm(dt); // the dials and the engine note follow the watched car
        return;
    }

    InputFrame heldInput = m_input;
    if (m_player.startActive) {
        updateStartSequence(dt);
        if (m_player.startActive) {
            m_input.buttons &= ~quint16(InputFrame::Throttle | InputFrame::Handbrake); // locked on the grid
        }
        if (m_player.startActive && m_startStyle == StartStyle::Rolling && !m_heldStart) { // the pace lap: the field rolls together at pace speed
            m_player.speed = kPaceKmh;
            const int left = qMax(0, int(std::ceil(m_player.startHold - m_player.startTimer)));
            if (left != m_paceShown) { // a countdown on the banner, once per second
                m_paceShown = left;
                m_player.lastAnnouncement = QStringLiteral("GREEN LIGHT IN %1 S: HOLD THE LINE BEHIND THE PACE CAR").arg(left);
                m_player.announcementTimer = 1.2;
            }
        }
    }
    if (m_tyresFuel) { // Endurance (plan D8): no drive with a dry tank, and the car is held still during a stop
        if (m_player.pitStopTimer > 0.0 || m_player.fuel <= 0.0) {
            m_input.buttons &= ~quint16(InputFrame::Throttle);
        }
        if (m_player.pitStopTimer > 0.0) {
            m_input.buttons &= ~quint16(InputFrame::Handbrake);
        }
    }

    m_player.lookingBack = m_input.has(InputFrame::LookBack);
    m_player.lookingLeft = m_input.has(InputFrame::LookLeft);
    m_player.lookingRight = m_input.has(InputFrame::LookRight);
    m_player.hornActive = m_input.has(InputFrame::Horn);

    // Smooth Sideways POV camera pan (-1.0 for look left, +1.0 for look right)
    qreal targetPan = 0;
    if (m_input.has(InputFrame::LookLeft)) {
        targetPan = -1.0;
    } else if (m_input.has(InputFrame::LookRight)) {
        targetPan = 1.0;
    }
    m_player.povPan += (targetPan - m_player.povPan) * 14.0 * dt;

    // Dynamic Windshield Wipers sweep animation
    if (m_player.wipersActive) {
        m_player.wiperAngle += m_player.wiperDirection * 160.0 * dt;
        if (m_player.wiperAngle >= 72.0) {
            m_player.wiperAngle = 72.0;
            m_player.wiperDirection = -1.0;
        } else if (m_player.wiperAngle <= 0.0) {
            m_player.wiperAngle = 0.0;
            m_player.wiperDirection = 1.0;
        }
    }

    m_playerZBeforeTick = m_player.worldZ;
    m_playerXBeforeTick = m_player.x;
    updatePlayerPhysics(dt);
    m_input = heldInput;
    updatePenalties(dt);
    updateDamageEffects(dt);
    updateGearAndRpm(dt);
    updateTraffic(dt);
    checkCollisionsAndNearMisses(dt);

    // Update active 3D crash sparks, glass shards, and smoke particles
    for (int s = m_sparks.size() - 1; s >= 0; --s) {
        CrashSpark& sp = m_sparks[s];
        sp.worldZ += sp.vz * dt * 14.0;
        sp.x += sp.vx * dt;
        sp.y += sp.vy * dt;
        sp.vy -= tuning::kGravityParticles * dt; // Gravity pulling downward to asphalt
        if (sp.type == 2) {
            sp.size += 24.0 * dt; // Smoke expands
        }
        sp.life -= dt * 1.8;
        if (sp.life <= 0 || sp.y < 0) {
            m_sparks.removeAt(s);
        }
    }

    // Dampen physical camera impact shake & lateral collision recoil
    if (m_player.impactCameraShake > 0) {
        m_player.impactCameraShake = qMax(0.0, m_player.impactCameraShake - dt * feel().impactShakeDecayPerSecond);
    }
    if (qAbs(m_player.lateralRecoil) > 0.001) {
        m_player.x += m_player.lateralRecoil * dt * 3.5;
        m_player.lateralRecoil -= m_player.lateralRecoil * dt * 5.5;
    }

    // Timers
    if (m_player.comboTimer > 0) {
        m_player.comboTimer -= dt;
        if (m_player.comboTimer <= 0) {
            m_player.nearMissCombo = 1;
        }
    }
    if (m_player.announcementTimer > 0) {
        m_player.announcementTimer -= dt;
        if (m_player.announcementTimer <= 0) {
            m_player.lastAnnouncement = "";
        }
    }
    if (m_player.crashTimer > 0) {
        m_player.crashTimer -= dt;
    }

    // Infotainment system dynamic updates
    m_infoState.webAnimTimer += dt;
    if (m_infoState.isPlaying) {
        m_infoState.trackElapsed += dt;
        if (m_infoState.trackElapsed >= m_infoState.trackDuration) {
            nextMusicTrack();
        }
    }
    emitFeelCues(dt);
    // Last: the saved hash must be the state at the end of the tick, which is what Replay::verify compares. Collisions,
    // knock-back and timers still run after the finish check.
    if (m_recording && m_player.raceFinished) {
        finishRecording();
    }
}

void GameEngine::emitFeelCues(qreal dt) {
    const FeelData::Juice& j = feel().juice;
    m_kerbQuiet = qMax(0.0, m_kerbQuiet - dt);
    const bool kerb = juice::kerbContact(m_player.x) && m_player.speed >= j.kerbMinKmh;
    if (kerb && !m_kerbWas && m_kerbQuiet <= 0.0) {
        m_kerbQuiet = j.kerbCooldownSeconds;
        notify({EngineEvent::KerbHit, m_player.x < 0.0 ? -1 : 1, 0, 0});
    }
    m_kerbWas = kerb;
    const bool boost = m_player.slipstreamStrength >= 0.6 || m_player.nitroActive;
    if (boost && !m_boostWas) {
        notify({EngineEvent::BoostStart, 0, 0, 0});
    }
    m_boostWas = boost;
}

void GameEngine::setWebPage(int page) {
    m_infoState.currentWebPage = qBound(0, page, 3);
    static const char* urls[] = {
        "https://speedr-highway.io/live",
        "https://apex-records.net/leaderboard",
        "https://weather-sat.gov/doppler",
        "https://gt-telemetry.org/v8-spec"};
    m_infoState.currentUrl = urls[m_infoState.currentWebPage];
    m_infoState.webScrollY = 0;
}

// 1. Steering dynamics: responsive turn-in, smooth auto-centering, lateral movement.
void GameEngine::applySteering(qreal dt) {
    // 1. Steering dynamics (easier, highly responsive, smooth, and natural)
    // Keys ramp: slow build-up through the centre (3.5/s while |steerKey| < 0.35, for fine control), then 7/s to full lock.
    // Reversing takes 12/s and releasing 24/s, so a tap leaves little carry. The analog axis (gamepad, wheel) is added on top and is not ramped.
    // Mirrored in web/js/physics.js.
    const qreal keyDir = (m_input.has(InputFrame::SteerRight) ? 1.0 : 0.0) - (m_input.has(InputFrame::SteerLeft) ? 1.0 : 0.0);
    const qreal keyRate = (keyDir != 0.0) ? ((m_player.steerKey * keyDir < 0.0) ? 12.0
                                                : (qAbs(m_player.steerKey) < 0.35 ? 3.5 : 7.0))
                                          : 24.0;
    const qreal keyStep = keyRate * dt;
    m_player.steerKey = (qAbs(keyDir - m_player.steerKey) <= keyStep) ? keyDir : m_player.steerKey + (keyDir > m_player.steerKey ? keyStep : -keyStep);
    m_player.steerTarget = qBound(-1.0, m_player.steerKey + m_input.steer / 127.0, 1.0);

    // Fast turn-in response with smooth, confident auto-centering
    qreal steerSpeedFactor = qBound(0.60, 1.0 - (m_player.speed / 480.0), 1.0);
    qreal steerInterpolationSpeed = (m_player.steerTarget == 0) ? 22.0 : (20.0 * steerSpeedFactor);
    m_player.steerAngle += (m_player.steerTarget - m_player.steerAngle) * steerInterpolationSpeed * dt;

    // The car turns before it moves (plan K8): the steering input (the ramped keys or the analog axis) sets the heading the
    // nose swings toward, and the sideways movement comes from that heading. It does not go through the smoothed
    // steerAngle as well: two delays in a row would keep the car moving after a tap. A soft curve (0.40 + 0.60 * |steer|)
    // gives finer control near centre. The gain rises with speed but is capped (tuning::kLateralMax), so the car
    // stays calm at high speed, and it fades to nothing as the car stops: a standing car cannot move sideways.
    // steerAngle (drift and wheel drawing) is unchanged.
    // Mirrored in web/js/physics.js.
    const qreal shaped = m_player.steerTarget * (0.40 + 0.60 * qAbs(m_player.steerTarget));
    // Speed-sensitive (plan K9): a slow car swings its nose further and quicker, a fast one stays planted.
    const qreal kmh = qAbs(m_player.speed);
    const qreal yawMax = tuning::steerBySpeed(kmh, tuning::kYawSlowRad, tuning::kYawFastRad);
    const qreal yawTarget = shaped * yawMax;
    const bool straightening = qAbs(yawTarget) < qAbs(m_player.heading) || yawTarget * m_player.heading < 0.0;
    const qreal yawRate = straightening ? tuning::steerBySpeed(kmh, tuning::kYawStraightenSlowPerS, tuning::kYawStraightenFastPerS)
                                        : tuning::steerBySpeed(kmh, tuning::kYawTurnInSlowPerS, tuning::kYawTurnInFastPerS);
    m_player.heading += (yawTarget - m_player.heading) * qMin(1.0, yawRate * dt);

    const qreal veff = qMax(tuning::kRollingKmh, qAbs(m_player.speed));
    const qreal rolling = qMin(1.0, qAbs(m_player.speed) / tuning::kRollingKmh);
    const qreal calm = 1.0 - tuning::kCalmAmount * qBound(0.0, (kmh - tuning::kCalmFromKmh) / (tuning::kCalmToKmh - tuning::kCalmFromKmh), 1.0);
    const qreal lateralGain = qMin(tuning::kLateralRise * veff / (veff + 40.0), tuning::kLateralMax) * rolling * calm;
    qreal lateralSpeed = m_player.heading / yawMax * m_player.gripMultiplier * weatherGrip() * lateralGain * dt;
    if (m_player.airborne) {
        lateralSpeed *= 0.35; // almost no steering with the wheels in the air (mirrored in web/js/physics.js)
    }
    if (m_tyresFuel) {
        lateralSpeed *= m_player.tyreGrip;
    }
    m_player.x += lateralSpeed;

    // Damage pulls the car sideways: a bent steering arm drifts one way, and the more damaged side drags.
    const qreal pull = (m_player.damage[PlayerCar::PartRight] - m_player.damage[PlayerCar::PartLeft]) * tuning::kSidePull +
                       m_player.damage[PlayerCar::PartSteering] * tuning::kSteeringPull * ((m_player.damage[PlayerCar::PartRight] >= m_player.damage[PlayerCar::PartLeft]) ? 1.0 : -1.0);
    m_player.x += pull * (qMax(45.0, m_player.speed) / 125.0) * dt;
}

// Gentle centrifugal curve push so taking corners feels effortless and intuitive.
void GameEngine::applyCurveForce(const RoadSegment& currentSeg, qreal dt) {
    const qreal adasFactor = m_player.adasEnabled ? tuning::kCurvePushAssist : tuning::kCurvePush;
    qreal curveForce = currentSeg.curve * (m_player.speed / 300.0) * adasFactor * dt;
    m_player.x -= curveForce;
}

// Driver assists: forward radar and ADAS lane-keep / obstacle avoidance, soft edge stabilisation, off-road detection.
void GameEngine::applyAssists(qreal dt) {
    // Forward radar and the steering assist: passing gap and obstacle avoidance
    m_player.adasRadarDistM = 99.0;
    m_player.adasInterventionActive = false;
    static const qreal kLaneCenters[4] = {-0.75, -0.25, 0.25, 0.75};
    qreal laneClearDist[4] = {2600.0, 2600.0, 2600.0, 2600.0};
    for (const NPCCar& npc : m_traffic) {
        qreal dz = npc.worldZ - m_player.worldZ;
        if (dz > 20.0 && dz < 2400.0) {
            if (qAbs(npc.x - m_player.x) < 0.23) {
                m_player.adasRadarDistM = qMin(m_player.adasRadarDistM, dz / 20.0);
            }
            for (int l = 0; l < 4; ++l) {
                if (qAbs(npc.x - kLaneCenters[l]) < 0.23) {
                    laneClearDist[l] = qMin(laneClearDist[l], dz);
                }
            }
        }
    }
    int bestLane = 1;
    qreal bestScore = -1e9;
    for (int l = 0; l < 4; ++l) {
        qreal score = laneClearDist[l] - qAbs(kLaneCenters[l] - m_player.x) * 320.0;
        if (score > bestScore) {
            bestScore = score;
            bestLane = l;
        }
    }
    m_player.adasBestLaneX = kLaneCenters[bestLane];

    if (m_player.adasEnabled && !m_player.airborne) { // no steering help in the air
        // Active lane-keep shoulder recovery (prevents accidental off-road drift)
        if (qAbs(m_player.x) > 0.88 && m_player.steerTarget == 0) {
            m_player.x += (m_player.x > 0 ? -1.0 : 1.0) * 0.55 * dt;
            m_player.adasInterventionActive = true;
        }
        // Gentle obstacle-avoidance nudge only after clearing starting grid and when very close to a car ahead
        if (m_player.worldZ > 4200.0 && m_player.adasRadarDistM < 26.0 && m_player.speed > 65.0 && m_player.steerTarget == 0) {
            qreal laneDelta = m_player.adasBestLaneX - m_player.x;
            if (qAbs(laneDelta) > 0.04) {
                qreal autoSteer = qBound(-1.0, laneDelta * 2.2, 1.0);
                m_player.x += autoSteer * 0.45 * dt;
                m_player.adasInterventionActive = true;
            }
        }
    }

    // Soft asphalt edge stabilization to prevent sudden spins
    if (!m_player.airborne && qAbs(m_player.x) > 0.98) {
        qreal assist = (m_player.x > 0 ? -1.0 : 1.0) * 0.6 * dt;
        m_player.x += assist;
    }

    m_player.isOffroad = (qAbs(m_player.x) > 1.02);
}

// Road slope, banking and the rally crest warning for the current position. Returns the slope (rise over run).
qreal GameEngine::updateRoadTelemetry(const RoadSegment& currentSeg, const RoadSegment& nextSeg) {
    // Hill elevation slope effect (Gravity & Uneven Road Telemetry)
    qreal segLen = (qreal)m_track.getInfo().segmentLength;
    qreal slope = (nextSeg.elevation - currentSeg.elevation) / segLen;
    m_player.roadSlopeDeg = qAtan(slope) * 57.2958;
    m_player.roadBankDeg = currentSeg.roadBank * 42.0;

    // Scan ahead 18 segments for steep hill crests (Rally Crest Warning)
    m_player.crestWarning = false;
    for (int d = 3; d <= 18; ++d) {
        const RoadSegment& sA = m_track.findSegment(m_player.worldZ + d * segLen);
        const RoadSegment& sB = m_track.findSegment(m_player.worldZ + (d + 2) * segLen);
        qreal slA = (sA.p2.worldY - sA.p1.worldY);
        qreal slB = (sB.p2.worldY - sB.p1.worldY);
        if (slA > 35.0 && slB < -15.0) {
            m_player.crestWarning = true;
            break;
        }
    }
    return slope;
}

// Nitro (Alt). The bar fills over fillSeconds when it is not burning. It burns while Alt is held with the throttle down,
// on the ground, on the road, not wrecked, and until it runs dry (then it stays off until the bar is back to relockBar).
// The extra drive is nitro.accelKmhPerS at a standstill and fades to nothing as the speed reaches the raised top speed
// (the normal cap plus topSpeedBonus), so it can never push the car past that. Steering lock and slip, and a wet or worn
// tyre, cut the drive as lost traction would, and damage to the engine cuts it like the normal drive.
qreal GameEngine::nitroAcceleration(qreal dt) {
    const FeelData::Nitro& n = feel().nitro;
    PlayerCar& p = m_player;
    if (p.nitroLocked && p.nitroBar >= n.relockBar) {
        p.nitroLocked = false;
    }
    const bool want = m_input.has(InputFrame::Nitro) && !p.airborne && !p.isOffroad && !p.nitroLocked && p.nitroBar > 0.0;
    if (!want) {
        if (p.nitroActive) {
            p.nitroActive = false;
            notify({EngineEvent::NitroEnd, 0, 0, 0});
        }
        p.nitroBar = qMin(1.0, p.nitroBar + dt / n.fillSeconds);
        return 0.0;
    }
    if (!p.nitroActive) {
        p.nitroActive = true;
        notify({EngineEvent::NitroStart, 0, 0, 0});
    }
    p.nitroEverUsed = true;
    p.nitroBar -= dt / n.drainSeconds;
    if (p.nitroBar <= 0.0) { // dry: this tick still burns, then it locks
        p.nitroBar = 0.0;
        p.nitroLocked = true;
        p.nitroActive = false;
        notify({EngineEvent::NitroEnd, 1, 0, 0});
    }
    const qreal baseCap = qBound(180.0, p.maxSpeed, 250.0) * (1.0 - tuning::kEngineTopSpeedLoss * p.damage[PlayerCar::PartEngine]);
    const qreal nitroCap = baseCap * (1.0 + n.topSpeedBonus);
    const qreal taper = qBound(0.0, (nitroCap - p.speed) / (0.5 * nitroCap), 1.0);
    qreal grip = weatherGrip();
    if (m_tyresFuel) {
        grip *= p.tyreGrip;
    }
    const qreal traction = qBound(0.25, 1.0 - n.steerPenalty * qAbs(p.steerAngle) - n.slipPenalty * qAbs(p.slipAngle), 1.0) * qMin(1.0, grip);
    return n.accelKmhPerS * taper * traction * (1.0 - tuning::kEnginePowerLoss * p.damage[PlayerCar::PartEngine]);
}

// With the throttle up (or wrecked) the bar only fills.
void GameEngine::nitroIdle(qreal dt) {
    const FeelData::Nitro& n = feel().nitro;
    PlayerCar& p = m_player;
    if (p.nitroActive) {
        p.nitroActive = false;
        notify({EngineEvent::NitroEnd, 0, 0, 0});
    }
    if (p.nitroLocked && p.nitroBar >= n.relockBar) {
        p.nitroLocked = false;
    }
    p.nitroBar = qMin(1.0, p.nitroBar + dt / n.fillSeconds);
}

// 2. Acceleration & braking: returns the net acceleration in km/h per second for this tick.
qreal GameEngine::computeAcceleration(qreal slope, qreal dt) {
    m_player.isAccelerating = m_input.has(InputFrame::Throttle) && (m_player.crashTimer <= 0) && !m_player.isWrecked;
    m_player.isBraking = m_input.has(InputFrame::Brake);
    m_player.isHandbraking = m_input.has(InputFrame::Handbrake);

    qreal accel = 0;
    if (m_player.isWrecked) {
        accel = -120.0; // Rapid braking when wrecked
        m_player.boostBar = 0.0;
    } else if (m_player.isAccelerating) {
        qreal topRef = qMax(215.0, m_player.maxSpeed + 18.0);
        qreal powerFactor = qBound(0.38, 1.0 - (m_player.speed / topRef), 1.0);
        qreal engineBandBonus = (m_player.speed < 95.0)
                                    ? m_player.lowSpeedTorqueBonus
                                    : ((m_player.speed > 130.0) ? m_player.highSpeedBoostBonus : (m_player.lowSpeedTorqueBonus * 0.35));
        accel = ((m_player.accelRate + engineBandBonus) * powerFactor + (m_player.slipstreamStrength * tuning::kSlipstreamAccelKmhPerS)) *
                (1.0 - tuning::kEnginePowerLoss * m_player.damage[PlayerCar::PartEngine]);
        if (m_tyresFuel) {
            accel *= tyrefuel::fuelMassFactor(m_player.fuel);
        }
        m_player.boostBar = qMin(1.0, m_player.boostBar + 1.2 * dt);
        accel += nitroAcceleration(dt); // 0 unless the Alt boost is burning, so everything else is as it was
    } else {
        m_player.boostBar = qMax(0.0, m_player.boostBar - 2.5 * dt);
    }
    if (!m_player.isAccelerating || m_player.isWrecked) {
        nitroIdle(dt);
    }

    qreal gravityForce = -slope * 35.0;
    accel += gravityForce;
    if (m_player.adasEnabled && m_player.adasRadarDistM < 18.0 && m_player.speed > 110.0) {
        accel -= 55.0; // ADAS Emergency Collision-Mitigation Braking
        m_player.adasInterventionActive = true;
    }

    if (m_player.isBraking) {
        if (m_player.speed > 5) {
            if (m_tyresFuel) {
                accel -= m_player.brakeRate * weatherGrip() * m_player.tyreGrip;
            } else {
                accel -= m_player.brakeRate * weatherGrip();
            }
        } else {
            accel -= 25.0;
        }
    }

    if (m_player.isHandbraking) {
        if (m_tyresFuel) {
            accel -= m_player.brakeRate * 1.6 * weatherGrip() * m_player.tyreGrip;
        } else {
            accel -= m_player.brakeRate * 1.6 * weatherGrip();
        }
    }

    // Aero loss: a damaged nose or tail adds drag.
    qreal drag = 0.00018 * m_player.speed * m_player.speed *
                 (1.0 + tuning::kAeroDragLoss * 0.5 * (m_player.damage[PlayerCar::PartFront] + m_player.damage[PlayerCar::PartRear]));
    qreal rollingResistance = 4.0;
    if (m_player.airborne) {
        return -(drag + rollingResistance); // no engine, brakes or slope force with the wheels off the ground
    }
    accel -= (drag + rollingResistance);

    if (m_player.isOffroad) {
        accel -= 65.0;
        if (m_player.speed > 110) {
            m_player.speed -= 85.0 * dt;
        }
    }
    return accel;
}

// Applies the acceleration, moves the car along the road and handles timing, sectors and scoring.
// Returns the world distance travelled this tick (used by the glass reflection effect).
qreal GameEngine::integrateMotion(const RoadSegment& currentSeg, qreal accel, qreal dt) {
    const qreal speedBefore = m_player.speed;
    m_player.speed += accel * dt;

    if (m_player.isBraking && m_player.speed < 0) {
        m_player.speed = qMax(-45.0, m_player.speed);
    } else {
        const qreal baseCap = qBound(180.0, m_player.maxSpeed, 250.0) * (1.0 - tuning::kEngineTopSpeedLoss * m_player.damage[PlayerCar::PartEngine]);
        qreal cap = baseCap;
        if (m_player.nitroActive) { // the raised top speed while it burns
            m_player.nitroOverCap = true;
            cap = baseCap * (1.0 + feel().nitro.topSpeedBonus);
        } else if (m_player.nitroOverCap) { // it stopped: the extra speed falls away instead of being cut off
            if (m_player.speed > baseCap) {
                // from the speed before this tick's drive: measured after it, the cap would climb with the engine
                cap = qMax(baseCap, speedBefore - feel().nitro.bleedKmhPerS * dt);
            } else {
                m_player.nitroOverCap = false;
            }
        }
        m_player.speed = qBound(0.0, m_player.speed, cap);
    }

    qreal absSpd = qAbs(m_player.speed);
    qreal signSpd = (m_player.speed >= 0.0) ? 1.0 : -1.0;
    qreal worldSpeed = (absSpd > 0.2)
                           ? signSpd * ((absSpd / 3.6) * tuning::kWorldUnitsPerMps + tuning::kLowSpeedFlowBoost * qMin(1.0, absSpd / tuning::kLowSpeedBlendKmh)) * dt
                           : 0.0;
    const bool clockRunning = m_networkRace ? m_player.raceGo : (m_player.isAccelerating || absSpd > 0.5 || m_player.worldZ > 15.0);
    if (clockRunning && !m_player.raceFinished) {
        m_player.raceTime += dt;
    }
    m_player.worldZ += worldSpeed;
    m_player.distanceTraveled += (m_player.speed / 3600.0) * dt;

    // Sector Transition Detection & Notification
    m_player.currentSector = currentSeg.sector;
    if (m_player.currentSector != m_player.lastSectorAnnounced && !currentSeg.sectorName.isEmpty()) {
        m_player.lastSectorAnnounced = m_player.currentSector;
        m_player.health = qMin(100, m_player.health + 25);
        m_player.lastAnnouncement = QString("CHECKPOINT ARCH: SECTOR %1 - %2 (+25% HEALTH)").arg(m_player.currentSector).arg(currentSeg.sectorName);
        m_player.announcementTimer = 3.5;
        m_player.score += 500;
        notify({EngineEvent::SectorComplete, m_player.currentSector, 0, 0});
    }

    // Continuous distance & high-speed scoring
    m_player.score += (int)((m_player.speed / 3600.0) * dt * 250);
    if (m_player.speed > 180.0) {
        m_player.score += (int)(25 * dt);
    }
    if (m_player.speed > 250.0) {
        m_player.score += (int)(50 * dt);
    }

    int totalTrackLength = m_track.trackLength();
    // A lap race keeps counting up past the line (the road lookup wraps by itself).
    if (!lapRace() && m_player.worldZ >= totalTrackLength) {
        m_player.worldZ -= totalTrackLength;
        ++m_playerLaps;
    } else if (m_player.worldZ < 0) {
        // Reversing behind the start line used to wrap to the far end of the track, which counted as crossing the finish
        // line. The car now stops at the line. (Mirrored in web/js/physics.js.)
        m_player.worldZ = 0;
        if (m_player.speed < 0) {
            m_player.speed = 0;
        }
    }
    return worldSpeed;
}

// Endurance tyres and fuel (plan D8). Wear builds with the driving and fuel burns on the throttle. Both feed back into
// the grip and the engine through the hooks above. Only called while m_tyresFuel is on.
void GameEngine::updateTyresAndFuel(qreal dt) {
    PlayerCar& p = m_player;
    const TyreFuelData& d = tyreFuel();
    const qreal wearStep = tyrefuel::wearPerSecond(p.tyreCompound, p.speed, p.steerAngle, p.slipAngle, p.isBraking, p.isHandbraking, p.isOffroad) * dt;
    p.tyreWear = qBound(0.0, p.tyreWear + wearStep, 1.0);
    if (p.isAccelerating) {
        p.fuel = qMax(0.0, p.fuel - d.fuelBurnPerThrottleSecond * dt);
    }

    if (!p.tyresWornAnnounced && p.tyreWear > d.gripCliffStart) {
        p.tyresWornAnnounced = true;
        notify({EngineEvent::TyresWorn, 0, 0, 0});
        p.lastAnnouncement = QStringLiteral("TYRES WORN: PIT FOR NEW ONES");
        p.announcementTimer = 3.0;
    }
    if (!p.fuelEmptyAnnounced && p.fuel <= 0.0) {
        p.fuelEmptyAnnounced = true;
        notify({EngineEvent::FuelEmpty, 0, 0, 0});
        p.lastAnnouncement = QStringLiteral("FUEL EMPTY");
        p.announcementTimer = 3.0;
    }
}

// The pit lane (plan D8). The lane runs from the entry line to the exit on the right-hand edge. Over the speed limit for
// longer than the grace time earns one penalty per visit. In the stop box, braking to a halt starts a stop: the car is held
// still while the tyres change (compound from the steering held at that moment) and the tank is filled.
void GameEngine::updatePitLane(qreal worldSpeed, qreal dt) {
    PlayerCar& p = m_player;
    const TyreFuelData& d = tyreFuel();
    const PitLane& lane = m_track.pitLane();
    const qreal lap = static_cast<qreal>(m_track.trackLength());
    const qreal local = std::fmod(p.worldZ, lap);

    if (p.pitStopTimer > 0.0) { // the stop in progress
        p.speed = 0.0;
        p.worldZ = p.pitStopZ;
        p.pitStopTimer -= dt;
        if (p.pitStopTimer <= 0.0) {
            p.pitStopTimer = 0.0;
            p.tyreWear = 0.0;
            p.tyreCompound = p.pitCompoundPending;
            p.fuel = qMin(d.fuelTank, p.fuel + p.pitFuelPending);
            notify({EngineEvent::PitStopDone, p.tyreCompound, 0, 0});
            p.lastAnnouncement = QStringLiteral("PIT STOP DONE: %1 TYRES").arg(d.compounds[p.tyreCompound].id.toUpper());
            p.announcementTimer = 3.0;
        }
        return;
    }

    if (!p.inPitLane) {
        // Crossing the entry line on the right-hand edge puts the car in the lane.
        const bool crossed = worldSpeed > 0.0 && (local - worldSpeed) < lane.entryZ && local >= lane.entryZ;
        if (crossed && p.x >= lane.minX) {
            p.inPitLane = true;
            p.pitSpeedTimer = 0.0;
            p.pitSpeedPenalised = false;
            p.pitServed = false;
            notify({EngineEvent::PitEntry, 0, 0, 0});
            p.lastAnnouncement = QStringLiteral("PIT LANE: KEEP UNDER %1 KM/H").arg(int(lane.limitKmh));
            p.announcementTimer = 3.0;
        }
        return;
    }
    if (local < lane.entryZ || local >= lane.exitZ) { // past the exit (or back before the entry)
        p.inPitLane = false;
        p.pitSpeedTimer = 0.0;
        p.pitSpeedPenalised = false;
        p.pitServed = false;
        return;
    }

    const qreal limit = lane.limitKmh + d.pitSpeedTolerance;
    p.pitSpeedTimer = (p.speed > limit) ? p.pitSpeedTimer + dt : 0.0;
    if (!p.pitSpeedPenalised && p.pitSpeedTimer >= d.pitSpeedGraceSeconds) {
        p.pitSpeedPenalised = true;
        if (penaltiesEnabled() && !p.raceFinished) {
            addPenalty(3, QStringLiteral("PIT LANE SPEEDING: +%1 S PENALTY").arg(int(tuning::kPenaltySeconds)));
        }
    }

    const bool inBox = local >= lane.boxStartZ && local <= lane.boxEndZ;
    if (!p.pitServed && inBox && p.speed < 3.0 && p.isBraking) {
        p.pitCompoundPending = m_input.has(InputFrame::SteerLeft) ? 0 : (m_input.has(InputFrame::SteerRight) ? 2 : 1);
        p.pitFuelPending = tyrefuel::fuelToAdd(p.fuel, p.raceTime);
        p.pitStopTimer = tyrefuel::pitStopSeconds(p.pitFuelPending);
        p.pitStopZ = p.worldZ;
        p.pitServed = true;
        p.speed = 0.0;
        notify({EngineEvent::PitStopStart, p.pitCompoundPending, qRound(p.pitFuelPending), 0});
        p.lastAnnouncement = QStringLiteral("PIT STOP: %1 S").arg(p.pitStopTimer, 0, 'f', 1);
        p.announcementTimer = 3.0;
    }
}

// 3. Vertical bump / crest hop suspension, then pitch, roll, banking, glare and vibration.
// The road slope at a world z, blended between the slopes at the centres of neighbouring segments so that the steps where
// track sections join (the slope can jump by up to 1.9 between adjacent segments) do not look like sudden launches.
qreal GameEngine::smoothRoadSlope(qreal z) const {
    const qreal segLen = static_cast<qreal>(m_track.getInfo().segmentLength);
    const qreal t = z / segLen - 0.5;
    const int i = static_cast<int>(std::floor(t));
    const qreal f = t - i;
    auto slopeAt = [&](int k) { return (m_track.getSegment(k + 1).elevation - m_track.getSegment(k).elevation) / segLen; };
    return slopeAt(i) * (1.0 - f) + slopeAt(i + 1) * f;
}

// Crest jumps. The car follows the road while the road curves away slower than gravity pulls; at speed over a sharp crest
// the road drops away faster than that and the car leaves it, flies on a ballistic arc relative to the road and lands
// with a thump (and damage when hard). Height is relative to the road so the arc is bounded whatever the hill does.
void GameEngine::updateAirborne(qreal worldSpeed, qreal dt) {
    PlayerCar& p = m_player;
    if (dt <= 0.0) {
        return;
    }
    p.landingShake = qMax(0.0, p.landingShake - 4.0 * dt);
    const qreal roadVy = smoothRoadSlope(p.worldZ) * worldSpeed / dt; // how fast the road surface rises under the car
    const qreal roadAcc = p.roadVyKnown ? (roadVy - p.prevRoadVy) / dt : 0.0;
    p.prevRoadVy = roadVy;
    p.roadVyKnown = true;

    if (!p.airborne) {
        if (p.speed >= tuning::kAirMinKmh && !p.isWrecked && p.crashTimer <= 0.0 && roadAcc < -tuning::kAirGravity) {
            p.airborne = true;
            p.airHeight = 0.0;
            p.airVy = 0.0;
            p.airTime = 0.0;
            notify({EngineEvent::Takeoff, 0, 0, 0});
        }
        return;
    }

    p.airTime += dt;
    const qreal g = tuning::kAirGravity * (p.airTime > 1.0 ? 3.0 : 1.0); // a long flight is cut short
    p.airVy += (-g - roadAcc) * dt;
    p.airVy = qMin(p.airVy, tuning::kAirMaxRiseSpeed);
    p.airHeight += p.airVy * dt;
    if (p.airHeight > tuning::kAirMaxHeight) {
        p.airHeight = tuning::kAirMaxHeight;
        p.airVy = qMin(p.airVy, 0.0);
    }
    if (p.airHeight > 0.0) {
        return;
    }

    // Touch down.
    const qreal landVy = p.airVy;
    p.airborne = false;
    p.airHeight = 0.0;
    p.airVy = 0.0;
    p.lastLandVy = landVy;
    const qreal sev = qBound(0.0, (qAbs(landVy) - 1200.0) / 2400.0, 1.0);
    p.verticalVelocity = -qMin(65.0, qAbs(landVy) * 0.025); // the suspension squats
    p.pitchG -= 0.02 * sev;
    p.landingShake = sev;
    p.speed *= 1.0 - 0.03 * sev; // a heavy landing scrubs a little speed (mirrored in web/js/physics.js)
    bool hard = false;
    if (qAbs(landVy) > tuning::kHardLandingVy) {
        hard = true;
        const int dmg = qMin(15, qRound(4.0 + (qAbs(landVy) - tuning::kHardLandingVy) / 150.0));
        p.health = qMax(1, p.health - dmg); // a hard landing hurts but never wrecks the car
        p.lastAnnouncement = QString("HARD LANDING! -%1% HEALTH").arg(dmg);
        p.announcementTimer = 1.8;
        p.impactCameraShake = qMax(p.impactCameraShake, feel().hardLandingShake);
    }
    notify({EngineEvent::Landing, qRound(sev * 100.0), hard ? 1 : 0, 0});
}

void GameEngine::updateSuspensionAndG(const RoadSegment& currentSeg, qreal slope, qreal worldSpeed, qreal dt) {
    // 3. Dynamic Vertical Bump / Hill-Crest Hop & Coilover Suspension Physics
    {
        qreal speedNorm = qBound(0.0, qAbs(m_player.speed) / 185.0, 1.25);

        // A. Detect hill crest / valley dip transition from road slope change
        qreal slopeDelta = (m_player.prevRoadSlope - slope);
        m_player.prevRoadSlope = slope;
        if (m_player.airborne) { // wheels hang loose: no crest kick, no bumps; the body relaxes to a slight droop
            slopeDelta = 0.0;
        }
        // Positive slopeDelta means cresting a hill (uphill -> flat/downhill): subtle upward lift impulse
        qreal crestImpulse = qBound(-32.0, slopeDelta * speedNorm * 420.0, 46.0);
        if (qAbs(crestImpulse) > 1.2 && speedNorm > 0.15) {
            m_player.verticalVelocity += crestImpulse;
        }

        // B. Continuous uneven road surface micro-bumps, camber ripples & rumble-strip vibration
        qreal unevenness = 1.0 + qAbs(slope) * 8.5 + qAbs(currentSeg.roadBank) * 4.0;
        bool onKerb = (qAbs(m_player.x) > 0.88 && qAbs(m_player.x) <= 1.04);
        if (onKerb) {
            unevenness += 2.2;
        }
        if (m_player.isOffroad) {
            unevenness += 3.2;
        }

        // Multi-frequency road wave excitation (triggers subtle upward & downward suspension motion)
        qreal roadWave = qSin(m_player.worldZ * 0.011) * 0.55 + qSin(m_player.worldZ * 0.029) * 0.35 + (onKerb ? qSin(m_player.worldZ * 0.14) * 0.65 : 0.0);
        // Bias slightly upward on sharp bumps so the car visibly hops up a few pixels over uneven crests
        qreal bumpExcitation = (roadWave + 0.22 * qMax(0.0, roadWave)) * unevenness * speedNorm * 58.0;
        if (m_player.airborne) {
            bumpExcitation = 0.0; // nothing is touching the road
        }

        // C. Spring-Mass-Damper Vertical Solver (subtle range: -4.5px squat to +14.0px upward bump/hop)
        qreal prevOffset = m_player.verticalOffset;
        const qreal kSpring = 150.0;
        const qreal cDamper = 17.5;
        qreal verticalAccel = 0.0;
        if (m_player.verticalOffset > 4.0) {
            // Brief crest hop: gravity + light suspension preload pulls car back to asphalt
            verticalAccel = -125.0 - (m_player.verticalOffset - 4.0) * 45.0 - cDamper * 0.45 * m_player.verticalVelocity;
        } else {
            verticalAccel = -kSpring * m_player.verticalOffset - cDamper * m_player.verticalVelocity + bumpExcitation;
        }

        m_player.verticalVelocity += verticalAccel * dt;
        m_player.verticalVelocity = qBound(-65.0, m_player.verticalVelocity, 65.0);
        m_player.verticalOffset += m_player.verticalVelocity * dt;
        m_player.verticalOffset = qBound(-4.5, m_player.verticalOffset, 14.0);
        m_player.suspensionRebound = m_player.verticalOffset / 14.0;

        // Subtle landing compression nod when tires touch back down after a crest hop
        if (prevOffset > 2.5 && m_player.verticalOffset <= 2.5 && m_player.verticalVelocity < -12.0) {
            m_player.pitchG -= 0.016;
        }
    }

    // 3b. Dynamic Pitch, Roll & Track Momentum
    qreal targetPitch = 0;
    if (m_player.isBraking) {
        targetPitch = -0.06;
    } else if (m_player.isAccelerating) {
        targetPitch = 0.035;
    }
    targetPitch += (slope * 0.08) + (m_player.verticalOffset * 0.0022);
    if (m_player.airborne) { // nose follows the flight path, kept small so the horizon does not leap
        targetPitch = qBound(-0.05, 0.08 * (slope + m_player.airVy / qMax(500.0, worldSpeed / dt)), 0.04);
    }
    m_player.pitchG += (targetPitch - m_player.pitchG) * 6.0 * dt;

    qreal targetRoll = -m_player.steerAngle * (m_player.speed / 200.0) * 0.05;
    m_player.rollG += (targetRoll - m_player.rollG) * 7.0 * dt;

    // Dynamic Road Banking on curves
    qreal targetBanking = -currentSeg.curve * (m_player.speed / 180.0) * 0.035;
    m_player.roadBanking += (targetBanking - m_player.roadBanking) * 5.0 * dt;

    // Dynamic front windshield reflections & sun glare sweep
    m_player.glassReflectionOffset += worldSpeed * 0.2;
    qreal targetGlareX = currentSeg.curve * 140.0;
    m_player.sunGlareX += (targetGlareX - m_player.sunGlareX) * 4.0 * dt;

    // Vibration
    qreal baseVib = 0.001 * (m_player.speed / 100.0);
    if (m_player.isOffroad) {
        baseVib += 0.008;
    }
    if (qAbs(m_player.x) > 0.92 && qAbs(m_player.x) < 1.08) {
        baseVib += 0.006;
    }
    m_player.vibration = baseVib;
}

// Slipstream (plan D4): inside a cone behind a car ahead the draft builds with closeness and speed, ramps up and down
// smoothly, and adds acceleration while the throttle is down.
void GameEngine::updateSlipstream(qreal dt) {
    qreal target = 0;
    if (m_player.speed > tuning::kSlipstreamMinKmh && !m_player.isWrecked) {
        const qreal speedFactor = qBound(0.0, (m_player.speed - tuning::kSlipstreamMinKmh) / 100.0, 1.0);
        for (const NPCCar& npc : m_traffic) {
            const qreal gap = npc.worldZ - m_player.worldZ;
            if (gap < tuning::kSlipstreamMinGapUnits || gap > tuning::kSlipstreamConeUnits) {
                continue;
            }
            if (qAbs(npc.x - m_player.x) > tuning::kSlipstreamHalfWidthLane) {
                continue;
            }
            const qreal closeness = 1.0 - gap / tuning::kSlipstreamConeUnits;
            target = qMax(target, closeness * (0.4 + 0.6 * speedFactor) * 1.5);
        }
        target = qMin(target, tuning::kSlipstreamMax);
    }
    const qreal rate = (target > m_player.slipstreamStrength) ? 1.0 / tuning::kSlipstreamRampUpS : 1.0 / tuning::kSlipstreamRampDownS;
    const qreal step = rate * dt;
    m_player.slipstreamStrength += qBound(-step, target - m_player.slipstreamStrength, step);
    m_player.slipstreamActive = m_player.slipstreamStrength > 0.05;
}

// Drifting (plan D5): the handbrake cuts rear grip, so steering turns into a slip angle and the car slides
// sideways. Counter-steering brings it back. Time spent sliding scores points that chain between drifts.
void GameEngine::updateDrift(qreal dt) {
    PlayerCar& p = m_player;
    if (p.airborne) {
        return; // the slide is frozen in the air; it carries on when the tyres touch down
    }
    const bool hand = p.isHandbraking && p.speed > 40.0;
    const qreal speedNorm = p.speed / 150.0;
    // Handbrake: strong forcing and little recovery. Normal driving has gripping tyres: no side-slip builds up, so a
    // steering tap leaves nothing pushing the car afterwards, and a slide left over from a drift dies away quickly.
    // (Mirrored in web/js/physics.js.)
    qreal forcing = hand ? p.steerAngle * speedNorm * 3.0 : 0.0;
    qreal damping = hand ? 0.8 : tuning::kGripSlipDamping;
    if (p.steerAngle * p.slipAngle < 0) {
        damping *= 2.5; // counter-steer: the car straightens up fast
    }
    p.slipAngle += forcing * dt;
    p.slipAngle *= qExp(-damping * dt);
    p.slipAngle = qBound(-0.9, p.slipAngle, 0.9);
    if (p.speed < 10.0) {
        p.slipAngle *= 0.9;
    }

    // A sliding car moves sideways and scrubs speed.
    p.x += p.slipAngle * (p.speed / 125.0) * 1.6 * dt;
    p.speed = qMax(0.0, p.speed - qAbs(p.slipAngle) * p.speed * 0.30 * dt);

    const bool sliding = qAbs(p.slipAngle) > tuning::kDriftMinSlipRad && p.speed > tuning::kDriftMinKmh && !p.isOffroad && !p.isWrecked;
    if (sliding) {
        if (!p.isDrifting) { // a new drift: chain it if the last one was recent
            p.isDrifting = true;
            if (p.driftIdleTimer > 0 && p.driftIdleTimer < tuning::kDriftChainWindowS) {
                p.driftChain = qMin(int(tuning::kDriftMaxChain), p.driftChain + 1);
            } else if (p.driftScore <= 0) {
                p.driftChain = 0;
            }
        }
        p.driftIdleTimer = 0;
        const qreal degrees = qRadiansToDegrees(qAbs(p.slipAngle));
        p.driftScore += degrees * (p.speed / 100.0) * (1.0 + 0.5 * p.driftChain) * dt;
    } else {
        p.isDrifting = false;
        p.driftIdleTimer += dt;
        if (p.driftScore > 0 && p.driftIdleTimer >= tuning::kDriftEndGapS) { // the drift is over: bank it
            const int points = qRound(p.driftScore);
            p.score += points;
            notify({EngineEvent::DriftBanked, points, p.driftChain, 0});
            p.driftScore = 0;
        }
        if (p.driftIdleTimer > tuning::kDriftChainWindowS) {
            p.driftChain = 0;
        }
    }
}

// Track limits: all wheels off the road for kTrackLimitSeconds is a warning, three warnings are a time penalty.
void GameEngine::updatePenalties(qreal dt) {
    PlayerCar& p = m_player;
    if (!penaltiesEnabled() || p.raceFinished) {
        return;
    }
    if (p.isOffroad) {
        p.offTrackTimer += dt;
        if (p.offTrackTimer >= tuning::kTrackLimitSeconds && !p.warnedThisExcursion) {
            p.warnedThisExcursion = true;
            p.trackLimitWarnings++;
            if (p.trackLimitWarnings % tuning::kWarningsPerPenalty == 0) {
                addPenalty(0, QStringLiteral("TRACK LIMITS: +%1 S PENALTY").arg(int(tuning::kPenaltySeconds)));
            } else {
                notify({EngineEvent::Warning, p.trackLimitWarnings, 0, 0});
                p.lastAnnouncement = QStringLiteral("TRACK LIMITS WARNING %1/%2").arg(p.trackLimitWarnings % tuning::kWarningsPerPenalty).arg(tuning::kWarningsPerPenalty);
                p.announcementTimer = 2.0;
            }
        }
    } else {
        p.offTrackTimer = 0;
        p.warnedThisExcursion = false;
    }
}

void GameEngine::addPenalty(int reason, const QString& text) {
    m_player.penaltySeconds += tuning::kPenaltySeconds;
    notify({EngineEvent::Penalty, int(m_player.penaltySeconds), reason, 0});
    m_player.lastAnnouncement = text;
    m_player.announcementTimer = 3.0;
}

void GameEngine::beginStartSequence() {
    resetPlayer();
    PlayerCar& p = m_player;
    p.startActive = true;
    p.raceGo = false;
    p.startLights = 0;
    p.startTimer = 0;
    p.jumpedStart = false;
    p.startHold = tuning::kStartHoldMinS + m_rng.generateDouble() * (tuning::kStartHoldMaxS - tuning::kStartHoldMinS); // from the seeded RNG
    if (m_startStyle == StartStyle::Rolling) {
        // Pace-car lap: the throttle stays locked until the timer runs out, then green. No lights and no false starts.
        p.startLights = 0;
        p.startHold = kPaceLapSeconds;
        m_paceShown = -1;
    }
    // Every race that begins here is recorded (plan D7): the replay setup carries the start style, the qualifying lap
    // and the upgrade levels, so standing, rolling and qualifying starts and upgraded cars all play back exactly.
    beginRecording(true);
}

void GameEngine::beginHeldStart() {
    resetPlayer();
    m_player.startActive = true;
    m_player.raceGo = false;
    m_heldStart = true;
    discardRecording(); // the green's timing comes from the server, so the run cannot be replayed
}

// Runs the lights. Returns after changing state; update() strips the throttle while the sequence is active.
void GameEngine::updateStartSequence(qreal dt) {
    if (m_heldStart) {
        return; // the caller owns the green light
    }
    PlayerCar& p = m_player;
    if (m_startStyle == StartStyle::Rolling) {
        p.startTimer += dt;
        if (p.startTimer >= p.startHold) {
            p.startActive = false;
            p.raceGo = true;
            notify({EngineEvent::GreenFlag, 0, 0, 0});
        }
        return;
    }
    if (m_input.has(InputFrame::Throttle)) {
        p.jumpedStart = true; // moving before the lights go out
    }
    p.startTimer += dt;
    const int lit = qMin(tuning::kStartLights, int(p.startTimer / tuning::kStartLightIntervalS) + 1);
    if (lit != p.startLights) {
        p.startLights = lit;
        notify({EngineEvent::StartLight, lit, 0, 0});
    }
    const qreal goTime = tuning::kStartLights * tuning::kStartLightIntervalS + p.startHold;
    if (p.startTimer >= goTime) {
        p.startActive = false;
        p.raceGo = true;
        p.startLights = 0;
        notify({EngineEvent::GreenFlag, 0, 0, 0});
        if (p.jumpedStart) {
            registerFalseStart(); // +5 s (not in Rookie)
        }
    }
}

bool GameEngine::hasAnyUpgrades() const {
    for (int car = 0; car < kCarCount; ++car) {
        if (hasUpgrades(car)) {
            return true;
        }
    }
    return false;
}

bool GameEngine::hasUpgrades(int car) const {
    const CarUpgrades& u = m_upgrades[qBound(0, car, kCarCount - 1)];
    for (int lv : u.levels) {
        if (lv != 0) {
            return true;
        }
    }
    return false;
}

void GameEngine::registerFalseStart() {
    if (!penaltiesEnabled() || m_player.raceFinished) {
        return;
    }
    addPenalty(2, QStringLiteral("FALSE START: +%1 S PENALTY").arg(int(tuning::kPenaltySeconds)));
}

void GameEngine::updatePlayerPhysics(qreal dt) {
    if (m_tyresFuel) {
        m_player.tyreGrip = tyrefuel::gripForWear(m_player.tyreCompound, m_player.tyreWear);
    }
    applySteering(dt);
    updateSlipstream(dt);
    updateDrift(dt);

    const RoadSegment& currentSeg = m_track.findSegment(m_player.worldZ);
    const RoadSegment& nextSeg = m_track.findSegment(m_player.worldZ + m_track.getInfo().segmentLength);
    applyCurveForce(currentSeg, dt);
    if (m_tyresFuel && m_player.inPitLane) {
        m_player.x = qBound(m_track.pitLane().minX, m_player.x, 1.0);
    }
    applyAssists(dt);

    const qreal slope = updateRoadTelemetry(currentSeg, nextSeg);
    const qreal accel = computeAcceleration(slope, dt);
    const qreal worldSpeed = integrateMotion(currentSeg, accel, dt);
    if (m_tyresFuel) {
        updateTyresAndFuel(dt);
        updatePitLane(worldSpeed, dt);
    }
    updateAirborne(worldSpeed, dt);
    updateSuspensionAndG(currentSeg, slope, worldSpeed, dt);
}

void GameEngine::updateGearAndRpm(qreal /*dt*/) {
    if (m_player.speed < 0) {
        m_player.gear = -1;
        m_player.rpm = 900 + qAbs(m_player.speed) * 90;
        return;
    }

    int oldGear = m_player.gear;
    qreal s = m_player.speed;

    if (s < 38) {
        m_player.gear = 1;
        m_player.rpm = 900 + (s / 38.0) * 6200.0;
    } else if (s < 72) {
        m_player.gear = 2;
        m_player.rpm = 3400 + ((s - 38.0) / 34.0) * 3700.0;
    } else if (s < 108) {
        m_player.gear = 3;
        m_player.rpm = 3800 + ((s - 72.0) / 36.0) * 3400.0;
    } else if (s < 144) {
        m_player.gear = 4;
        m_player.rpm = 4200 + ((s - 108.0) / 36.0) * 3100.0;
    } else if (s < 176) {
        m_player.gear = 5;
        m_player.rpm = 4600 + ((s - 144.0) / 32.0) * 2700.0;
    } else {
        m_player.gear = 6;
        m_player.rpm = 5100 + ((s - 176.0) / 24.0) * 2300.0;
    }

    if (m_player.isAccelerating && m_player.rpm > 7400) {
        m_player.rpm = 7400 + (m_rng.generate() % 200) - 100;
    }

    if (m_player.gear != oldGear) {
        emit gearChanged(m_player.gear);
        notify({EngineEvent::GearChange, m_player.gear, 0, 0});
    }
}

void GameEngine::spawnCrashSparks(qreal z, qreal x, int count, bool isHeadOn, qreal severity) {
    for (int k = 0; k < count; ++k) {
        CrashSpark spark;
        spark.worldZ = z + ((m_fxRng.generateDouble() - 0.5) * 35.0);
        spark.x = x + ((m_fxRng.generateDouble() - 0.5) * 0.16);
        spark.y = 80.0 + (m_fxRng.generateDouble() * 110.0);

        qreal angle = m_fxRng.generateDouble() * 2.0 * M_PI;
        qreal speed = (160.0 + m_fxRng.generateDouble() * 340.0) * severity;

        spark.vx = cos(angle) * speed * 0.003;
        spark.vy = 90.0 + m_fxRng.generateDouble() * 170.0; // Upward explosive arc
        spark.vz = sin(angle) * speed * (isHeadOn ? -1.3 : 0.9);
        spark.life = 0.45 + m_fxRng.generateDouble() * 0.55;
        spark.maxLife = spark.life;
        spark.type = (k % 4 == 0) ? 1 : ((k % 7 == 0) ? 2 : 0); // 0: spark, 1: glass shard, 2: smoke
        spark.size = (spark.type == 2) ? 18.0 : (2.5 + m_fxRng.generateDouble() * 3.5);

        m_sparks.append(spark);
    }
}

// How many rivals race, where the player starts in the pack, and how much faster or slower the field is.
GameEngine::GridPlan GameEngine::buildGrid() const {
    const DriverData& dd = driverData();
    const DifficultySpec& diff = dd.difficulties[qBound(0, int(m_difficulty), 2)];
    GridPlan plan;
    plan.rivalCount = m_networkRace ? 0 : qMin(dd.drivers.size(), diff.rivalCount + m_rules->extraRivals()); // AI would differ on each screen
    plan.aheadCount = (plan.rivalCount + 1) / 2; // Player starts in the middle of the pack!
    qreal trackDiffBonus = (m_track.getInfo().difficulty - 2) * dd.trackDifficultySpeedStep;
    plan.diffBoost = diff.speedBoost + trackDiffBonus;
    plan.accelBoost = diff.accelBoost;
    return plan;
}

// Creates rival number `i` from the roster: name, car, lane and speed limits.
NPCCar GameEngine::assignDriver(int i, const GridPlan& plan) {
    const qreal laneCoords[4] = {-0.75, -0.25, 0.25, 0.75};
    const DriverData& dd = driverData();
    const DriverSpec& drv = dd.drivers[i];
    NPCCar npc;
    npc.id = m_nextNpcId++;
    npc.racerName = drv.name;
    npc.type = drv.vehicle;
    npc.assignedLane = drv.lane;
    npc.laneFrom = drv.lane;
    npc.isOncoming = false; // 100% One-Way Motorsport Race Track
    npc.x = laneCoords[drv.lane];
    npc.targetX = npc.x;
    npc.speed = 0.0; // Starts stationary on the Starting Grid with the player!
    npc.maxSpeed = qBound(dd.minSpeed, drv.baseSpeed + plan.diffBoost, dd.maxSpeed);
    npc.accelRate = drv.baseAccel + plan.accelBoost;
    for (const DriverSpec& other : dd.drivers) {
        npc.behindLeader = qMax(npc.behindLeader, other.baseSpeed - drv.baseSpeed);
    }
    npc.consistency = qBound(0.0, drv.consistency + dd.difficulties[qBound(0, int(m_difficulty), 2)].consistencyShift, 1.0);
    npc.aggression = drv.aggression;
    npc.hasFinished = false;
    npc.finishTime = 0.0;
    return npc;
}

// Puts rival `i` on its starting-grid slot in staggered rows ahead of or behind the player.
void GameEngine::placeOnGrid(NPCCar& npc, int i, const GridPlan& plan) const {
    qreal startZ = 0.0;
    if (i < plan.aheadCount) {
        // Staggered rows ahead of the player (furthest is P1 at ~3400)
        int stepsAhead = plan.aheadCount - i;
        startZ = 1120.0 + stepsAhead * 290.0;
        npc.currentPosition = i + 1;
    } else {
        // Staggered rows behind the player
        int stepsBehind = (i - plan.aheadCount) + 1;
        startZ = -140.0 - stepsBehind * 210.0;
        npc.currentPosition = i + 2;
    }
    npc.worldZ = m_player.worldZ + startZ;
}

void GameEngine::spawnTraffic() {
    m_traffic.clear();
    m_nextNpcId = 1; // ids restart with every grid, so a race run twice on one engine hashes the same (replays rely on it)
    m_sparks.clear();
    m_player.impactCameraShake = 0;
    m_player.lateralRecoil = 0;

    GridPlan plan = buildGrid();
    // Roster index for each grid slot. Standing and rolling starts keep the roster order.
    QVector<int> slotDriver(plan.rivalCount);
    for (int i = 0; i < plan.rivalCount; ++i) {
        slotDriver[i] = i;
    }
    if (m_startStyle == StartStyle::Qualifying) {
        const QVector<qreal> laps = qualifyingFieldFor(plan.rivalCount);
        slotDriver = qualifying::gridOrder(laps);
        if (m_qualifyingLap > 0.0) {
            plan.aheadCount = qualifying::fasterCount(laps, m_qualifyingLap);
        }
    }
    for (int i = 0; i < plan.rivalCount; ++i) {
        NPCCar npc = assignDriver(slotDriver[i], plan);
        placeOnGrid(npc, i, plan);
        m_traffic.append(npc);
    }
    m_player.totalRacers = m_traffic.size() + 1;
    m_player.currentPosition = plan.aheadCount + 1;
    m_rules->onStart(*this);
}

QVector<qreal> GameEngine::qualifyingFieldFor(int count) const {
    const DriverData& dd = driverData();
    QVector<qreal> laps;
    for (int i = 0; i < count && i < dd.drivers.size(); ++i) {
        const DriverSpec& drv = dd.drivers[i];
        const qreal skill = qualifying::driverSkill(drv.baseSpeed, drv.consistency, dd.minSpeed, dd.maxSpeed);
        laps.append(qualifying::simulatedLapSeconds(skill, m_seed, i));
    }
    return laps;
}

QVector<RaceStandingEntry> GameEngine::getRaceStandings() const {
    QVector<RaceStandingEntry> list;
    list.reserve(m_traffic.size() + 1);

    RaceStandingEntry playerEntry;
    playerEntry.name = m_player.watchingName.isEmpty() ? QString("[YOU] %1").arg(m_player.carModelName) : m_player.watchingName;
    playerEntry.isPlayer = true;
    playerEntry.hasFinished = m_player.raceFinished;
    playerEntry.finishTime = m_player.finishTime;
    playerEntry.progressZ = m_player.worldZ;
    playerEntry.speed = m_player.speed;
    list.append(playerEntry);

    for (const NPCCar& npc : m_traffic) {
        RaceStandingEntry e;
        if (npc.isRemotePlayer) {
            int pNum = (npc.id >= 9000 && npc.id < 9100) ? (npc.id - 9000 + 1) : 2;
            e.name = QString("[P%1] %2").arg(pNum).arg(npc.racerName.isEmpty() ? QString("Racer %1").arg(pNum) : npc.racerName);
        } else {
            e.name = npc.racerName.isEmpty() ? QString("RACER #%1").arg(npc.id) : npc.racerName;
        }
        e.isPlayer = false;
        e.hasFinished = npc.hasFinished;
        e.finishTime = npc.finishTime;
        e.progressZ = npc.worldZ;
        e.speed = npc.speed;
        list.append(e);
    }

    // stable_sort: cars with identical progress keep a deterministic order (player first, then spawn order).
    std::stable_sort(list.begin(), list.end(), [](const RaceStandingEntry& a, const RaceStandingEntry& b) {
        if (a.hasFinished && b.hasFinished) {
            return a.finishTime < b.finishTime;
        }
        if (a.hasFinished != b.hasFinished) {
            return a.hasFinished;
        }
        return a.progressZ > b.progressZ;
    });

    for (int i = 0; i < list.size(); ++i) {
        list[i].position = i + 1;
    }
    return list;
}

void GameEngine::setRemotePlayerCar(int peerId, const NPCCar& remoteCar) {
    m_remoteCars[peerId] = remoteCar;
    int targetId = 9000 + peerId;

    bool found = false;
    for (int i = 0; i < m_traffic.size(); ++i) {
        if (m_traffic[i].id == targetId) {
            m_traffic[i].worldZ += (remoteCar.worldZ - m_traffic[i].worldZ) * 0.45;
            m_traffic[i].x += (remoteCar.x - m_traffic[i].x) * 0.50;
            m_traffic[i].speed = remoteCar.speed;
            m_traffic[i].type = remoteCar.type;
            m_traffic[i].racerName = remoteCar.racerName;
            m_traffic[i].isRemotePlayer = true;
            m_traffic[i].isBraking = remoteCar.isBraking;
            m_traffic[i].isCrashing = remoteCar.isCrashing;
            m_traffic[i].hazardLights = remoteCar.hazardLights;
            m_traffic[i].hasFinished = remoteCar.hasFinished;
            m_traffic[i].finishTime = remoteCar.finishTime;
            found = true;
            break;
        }
    }
    if (!found) {
        NPCCar newCar = remoteCar;
        newCar.id = targetId;
        newCar.isRemotePlayer = true;
        m_traffic.append(newCar);
        m_player.totalRacers = m_traffic.size() + 1;
    }
}

void GameEngine::followDriver(const NPCCar& car, int position, int racers, bool jump) {
    const qreal blend = jump ? 1.0 : 0.45; // the same smoothing the other remote cars get
    m_player.worldZ += (car.worldZ - m_player.worldZ) * blend;
    m_player.x += (car.x - m_player.x) * blend;
    m_player.speed = car.speed;
    m_player.watchingName = car.racerName;
    m_player.currentPosition = position;
    m_player.totalRacers = racers;
    if (jump) {
        m_prevPlayer.worldZ = m_player.worldZ; // no interpolation across the cut
        m_prevPlayer.x = m_player.x;
    }
}

void GameEngine::removeRemotePlayer(int peerId) {
    m_remoteCars.remove(peerId);
    int targetId = 9000 + peerId;
    for (int i = m_traffic.size() - 1; i >= 0; --i) {
        if (m_traffic[i].id == targetId) {
            m_traffic.removeAt(i);
            break;
        }
    }
    m_player.totalRacers = m_traffic.size() + 1;
}

void GameEngine::clearAllRemotePlayers() {
    m_remoteCars.clear();
    for (int i = m_traffic.size() - 1; i >= 0; --i) {
        if (m_traffic[i].isRemotePlayer || m_traffic[i].id >= 9000) {
            m_traffic.removeAt(i);
        }
    }
    if (!m_player.raceEndedEarly) {
        m_player.totalRacers = m_traffic.size() + 1;
    }
}

namespace {
// The four one-way racing lanes, as road positions from -1 (left edge) to +1 (right edge).
constexpr qreal kLaneCoords[4] = {-0.75, -0.25, 0.25, 0.75};
} // namespace

// A network player's car is moved by packets; the engine only decides whether it has finished.
void GameEngine::updateRemoteRival(NPCCar& npc) {
    if (!npc.hasFinished && npc.worldZ >= m_player.finishLineZ && m_rules->endsAtFinishLine()) {
        npc.hasFinished = true;
        if (npc.finishTime <= 0) {
            npc.finishTime = m_player.raceTime;
        }
    }
}

// Post-crash skid, fishtailing and recovery.
void GameEngine::updateRivalCrash(NPCCar& npc, qreal dt) {
    npc.crashRecoveryTimer -= dt;
    const qreal oldX = npc.x;
    npc.x += npc.lateralVelocity * dt;
    npc.x = qBound(-1.10, npc.x, 1.10);
    keepClearOfPlayer(npc, oldX);
    npc.lateralVelocity *= (1.0 - 2.8 * dt);
    npc.skidAngle = sin(npc.crashRecoveryTimer * 15.0) * 0.35 * qMax(0.0, npc.crashRecoveryTimer / 2.5);
    npc.hazardLights = true;
    npc.isBraking = true;
    if (npc.crashRecoveryTimer <= 0) {
        npc.isCrashing = false;
        npc.hazardLights = false;
        npc.skidAngle = 0;
        npc.isBraking = false;
        npc.targetX = kLaneCoords[qBound(0, npc.assignedLane, 3)];
    }
}

// Finds the nearest car ahead in (about) the same lane. Spacing between rivals is resolved from this distance.
void GameEngine::findLeadCar(int rivalIndex, qreal& minLeadDist, qreal& leadSpeed) const {
    const NPCCar& npc = m_traffic[rivalIndex];
    minLeadDist = 99999.0;
    leadSpeed = npc.maxSpeed;
    for (int j = 0; j < m_traffic.size(); ++j) {
        if (rivalIndex == j) {
            continue;
        }
        const NPCCar& other = m_traffic[j];
        if (qAbs(other.x - npc.x) < 0.22) {
            qreal dist = other.worldZ - npc.worldZ;
            if (dist > 0 && dist < minLeadDist) {
                minLeadDist = dist;
                leadSpeed = other.speed;
            }
        }
    }
    // The player is a car on the road too. Rivals used to ignore it and drove straight into its back whenever it was
    // slower (on every climb, for example), which looked like the player crashing by itself.
    if (qAbs(m_player.x - npc.x) < 0.30) { // wider than for rivals: the player straddles lanes and cuts in
        const qreal dist = m_player.worldZ - npc.worldZ;
        if (dist > 0 && dist < minLeadDist) {
            minLeadDist = dist;
            leadSpeed = qMax(0.0, m_player.speed);
        }
    }
}

// Rival speed control (plan D1/D2): carry speed through bends by braking early enough, follow slower cars, accelerate
// on straights, and let rubber-banding nudge the top speed by a few percent. Drivers with low consistency sometimes
// get a bend wrong: they run wide and lose speed (Recover).
void GameEngine::updateRivalSpeed(NPCCar& npc, qreal minLeadDist, qreal leadSpeed, qreal dt) {
    const DriverData& dd = driverData();
    const qreal progress = qBound(0.0, npc.worldZ / qMax(1.0, m_player.finishLineZ), 1.0);
    npc.rubberFactor = rivalai::rubberBandFactor(npc.worldZ - m_player.worldZ, progress, static_cast<int>(m_difficulty),
                                                 !m_remoteCars.isEmpty(), npc.rubberFactor, dt);
    // The field keeps up with the car it is racing (data/drivers.json "pace"), never above the pace cap.
    const qreal pace = rivalai::paceTopSpeed(npc.maxSpeed, qBound(180.0, m_player.maxSpeed, 250.0), npc.behindLeader,
                                             static_cast<int>(m_difficulty));
    const qreal topSpeed = qMin(pace * npc.rubberFactor, dd.pace.cap);
    // A faster field also carries more speed through bends, or the corner limit would undo the pace.
    const qreal skill = (0.9 + 0.2 * npc.consistency) * qMax(1.0, pace / dd.maxSpeed);
    npc.cornerTarget = rivalai::cornerTargetSpeed(m_track, npc.worldZ, 14, topSpeed, skill);

    const bool cornerAhead = npc.cornerTarget < topSpeed - 5.0;
    if (cornerAhead && !npc.inCorner) {
        npc.inCorner = true; // entering a bend: the driver may get it wrong
        if (npc.aiState != RIVAL_RECOVER && m_rng.generateDouble() < (1.0 - npc.consistency) * 0.6) {
            npc.aiState = RIVAL_RECOVER;
            npc.aiTimer = 1.6;
        }
    } else if (!cornerAhead) {
        npc.inCorner = false;
        npc.defendedThisStraight = false;
    }

    qreal targetRaceSpeed = topSpeed; // behind or ahead, a rival pushes at its own pace
    const qreal relDist = npc.worldZ - m_player.worldZ;
    if (npc.aiState == RIVAL_RECOVER) {
        npc.aiTimer -= dt;
        targetRaceSpeed = qMin(targetRaceSpeed, npc.cornerTarget * 0.88);
        // Running wide: drift towards the nearer road edge until the car is back under control.
        {
            const qreal oldX = npc.x;
            npc.x = qBound(-1.12, npc.x + ((npc.x >= 0) ? 0.25 : -0.25) * dt, 1.12);
            keepClearOfPlayer(npc, oldX);
        }
        if (npc.aiTimer <= 0) {
            npc.aiState = RIVAL_CRUISE;
        }
    }

    // Nitro for rivals (data/feel.json, scaled per difficulty). On a clear straight a rival with a full bar spends it in
    // one short burst, a raised target speed and sharper pick-up, when it has fallen behind or when the player is burning.
    qreal nitroMult = 1.0;
    {
        const FeelData::Nitro& nit = feel().nitro;
        const qreal strength = nit.rivalStrength[qBound(0, int(m_difficulty), 2)];
        if (strength > 0.0 && !npc.hasFinished) {
            if (npc.nitroBurst > 0.0) {
                npc.nitroBurst -= dt;
                nitroMult = 1.0 + nit.topSpeedBonus * strength;
            } else {
                npc.nitroBar = qMin(1.0, npc.nitroBar + dt / nit.rivalFillSeconds);
                const bool answering = m_player.nitroActive && qAbs(relDist) < 3000.0;
                if (npc.nitroBar >= 1.0 && (relDist < -300.0 || answering) && !cornerAhead && npc.aiState == RIVAL_CRUISE) {
                    npc.nitroBurst = nit.rivalBurstSeconds;
                    npc.nitroBar = 0.0;
                }
            }
        }
    }
    targetRaceSpeed *= nitroMult;

    if (m_tyresFuel) { // Endurance (plan D8): rivals slow a little as the race wears on, as the player's tyres do
        targetRaceSpeed *= 1.0 - tyreFuel().rivalMaxSlowdown * qMin(1.0, m_player.raceTime / tyrefuel::kEnduranceClockSeconds);
    }

    if (npc.speed > npc.cornerTarget + 4.0) {
        // Brake early enough to hit the bend speed.
        if (npc.aiState != RIVAL_RECOVER) {
            npc.aiState = RIVAL_BRAKE_FOR_CORNER;
        }
        npc.isBraking = true;
        npc.speed -= 55.0 * dt;
    } else if (minLeadDist < 430.0 + 0.16 * qMax(0.0, npc.speed - leadSpeed) * qMax(0.0, npc.speed - leadSpeed) &&
               (npc.laneChangeTimer <= 1.2 || npc.speed - leadSpeed > 12.0)) { // closing on it: brake whatever the lane timer says
        // Following a slower car (the player included): start braking early enough to stop in time. Braking at 70 km/h per
        // second from a closing speed c km/h takes about 0.15 * c^2 world units, plus a car length. The old fixed 220 unit gap
        // and 140 km/h floor made rivals ram slow cars.
        if (npc.aiState != RIVAL_RECOVER) {
            npc.aiState = RIVAL_FOLLOW;
        }
        npc.isBraking = (npc.speed > leadSpeed + 8.0);
        const qreal followSpd = (leadSpeed >= 140.0) ? qMax(140.0, leadSpeed - 3.0) : qMax(0.0, leadSpeed - 3.0);
        if (npc.speed > followSpd) {
            // Firm braking (70 km/h per second), harder (up to 140) when there is not enough room left to stop gently.
            const qreal c = npc.speed - followSpd;
            const qreal room = qMax(1.0, minLeadDist - 330.0);
            const qreal decel = qBound(70.0, 70.0 * (0.15 * c * c) / room, 140.0);
            npc.speed = qMax(followSpd, npc.speed - decel * dt);
        } else {
            npc.speed += (followSpd - npc.speed) * 3.5 * dt;
        }
    } else {
        if (npc.aiState == RIVAL_BRAKE_FOR_CORNER || npc.aiState == RIVAL_FOLLOW) {
            npc.aiState = RIVAL_CRUISE;
        }
        npc.isBraking = false;
        if (npc.speed < targetRaceSpeed) {
            const qreal drive = rivalai::paceDrive(npc.accelRate, m_player.accelRate, npc.speed, topSpeed, static_cast<int>(m_difficulty));
            npc.speed += drive * (1.0 + (nitroMult - 1.0) * 5.0) * dt;
            if (npc.speed > targetRaceSpeed) {
                npc.speed = targetRaceSpeed;
            }
        } else {
            npc.speed -= 28.0 * dt;
        }
    }

    // Hard backstop against rear-ending the player: whatever the state above decided, never let the closing speed exceed
    // what braking can absorb in the room left (the player's car is 280 units long).
    if (qAbs(m_player.x - npc.x) < 0.30) {
        const qreal g = m_player.worldZ - npc.worldZ - 280.0;
        const qreal c = npc.speed - m_player.speed;
        if (g >= 0.0 && c > 0.0) { // already overlapping (g < 0): the contact response handles it
            const qreal need = 8.61 * c * c / qMax(g, 1.0); // km/h per second
            if (need > 140.0) {
                npc.speed = qMax(0.0, npc.speed - qMin(need, 400.0) * dt);
                npc.isBraking = true;
            }
            if (g < 60.0) {
                npc.speed = qMin(npc.speed, qMax(0.0, m_player.speed));
            }
        }
    }
}

// Every other car, rivals and the player, that would be in the way of rival `rivalIndex` moving into lane `cand`.
bool GameEngine::laneClear(int rivalIndex, int cand) const {
    const NPCCar& npc = m_traffic[rivalIndex];
    const qreal candX = kLaneCoords[qBound(0, cand, 3)];
    auto blocks = [&](qreal ox, qreal oTargetX, qreal oz, qreal ov, qreal lateralLimit, bool useTarget) {
        const qreal lat = useTarget ? qMin(qAbs(ox - candX), qAbs(oTargetX - candX)) : qAbs(ox - candX);
        if (lat >= lateralLimit) {
            return false;
        }
        const qreal d = oz - npc.worldZ;
        const qreal behindWindow = 450.0 + 12.0 * qMax(0.0, ov - npc.speed); // a faster car behind needs more room
        const qreal aheadWindow = 450.0 + 6.0 * qMax(0.0, npc.speed - ov);
        return d > -behindWindow && d < aheadWindow;
    };
    for (int k = 0; k < m_traffic.size(); ++k) {
        if (k == rivalIndex) {
            continue;
        }
        const NPCCar& o = m_traffic[k];
        if (blocks(o.x, o.targetX, o.worldZ, o.speed, 0.40, true)) {
            return false;
        }
    }
    return !blocks(m_player.x, m_player.x, m_player.worldZ, m_player.speed, 0.45, false);
}

// Last line of defence: a rival never moves sideways into the player's keep-out zone (the move is stopped, and an unsafe
// lane change is called off), so a sideswipe cannot be the rival's doing.
void GameEngine::keepClearOfPlayer(NPCCar& npc, qreal oldX) {
    if (qAbs(npc.worldZ - m_player.worldZ) >= 300.0) {
        return;
    }
    const qreal px = m_player.x;
    const qreal newDist = qAbs(npc.x - px), oldDist = qAbs(oldX - px);
    if (newDist >= 0.20 || newDist >= oldDist) {
        return;
    }
    npc.x = (oldDist >= 0.20) ? px + (oldX >= px ? 1.0 : -1.0) * 0.20 : oldX;
    npc.assignedLane = npc.laneFrom;
    npc.targetX = kLaneCoords[qBound(0, npc.laneFrom, 3)];
    if (npc.isCrashing) {
        npc.lateralVelocity = 0.0;
    }
}

// A car level with or behind the player is outside the front view, so a contact it causes reads as a crash out of
// nowhere. After a rival has moved: if that move is what made the footprints overlap, undo it. A player who steers
// into a car alongside, or runs into one ahead, still collides as before.
void GameEngine::holdOffPlayer(NPCCar& npc, qreal oldX, qreal oldZ) {
    const qreal total = m_track.trackLength();
    const auto wrapped = [total](qreal rel) {
        if (rel < -total / 2) {
            rel += total;
        }
        if (rel > total / 2) {
            rel -= total;
        }
        return rel;
    };
    const bool truck = npc.type == VEHICLE_TRUCK_SEMI;
    const qreal halfLen = 0.5 * (tuning::kCarLengthUnits + (truck ? tuning::kTruckLengthUnits : tuning::kCarLengthUnits));
    const qreal halfWidth = tuning::kCarHalfWidthLane + (truck ? tuning::kTruckHalfWidthLane : tuning::kCarHalfWidthLane);
    const qreal relZ = wrapped(npc.worldZ - m_player.worldZ);
    if (relZ > 0.5 * halfLen || qAbs(relZ) >= halfLen || qAbs(npc.x - m_player.x) >= halfWidth) {
        return; // clearly ahead (in plain view), or not touching
    }
    const bool fromBehind = wrapped(oldZ - m_playerZBeforeTick) <= -halfLen && qAbs(oldX - m_playerXBeforeTick) < halfWidth;
    // A rival still spinning from an earlier hit must not drive back into the player from behind either.
    if (fromBehind || (npc.isCrashing && relZ < 0 && npc.speed > m_player.speed)) {
        npc.worldZ -= relZ + halfLen + 0.5; // caught up from behind: stay on the bumper at the player's speed
        npc.speed = qMin(npc.speed, qMax(0.0, m_player.speed));
        npc.isBraking = true;
    } else if (qAbs(oldX - m_player.x) >= halfWidth) {
        npc.x = oldX; // moved across into the player: stay in its own line and call the lane change off
        npc.targetX = oldX;
        npc.assignedLane = npc.laneFrom;
        npc.laneChangeTimer = 0;
        npc.lateralVelocity = 0.0;
    }
}

// Lane decisions: overtake when blocked and the next lane is clear (with a commit timer, so cars never flicker between
// lanes), and defend once per straight by moving into the lane of a car closing in from behind.
void GameEngine::updateRivalLane(int rivalIndex, NPCCar& npc, qreal minLeadDist, qreal dt) {
    npc.laneChangeTimer += dt;
    if (npc.laneChangeTimer <= 1.2) {
        return; // committed to the last move
    }

    // Defend: a faster car right behind, in my lane, and I am the aggressive type.
    if (!npc.defendedThisStraight && !npc.inCorner && npc.aggression > 0.5) {
        const qreal behind = npc.worldZ - m_player.worldZ; // positive: the player is behind me
        const qreal closing = m_player.speed - npc.speed;
        if (behind > 500.0 + 10.0 * closing && behind < 1100.0 && qAbs(m_player.x - npc.x) < 0.6 && closing > 0.0 && closing <= 25.0) {
            int lane = 0;
            for (int l = 1; l < 4; ++l) {
                if (qAbs(kLaneCoords[l] - m_player.x) < qAbs(kLaneCoords[lane] - m_player.x)) {
                    lane = l;
                }
            }
            if (lane != npc.assignedLane && qAbs(lane - npc.assignedLane) <= 1 && laneClear(rivalIndex, lane)) {
                npc.defendedThisStraight = true;
                npc.laneChangeTimer = 0;
                npc.laneFrom = npc.assignedLane;
                npc.assignedLane = lane;
                npc.targetX = kLaneCoords[lane];
                if (npc.aiState != RIVAL_RECOVER) {
                    npc.aiState = RIVAL_DEFEND;
                }
                return;
            }
        }
    }

    // A rival that has braked down to a slower car's speed pulls out early; it would otherwise queue behind it.
    if (minLeadDist < 320.0 || (npc.aiState == RIVAL_FOLLOW && minLeadDist < 700.0)) {
        npc.laneChangeTimer = 0;
        int curLane = qBound(0, npc.assignedLane, 3);
        int bestLane = curLane;
        for (int cand = 0; cand < 4; ++cand) {
            if (cand == curLane || qAbs(cand - curLane) > 1) {
                continue;
            }
            const bool clear = laneClear(rivalIndex, cand);
            if (clear) {
                bestLane = cand;
                break;
            }
        }
        if (bestLane != curLane && npc.aiState != RIVAL_RECOVER) {
            npc.aiState = RIVAL_OVERTAKE;
        }
        if (bestLane != curLane) {
            npc.laneFrom = curLane;
        }
        npc.assignedLane = bestLane;
        npc.targetX = kLaneCoords[bestLane];
    }
}

// Moves a rival along the road, checks the finish line and eases it sideways into its target lane.
void GameEngine::advanceRival(NPCCar& npc, qreal dt) {
    // Exact same road-speed formula as the player so relative speeds match 1:1!
    qreal absSpd = qAbs(npc.speed);
    qreal worldSpeed = (absSpd > 0.2)
                           ? ((absSpd / 3.6) * tuning::kWorldUnitsPerMps + tuning::kLowSpeedFlowBoost * qMin(1.0, absSpd / tuning::kLowSpeedBlendKmh)) * dt
                           : 0.0;
    npc.worldZ += worldSpeed;

    // Check if this AI racer crossed the Finish Line
    if (!npc.hasFinished && npc.worldZ >= m_player.finishLineZ && m_rules->endsAtFinishLine()) {
        npc.hasFinished = true;
        npc.finishTime = qMax(0.1, m_player.raceTime);
    }

    // Blinker & lateral lane-change interpolation
    npc.blinkerTimer += dt;
    npc.blinkerFlash = (fmod(npc.blinkerTimer, 0.28) < 0.14);
    if (qAbs(npc.x - npc.targetX) > 0.02) {
        const qreal oldX = npc.x;
        npc.x += (npc.targetX - npc.x) * 2.8 * dt;
        keepClearOfPlayer(npc, oldX);
        if (!npc.hazardLights) {
            npc.turnLeft = (npc.targetX < npc.x);
            npc.turnRight = (npc.targetX > npc.x);
        }
    } else {
        npc.x = npc.targetX;
        if (!npc.hazardLights) {
            npc.turnLeft = false;
            npc.turnRight = false;
        }
    }
}

// Marks the player as finished when the line is crossed and projects finish times for rivals still racing.
// Returns true on the tick the player finishes.
qreal GameEngine::playerDistanceZ() const {
    return m_playerLaps * static_cast<qreal>(m_track.trackLength()) + m_player.worldZ;
}

bool GameEngine::checkPlayerFinish() {
    const bool crossedLine = m_player.worldZ >= m_player.finishLineZ && m_rules->endsAtFinishLine();
    if (m_player.raceFinished || (!crossedLine && !m_forceFinish)) {
        return false;
    }
    m_player.raceFinished = true;
    m_player.finishTime = qMax(0.1, m_player.raceTime) + m_player.penaltySeconds; // penalties count against the finish time
    // Ended by the rules before the line (Elimination, player last): everyone still on track finished ahead of the player.
    const bool endedByRules = m_forceFinish && m_player.worldZ < m_player.finishLineZ && m_rules->rivalsFinishAhead();

    // Compute projected finish times for any AI racers still behind the finish line
    const qreal playerDistance = playerDistanceZ();
    for (int i = 0; i < m_traffic.size(); ++i) {
        NPCCar& npc = m_traffic[i];
        if (npc.isRemotePlayer) {
            continue; // another player's result comes from their own game, never a projection
        }
        if (!npc.hasFinished && !m_rules->endsAtFinishLine()) {
            // Clock race: whoever covered more road is ahead. The gap in road units becomes a gap in seconds.
            const qreal unitsPerSec = (qMax(165.0, npc.speed) / 3.6) * tuning::kWorldUnitsPerMps + tuning::kLowSpeedFlowBoost;
            npc.finishTime = m_player.finishTime + (playerDistance - npc.worldZ) / unitsPerSec + i * 0.0001;
            npc.hasFinished = true;
        } else if (!npc.hasFinished) {
            qreal remZ = qMax(40.0, m_player.finishLineZ - npc.worldZ);
            qreal estSpd = qMax(165.0, npc.speed);
            qreal unitsPerSec = (estSpd / 3.6) * tuning::kWorldUnitsPerMps + tuning::kLowSpeedFlowBoost;
            npc.finishTime = endedByRules ? (m_player.finishTime - 1.0 + i * 0.001) : (m_player.finishTime + (remZ / unitsPerSec) + (i * 0.18));
            npc.hasFinished = true;
        }
    }
    return true;
}

bool GameEngine::endRaceEarly() {
    if (!m_player.raceGo || m_player.raceFinished) {
        return false;
    }
    updateStandings(); // the order at this moment is the result
    m_player.raceFinished = true;
    m_player.raceEndedEarly = true;
    m_player.finishTime = m_player.raceTime + m_player.penaltySeconds;
    m_player.raceRewardClaimed = true; // an unfinished race pays nothing and is not recorded
    m_player.lastRaceCoinsEarned = 0;
    m_lastDailyBonus = 0;
    m_lastUnlocked.clear();
    discardRecording();
    m_player.lastAnnouncement = QStringLiteral("HOST LEFT, RACE ENDED");
    m_player.announcementTimer = 999.0;
    return true;
}

// Update live race positions (1st to 8th) for player and all AI racers.
void GameEngine::updateStandings() {
    if (m_player.raceEndedEarly) {
        return; // the other cars are gone: the result stays as it stood
    }
    QVector<RaceStandingEntry> standings = getRaceStandings();
    for (const RaceStandingEntry& e : standings) {
        if (e.isPlayer) {
            m_player.currentPosition = e.position;
        } else {
            for (int i = 0; i < m_traffic.size(); ++i) {
                if (m_traffic[i].racerName == e.name) {
                    m_traffic[i].currentPosition = e.position;
                }
            }
        }
    }
}

// Award career coins based on final finishing position and difficulty multiplier.
void GameEngine::awardRaceReward() {
    if (m_playbackMode || !m_rewardsEnabled) {
        return; // a replay or a qualifying lap pays nothing, saves nothing and unlocks nothing
    }
    if (m_player.raceRewardClaimed) {
        return;
    }
    m_player.raceRewardClaimed = true;
    CoinReward reward = computeCoinReward(
        m_player.currentPosition,
        static_cast<int>(m_difficulty),
        !m_remoteCars.isEmpty(),
        m_player.crashCount,
        m_rules->rewardMultiplier() * lapRewardMultiplier(lapCount()));
    m_player.lastRaceCoinsEarned = reward.total;
    m_player.lastRaceBaseCoins = reward.base;
    m_player.lastRaceCleanBonus = reward.cleanBonus;
    m_player.lastRaceCoinMult = reward.difficultyMult * reward.multiplayerMult * reward.modeMult;
    m_profile.recordRace(m_player.currentPosition, reward.total);

    // Daily challenge (one reward per day per player) and achievements (plan D15)
    RaceOutcome outcome;
    outcome.position = m_player.currentPosition;
    outcome.crashes = m_player.crashCount;
    outcome.mode = m_rules->mode();
    outcome.weather = m_weather;
    outcome.difficulty = static_cast<int>(m_difficulty);
    m_lastDailyBonus = 0;
    if (m_dailyActive && m_daily.met(outcome.position, outcome.crashes) && !dailyRewardClaimed(m_profile.username, m_daily.date)) {
        markDailyRewardClaimed(m_profile.username, m_daily.date);
        m_profile.addCoins(m_daily.rewardCoins);
        m_profile.save();
        m_lastDailyBonus = m_daily.rewardCoins;
        outcome.dailyMet = true;
    }
    if (m_rules->mode() == RaceMode::Championship && !m_series.complete()) {
        m_series.recordRound(getRaceStandings());
        m_series.save(championshipPath());
    }
    m_lastUnlocked = AchievementTracker(m_profile.username).record(outcome, m_profile.racesCompleted, m_profile.wins, m_profile.podiums);
    for (const AchievementDef& d : m_lastUnlocked) {
        const auto& defs = achievementDefs();
        for (int i = 0; i < defs.size(); ++i) {
            if (defs[i].id == d.id) {
                notify({EngineEvent::Achievement, i, 0, 0});
            }
        }
    }
    m_player.lastAnnouncement = QString("CHECKERED FLAG P%1/%2!  +%3 COINS EARNED (WALLET: %4 COINS)")
                                    .arg(m_player.currentPosition)
                                    .arg(m_player.totalRacers)
                                    .arg(reward.total)
                                    .arg(m_profile.coins);
    if (!m_lastUnlocked.isEmpty()) {
        m_player.lastAnnouncement += QString("  \u2022 ACHIEVEMENT: %1").arg(m_lastUnlocked.first().name.toUpper());
    }
    if (m_lastDailyBonus > 0) {
        m_player.lastAnnouncement += QString("  \u2022 DAILY +%1").arg(m_lastDailyBonus);
    }
    m_player.announcementTimer = 4.5;
    emit raceFinishedWithReward(m_player.currentPosition, reward.total);
    notify({EngineEvent::Finish, m_player.currentPosition, reward.total, 0});
}

// Banners for gaining a position and for finishing.
void GameEngine::announceRaceProgress(int prevPlayerPos) {
    if (!m_player.raceFinished && m_player.raceTime > 0.3 && m_player.currentPosition < prevPlayerPos) {
        int gained = prevPlayerPos - m_player.currentPosition;
        m_player.score += gained * 1000;
        notify({EngineEvent::Overtake, gained, m_player.currentPosition, 0});
        m_player.lastAnnouncement = (m_player.currentPosition == 1)
                                        ? QString("RACE LEADER! OVERTAKE FOR P1 / %1 (+%2 PTS)").arg(m_player.totalRacers).arg(gained * 1000)
                                        : QString("OVERTAKE! ADVANCED TO P%1 / %2 (+%3 PTS)").arg(m_player.currentPosition).arg(m_player.totalRacers).arg(gained * 1000);
        m_player.announcementTimer = 2.4;
    }

    if (m_player.raceFinished && m_player.announcementTimer < 100.0) {
        m_player.lastAnnouncement = QString("FINISH LINE! YOU FINISHED P%1 / %2 (%3s%4) — PRESS [R] TO RACE AGAIN")
                                        .arg(m_player.currentPosition)
                                        .arg(m_player.totalRacers)
                                        .arg(QString::number(m_player.finishTime, 'f', 2))
                                        .arg(m_player.penaltySeconds > 0 ? QString(", INCL. +%1 S PENALTY").arg(int(m_player.penaltySeconds)) : QString());
        m_player.announcementTimer = 999.0;
    }
}

void GameEngine::updateTraffic(qreal dt) {
    const bool raceStarted = m_player.raceGo && (m_player.isAccelerating || m_player.speed > 0.5 || m_player.raceTime > 0.0 || m_player.worldZ > 15.0);

    for (int i = 0; i < m_traffic.size(); ++i) {
        NPCCar& npc = m_traffic[i];

        if (npc.isRemotePlayer) {
            updateRemoteRival(npc);
            continue; // Movement controlled by network packets
        }
        npc.isOncoming = false; // Strictly one-sided race cars
        if (m_startStyle == StartStyle::Rolling && m_player.startActive && !npc.isCrashing) {
            npc.speed = kPaceKmh; // the pace lap
        }

        const qreal oldX = npc.x;
        const qreal oldZ = npc.worldZ;
        if (npc.isCrashing) {
            updateRivalCrash(npc, dt);
        } else if (raceStarted) {
            qreal minLeadDist = 0, leadSpeed = 0;
            findLeadCar(i, minLeadDist, leadSpeed);
            updateRivalSpeed(npc, minLeadDist, leadSpeed, dt);
            updateRivalLane(i, npc, minLeadDist, dt);
        }
        advanceRival(npc, dt);
        holdOffPlayer(npc, oldX, oldZ);
    }

    recordLaps(); // before the finish check, so the last lap is timed
    const bool justFinishedNow = checkPlayerFinish();
    const int prevPlayerPos = m_player.currentPosition;
    updateStandings();
    m_rules->onTick(*this, dt);
    if (justFinishedNow) {
        awardRaceReward();
    }
    announceRaceProgress(prevPlayerPos);
    updateGhost();
}

// Contact response for two cars travelling the same way (plan D3). The shortest overlap decides the axis:
//  - along the road (one car runs into the back of the other): push the cars apart along z and exchange speed with an
//    impulse that depends on the closing speed, the masses and a small restitution;
//  - across the lanes (a sideswipe): push them apart sideways, split by mass, and scrub a little speed from both.
// Overlap is compared as a fraction of the contact size, so the long road axis and the narrow lane axis are comparable.
void GameEngine::applyContactResponse(NPCCar& npc, qreal relZ, qreal lateralOffset, qreal halfLen, qreal halfWidth, qreal mass) {
    const qreal mp = 1.0; // the player's car
    const qreal total = mp + mass;
    const int trackLen = m_track.trackLength();
    const qreal penZ = (halfLen - qAbs(relZ)) / halfLen;
    const qreal penX = (halfWidth - qAbs(lateralOffset)) / halfWidth;
    const qreal oldSpeed = m_player.speed;

    if (penZ <= penX) {
        const bool playerBehind = relZ > 0; // the rival is ahead of the player
        const qreal gap = (halfLen - qAbs(relZ)) + 4.0;
        const qreal shove = playerBehind ? gap : -gap;
        npc.worldZ = lapRace() ? npc.worldZ + shove : fmod(npc.worldZ + shove + trackLen, static_cast<qreal>(trackLen));
        const qreal vp = m_player.speed, vn = npc.speed;
        const qreal d = vp - vn; // positive when the player is the faster car
        const bool closing = playerBehind ? d > 0 : d < 0;
        if (closing) {
            const qreal e = 0.25; // restitution: the cars part, they do not bounce
            m_player.speed = qMax(qMin(oldSpeed, 30.0), (mp * vp + mass * vn - mass * e * d) / total);
            npc.speed = qMax(0.0, (mp * vp + mass * vn + mp * e * d) / total);
        }
    } else {
        const qreal push = (halfWidth - qAbs(lateralOffset)) + 0.01;
        const qreal side = lateralOffset >= 0 ? 1.0 : -1.0; // the player is on this side of the rival
        m_player.x += side * push * mass / total;
        npc.x -= side * push * mp / total;
        npc.targetX = npc.x;
        m_player.speed = qMax(qMin(oldSpeed, 25.0), m_player.speed * (1.0 - 0.16 / total * 2.0));
        npc.speed *= 1.0 - 0.16 / total * 2.0 * mp / mass;
    }
}

void GameEngine::checkCollisionsAndNearMisses(qreal dt) {
    if (m_player.collisionCooldown > 0) {
        m_player.collisionCooldown -= dt;
    }
    if (m_player.damageFlashTimer > 0) {
        m_player.damageFlashTimer -= dt;
    }

    int totalTrackLen = m_track.trackLength();

    for (int i = 0; i < m_traffic.size(); ++i) {
        NPCCar& npc = m_traffic[i];

        qreal relZ = npc.worldZ - m_player.worldZ;
        if (relZ < -totalTrackLen / 2) {
            relZ += totalTrackLen;
        }
        if (relZ > totalTrackLen / 2) {
            relZ -= totalTrackLen;
        }

        qreal lateralDist = qAbs(m_player.x - npc.x);
        qreal lateralOffset = m_player.x - npc.x; // Positive: player is to right of NPC

        // World-space contact: the two car footprints (length along the road, width across the lanes) overlap.
        // This depends only on positions, never on the camera, pixel size or screen resolution.
        const bool isTruck = (npc.type == VEHICLE_TRUCK_SEMI);
        const qreal halfLen = 0.5 * (tuning::kCarLengthUnits + (isTruck ? tuning::kTruckLengthUnits : tuning::kCarLengthUnits));
        const qreal halfWidth = tuning::kCarHalfWidthLane + (isTruck ? tuning::kTruckHalfWidthLane : tuning::kCarHalfWidthLane);
        const bool carsTouchingOnScreen = qAbs(relZ) < halfLen && lateralDist < halfWidth;
        const qreal hitLateralWidth = halfWidth; // a near miss is "close, but outside the contact width"

        // In the air the car passes over traffic: a landing on top of a car is an ordinary hit, a flight over it is not.
        const bool flyingOver = m_player.airborne && m_player.airHeight > (isTruck ? 220.0 : 90.0);
        if (m_player.collisionCooldown <= 0 && carsTouchingOnScreen && !flyingOver) {
            qreal deltaV = npc.isOncoming ? (m_player.speed + npc.speed) : qAbs(m_player.speed - npc.speed);
            qreal mass = (npc.type == VEHICLE_TRUCK_SEMI) ? 2.8 : ((npc.type == VEHICLE_COMPACT_BLUE) ? 0.75 : 1.0);
            int damageTaken = 0;

            if (npc.isOncoming) {
                // 1. Violent Head-On Crash (Delta V > 200 km/h)
                // kick the wreck clear so both cars stay visible
                npc.worldZ = lapRace() ? npc.worldZ + 45.0 : fmod(npc.worldZ + 45.0, (qreal)totalTrackLen);
                damageTaken = 48 + (m_rng.generate() % 14);
                m_player.speed = qMin(30.0, m_player.speed * 0.20);
                m_player.impactCameraShake = feel().headOnShake;
                m_player.pitchG = -0.85;
                m_player.rollG = (lateralOffset >= 0 ? 0.95 : -0.95);
                m_player.steerAngle += (lateralOffset >= 0 ? 0.45 : -0.45);
                m_player.heading += (lateralOffset >= 0 ? 0.45 : -0.45) * tuning::steerBySpeed(m_player.speed, tuning::kYawSlowRad, tuning::kYawFastRad); // the hit knocks the nose round
                m_player.lateralRecoil = (lateralOffset >= 0 ? 0.35 : -0.35);

                // NPC knocked backwards and deflected towards shoulder
                npc.isCrashing = true;
                npc.speed = qMax(npc.speed, m_player.speed + 28.0);
                npc.crashRecoveryTimer = 3.2;
                npc.lateralVelocity = (lateralOffset >= 0 ? -2.6 : 2.6);
                npc.skidAngle = (lateralOffset >= 0 ? -0.55 : 0.55);
                npc.speed *= 0.35;

                spawnCrashSparks((m_player.worldZ + npc.worldZ) / 2.0, (m_player.x + npc.x) / 2.0, 48, true, 1.2);
            } else if (deltaV > 110) {
                // 2. High-Speed Rear-End Collision
                damageTaken = 28 + (m_rng.generate() % 10);
                applyContactResponse(npc, relZ, lateralOffset, halfLen, halfWidth, mass); // separate and exchange momentum
                m_player.impactCameraShake = feel().rearEndShake;
                m_player.pitchG = -0.65;
                m_player.rollG = (lateralOffset >= 0 ? 0.60 : -0.60);
                m_player.steerAngle += (lateralOffset >= 0 ? 0.35 : -0.35);
                m_player.heading += (lateralOffset >= 0 ? 0.35 : -0.35) * tuning::steerBySpeed(m_player.speed, tuning::kYawSlowRad, tuning::kYawFastRad); // the hit knocks the nose round
                m_player.lateralRecoil = (lateralOffset >= 0 ? 0.25 : -0.25) / mass;

                // NPC shoved by impact momentum (speeds were set by the contact response above)
                npc.isCrashing = true;
                npc.crashRecoveryTimer = 2.6;
                npc.lateralVelocity = (lateralOffset >= 0 ? -1.8 : 1.8) / mass;
                npc.skidAngle = (lateralOffset >= 0 ? -0.35 : 0.35);

                spawnCrashSparks((m_player.worldZ + npc.worldZ) / 2.0, (m_player.x + npc.x) / 2.0, 36, false, 1.0);
            } else {
                // 3. Glancing Sideswipe Scrape
                damageTaken = 9 + (m_rng.generate() % 6);
                applyContactResponse(npc, relZ, lateralOffset, halfLen, halfWidth, mass);
                m_player.impactCameraShake = feel().sideswipeShake;
                m_player.rollG = (lateralOffset >= 0 ? 0.35 : -0.35);
                m_player.steerAngle += (lateralOffset >= 0 ? 0.22 : -0.22);
                m_player.heading += (lateralOffset >= 0 ? 0.22 : -0.22) * tuning::steerBySpeed(m_player.speed, tuning::kYawSlowRad, tuning::kYawFastRad); // the hit knocks the nose round
                m_player.lateralRecoil = (lateralOffset >= 0 ? 0.18 : -0.18);

                // NPC fishtails from lateral glance
                npc.isCrashing = true;
                npc.crashRecoveryTimer = 1.8;
                npc.lateralVelocity = (lateralOffset >= 0 ? -1.2 : 1.2);
                npc.skidAngle = (lateralOffset >= 0 ? -0.22 : 0.22);

                spawnCrashSparks((m_player.worldZ + npc.worldZ) / 2.0, (m_player.x + npc.x) / 2.0, 24, false, 0.7);
            }

            // Difficulty damage scaling
            qreal damageScale = ((m_difficulty == DIFFICULTY_EASY) ? 0.45 : ((m_difficulty == DIFFICULTY_PRO) ? 1.6 : 1.0)) / qMax(0.5, m_player.armorMultiplier);
            damageTaken = qMax(3, qRound(damageTaken * damageScale));

            m_player.health = qMax(0, m_player.health - damageTaken);
            addCollisionDamage(damageTaken / 100.0, relZ, lateralOffset);
            // Blame: driving into the back of a slower car is the player's fault. First a warning, then a penalty.
            if (penaltiesEnabled() && relZ > 0 && qAbs(lateralOffset) < 0.12 && !npc.isOncoming && deltaV > tuning::kBlameMinClosingKmh && !m_player.raceFinished) {
                if (++m_player.blameWarnings >= 2) {
                    m_player.blameWarnings = 0;
                    addPenalty(1, QStringLiteral("AT-FAULT COLLISION: +%1 S PENALTY").arg(int(tuning::kPenaltySeconds)));
                } else {
                    notify({EngineEvent::Warning, 1, 1, 0});
                    m_player.lastAnnouncement = QStringLiteral("AT-FAULT COLLISION WARNING");
                    m_player.announcementTimer = 2.0;
                }
            }
            m_player.crashCount++;
            m_player.collisionCooldown = 0.8;
            m_player.crashTimer = 3.0;
            m_player.damageFlashTimer = feel().damageFlashSeconds;
            m_player.nearMissCombo = 1;
            m_player.score = qMax(0, m_player.score - 300);

            if (m_player.health <= 0) {
                m_player.isWrecked = true;
                m_player.speed = 0;
                m_player.lastAnnouncement = "TOTAL WRECK! PRESS [R] TO TOW & REPAIR";
                m_player.announcementTimer = 999.0;
            } else {
                m_player.lastAnnouncement = QString("CRASH IMPACT! -%1% HEALTH (%2 HITS)").arg(damageTaken).arg(m_player.crashCount);
                m_player.announcementTimer = 2.2;
            }
            emit collisionOccurred();
            notify({EngineEvent::Collision, 0, 0, qBound(0.0, deltaV / 200.0, 1.0)});
        }

        // Near Miss Check
        if (!npc.nearMissAwarded && relZ < 680 && relZ > 380 && lateralDist < 0.36 && lateralDist >= hitLateralWidth && m_player.speed > 75) {
            npc.nearMissAwarded = true;
            int basePoints = npc.isOncoming ? 450 : 180;
            qreal scoreScale = (m_difficulty == DIFFICULTY_EASY) ? 1.0 : ((m_difficulty == DIFFICULTY_PRO) ? 2.5 : 1.5);
            int points = qRound(basePoints * m_player.nearMissCombo * scoreScale);
            m_player.score += points;
            m_player.nearMissCombo = qMin(8, m_player.nearMissCombo + 1);
            m_player.comboTimer = 3.8;

            if (npc.isOncoming) {
                m_player.lastAnnouncement = QString("ONCOMING CLOSE CALL! +%1 PTS (x%2)").arg(points).arg(m_player.nearMissCombo);
            } else {
                m_player.lastAnnouncement = QString("NEAR MISS! +%1 PTS (x%2)").arg(points).arg(m_player.nearMissCombo);
            }
            m_player.announcementTimer = 1.8;
            emit nearMissOccurred(points, m_player.nearMissCombo);
            notify({EngineEvent::NearMiss, points, m_player.nearMissCombo, 0});
        }
    }
}

namespace {
// FNV-1a over raw bytes. Doubles are hashed by bit pattern, so any floating-point difference shows up.
class StateHasher {
public:
    template <typename T>
    void add(T value) {
        const unsigned char* bytes = reinterpret_cast<const unsigned char*>(&value);
        for (size_t i = 0; i < sizeof(T); ++i) {
            m_hash ^= bytes[i];
            m_hash *= 1099511628211ull;
        }
    }
    quint64 value() const { return m_hash; }

private:
    quint64 m_hash = 14695981039346656037ull;
};
} // namespace

quint64 GameEngine::stateHash() const {
    StateHasher h;
    const PlayerCar& p = m_player;
    for (qreal v : {p.worldZ, p.x, p.speed, p.steerAngle, p.steerTarget, p.steerKey, p.heading, p.rpm, p.boostBar, p.pitchG, p.rollG, p.roadBanking,
                    p.vibration, p.verticalOffset, p.verticalVelocity, p.airHeight, p.airVy, p.airTime, p.landingShake, p.comboTimer, p.distanceTraveled, p.raceTime, p.finishTime}) {
        h.add(v);
    }
    for (qreal d : p.damage) {
        h.add(d);
    }
    h.add(p.penaltySeconds);
    h.add(p.slipAngle);
    h.add(p.driftScore);
    h.add(p.slipstreamStrength);
    for (int v : {p.driftChain, p.gear, p.health, p.crashCount, p.score, p.nearMissCombo, p.currentPosition, int(p.raceFinished), int(p.isWrecked),
                  int(m_startStyle)}) {
        h.add(v);
    }
    h.add(m_qualifyingLap);
    if (p.nitroEverUsed) { // nitro state counts only once it has been used, so races without it hash as they always did
        h.add(p.nitroBar);
        for (int v : {int(p.nitroActive), int(p.nitroLocked), int(p.nitroOverCap)}) {
            h.add(v);
        }
    }
    if (m_tyresFuel) { // the tyre and fuel model (plan D8): absent from every other mode, so their hashes do not change
        for (qreal v : {p.tyreWear, p.fuel, p.pitStopTimer, p.pitSpeedTimer, p.pitFuelPending}) {
            h.add(v);
        }
        for (int v : {p.tyreCompound, p.pitCompoundPending, int(p.inPitLane), int(p.pitSpeedPenalised), int(p.pitServed)}) {
            h.add(v);
        }
    }
    // The first four cars are always hashed, as they were when the game had four. Later cars are hashed only once they
    // carry an upgrade, so a stock race hashes exactly as before (tst_tyres_fuel pins it) and upgrades still count.
    for (int car = 0; car < kCarCount; ++car) {
        const CarUpgrades& u = m_upgrades[car];
        bool any = car < 4;
        for (int lv : u.levels) {
            any = any || lv != 0;
        }
        if (!any) {
            continue;
        }
        if (car >= 4) {
            h.add(car);
        }
        for (int lv : u.levels) {
            h.add(lv);
        }
    }
    for (const NPCCar& n : m_traffic) {
        h.add(n.id);
        for (qreal v : {n.worldZ, n.x, n.targetX, n.speed, n.finishTime}) {
            h.add(v);
        }
        for (int v : {n.assignedLane, n.currentPosition, int(n.hasFinished), int(n.isCrashing)}) {
            h.add(v);
        }
    }
    // The next value the simulation generator will produce: proves both runs consumed the same randomness.
    QRandomGenerator rngCopy = m_rng;
    h.add(rngCopy.generate());
    return h.value();
}
