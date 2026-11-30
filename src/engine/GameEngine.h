#ifndef GAMEENGINE_H
#define GAMEENGINE_H

#include "Track.h"
#include "InputFrame.h"
#include "EngineEvents.h"
#include "RivalAI.h"
#include <functional>
#include "GameData.h"
#include "PlayerProfile.h"
#include "RaceRules.h"
#include "RaceSetup.h"
#include "Championship.h"
#include "Replay.h"
#include "Achievements.h"
#include <QMap>
#include <QObject>
#include <QRandomGenerator>
#include <QVector>
#include <QString>

struct CrashSpark {
    qreal worldZ = 0;
    qreal x = 0;
    qreal y = 0; // World elevation height above road
    qreal vx = 0;
    qreal vy = 0;
    qreal vz = 0;
    qreal life = 1.0;
    qreal maxLife = 1.0;
    int type = 0; // 0: golden spark, 1: glass fragment, 2: smoke puff
    qreal size = 4.0;
};

struct NPCCar {
    qreal nitroBar = 0.5;   // rivals' nitro (data/feel.json, per difficulty): 0..1
    qreal nitroBurst = 0.0; // seconds of burn left in the current burst
    int id = 0;
    VehicleType type = VEHICLE_SEDAN_SILVER;
    qreal worldZ = 0;
    qreal x = 0;       // -1.0 to 1.0 (lanes)
    qreal targetX = 0; // For lane changes
    qreal speed = 100; // km/h
    qreal maxSpeed = 130;
    int laneFrom = 0; // lane the current lane change started from (so an unsafe change can be aborted)
    int assignedLane = 0; // 0: Far Left (Oncoming), 1: Mid Left, 2: Mid Right, 3: Far Right
    bool isOncoming = false;
    bool isSideLanePacer = false;
    bool isBraking = false;
    bool turnLeft = false;
    bool turnRight = false;
    bool blinkerFlash = false;
    qreal blinkerTimer = 0;
    qreal laneChangeTimer = 0;
    bool passedByPlayer = false;
    bool nearMissAwarded = false;

    // Realistic Post-Crash Reaction & Dynamics
    bool isCrashing = false;
    qreal crashRecoveryTimer = 0;
    qreal lateralVelocity = 0; // Knockback sideways speed across lanes
    qreal skidAngle = 0;       // Fishtailing rotation angle in radians
    bool hazardLights = false; // Emergency 4-way flashers
    qreal signalWarnTimer = 0; // Pre-lane-change signal warning duration
    bool isOvertaking = false;
    QString racerName;
    int currentPosition = 1;
    bool hasFinished = false;
    qreal finishTime = 0.0;
    qreal accelRate = 48.0;
    qreal behindLeader = 0.0; // km/h its roster speed is below the fastest driver's (spreads the field)
    bool isRemotePlayer = false;
    bool isGhost = false; // a replayed car: drawn translucent, no collision, not in the standings (plan D7)

    // Rival driving state (plan D1/D2)
    int aiState = 0;   // RivalState
    qreal aiTimer = 0; // time left in a timed state (Recover)
    bool defendedThisStraight = false;
    qreal consistency = 0.85;   // 0..1: low means more mistakes
    qreal aggression = 0.5;     // 0..1: willingness to defend and to dive for gaps
    qreal rubberFactor = 1.0;   // current top-speed scale from rubber-banding (read by the developer overlay)
    qreal cornerTarget = 999.0; // km/h the driver is aiming for through the next bend
    bool inCorner = false;
};

enum InfotainmentMode {
    INFO_MODE_WEB = 0,
    INFO_MODE_MUSIC = 1,
    INFO_MODE_RADAR = 2,
    INFO_MODE_CAR = 3
};

struct InfotainmentState {
    InfotainmentMode mode = INFO_MODE_WEB;

    // Music Player State
    int currentTrack = 0;
    bool isPlaying = true;
    qreal trackElapsed = 48.0;
    qreal trackDuration = 210.0;
    qreal volume = 0.85;
    qreal visualizer[16] = {0};

    // Web Browser State
    int currentWebPage = 0; // 0: Chatter Feed, 1: News/Leaderboard, 2: Doppler Radar, 3: Specs
    QString currentUrl = "https://speedr-highway.io/live";
    qreal webScrollY = 0;
    qreal webAnimTimer = 0;
};

