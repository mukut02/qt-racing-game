#include "GameData.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <deque>

// Loads data/*.json (embedded as Qt resources; APEX_DATA_DIR overrides the source, handy for tuning without
// rebuilding). A malformed or inconsistent file is a programming error, so it stops the program with a clear message.
namespace {

QJsonObject readJson(const QString& name) {
    const QString dir = qEnvironmentVariable("APEX_DATA_DIR");
    const QString path = dir.isEmpty() ? QStringLiteral(":/data/%1.json").arg(name) : QStringLiteral("%1/%2.json").arg(dir, name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("GameData: cannot open %s", qPrintable(path));
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (!doc.isObject()) {
        qFatal("GameData: %s is not a JSON object (%s)", qPrintable(path), qPrintable(err.errorString()));
    }
    return doc.object();
}

quint32 rgb(const QString& hex) { return hex.mid(1).toUInt(nullptr, 16); }

struct Store {
    std::deque<QByteArray> text; // owns the strings the const char* fields point at
    QVector<CarSpec> cars;
    QVector<EngineSpec> engines;
    QVector<int> displayOrder;
    TrackMeta tracks[4];
    DriverData drivers;
    EconomyData economy;
    QVector<AchievementDefData> achievements;
    FeelData feel;
    TyreFuelData tyres;

    const char* keep(const QString& s) {
        text.push_back(s.toUtf8());
        return text.back().constData();
    }

    Store() {
        const QJsonObject carsJson = readJson("cars");
        for (const QJsonValue v : carsJson["cars"].toArray()) {
            const QJsonObject o = v.toObject();
            CarSpec c{};
            c.name = keep(o["name"].toString());
            c.tagline = keep(o["tagline"].toString());
            c.feature = keep(o["feature"].toString());
            c.price = o["price"].toInt();
            c.maxSpeed = o["maxSpeed"].toDouble();
            c.accel = o["accel"].toDouble();
            c.grip = o["grip"].toDouble();
            c.armor = o["armor"].toDouble();
            c.accentRgb = rgb(o["accent"].toString());
            c.sprite = static_cast<VehicleType>(o["sprite"].toInt());
            const QJsonObject up = o["upgrades"].toObject();
            const char* partKeys[kUpgradePartCount] = {"tyres", "brakes", "aero", "engine"};
            for (int part = 0; part < kUpgradePartCount; ++part) {
                const QJsonArray levels = up[partKeys[part]].toArray();
                if (levels.size() != kUpgradeLevels) {
                    qFatal("GameData: cars.json upgrades.%s must list %d levels", partKeys[part], kUpgradeLevels);
                }
                for (int lv = 0; lv < kUpgradeLevels; ++lv) {
                    c.upgrade[part][lv] = levels[lv].toDouble(1.0);
                }
            }
            const QJsonArray lv = o["liveries"].toArray();
            if (lv.size() != kLiveriesPerCar) {
                qFatal("GameData: cars.json liveries must list %d entries", kLiveriesPerCar);
            }
            for (int i = 0; i < kLiveriesPerCar; ++i) {
                const QJsonObject l = lv[i].toObject();
                c.liveries[i].name = keep(l["name"].toString());
                c.liveries[i].price = l["price"].toInt();
                c.liveries[i].unlockWins = l["unlockWins"].toInt();
                c.liveries[i].recolour = !l["body"].isNull() && i > 0;
                if (c.liveries[i].recolour) {
                    c.liveries[i].bodyRgb = rgb(l["body"].toString());
                }
            }
            c.unlockWins = o["unlockWins"].toInt(0);
            const QJsonObject tg = o["target"].toObject();
            c.target.zeroTo100 = tg["zeroTo100"].toDouble();
            c.target.topSpeed = tg["topSpeed"].toDouble();
            cars.append(c);
        }
        for (const QJsonValue v : carsJson["displayOrder"].toArray()) {
            displayOrder.append(v.toInt());
        }
        if (cars.size() != kCarCount || displayOrder.size() != kCarCount) {
            qFatal("GameData: cars.json must define exactly %d cars", kCarCount);
        }

        for (const QJsonValue v : readJson("engines")["engines"].toArray()) {
            const QJsonObject o = v.toObject();
            EngineSpec e{};
            e.name = keep(o["name"].toString());
            e.layout = keep(o["layout"].toString());
            e.feature = keep(o["feature"].toString());
            e.price = o["price"].toInt();
            e.horsepower = o["horsepower"].toInt();
            e.topSpeedBonus = o["topSpeedBonus"].toDouble();
            e.accelBonus = o["accelBonus"].toDouble();
            e.gripMod = o["gripMod"].toDouble();
            e.armorMod = o["armorMod"].toDouble();
            e.lowSpeedTorque = o["lowSpeedTorque"].toDouble();
            e.highSpeedBoost = o["highSpeedBoost"].toDouble();
            e.accentRgb = rgb(o["accent"].toString());
            const QJsonObject snd = o["sound"].toObject();
            e.sound = {snd["cylinders"].toInt(4), snd["idleRpm"].toDouble(850), snd["redlineRpm"].toDouble(7000),
                       snd["harmonicMix"].toDouble(0.4), snd["exhaustMix"].toDouble(0.4)};
            engines.append(e);
        }
        if (engines.size() != kEngineCount) {
            qFatal("GameData: engines.json must define exactly %d engines", kEngineCount);
        }

        const QJsonArray t = readJson("tracks")["tracks"].toArray();
        if (t.size() != 4) {
            qFatal("GameData: tracks.json must define exactly 4 tracks");
        }
        for (int i = 0; i < 4; ++i) {
            const QJsonObject o = t[i].toObject();
            tracks[i] = {o["name"].toString(), o["description"].toString(), o["hillRating"].toInt(), o["trafficRating"].toInt(), o["difficulty"].toInt()};
        }

        const QJsonObject d = readJson("drivers");
        for (const QJsonValue v : d["drivers"].toArray()) {
            const QJsonObject o = v.toObject();
            drivers.drivers.append({o["consistency"].toDouble(0.85), o["aggression"].toDouble(0.5), o["name"].toString(), static_cast<VehicleType>(o["vehicle"].toInt()), o["lane"].toInt(), o["baseSpeed"].toDouble(), o["baseAccel"].toDouble()});
        }
        const QJsonArray diffs = d["difficulties"].toArray();
        for (int i = 0; i < 3 && i < diffs.size(); ++i) {
            const QJsonObject o = diffs[i].toObject();
            drivers.difficulties[i] = {o["consistencyShift"].toDouble(0.0), o["rivalCount"].toInt(), o["speedBoost"].toDouble(), o["accelBoost"].toDouble()};
            if (drivers.difficulties[i].rivalCount > drivers.drivers.size()) {
                qFatal("GameData: drivers.json has fewer drivers than a difficulty needs");
            }
        }
        drivers.trackDifficultySpeedStep = d["trackDifficultySpeedStep"].toDouble();
        drivers.minSpeed = d["minSpeed"].toDouble();
        drivers.maxSpeed = d["maxSpeed"].toDouble();
        {
            const QJsonObject pj = d["pace"].toObject();
            DriverData::Pace& pc = drivers.pace;
            const auto perDifficulty = [&pj](const char* key, qreal(&out)[3]) {
                const QJsonArray a = pj[QLatin1String(key)].toArray();
                for (int i = 0; i < 3 && i < a.size(); ++i) {
                    out[i] = a[i].toDouble(out[i]);
                }
            };
            perDifficulty("topSpeedRatio", pc.topSpeedRatio);
            perDifficulty("driveRatio", pc.driveRatio);
            perDifficulty("catchUp", pc.catchUp);
            perDifficulty("easeOff", pc.easeOff);
            pc.spreadScale = pj["spreadScale"].toDouble(pc.spreadScale);
            pc.cap = pj["cap"].toDouble(pc.cap);
        }

        for (const QJsonValue v : readJson("achievements")["achievements"].toArray()) {
            const QJsonObject o = v.toObject();
            achievements.append({o["id"].toString(), o["name"].toString(), o["description"].toString(), o["stat"].toString(), o["target"].toInt(1)});
        }

        const QJsonObject f = readJson("feel");
        const QJsonObject fi = f["impactShake"].toObject();
        feel.headOnShake = fi["headOn"].toDouble(feel.headOnShake);
        feel.rearEndShake = fi["rearEnd"].toDouble(feel.rearEndShake);
        feel.sideswipeShake = fi["sideswipe"].toDouble(feel.sideswipeShake);
        feel.hardLandingShake = fi["hardLanding"].toDouble(feel.hardLandingShake);
        feel.impactShakeDecayPerSecond = f["impactShakeDecayPerSecond"].toDouble(feel.impactShakeDecayPerSecond);
        feel.shakeGain = f["shakeGain"].toDouble(feel.shakeGain);
        feel.shakeMagnitudeMax = f["shakeMagnitudeMax"].toDouble(feel.shakeMagnitudeMax);
        feel.damageFlashSeconds = f["damageFlashSeconds"].toDouble(feel.damageFlashSeconds);
        {
            const QJsonObject c = f["ceremony"].toObject();
            FeelData::Ceremony& k = feel.ceremony;
            k.flybySeconds = c["flybySeconds"].toDouble(k.flybySeconds);
            k.flybyReducedSeconds = c["flybyReducedSeconds"].toDouble(k.flybyReducedSeconds);
            k.flybyStartBehind = c["flybyStartBehind"].toDouble(k.flybyStartBehind);
            k.flybyStartHeight = c["flybyStartHeight"].toDouble(k.flybyStartHeight);
            k.flybyStartSide = c["flybyStartSide"].toDouble(k.flybyStartSide);
            k.finishSlowScale = c["finishSlowScale"].toDouble(k.finishSlowScale);
            k.finishSlowHoldSeconds = c["finishSlowHoldSeconds"].toDouble(k.finishSlowHoldSeconds);
            k.finishSlowEaseSeconds = c["finishSlowEaseSeconds"].toDouble(k.finishSlowEaseSeconds);
            k.orbitPeriodSeconds = c["orbitPeriodSeconds"].toDouble(k.orbitPeriodSeconds);
            k.orbitSide = c["orbitSide"].toDouble(k.orbitSide);
            k.orbitHeight = c["orbitHeight"].toDouble(k.orbitHeight);
            k.orbitPullBack = c["orbitPullBack"].toDouble(k.orbitPullBack);
            k.orbitRampSeconds = c["orbitRampSeconds"].toDouble(k.orbitRampSeconds);
            k.splitPopSeconds = c["splitPopSeconds"].toDouble(k.splitPopSeconds);
            k.finalSectorBannerSeconds = c["finalSectorBannerSeconds"].toDouble(k.finalSectorBannerSeconds);
        }
        {
            const QJsonObject j = f["juice"].toObject();
            FeelData::Juice& k = feel.juice;
            k.hitStopScale = j["hitStopScale"].toDouble(k.hitStopScale);
            k.hitStopSeconds = j["hitStopSeconds"].toDouble(k.hitStopSeconds);
            k.hitStopMinSeverity = j["hitStopMinSeverity"].toDouble(k.hitStopMinSeverity);
            k.hitStopCooldownSeconds = j["hitStopCooldownSeconds"].toDouble(k.hitStopCooldownSeconds);
            k.fovSpeedStartKmh = j["fovSpeedStartKmh"].toDouble(k.fovSpeedStartKmh);
            k.fovSpeedFullKmh = j["fovSpeedFullKmh"].toDouble(k.fovSpeedFullKmh);
            k.fovSpeedMax = j["fovSpeedMax"].toDouble(k.fovSpeedMax);
            k.fovBoostKick = j["fovBoostKick"].toDouble(k.fovBoostKick);
            k.fovNearMissPulse = j["fovNearMissPulse"].toDouble(k.fovNearMissPulse);
            k.fovPulseSeconds = j["fovPulseSeconds"].toDouble(k.fovPulseSeconds);
            k.fovMax = j["fovMax"].toDouble(k.fovMax);
            k.fovSmoothingPerSecond = j["fovSmoothingPerSecond"].toDouble(k.fovSmoothingPerSecond);
            k.kerbShakePx = j["kerbShakePx"].toDouble(k.kerbShakePx);
            k.kerbShakeSeconds = j["kerbShakeSeconds"].toDouble(k.kerbShakeSeconds);
            k.kerbCooldownSeconds = j["kerbCooldownSeconds"].toDouble(k.kerbCooldownSeconds);
            k.kerbMinKmh = j["kerbMinKmh"].toDouble(k.kerbMinKmh);
            k.bannerMinSeconds = j["bannerMinSeconds"].toDouble(k.bannerMinSeconds);
            k.bannerMaxSeconds = j["bannerMaxSeconds"].toDouble(k.bannerMaxSeconds);
            k.tickerRows = j["tickerRows"].toInt(k.tickerRows);
            k.tickerSeconds = j["tickerSeconds"].toDouble(k.tickerSeconds);
            const QJsonArray chime = j["overtakeChimeHz"].toArray();
            for (int i = 0; i < 3 && i < chime.size(); ++i) {
                k.overtakeChimeHz[i] = chime[i].toDouble(k.overtakeChimeHz[i]);
            }
            k.overtakeNoteSeconds = j["overtakeNoteSeconds"].toDouble(k.overtakeNoteSeconds);
            k.overtakePulseSeconds = j["overtakePulseSeconds"].toDouble(k.overtakePulseSeconds);
            k.driftSquealMinSlipDeg = j["driftSquealMinSlipDeg"].toDouble(k.driftSquealMinSlipDeg);
            k.driftSquealFullSlipDeg = j["driftSquealFullSlipDeg"].toDouble(k.driftSquealFullSlipDeg);
            k.driftSmokeMaxAlpha = j["driftSmokeMaxAlpha"].toDouble(k.driftSmokeMaxAlpha);
            k.driftMeterFadeSeconds = j["driftMeterFadeSeconds"].toDouble(k.driftMeterFadeSeconds);
            k.tickerInSeconds = j["tickerInSeconds"].toDouble(k.tickerInSeconds);
            k.tickerOutSeconds = j["tickerOutSeconds"].toDouble(k.tickerOutSeconds);
            k.tickerSlidePx = j["tickerSlidePx"].toDouble(k.tickerSlidePx);
        }

        {
            const QJsonObject nj = f["nitro"].toObject();
            FeelData::Nitro& n = feel.nitro;
            n.startBar = nj["startBar"].toDouble(n.startBar);
            n.fillSeconds = nj["fillSeconds"].toDouble(n.fillSeconds);
            n.drainSeconds = nj["drainSeconds"].toDouble(n.drainSeconds);
            n.relockBar = nj["relockBar"].toDouble(n.relockBar);
            n.accelKmhPerS = nj["accelKmhPerS"].toDouble(n.accelKmhPerS);
            n.topSpeedBonus = nj["topSpeedBonus"].toDouble(n.topSpeedBonus);
            n.steerPenalty = nj["steerPenalty"].toDouble(n.steerPenalty);
            n.slipPenalty = nj["slipPenalty"].toDouble(n.slipPenalty);
            n.bleedKmhPerS = nj["bleedKmhPerS"].toDouble(n.bleedKmhPerS);
            const QJsonArray rs = nj["rivalStrength"].toArray();
            for (int i = 0; i < 3 && i < rs.size(); ++i) {
                n.rivalStrength[i] = rs[i].toDouble(n.rivalStrength[i]);
            }
            n.rivalBurstSeconds = nj["rivalBurstSeconds"].toDouble(n.rivalBurstSeconds);
            n.rivalFillSeconds = nj["rivalFillSeconds"].toDouble(n.rivalFillSeconds);
        }

        const QJsonObject tj = readJson("tyres");
        for (const QJsonValue v : tj["compounds"].toArray()) {
            const QJsonObject o = v.toObject();
            tyres.compounds.append({o["id"].toString(), o["grip"].toDouble(1.0), o["wearRate"].toDouble(1.0)});
        }
        if (tyres.compounds.size() != 3) {
            qFatal("GameData: tyres.json needs exactly three compounds");
        }
        const QJsonObject tw = tj["wear"].toObject();
        tyres.wearRolling = tw["rolling"].toDouble(tyres.wearRolling);
        tyres.wearCornering = tw["cornering"].toDouble(tyres.wearCornering);
        tyres.wearSlip = tw["slip"].toDouble(tyres.wearSlip);
        tyres.wearBraking = tw["braking"].toDouble(tyres.wearBraking);
        tyres.wearHandbrake = tw["handbrake"].toDouble(tyres.wearHandbrake);
        tyres.wearOffroad = tw["offroad"].toDouble(tyres.wearOffroad);
        const QJsonObject tg = tj["gripCurve"].toObject();
        tyres.gripLinearLoss = tg["linearLoss"].toDouble(tyres.gripLinearLoss);
        tyres.gripCliffStart = tg["cliffStart"].toDouble(tyres.gripCliffStart);
        tyres.gripCliffK = tg["cliffK"].toDouble(tyres.gripCliffK);
        const QJsonObject tf = tj["fuel"].toObject();
        tyres.fuelTank = tf["tank"].toDouble(tyres.fuelTank);
        tyres.fuelStart = tf["start"].toDouble(tyres.fuelStart);
        tyres.fuelBurnPerThrottleSecond = tf["burnPerThrottleSecond"].toDouble(tyres.fuelBurnPerThrottleSecond);
        tyres.fuelMassFraction = tf["massFraction"].toDouble(tyres.fuelMassFraction);
        const QJsonObject tp = tj["pit"].toObject();
        tyres.pitEntryFraction = tp["entryFraction"].toDouble(tyres.pitEntryFraction);
        tyres.pitBoxStart = tp["boxStart"].toDouble(tyres.pitBoxStart);
        tyres.pitBoxEnd = tp["boxEnd"].toDouble(tyres.pitBoxEnd);
        tyres.pitLength = tp["length"].toDouble(tyres.pitLength);
        tyres.pitMinX = tp["minX"].toDouble(tyres.pitMinX);
        tyres.pitSpeedLimitKmh = tp["speedLimitKmh"].toDouble(tyres.pitSpeedLimitKmh);
        tyres.pitSpeedTolerance = tp["speedTolerance"].toDouble(tyres.pitSpeedTolerance);
        tyres.pitSpeedGraceSeconds = tp["speedGraceSeconds"].toDouble(tyres.pitSpeedGraceSeconds);
        tyres.pitBaseSeconds = tp["baseSeconds"].toDouble(tyres.pitBaseSeconds);
        tyres.pitSecondsPerFuelUnit = tp["secondsPerFuelUnit"].toDouble(tyres.pitSecondsPerFuelUnit);
        tyres.pitFuelMargin = tp["fuelMargin"].toDouble(tyres.pitFuelMargin);
        tyres.rivalMaxSlowdown = tj["rivals"].toObject()["maxSlowdown"].toDouble(tyres.rivalMaxSlowdown);

        const QJsonObject e = readJson("economy");
        economy.startingCoins = e["startingCoins"].toInt();
        economy.basePayouts.clear();
        for (const QJsonValue v : e["basePayouts"].toArray()) {
            economy.basePayouts.append(v.toInt());
        }
        economy.defaultPayout = e["defaultPayout"].toInt();
        economy.cleanRaceBonus = e["cleanRaceBonus"].toInt();
        const QJsonArray dm = e["difficultyMultipliers"].toArray();
        for (int i = 0; i < 3 && i < dm.size(); ++i) {
            economy.difficultyMultipliers[i] = dm[i].toDouble();
        }
        economy.multiplayerMultiplier = e["multiplayerMultiplier"].toDouble();
        {
            const QJsonObject up = e["upgradePrices"].toObject();
            const char* partKeys[kUpgradePartCount] = {"tyres", "brakes", "aero", "engine"};
            for (int part = 0; part < kUpgradePartCount; ++part) {
                const QJsonArray prices = up[partKeys[part]].toArray();
                if (prices.size() != kUpgradeLevels) {
                    qFatal("GameData: economy.json upgradePrices.%s must list %d prices", partKeys[part], kUpgradeLevels);
                }
                for (int lv = 0; lv < kUpgradeLevels; ++lv) {
                    economy.upgradePrices[part][lv] = prices[lv].toInt();
                }
            }
        }
        const QJsonObject mm = e["modeMultipliers"].toObject();
        economy.modeMultipliers[0] = qBound(0.0, mm.value("classic").toDouble(1.0), 1.0);
        economy.modeMultipliers[1] = qBound(0.0, mm.value("timeTrial").toDouble(0.5), 1.0);
        economy.modeMultipliers[2] = qBound(0.0, mm.value("elimination").toDouble(0.9), 1.0);
        economy.modeMultipliers[3] = qBound(0.0, mm.value("drift").toDouble(0.6), 1.0);
        economy.modeMultipliers[4] = qBound(0.0, mm.value("endurance").toDouble(0.9), 1.0);
        economy.modeMultipliers[5] = qBound(0.0, mm.value("championship").toDouble(1.0), 1.0);
    }
};

const Store& store() {
    static const Store s;
    return s;
}

} // namespace

const CarTable kCars;

int upgradePrice(int part, int level) {
    if (part < 0 || part >= kUpgradePartCount || level < 1 || level > kUpgradeLevels) {
        return 0;
    }
    return economy().upgradePrices[part][level - 1];
}

quint64 factoryLiveryMask() {
    quint64 m = 0;
    for (int car = 0; car < kCarCount; ++car) {
        m |= quint64(1) << (car * kLiveriesPerCar);
    }
    return m;
}

qreal upgradeMultiplier(int carIndex, int part, int level) {
    if (level <= 0 || part < 0 || part >= kUpgradePartCount) {
        return 1.0;
    }
    return kCars[qBound(0, carIndex, kCarCount - 1)].upgrade[part][qBound(0, level, kUpgradeLevels) - 1];
}
const EngineTable kEngines;
const IntTable kCarDisplayOrder;

const CarSpec& CarTable::operator[](int i) const { return store().cars[i]; }
const EngineSpec& EngineTable::operator[](int i) const { return store().engines[i]; }
int IntTable::operator[](int i) const { return store().displayOrder[i]; }
const TrackMeta& trackMeta(TrackTheme theme) { return store().tracks[qBound(0, int(theme), 3)]; }
const DriverData& driverData() { return store().drivers; }
const EconomyData& economy() { return store().economy; }
const QVector<AchievementDefData>& achievementData() { return store().achievements; }
const FeelData& feel() { return store().feel; }
const TyreFuelData& tyreFuel() { return store().tyres; }
