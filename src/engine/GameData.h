#ifndef GAMEDATA_H
#define GAMEDATA_H

// =====================================================================
//  APEX VELOCITY - Garage Catalog & Career Economy
//  Cars, engines, unlock prices and race coin rewards.
// =====================================================================

#include <QtGlobal>
#include <QString>
#include <QVector>
#include "GameTypes.h"

// Car upgrades (plan D13). Level 0 is stock and multiplies by exactly 1.0, so stock physics is bit-identical.
enum UpgradePart { UpgradeTyres = 0, UpgradeBrakes = 1, UpgradeAero = 2, UpgradeEngine = 3, kUpgradePartCount = 4 };
constexpr int kUpgradeLevels = 3;
struct CarUpgrades {
    int levels[kUpgradePartCount] = {0, 0, 0, 0};
    bool operator==(const CarUpgrades& o) const {
        for (int i = 0; i < kUpgradePartCount; ++i) {
            if (levels[i] != o.levels[i]) {
                return false;
            }
        }
        return true;
    }
};

// Liveries (plan D13): palette swaps of a car's body. Index 0 is the factory paint: free, never recoloured. A paid livery
// costs coins; unlockWins also needs that many career wins (a win-gated livery is free once earned).
constexpr int kLiveriesPerCar = 4;
struct LiverySpec {
    const char* name = "";
    int price = 0;
    int unlockWins = 0;
    bool recolour = false; // false for the factory paint
    quint32 bodyRgb = 0;   // the body's new mid-tone
};

// What a car is aiming at (data/cars.json "target"), in the game'"'"'s own units: 0-100 km/h seconds on the flat and the top
// speed it settles at. Zero for the four original cars, whose numbers are frozen (golden trace). tst_car_physics checks
// the simulated car against it.
struct CarTarget {
    qreal zeroTo100 = 0;
    qreal topSpeed = 0;
};

struct CarSpec {
    const char* name;
    const char* tagline;
    const char* feature; // Signature handling trait
    int price;           // 0 = unlocked from the start
    int unlockWins;      // career wins needed before the car can be bought (0 = none)
    qreal maxSpeed;      // km/h (before engine bonus)
    qreal accel;         // base acceleration
    qreal grip;          // steering / cornering multiplier
    qreal armor;         // crash damage resistance multiplier
    quint32 accentRgb;   // UI accent colour
    VehicleType sprite;  // visual model (matches renderer car index)
    qreal upgrade[kUpgradePartCount][kUpgradeLevels]; // multiplier at level 1..3 per part (data/cars.json "upgrades")
    LiverySpec liveries[kLiveriesPerCar];             // data/cars.json "liveries"
    CarTarget target;                                 // data/cars.json "target" (zero for the original four)
};

// Synthesised engine voice (data/engines.json "sound"), used by the audio layer.
struct EngineSound {
    int cylinders = 4;
    qreal idleRpm = 850;
    qreal redlineRpm = 7000;
    qreal harmonicMix = 0.4; // 0..1: how much upper-harmonic "edge" builds with throttle load
    qreal exhaustMix = 0.4;  // 0..1: balance between intake whine (0) and exhaust note (1)
};

struct EngineSpec {
    const char* name;
    const char* layout;
    const char* feature;
    int price;
    int horsepower;
    qreal topSpeedBonus;  // km/h added to the car's top speed
    qreal accelBonus;     // added to base acceleration
    qreal gripMod;        // multiplies handling
    qreal armorMod;       // multiplies armour
    qreal lowSpeedTorque; // extra accel below 90 km/h (launch)
    qreal highSpeedBoost; // extra accel above 130 km/h (top end)
    quint32 accentRgb;
    EngineSound sound;
};

// Car index MUST match the renderer's visual model index (data/cars.json "id").
// The values live in data/*.json, embedded as Qt resources and loaded on first use (GameData.cpp).
// The counts stay compile-time constants because the menus lay out a fixed number of cards; the loader refuses
// to start if a data file disagrees.
static const int kCarCount = 14;
static const int kEngineCount = 5;