struct PlayerCar {
    qreal worldZ = 0;
    qreal x = 0;          // Road position: -1.0 to 1.0 (lanes)
    qreal speed = 0;      // km/h (0 to 200)
    qreal maxSpeed = 200; // km/h (competitive cap)
    qreal accelRate = 58; // Base acceleration
    qreal brakeRate = 95; // Braking deceleration
    qreal steerAngle = 0; // -1.0 (left) to 1.0 (right)
    qreal steerTarget = 0;
    qreal heading = 0; // rad, + = the nose points right of the road direction (plan K8)
    qreal steerKey = 0; // keyboard steering, ramped from 0 to +-1 so taps give fine control

    int gear = 1;    // 1 to 6, 0 for Neutral, -1 for Reverse
    qreal rpm = 900; // 800 to 8000
    qreal targetRpm = 900;
    qreal boostBar = 0.0; // 0.0 to 1.0 (turbo boost)
    // Nitro (Alt): a separate bar from the turbo gauge above. Fills over time, burns while held with the throttle down.
    qreal nitroBar = 0.3;        // 0..1 (start value from data/feel.json)
    bool nitroActive = false;    // burning this tick
    bool nitroLocked = false;    // ran dry: unavailable until the bar refills to nitro.relockBar
    bool nitroOverCap = false;   // above the normal top speed because of nitro, bleeding back down
    bool nitroEverUsed = false;  // part of the state hash only once the player has used it (so unused races hash as before)

    // Cockpit dynamic suspension & track momentum
    qreal pitchG = 0;      // Acceleration squat / braking dive / hill crest pitch
    qreal rollG = 0;       // Lateral sway into turns
    qreal roadBanking = 0; // Dynamic track banking on curves
    qreal vibration = 0;   // Road and engine vibration
    qreal suspensionRebound = 0;
    qreal verticalOffset = 0;   // Subtle upward/downward car body & suspension bump motion (px)
    // Airborne (plan: hill physics). Height is relative to the road surface, in world units.
    bool airborne = false;
    qreal airHeight = 0;      // above the road
    qreal airVy = 0;          // vertical speed relative to the road (up is positive)
    qreal airTime = 0;        // seconds since take-off
    qreal prevRoadVy = 0;     // how fast the road surface rose under the car on the previous step
    bool roadVyKnown = false; // false until the first step after a reset
    qreal landingShake = 0;   // 0..1, decays after a hard landing
    qreal lastLandVy = 0;
    qreal verticalVelocity = 0; // Vertical spring-damper velocity
    qreal prevRoadSlope = 0;    // Previous segment slope for hill-crest impulse detection

    // Sideways POV glance
    bool lookingLeft = false;
    bool lookingRight = false;
    qreal povPan = 0; // -1.0 (left window glance), 0.0 (forward), +1.0 (right window glance)

    // Dynamic front windshield glass states
    qreal wiperAngle = 0; // 0 to 75 deg
    bool wipersActive = true;
    qreal wiperDirection = 1.0;
    qreal glassReflectionOffset = 0;
    qreal sunGlareX = 0;

    bool isBraking = false;
    bool isAccelerating = false;
    bool isHandbraking = false;
    bool isOffroad = false;
    bool hornActive = false;
    bool lookingBack = false;
    bool thirdPersonView = false;

    // Realistic Car Health & Crash Counter
    // Per-part damage, 0 (new) to 1 (destroyed). Collisions add to these; fieldRepair() removes it (plan D10).
    enum Part { PartFront = 0,
                PartRear,
                PartLeft,
                PartRight,
                PartEngine,
                PartSteering,
                PartCount };
    qreal damage[PartCount] = {0, 0, 0, 0, 0, 0};
    int health = 100;            // 0 to 100%
    int crashCount = 0;          // Total collisions
    bool isWrecked = false;      // Health == 0 (engine totaled, must press R)
    qreal collisionCooldown = 0; // Debounce cooldown between crash impacts
    qreal damageFlashTimer = 0;  // Red damage vignette on impact

    // Stats & Scoring (Traffic Rider inspired)
    int score = 0;
    int nearMissCombo = 1;
    qreal comboTimer = 0;
    qreal distanceTraveled = 0; // km
    int currentSector = 1;
    int lastSectorAnnounced = 1;
    QString lastAnnouncement;
    qreal announcementTimer = 0;
    qreal crashTimer = 0;
    qreal impactCameraShake = 0; // High-frequency crash camera jolt
    qreal lateralRecoil = 0;     // Lateral displacement recoil from collision
    qreal raceTime = 0.0;
    qreal finishTime = 0.0;
    bool raceFinished = false;
    int currentPosition = 8;
    int totalRacers = 8;
    qreal finishLineZ = 48000.0;

    // Merged Contributor Features: 4 Selectable Supercars, 5 Engines, Coin Economy, ADAS, AR Guides & 3D Z-Buffer Mode
    int selectedCar = 0;    // 0: APEX GT-R, 1: VORTEX V12, 2: DRIFT SPEC-R, 3: TITAN ENFORCER
    int selectedEngine = 0; // 0: STREET I4, 1: TWIN-TURBO V6, 2: SUPERCHARGED V8, 3: HYBRID V10, 4: QUAD-TURBO W16
    QString carModelName = "APEX GT-R";
    QString engineModelName = "STREET I4 TURBO";
    int horsepower = 280;
    qreal lowSpeedTorqueBonus = 0.0;
    qreal highSpeedBoostBonus = 0.0;
    qreal armorMultiplier = 1.0; // Damage resistance scaling per car + engine
    qreal gripMultiplier = 1.0;  // Cornering & steering response scaling per car + engine

    // Race Coin Reward Telemetry (populated at Finish Line)
    int lastRaceCoinsEarned = 0;
    int lastRaceBaseCoins = 0;
    int lastRaceCleanBonus = 0;
    qreal lastRaceCoinMult = 1.0;
    bool raceRewardClaimed = false;
    bool raceEndedEarly = false;  // the race was cut off (the LAN host left): the result is frozen as it stood
    QString watchingName;         // a spectator's view: the driver it rides with (empty: this is our own car)
    bool adasEnabled = false;     // OFF by default so car drives straight unless ADAS ([2]/[G]) is enabled
    bool arGuidesEnabled = true;  // Toggleable 3D AR Bumper Trajectory Rails & Passing Brackets ([F])
    bool zBuffer3DMode = true;    // Toggleable Full-Depth 3D Z-Buffer & Polygon Shading Pipeline ([Z]/[L])
    qreal slipstreamStrength = 0; // 0..1 ramped draft strength (HUD gauge, acceleration bonus)
    qreal slipAngle = 0;          // rad, signed: how far the car is sliding sideways (plan D5)
    qreal driftScore = 0;         // points in the current, not yet banked, drift
    int driftChain = 0;           // consecutive drifts linked within the chain window
    qreal driftIdleTimer = 0;     // time since the car last counted as drifting
    bool isDrifting = false;
    // Race start (plan G6): five lights, then a random hold, then lights out. Cars cannot move until then.
    bool startActive = false;
    int startLights = 0;
    qreal startTimer = 0;
    qreal startHold = 0;
    bool jumpedStart = false;
    bool raceGo = true; // false while the lights are on
    // Penalties (plan D11). Off on the easiest difficulty (Rookie).
    qreal penaltySeconds = 0; // added to the finish time
    int trackLimitWarnings = 0;
    int blameWarnings = 0;
    qreal offTrackTimer = 0;
    bool warnedThisExcursion = false;
    bool slipstreamActive = false;       // Active aerodynamic drafting lock behind lead car
    int pixelSize = 1;                   // Variable Retro Software Pixelation: 1px, 2px, 3px, 4px, 6px ([J] / [5]-[9])
    bool crtScanlines = false;           // Retro CRT Phosphor Scanline Toggle ([K])
    qreal roadSlopeDeg = 0.0;            // Live uneven road vertical pitch/slope in degrees
    qreal roadBankDeg = 0.0;             // Live 3D road camber/banking angle in degrees
    bool crestWarning = false;           // True when approaching a steep hill crest
    qreal adasRadarDistM = 99.0;         // forward radar distance in metres
    qreal adasBestLaneX = 0.25;          // Clearest passing lane center (-0.75, -0.25, +0.25, +0.75)
    bool adasInterventionActive = false; // True when ADAS obstacle-avoidance steer/brake assist is active

    // Endurance tyres, fuel and pit stops (plan D8). Only written and read while the engine's tyre model is on.
    int tyreCompound = 1;          // 0 soft, 1 medium, 2 hard (data/tyres.json)
    qreal tyreWear = 0.0;          // 0 new .. 1 worn
    qreal tyreGrip = 1.0;          // grip multiplier from the compound and wear, used by steering and braking
    qreal fuel = 100.0;            // litres
    bool inPitLane = false;
    bool pitSpeedPenalised = false; // the speeding penalty for this visit has been given (or was not due)
    bool pitServed = false;         // this visit's stop has started; one stop per visit
    bool fuelEmptyAnnounced = false;
    bool tyresWornAnnounced = false;
    qreal pitSpeedTimer = 0.0;     // seconds over the pit lane limit in a row
    qreal pitStopTimer = 0.0;      // seconds left in a stop (the car is held still)
    qreal pitStopZ = 0.0;          // where the car stands during the stop
    qreal pitFuelPending = 0.0;    // fuel being added by the stop in progress
    int pitCompoundPending = 1;    // compound being fitted by the stop in progress
};