struct CarTable {
    const CarSpec& operator[](int i) const;
};
struct EngineTable {
    const EngineSpec& operator[](int i) const;
};
struct IntTable { // garage display order (cheapest -> most exclusive)
    int operator[](int i) const;
};
extern const CarTable kCars;
extern const EngineTable kEngines;
extern const IntTable kCarDisplayOrder;

// Multiplier one upgrade part gives a car at a level: exactly 1.0 at level 0 (plan D13).
qreal upgradeMultiplier(int carIndex, int part, int level);

// Track metadata (name, blurb, star ratings) from data/tracks.json, indexed by TrackTheme.
struct TrackMeta {
    QString name;
    QString description;
    int hillRating = 1;
    int trafficRating = 1;
    int difficulty = 1;
};
const TrackMeta& trackMeta(TrackTheme theme);

// Rival roster and per-difficulty field tuning from data/drivers.json.
struct DriverSpec {
    qreal consistency = 0.85; // 0..1, low = more mistakes in corners
    qreal aggression = 0.5;   // 0..1, willingness to defend and dive
    QString name;
    VehicleType vehicle = VEHICLE_SPORTS_RED;
    int lane = 0;
    qreal baseSpeed = 0;
    qreal baseAccel = 0;
};
struct DifficultySpec {
    qreal consistencyShift = 0; // added to every driver's consistency
    int rivalCount = 0;
    qreal speedBoost = 0;
    qreal accelBoost = 0;
};
struct DriverData {
    QVector<DriverSpec> drivers;
    DifficultySpec difficulties[3];
    qreal trackDifficultySpeedStep = 2.0;
    qreal minSpeed = 168.0;
    qreal maxSpeed = 200.0;
    // How the field keeps up with the player's car (index = difficulty). A rival never drives slower than its own
    // numbers above; in a faster car it is lifted to these shares of the player's top speed and drive.
    struct Pace {
        qreal topSpeedRatio[3] = {0.95, 1.0, 1.04};
        qreal driveRatio[3] = {0.74, 0.86, 0.98};
        qreal spreadScale = 0.4; // km/h a rival gives away per km/h its roster speed is below the fastest driver's
        qreal cap = 275.0;       // km/h, before nitro
        qreal catchUp[3] = {0.04, 0.08, 0.12}; // rubber-banding: the most a rival behind the player speeds up
        qreal easeOff[3] = {0.08, 0.05, 0.02}; // ... and the most a rival ahead slows down
    } pace;
};
const DriverData& driverData();

// Economy from data/economy.json.
struct EconomyData {
    int startingCoins = 500;
    QVector<int> basePayouts; // index 0 = first place
    int defaultPayout = 70;
    int cleanRaceBonus = 100;
    qreal difficultyMultipliers[3] = {1.0, 1.5, 2.5};
    qreal multiplayerMultiplier = 1.25;
    int upgradePrices[kUpgradePartCount][kUpgradeLevels] = {{900, 2400, 5200}, {800, 2200, 4800}, {1200, 3000, 6500}, {1500, 4000, 8500}}; // coins for level 1..3 (data/economy.json)
    qreal modeMultipliers[6] = {1.0, 0.5, 0.9, 0.6, 0.9, 1.0}; // Classic, Time Trial, Elimination, Drift, Endurance, Championship; each at most 1.0 (plan D6)
};
const EconomyData& economy();
// Coins for taking `part` to `level` (1..3) from the level below; 0 for an invalid request.
int upgradePrice(int part, int level);
// Bit mask with the factory-paint bit (livery 0) of every car: what an account always owns.
quint64 factoryLiveryMask(); // bit car * kLiveriesPerCar; 14 cars x 4 liveries needs 56 bits