struct RaceStandingEntry {
    int position = 1;
    QString name;
    bool isPlayer = false;
    bool hasFinished = false;
    qreal finishTime = 0.0;
    qreal progressZ = 0.0;
    qreal speed = 0.0;
};

enum GameDifficulty {
    DIFFICULTY_EASY = 0,
    DIFFICULTY_NORMAL = 1,
    DIFFICULTY_PRO = 2
};

class GameEngine : public QObject {
    Q_OBJECT
public:
    explicit GameEngine(QObject* parent = nullptr);
    ~GameEngine() override;

    // Recording (plan D7). Call right after the race has been set up (and beginStartSequence() when the race has the
    // lights). The recording ends by itself when the player finishes.
    void beginRecording(bool withStartSequence);
    void cancelRecording() { m_recording = false; }
    bool isRecording() const { return m_recording; }
    const Replay& lastReplay() const { return m_replay; }
    ReplaySetup currentSetup(bool withStartSequence = true) const; // the setup a race started now would record (seed not set)

    // Ghost (plan D7): the best run replayed beside you. It is drawn but never touches the race.
    void setGhost(const QVector<GhostSample>& samples) { m_ghost = samples; m_ghostCar = NPCCar(); updateGhost(); }
    void clearGhost() { m_ghost.clear(); }
    bool hasGhost() const { return !m_ghost.isEmpty(); }
    const NPCCar& ghostCar() const { return m_ghostCar; }

    // Daily challenge and achievements (plan D15)
    void setDaily(const DailyChallenge& c) { m_daily = c; m_dailyActive = true; }
    void clearDaily() { m_dailyActive = false; }
    bool dailyActive() const { return m_dailyActive; }
    const DailyChallenge& daily() const { return m_daily; }
    int lastDailyBonus() const { return m_lastDailyBonus; }                         // coins the finished race earned from the daily
    const QVector<AchievementDef>& lastUnlocked() const { return m_lastUnlocked; } // what the finished race unlocked

    // Race modes (plan D6)
    RaceMode raceMode() const { return m_rules->mode(); }
    const RaceRules& rules() const { return *m_rules; }
    void setRaceMode(RaceMode mode); // rebuilds the grid for the mode
    int rivalCount() const;
    // True when the tyre and fuel model is running (Endurance only; plan D8). Every other mode leaves it off.
    bool tyresFuelEnabled() const { return m_tyresFuel; }
    void removeRivals();             // Time Trial: an empty road
    void eliminateLastRival();       // Elimination: the worst-placed rival is out
    qreal playerDistanceZ() const; // road covered including wrapped laps (clock-ended races rank by it)
    void requestFinish() { m_forceFinish = true; } // the rules end the race for the player on the next step
    // Stops a running race where it is, keeping the current position. Nothing is paid or recorded. False when no race
    // is running (still on the grid, or already finished).
    bool endRaceEarly();

    // Championship (plan D6): the saved season for the signed-in player. A round is scored when a championship race ends.
    const ChampionshipSeries& championship() const { return m_series; }
    void resetChampionship();

    // Race setup (plan D12, D9). The start style and qualifying lap decide the grid, so set them before the race starts.
    // A qualifying lap of 0 means the player has not run one: the player starts mid-grid.
    void applyRaceSetup(const RaceSetup& s);
    RaceSetup raceSetup() const;
    StartStyle startStyle() const { return m_startStyle; }
    void setStartStyle(StartStyle style) { m_startStyle = style; }
    qreal qualifyingLap() const { return m_qualifyingLap; }
    // The simulated qualifying laps of the first `rivals` grid drivers for this seed, in roster order (plan D12). The pole
    // time is the smallest.
    QVector<qreal> qualifyingField(int rivals) const { return qualifyingFieldFor(rivals); }
    // True while a replay is being played back: nothing is paid, saved or unlocked, because the race was already run.
    bool playbackMode() const { return m_playbackMode; }
    void setPlaybackMode(bool on) { m_playbackMode = on; }
    // Off during a qualifying lap: the lap is practice for the grid, so it pays no coins.
    void setRewardsEnabled(bool on) { m_rewardsEnabled = on; }
    void setQualifyingLap(qreal seconds) { m_qualifyingLap = seconds > 0.0 ? seconds : 0.0; }

    // Laps (docs/laps-plan.md). laps() is the player's choice; lapCount() is what this race really runs, fixed at the
    // reset that built it (1 for the clock-ended modes and the daily challenge). One lap is the single run to the difficulty's finish line. Two or more
    // are full trips round the circuit, and the positions of all cars then count up instead of wrapping at the line.
    int laps() const { return m_laps; }
    void setLaps(int laps); // clamped to 1..kMaxLaps; a change rebuilds the grid
    int lapCount() const { return m_raceLaps; }
    int nextRaceLaps() const { return (m_rules->supportsLaps() && !m_dailyActive) ? m_laps : 1; } // what a reset now would build
    bool lapRace() const { return lapCount() > 1; }
    int currentLap() const { return qMin(int(m_lapTimes.size()) + 1, lapCount()); }
    const QVector<qreal>& lapTimes() const { return m_lapTimes; } // completed laps of a lap race, without penalties
    qreal currentLapTime() const { return qMax(0.0, m_player.raceTime - m_lapStart); }
    qreal bestLapTime() const; // 0 until a lap is complete

    // Car upgrades (plan D13): levels per car and part. Applied to the selected car in applyCarAndEngineSpecs().
    const CarUpgrades& carUpgrades(int car) const { return m_upgrades[qBound(0, car, kCarCount - 1)]; }
    void setCarUpgrades(int car, const CarUpgrades& u);
    // Puts the signed-in account's bought upgrade levels into the engine (call after sign-in and after a purchase).
    void syncGarageFromProfile();
    bool hasUpgrades(int car) const;
    bool hasAnyUpgrades() const;
    QVector<qreal> qualifyingFieldFor(int count) const;

    void setTrackTheme(TrackTheme theme);
    void setTimeOfDay(TimeOfDay tod) { m_timeOfDay = tod; }
    TimeOfDay getTimeOfDay() const { return m_timeOfDay; }
    void cycleTimeOfDay() {
        m_timeOfDay = static_cast<TimeOfDay>((m_timeOfDay + 1) % 3);
    }

    void setDifficulty(GameDifficulty diff);
    GameDifficulty getDifficulty() const { return m_difficulty; }

    void update(qreal dt); // 60 FPS update step

    // Inputs
    // Plain-callback event hook. Called synchronously from update(); keep the handler short.
    void setEventListener(std::function<void(const EngineEvent&)> listener) { m_eventListener = std::move(listener); }

    // Whole-tick input. The per-button setters below are thin wrappers that edit the same frame.
    // Called by the race-start sequence (plan G6) when the player moves before the lights go out.
    void registerFalseStart();
    // Resets the race and runs the start-lights sequence (offline races; online races use the network countdown).
    void beginStartSequence();
    void updateStartSequence(qreal dt);
    void emitFeelCues(qreal dt); // KerbHit and BoostStart, on their rising edges (plan AU4)
    bool penaltiesEnabled() const { return m_difficulty != DIFFICULTY_EASY; }

    // For tests: runs only the slipstream step (no other physics), so the cone geometry can be measured on its own.
    void updateSlipstreamForTest() { updateSlipstream(kSimDt); }
    void setInput(const InputFrame& frame) { m_input = frame; }
    const InputFrame& input() const { return m_input; }

    // Hash of the simulation state only (no presentation fields), used to prove two runs are identical.
    quint64 stateHash() const;