// Game-feel strengths from data/feel.json (plan G7): how hard impacts shake the camera, how long flashes last.
// Presentation only; the simulation reads none of these, so tuning them never changes a replay.
struct FeelData {
    qreal headOnShake = 1.0;
    qreal rearEndShake = 0.8;
    qreal sideswipeShake = 0.45;
    qreal hardLandingShake = 0.35;
    qreal impactShakeDecayPerSecond = 2.4;
    qreal shakeGain = 12.0;        // renderer: shake value -> pixels
    qreal shakeMagnitudeMax = 10.0; // renderer: cap on the shake offset in pixels
    qreal damageFlashSeconds = 1.2;
    // Race-flow ceremony (plan G6): fly-by, finish slow motion, orbit and split pop-ups. Presentation only.
    struct Ceremony {
        qreal flybySeconds = 2.6, flybyReducedSeconds = 1.2;
        qreal flybyStartBehind = 1800, flybyStartHeight = 2400, flybyStartSide = 0.9;
        qreal finishSlowScale = 0.3, finishSlowHoldSeconds = 1.0, finishSlowEaseSeconds = 0.5;
        qreal orbitPeriodSeconds = 12, orbitSide = 0.85, orbitHeight = 700, orbitPullBack = 900, orbitRampSeconds = 3.0;
        qreal splitPopSeconds = 2.5, finalSectorBannerSeconds = 2.0;
    } ceremony;
    // Juice (plan G7): hit-stop, the speed FOV kick and the kerb shake, and the banner / ticker timings. Presentation only.
    struct Juice {
        qreal hitStopScale = 0.15, hitStopSeconds = 0.075, hitStopMinSeverity = 0.5, hitStopCooldownSeconds = 0.5;
        qreal fovSpeedStartKmh = 180, fovSpeedFullKmh = 300, fovSpeedMax = 0.06, fovBoostKick = 0.04;
        qreal fovNearMissPulse = 0.05, fovPulseSeconds = 0.35, fovMax = 0.10, fovSmoothingPerSecond = 6;
        qreal kerbShakePx = 2, kerbShakeSeconds = 0.2, kerbCooldownSeconds = 0.4, kerbMinKmh = 60;
        qreal bannerMinSeconds = 0.6, bannerMaxSeconds = 4.0, tickerSeconds = 2.0;
        int tickerRows = 3;
        // Overtake chime and pulse, drift sound, smoke and meter, ticker animation (plan G7).
        qreal overtakeChimeHz[3] = {660, 830, 1040};
        qreal overtakeNoteSeconds = 0.07, overtakePulseSeconds = 0.9;
        qreal driftSquealMinSlipDeg = 8, driftSquealFullSlipDeg = 35, driftSmokeMaxAlpha = 0.5, driftMeterFadeSeconds = 1.2;
        qreal tickerInSeconds = 0.18, tickerOutSeconds = 0.4, tickerSlidePx = 36;
    } juice;
    // Nitro boost (data/feel.json "nitro"): the numbers of the Alt boost, for the player and the rivals.
    struct Nitro {
        qreal startBar = 0.3;        // the bar when a race starts (0..1)
        qreal fillSeconds = 45;      // empty to full when not in use
        qreal drainSeconds = 4;      // full to empty while in use
        qreal relockBar = 0.15;      // after running dry it works again from this much
        qreal accelKmhPerS = 55;     // extra drive at standstill, fading to 0 at the raised top speed
        qreal topSpeedBonus = 0.10;  // the top speed rises by this fraction while it burns
        qreal steerPenalty = 0.35;   // drive lost per unit of steering lock (traction)
        qreal slipPenalty = 1.2;     // drive lost per radian of slip
        qreal bleedKmhPerS = 14;     // speed above the normal top speed falls away at this rate once it stops
        qreal rivalStrength[3] = {0.35, 0.7, 1.0}; // scale of the rivals' use per difficulty (0 = they never use it)
        qreal rivalBurstSeconds = 2.5;
        qreal rivalFillSeconds = 30;
    } nitro;
};
const FeelData& feel();