    void setThrottle(bool active);
    void setBrake(bool active);
    void setSteerLeft(bool active);
    void setSteerRight(bool active);
    void setHandbrake(bool active);
    void setLookBack(bool active);
    void setLookLeft(bool active);
    void setLookRight(bool active);
    void setHorn(bool active);
    void setNitro(bool active); // Alt: burn nitro while the throttle is down
    void toggleWipers() { m_player.wipersActive = !m_player.wipersActive; }
    Weather weather() const { return m_weather; }
    void setWeather(Weather w) {
        m_weather = w;
        m_player.wipersActive = (w == WEATHER_RAIN); // wipers come on with rain and go off without it; X still toggles them
    }
    // Tyres lose grip on a wet road: steering authority and braking are both scaled by this.
    qreal weatherGrip() const { return m_weather == WEATHER_RAIN ? 0.8 : 1.0; }
    // A LAN or relay race: the field is the human players only, nobody is promoted between rounds, and the clock
    // starts for everybody on the shared green light instead of on the first throttle.
    bool networkRace() const { return m_networkRace; }
    void setNetworkRace(bool on) {
        m_networkRace = on;
        if (!on && !m_player.startActive) m_player.raceGo = true;
    }
    // A race whose green light comes from outside (a ranked server's clock): the car is held, with no lights and no
    // pace lap, until the caller clears startActive and sets raceGo.
    void beginHeldStart();
    bool heldStart() const { return m_heldStart && m_player.startActive; }
    void holdForNetworkStart() {
        m_player.raceGo = false;
        discardRecording(); // another player's car cannot be replayed from this machine's inputs
    }
    void discardRecording() {
        m_recording = false;
        m_replay = Replay();
    }
    void greenForNetworkStart() { m_player.raceGo = true; }
    // Watching a race (plan M6): there is no car of our own. The view rides with another driver, whose position comes
    // from followDriver(); nothing is simulated, finished or paid.
    void setSpectating(bool on) {
        m_spectating = on;
        if (!on) m_player.watchingName.clear();
    }
    bool spectating() const { return m_spectating; }
    // Moves the view to `car`. `jump` cuts to it (a newly chosen driver) instead of easing towards it.
    void followDriver(const NPCCar& car, int position, int racers, bool jump);
    void toggleCameraView() { m_player.thirdPersonView = !m_player.thirdPersonView; }
    void setThirdPersonView(bool active) { m_player.thirdPersonView = active; }
    bool isThirdPersonView() const { return m_player.thirdPersonView; }

    // Contributor Features: Car & Engine Selection, Coin Economy, ADAS, AR Trajectory Guides, 3D Z-Buffer Mode
    void setSelectedCar(int carIdx);
    void setSelectedEngine(int engineIdx);
    void applyCarAndEngineSpecs();
    void cycleSelectedCar() { setSelectedCar((m_player.selectedCar + 1) % 4); }
    void cycleSelectedEngine() { setSelectedEngine((m_player.selectedEngine + 1) % kEngineCount); }
    const PlayerProfile& getProfile() const { return m_profile; }
    PlayerProfile& getProfileMutable() { return m_profile; }
    void toggleAdas();
    void setAdasEnabled(bool on) { m_player.adasEnabled = on; } // quiet: the Gameplay setting, no announcement
    void toggleArGuides();
    void toggleZBuffer3DMode();
    void setPixelSizePreset(int presetIdx);
    void cyclePixelSize(int dir = 1);
    void toggleCrtScanlines();
    void fieldRepair();

    // Fixed-step simulation. update() must always be called with kSimDt; the window accumulates real
    // time and steps the engine (see FixedStepper.h).
    static constexpr qreal kSimDt = 1.0 / 120.0;
    static constexpr qreal kPaceLapSeconds = 8.0;  // rolling start: the pace lap before green (the whole field rolls at kPaceKmh)
    static constexpr qreal kPaceKmh = 70.0;

    // Deterministic randomness. setSeed() pins the seed that the next resetPlayer() will use, so the same
    // seed gives the same traffic grid. Without it, every race picks a fresh seed (logged at race start).
    void setSeed(quint32 seed);
    quint32 seed() const { return m_seed; }

    // Render interpolation: after stepping, the window passes alpha = (leftover time / kSimDt). Renderers read
    // getRenderPlayer()/getRenderTraffic(), which blend the previous and current simulation states.
    void updateRenderState(qreal alpha);
    const PlayerCar& getRenderPlayer() const { return m_renderAlpha < 0 ? m_player : m_renderPlayer; }
    const QVector<NPCCar>& getRenderTraffic() const { return m_renderAlpha < 0 ? m_traffic : m_renderTraffic; }

    // Getters
    const Track& getTrack() const { return m_track; }
    const PlayerCar& getPlayer() const { return m_player; }
    PlayerCar& getPlayerMutable() { return m_player; }
    const QVector<NPCCar>& getTraffic() const { return m_traffic; }
    QVector<NPCCar>& getTrafficMutable() { return m_traffic; }
    const QVector<CrashSpark>& getSparks() const { return m_sparks; }
    TrackTheme getCurrentTheme() const { return m_track.getInfo().theme; }
    // Developer HUD (plan G4): off for players. The window sets it from --dev / APEX_DEV=1.
    void setDevHud(bool on) { m_devHud = on; }
    bool devHud() const { return m_devHud; }
    bool isPaused() const { return m_paused; }
    void togglePause() { m_paused = !m_paused; }
    void setPaused(bool paused) { m_paused = paused; }
    void resetPlayer();
    QVector<RaceStandingEntry> getRaceStandings() const;
    void spawnCrashSparks(qreal z, qreal x, int count, bool isHeadOn, qreal severity);

    // Multiplayer Remote Player integration (Supports up to 8 racers)
    void setRemotePlayerCar(int peerId, const NPCCar& remoteCar);
    void removeRemotePlayer(int peerId);
    void clearAllRemotePlayers();
    bool hasRemotePlayer() const { return !m_remoteCars.isEmpty(); }
    const QMap<int, NPCCar>& getRemotePlayerCars() const { return m_remoteCars; }

    // Infotainment controls
    const InfotainmentState& getInfotainment() const { return m_infoState; }
    InfotainmentState& getInfotainmentMutable() { return m_infoState; }
    void setInfotainmentMode(InfotainmentMode mode) { m_infoState.mode = mode; }
    // The tab a new race starts on (GPS unless the player picked another; the window stores the pick). Applied by resetPlayer().
    void setInfotainmentDefault(InfotainmentMode mode) { m_infoDefault = mode; }
    InfotainmentMode infotainmentDefault() const { return m_infoDefault; }
    void cycleInfotainmentMode() {
        m_infoState.mode = static_cast<InfotainmentMode>((static_cast<int>(m_infoState.mode) + 1) % 4);
    }
    void nextMusicTrack() {
        m_infoState.currentTrack = (m_infoState.currentTrack + 1) % 4;
        m_infoState.trackElapsed = 0;
    }
    void prevMusicTrack() {
        m_infoState.currentTrack = (m_infoState.currentTrack + 3) % 4;
        m_infoState.trackElapsed = 0;
    }
    void toggleMusicPlay() {
        m_infoState.isPlaying = !m_infoState.isPlaying;
    }
    void setMusicVolume(qreal vol) {
        m_infoState.volume = qBound(0.0, vol, 1.0);
    }
    void seekMusic(qreal fraction) {
        m_infoState.trackElapsed = qBound(0.0, fraction * m_infoState.trackDuration, m_infoState.trackDuration);
    }
    void setVisualizerLevels(const qreal* levels, int count) {
        int n = qMin(count, 16);
        for (int i = 0; i < n; ++i) {
            m_infoState.visualizer[i] = levels[i];
        }
    }
    void setWebPage(int page);
    void nextWebPage() { setWebPage((m_infoState.currentWebPage + 1) % 4); }
    void prevWebPage() { setWebPage((m_infoState.currentWebPage + 3) % 4); }

signals:
    void collisionOccurred();
    void nearMissOccurred(int points, int combo);
    void gearChanged(int newGear);
    void raceFinishedWithReward(int position, int coinsEarned);

private:
    void updatePlayerPhysics(qreal dt);
    // Pieces of updatePlayerPhysics (E6)
    void applySteering(qreal dt);
    void addCollisionDamage(qreal amount, qreal relZ, qreal lateralOffset);
    void applyContactResponse(NPCCar& npc, qreal relZ, qreal lateralOffset, qreal halfLen, qreal halfWidth, qreal mass);
    void updateDamageEffects(qreal dt);
    void updateSlipstream(qreal dt);
    void updateTyresAndFuel(qreal dt);
    void updatePitLane(qreal worldSpeed, qreal dt);
    void updateDrift(qreal dt);
    void updatePenalties(qreal dt);
    void addPenalty(int reason, const QString& text);
    void applyCurveForce(const RoadSegment& currentSeg, qreal dt);
    void applyAssists(qreal dt);
    qreal updateRoadTelemetry(const RoadSegment& currentSeg, const RoadSegment& nextSeg);
    qreal computeAcceleration(qreal slope, qreal dt);
    qreal nitroAcceleration(qreal dt);
    void nitroIdle(qreal dt);
    qreal integrateMotion(const RoadSegment& currentSeg, qreal accel, qreal dt);
    void updateAirborne(qreal worldSpeed, qreal dt);
    qreal smoothRoadSlope(qreal z) const;
    void updateSuspensionAndG(const RoadSegment& currentSeg, qreal slope, qreal worldSpeed, qreal dt);
    void updateGearAndRpm(qreal dt);
    void updateTraffic(qreal dt);
    // Pieces of updateTraffic (E6)
    void updateRemoteRival(NPCCar& npc);
    void updateRivalCrash(NPCCar& npc, qreal dt);
    void findLeadCar(int rivalIndex, qreal& minLeadDist, qreal& leadSpeed) const;
    void updateRivalSpeed(NPCCar& npc, qreal minLeadDist, qreal leadSpeed, qreal dt);
    void updateRivalLane(int rivalIndex, NPCCar& npc, qreal minLeadDist, qreal dt);
    void advanceRival(NPCCar& npc, qreal dt);
    bool laneClear(int rivalIndex, int cand) const;
    void keepClearOfPlayer(NPCCar& npc, qreal oldX);
    void holdOffPlayer(NPCCar& npc, qreal oldX, qreal oldZ); // no strike from level with or behind the player
    qreal raceFinishZ() const; // where this race ends, in road units from the start
    void recordLaps();
    bool checkPlayerFinish();
    void updateStandings();
    void awardRaceReward();
    void announceRaceProgress(int prevPlayerPos);
    void checkCollisionsAndNearMisses(qreal dt);
    void spawnTraffic();
    // Pieces of spawnTraffic (E6)
    struct GridPlan {
        int rivalCount = 0;
        int aheadCount = 0;
        qreal diffBoost = 0;
        qreal accelBoost = 0;
    };
    GridPlan buildGrid() const;
    NPCCar assignDriver(int i, const GridPlan& plan);
    void placeOnGrid(NPCCar& npc, int i, const GridPlan& plan) const;