namespace juice {
// The kerb band: the car's wheels are on the rumble strip beside the road (the engine's KerbHit cue, the surface sound
// and the captions all use it).
inline bool kerbContact(qreal laneX) {
    const qreal a = qAbs(laneX);
    return a > 0.88 && a <= 1.04;
}
} // namespace juice

// Endurance tyres and fuel (plan D8), from data/tyres.json. Only the Endurance race reads these; every other mode
// ignores them, so changing the numbers never changes a Classic, Time Trial, Drift or Championship replay.
struct TyreCompoundData {
    QString id;
    qreal grip = 1.0;     // scales steering and braking grip on a new set
    qreal wearRate = 1.0; // scales how fast this compound wears
};
struct TyreFuelData {
    QVector<TyreCompoundData> compounds; // soft, medium, hard
    qreal wearRolling = 0.0012;
    qreal wearCornering = 0.0020;
    qreal wearSlip = 0.0100;
    qreal wearBraking = 0.0030;
    qreal wearHandbrake = 0.0060;
    qreal wearOffroad = 0.0020;
    qreal gripLinearLoss = 0.12;  // grip lost across the whole wear range
    qreal gripCliffStart = 0.7;   // wear where the grip cliff begins
    qreal gripCliffK = 1.5;       // steepness of the cliff
    qreal fuelTank = 100.0;
    qreal fuelStart = 100.0;
    qreal fuelBurnPerThrottleSecond = 0.55;
    qreal fuelMassFraction = 0.06; // car mass fraction of a full tank: lighter as it burns
    qreal pitEntryFraction = 0.30; // pit lane entry, as a fraction of the lap
    qreal pitBoxStart = 2400;      // metres of world units after the entry
    qreal pitBoxEnd = 3600;
    qreal pitLength = 6000;        // entry to exit
    qreal pitMinX = 0.80;          // the lane sits at the right-hand edge
    qreal pitSpeedLimitKmh = 80;
    qreal pitSpeedTolerance = 2;
    qreal pitSpeedGraceSeconds = 0.25;
    qreal pitBaseSeconds = 2.5;
    qreal pitSecondsPerFuelUnit = 0.04;
    qreal pitFuelMargin = 1.1;
    qreal rivalMaxSlowdown = 0.04;
};
const TyreFuelData& tyreFuel();

// data/achievements.json (plan D15). The tracker that uses it is in Achievements.h.
struct AchievementDefData {
    QString id, name, description, stat;
    int target = 1;
};
const QVector<AchievementDefData>& achievementData();

// ---------------------------------------------------------------------
//  Race coin rewards
//  Base by finishing position, multiplied by difficulty, +clean bonus,
//  +25% when racing other humans online/LAN.
// ---------------------------------------------------------------------
inline qreal difficultyCoinMultiplier(int difficulty) {
    return economy().difficultyMultipliers[qBound(0, difficulty, 2)];
}

inline int basePositionCoins(int position) {
    const QVector<int>& table = economy().basePayouts;
    return (position >= 1 && position <= table.size()) ? table[position - 1] : economy().defaultPayout; // finishing bonus
}

struct CoinReward {
    int base = 0;
    int cleanBonus = 0;
    qreal difficultyMult = 1.0;
    qreal multiplayerMult = 1.0;
    qreal modeMult = 1.0;
    int total = 0;
};

inline CoinReward computeCoinReward(int position, int difficulty, bool multiplayer, int crashCount, qreal modeMult = 1.0) {
    CoinReward r;
    r.base = basePositionCoins(position);
    r.cleanBonus = (crashCount == 0) ? economy().cleanRaceBonus : 0;
    r.difficultyMult = difficultyCoinMultiplier(difficulty);
    r.multiplayerMult = multiplayer ? economy().multiplayerMultiplier : 1.0;
    r.modeMult = qBound(0.0, modeMult, 1.0);
    r.total = qRound((r.base + r.cleanBonus) * r.difficultyMult * r.multiplayerMult * r.modeMult);
    return r;
}

#endif // GAMEDATA_H