    void seedGenerators();
    void notify(const EngineEvent& e) const {
        if (m_eventListener) {
            m_eventListener(e);
        }
        if (m_rules) {
            m_rules->onEvent(const_cast<GameEngine&>(*this), e); // the rules may react; notify is only called from the engine itself
        }
    }
    std::function<void(const EngineEvent&)> m_eventListener;
    std::unique_ptr<RaceRules> m_rules;
    DailyChallenge m_daily;
    bool m_dailyActive = false;
    bool m_networkRace = false;
    bool m_spectating = false;
    bool m_heldStart = false;
    int m_lastDailyBonus = 0;
    QVector<AchievementDef> m_lastUnlocked;
    ChampionshipSeries m_series;
    QString championshipPath() const;
    StartStyle m_startStyle = StartStyle::Standing;
    qreal m_qualifyingLap = 0.0;
    bool m_playbackMode = false;
    int m_paceShown = -1; // the pace-lap countdown second last put on the banner
    // Sound and feel cue edges. Not simulation state: never hashed or recorded.
    bool m_kerbWas = false, m_boostWas = false;
    qreal m_kerbQuiet = 0.0; // seconds before another KerbHit may fire
    bool m_rewardsEnabled = true;
    CarUpgrades m_upgrades[kCarCount];
    Replay m_replay;
    bool m_recording = false;
    quint32 m_recTick = 0;
    InputFrame m_recLast;
    void recordTick();
    QVector<GhostSample> m_ghost;
    NPCCar m_ghostCar;
    void updateGhost();
    void finishRecording();
    Weather m_weather = WEATHER_CLEAR;
    bool m_forceFinish = false;
    qreal m_playerZBeforeTick = 0; // the player's position before this tick's physics (see holdOffPlayer)
    qreal m_playerXBeforeTick = 0;
    int m_playerLaps = 0; // times the player's worldZ has wrapped past the end of the road
    int m_laps = 1;       // the chosen number of laps
    int m_raceLaps = 1;   // the laps of the race on screen (see lapCount())
    QVector<qreal> m_lapTimes;
    qreal m_lapStart = 0.0; // race time at which the current lap began
    bool m_tyresFuel = false; // set by resetPlayer() from the race rules (plan D8)

    // Simulation randomness (traffic, AI, damage). Cosmetic effects use m_fxRng so visuals never
    // change the simulation's random sequence.
    QRandomGenerator m_rng;
    QRandomGenerator m_fxRng;
    quint32 m_seed = 0;
    bool m_seedPending = false;

    // Previous/interpolated copies for fixed-step rendering. m_renderAlpha < 0 means "use the live state".
    PlayerCar m_prevPlayer;
    QVector<NPCCar> m_prevTraffic;
    PlayerCar m_renderPlayer;
    QVector<NPCCar> m_renderTraffic;
    qreal m_renderAlpha = -1.0;

    Track m_track;
    PlayerCar m_player;
    QVector<NPCCar> m_traffic;
    QVector<CrashSpark> m_sparks;
    InfotainmentState m_infoState;
    InfotainmentMode m_infoDefault = INFO_MODE_RADAR; // the GPS tab, unless the player chose another
    TimeOfDay m_timeOfDay = TIME_SUNSET;

    // Input for the current tick (set through setInput() or the per-button setters)
    InputFrame m_input;

    bool m_paused = false;
    bool m_devHud = false;
    int m_nextNpcId = 1;
    GameDifficulty m_difficulty = DIFFICULTY_NORMAL;
    PlayerProfile m_profile;

    QMap<int, NPCCar> m_remoteCars;
};

#endif // GAMEENGINE_H
