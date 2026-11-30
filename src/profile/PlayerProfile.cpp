#include "PlayerProfile.h"
#include "GameData.h"
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QCryptographicHash>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QRegularExpression>
#include <QSet>

static const char* kDbConnName = "ApexVelocityAccountsConnection";

QString PlayerProfile::databaseFilePath() {
    // APEX_DB_PATH lets tests (and power users) point at a separate database file.
    const QString override = qEnvironmentVariable("APEX_DB_PATH");
    if (!override.isEmpty()) {
        return override;
    }
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        return appDir + QStringLiteral("/apex_accounts.db");
    }
    return QDir::currentPath() + QStringLiteral("/apex_accounts.db");
}

void PlayerProfile::ensureDatabaseInitialized() {
    QSqlDatabase db;
    if (QSqlDatabase::contains(QLatin1String(kDbConnName))) {
        db = QSqlDatabase::database(QLatin1String(kDbConnName));
    } else {
        db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QLatin1String(kDbConnName));
        db.setDatabaseName(databaseFilePath());
    }

    if (!db.isOpen()) {
        if (!db.open()) {
            qWarning() << "[DB ERROR] Failed to open SQLite database:" << db.lastError().text();
            return;
        }
    }

    QSqlQuery q(db);
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS users ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  username TEXT UNIQUE NOT NULL COLLATE NOCASE,"
        "  password_salt TEXT NOT NULL,"
        "  password_hash TEXT NOT NULL,"
        "  coins INTEGER NOT NULL DEFAULT 500,"
        "  owned_cars INTEGER NOT NULL DEFAULT 1,"
        "  owned_engines INTEGER NOT NULL DEFAULT 1,"
        "  selected_car INTEGER NOT NULL DEFAULT 0,"
        "  selected_engine INTEGER NOT NULL DEFAULT 0,"
        "  races_completed INTEGER NOT NULL DEFAULT 0,"
        "  wins INTEGER NOT NULL DEFAULT 0,"
        "  podiums INTEGER NOT NULL DEFAULT 0,"
        "  total_earned INTEGER NOT NULL DEFAULT 500,"
        "  relay_server TEXT DEFAULT '',"
        "  created_at TEXT NOT NULL,"
        "  last_login_at TEXT NOT NULL"
        ");"));

    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS race_history ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  username TEXT NOT NULL COLLATE NOCASE,"
        "  position INTEGER NOT NULL,"
        "  coins_earned INTEGER NOT NULL,"
        "  car_id INTEGER NOT NULL,"
        "  engine_id INTEGER NOT NULL,"
        "  played_at TEXT NOT NULL"
        ");"));

    // Garage columns (plan D13), added to databases made before them. Empty text means stock and factory paint.
    QSet<QString> have;
    if (q.exec(QStringLiteral("PRAGMA table_info(users)"))) {
        while (q.next()) {
            have.insert(q.value(1).toString());
        }
    }
    if (!have.contains(QStringLiteral("car_upgrades"))) {
        q.exec(QStringLiteral("ALTER TABLE users ADD COLUMN car_upgrades TEXT NOT NULL DEFAULT ''"));
    }
    if (!have.contains(QStringLiteral("owned_liveries"))) {
        q.exec(QStringLiteral("ALTER TABLE users ADD COLUMN owned_liveries INTEGER NOT NULL DEFAULT 0"));
    }
    if (!have.contains(QStringLiteral("car_liveries"))) {
        q.exec(QStringLiteral("ALTER TABLE users ADD COLUMN car_liveries TEXT NOT NULL DEFAULT ''"));
    }
}

namespace {
// "1,0,2,..." with `count` ints each in 0..hi; anything else reads as all zeros (a damaged or older row means stock).
QVector<int> parseIntList(const QString& text, int count, int hi) {
    QVector<int> out(count, 0);
    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() != count) {
        return out;
    }
    QVector<int> vals;
    for (const QString& p : parts) {
        bool ok = false;
        const int v = p.toInt(&ok);
        if (!ok || v < 0 || v > hi) {
            return out;
        }
        vals.append(v);
    }
    return vals;
}
QString joinInts(const int* v, int n) {
    QStringList parts;
    for (int i = 0; i < n; ++i) {
        parts << QString::number(v[i]);
    }
    return parts.join(QLatin1Char(','));
}
} // namespace

// Reads the garage columns of the signed-in account into the profile.
void PlayerProfile::loadGarage(const QString& user) {
    QSqlDatabase db = QSqlDatabase::database(QLatin1String(kDbConnName));
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT car_upgrades, owned_liveries, car_liveries FROM users WHERE username = :u COLLATE NOCASE"));
    q.bindValue(QStringLiteral(":u"), user);
    QString up, eq;
    quint64 owned = 0;
    if (q.exec() && q.next()) {
        up = q.value(0).toString();
        owned = q.value(1).toULongLong();
        eq = q.value(2).toString();
    }
    const QVector<int> levels = parseIntList(up, kCarCount * kUpgradePartCount, kUpgradeLevels);
    for (int car = 0; car < kCarCount; ++car) {
        for (int part = 0; part < kUpgradePartCount; ++part) {
            carUpgradeLevel[car][part] = levels[car * kUpgradePartCount + part];
        }
    }
    const quint64 limit = (kCarCount * kLiveriesPerCar >= 64) ? ~quint64(0) : ((quint64(1) << (kCarCount * kLiveriesPerCar)) - 1u);
    ownedLiveries = (owned | factoryLiveryMask()) & limit;
    const QVector<int> equipped = parseIntList(eq, kCarCount, kLiveriesPerCar - 1);
    for (int car = 0; car < kCarCount; ++car) {
        carLivery[car] = ownsLivery(car, equipped[car]) ? equipped[car] : 0;
    }
}

QString PlayerProfile::hashPasswordWithSalt(const QString& salt, const QString& password) {
    QByteArray payload = (salt + QStringLiteral(":APEX_AUTH_v1:") + password).toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
}

namespace {
constexpr int kPbkdf2DefaultIterations = 600000;
const QLatin1String kPbkdf2Prefix("pbkdf2_sha256");

bool constantTimeEquals(const QByteArray& a, const QByteArray& b) {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
    }
    return diff == 0;
}
} // namespace

int PlayerProfile::pbkdf2Iterations() {
    // APEX_PBKDF2_ITERATIONS exists only so the test suite is fast; production uses the default.
    bool ok = false;
    const int fromEnv = qEnvironmentVariable("APEX_PBKDF2_ITERATIONS").toInt(&ok);
    return (ok && fromEnv > 0) ? fromEnv : kPbkdf2DefaultIterations;
}

QString PlayerProfile::encodePbkdf2(const QString& password) {
    // Salts are security-sensitive: use the system RNG, never QRandomGenerator::global().
    QByteArray salt(16, Qt::Uninitialized);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(salt.data()), salt.size() / 4);
    const int iterations = pbkdf2Iterations();
    const QByteArray digest = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, password.toUtf8(), salt, iterations, 32);
    return QStringLiteral("%1$%2$%3$%4").arg(kPbkdf2Prefix).arg(iterations).arg(QString::fromLatin1(salt.toBase64()), QString::fromLatin1(digest.toBase64()));
}

bool PlayerProfile::needsUpgrade(const QString& stored) {
    const QStringList parts = stored.split(QLatin1Char('$'));
    if (parts.size() != 4 || parts[0] != kPbkdf2Prefix) {
        return true;
    }
    return parts[1].toInt() < pbkdf2Iterations();
}

bool PlayerProfile::verifyPassword(const QString& stored, const QString& legacySalt, const QString& password) {
    const QStringList parts = stored.split(QLatin1Char('$'));
    if (parts.size() == 4 && parts[0] == kPbkdf2Prefix) {
        bool ok = false;
        const int iterations = parts[1].toInt(&ok);
        const QByteArray salt = QByteArray::fromBase64(parts[2].toLatin1());
        const QByteArray expected = QByteArray::fromBase64(parts[3].toLatin1());
        if (!ok || iterations <= 0 || salt.isEmpty() || expected.isEmpty()) {
            return false;
        }
        const QByteArray actual = QPasswordDigestor::deriveKeyPbkdf2(
            QCryptographicHash::Sha256, password.toUtf8(), salt, iterations, expected.size());
        return constantTimeEquals(actual, expected);
    }
    return constantTimeEquals(hashPasswordWithSalt(legacySalt, password).toLatin1(), stored.toLatin1());
}

void PlayerProfile::resetToDefaults() {
    coins = kStartingCoins;
    ownedCars = 1u;
    ownedEngines = 1u;
    selectedCar = 0;
    selectedEngine = 0;
    racesCompleted = 0;
    wins = 0;
    podiums = 0;
    totalEarned = kStartingCoins;
    for (auto& car : carUpgradeLevel) {
        for (int& lv : car) {
            lv = 0;
        }
    }
    ownedLiveries = factoryLiveryMask();
    for (int& l : carLivery) {
        l = 0;
    }
}

void PlayerProfile::load() {
    ensureDatabaseInitialized();
    resetToDefaults();
    // Account starts logged out until the user authenticates with username + password
    isLoggedIn = false;
    username.clear();
}

bool PlayerProfile::registerAccount(const QString& user, const QString& password, QString& outError) {
    ensureDatabaseInitialized();
    QString cleanUser = user.trimmed();
    if (cleanUser.compare(QLatin1String(kGuestName), Qt::CaseInsensitive) == 0) {
        outError = QStringLiteral("'Guest' is reserved. Please choose another name.");
        return false;
    }
    // Same rules as the relay server (plan S1): 3-20 letters, digits, '_' or '-'; password 8-128 characters.
    static const QRegularExpression kUserRe(QStringLiteral("^[A-Za-z0-9_-]{3,20}$"));
    if (!kUserRe.match(cleanUser).hasMatch()) {
        outError = QStringLiteral("Username must be 3-20 characters: letters, numbers, _ or -.");
        return false;
    }
    if (password.length() < 8 || password.length() > 128) {
        outError = QStringLiteral("Password must be 8-128 characters long.");
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(QLatin1String(kDbConnName));
    if (!db.isOpen()) {
        outError = QStringLiteral("Database connection is not open.");
        return false;
    }

    // Check if username already exists
    {
        QSqlQuery checkQ(db);
        checkQ.prepare(QStringLiteral("SELECT id FROM users WHERE username = :u COLLATE NOCASE"));
        checkQ.bindValue(QStringLiteral(":u"), cleanUser);
        if (checkQ.exec() && checkQ.next()) {
            outError = QString("Username '%1' is already registered. Click [LOGIN TO ACCOUNT] to sign in!").arg(cleanUser);
            return false;
        }
    }

    // The salt lives inside the encoded hash string; the legacy salt column stays empty.
    const QString salt = QStringLiteral(""); // non-null empty: a null QString would bind as SQL NULL
    const QString passHash = encodePbkdf2(password);
    QString nowIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    resetToDefaults();

    QSqlQuery ins(db);
    ins.prepare(QStringLiteral(
        "INSERT INTO users ("
        "  username, password_salt, password_hash, coins, owned_cars, owned_engines,"
        "  selected_car, selected_engine, races_completed, wins, podiums, total_earned,"
        "  relay_server, created_at, last_login_at"
        ") VALUES ("
        "  :u, :salt, :hash, :coins, :oc, :oe, :sc, :se, 0, 0, 0, :te, :relay, :now, :now"
        ")"));
    ins.bindValue(QStringLiteral(":u"), cleanUser);
    ins.bindValue(QStringLiteral(":salt"), salt);
    ins.bindValue(QStringLiteral(":hash"), passHash);
    ins.bindValue(QStringLiteral(":coins"), coins);
    ins.bindValue(QStringLiteral(":oc"), ownedCars);
    ins.bindValue(QStringLiteral(":oe"), ownedEngines);
    ins.bindValue(QStringLiteral(":sc"), selectedCar);
    ins.bindValue(QStringLiteral(":se"), selectedEngine);
    ins.bindValue(QStringLiteral(":te"), totalEarned);
    ins.bindValue(QStringLiteral(":relay"), relayServer.isEmpty() ? QStringLiteral("") : relayServer);
    ins.bindValue(QStringLiteral(":now"), nowIso);

    if (!ins.exec()) {
        outError = QString("Database error creating account: %1").arg(ins.lastError().text());
        return false;
    }

    isLoggedIn = true;
    username = cleanUser;
    driverName = cleanUser;
    outError.clear();
    return true;
}

bool PlayerProfile::loginAccount(const QString& user, const QString& password, QString& outError) {
    ensureDatabaseInitialized();
    QString cleanUser = user.trimmed();
    if (!m_guestLoginInProgress && cleanUser.compare(QLatin1String(kGuestName), Qt::CaseInsensitive) == 0) {
        outError = QStringLiteral("'Guest' is a local guest profile. Register your own name to sign in online.");
        return false;
    }
    if (cleanUser.isEmpty() || password.isEmpty()) {
        outError = QStringLiteral("Please enter both Username and Password.");
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(QLatin1String(kDbConnName));
    if (!db.isOpen()) {
        outError = QStringLiteral("Database connection is not open.");
        return false;
    }

    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT username, password_salt, password_hash, coins, owned_cars, owned_engines,"
        "       selected_car, selected_engine, races_completed, wins, podiums, total_earned, relay_server "
        "FROM users WHERE username = :u COLLATE NOCASE"));
    q.bindValue(QStringLiteral(":u"), cleanUser);

    if (!q.exec() || !q.next()) {
        outError = QString("Account '%1' does not exist. Click [REGISTER NEW ACCOUNT] to create it!").arg(cleanUser);
        return false;
    }

    QString dbUser = q.value(0).toString();
    QString salt = q.value(1).toString();
    QString expectedHash = q.value(2).toString();

    if (!verifyPassword(expectedHash, salt, password)) {
        outError = QString("Invalid password for account '%1'.").arg(dbUser);
        return false;
    }

    // Lazy migration: rehash legacy SHA-256 (or lower-iteration) rows now that we know the password.
    if (needsUpgrade(expectedHash)) {
        QSqlQuery upg(db);
        upg.prepare(QStringLiteral("UPDATE users SET password_hash = :h, password_salt = '' WHERE username = :u COLLATE NOCASE"));
        upg.bindValue(QStringLiteral(":h"), encodePbkdf2(password));
        upg.bindValue(QStringLiteral(":u"), dbUser);
        upg.exec();
    }

    isLoggedIn = true;
    username = dbUser;
    driverName = dbUser;
    coins = q.value(3).toInt();
    ownedCars = q.value(4).toUInt() | 1u;
    ownedEngines = q.value(5).toUInt() | 1u;
    selectedCar = qBound(0, q.value(6).toInt(), kCarCount - 1);
    selectedEngine = qBound(0, q.value(7).toInt(), kEngineCount - 1);
    if (!ownsCar(selectedCar)) {
        selectedCar = 0;
    }
    if (!ownsEngine(selectedEngine)) {
        selectedEngine = 0;
    }
    racesCompleted = q.value(8).toInt();
    wins = q.value(9).toInt();
    podiums = q.value(10).toInt();
    totalEarned = q.value(11).toLongLong();
    relayServer = q.value(12).toString();
    loadGarage(dbUser);

    // Update last_login_at timestamp in database
    QSqlQuery up(db);
    up.prepare(QStringLiteral("UPDATE users SET last_login_at = :now WHERE username = :u COLLATE NOCASE"));
    up.bindValue(QStringLiteral(":now"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    up.bindValue(QStringLiteral(":u"), username);
    up.exec();

    outError.clear();
    return true;
}

bool PlayerProfile::loginGuest() {
    ensureDatabaseInitialized();
    QSqlDatabase db = QSqlDatabase::database(QLatin1String(kDbConnName));
    if (!db.isOpen()) {
        return false;
    }
    // The guest row is created on first use with a fixed local secret. The normal forms refuse the name, so
    // nobody can reach it by typing "Guest", and it is never sent anywhere.
    const QString secret = QStringLiteral("guest-local-profile");
    QSqlQuery check(db);
    check.prepare(QStringLiteral("SELECT id FROM users WHERE username = :u COLLATE NOCASE"));
    check.bindValue(QStringLiteral(":u"), QLatin1String(kGuestName));
    if (!(check.exec() && check.next())) {
        const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        QSqlQuery ins(db);
        ins.prepare(QStringLiteral(
            "INSERT INTO users (username, password_salt, password_hash, coins, owned_cars, owned_engines, selected_car, selected_engine,"
            " races_completed, wins, podiums, total_earned, relay_server, created_at, last_login_at)"
            " VALUES (:u, '', :h, :c, 1, 1, 0, 0, 0, 0, 0, :c, '', :n, :n)"));
        ins.bindValue(QStringLiteral(":u"), QLatin1String(kGuestName));
        ins.bindValue(QStringLiteral(":h"), encodePbkdf2(secret));
        ins.bindValue(QStringLiteral(":c"), kStartingCoins);
        ins.bindValue(QStringLiteral(":n"), now);
        if (!ins.exec()) {
            return false;
        }
    }
    QString err;
    m_guestLoginInProgress = true;
    const bool ok = loginAccount(QLatin1String(kGuestName), secret, err);
    m_guestLoginInProgress = false;
    return ok;
}

void PlayerProfile::logout() {
    if (isLoggedIn) {
        save();
    }
    isLoggedIn = false;
    username.clear();
    driverName.clear();
    resetToDefaults();
}

QStringList PlayerProfile::listRegisteredUsernames() const {
    ensureDatabaseInitialized();
    QStringList list;
    QSqlDatabase db = QSqlDatabase::database(QLatin1String(kDbConnName));
    if (!db.isOpen()) {
        return list;
    }

    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT username FROM users WHERE username <> 'Guest' COLLATE NOCASE ORDER BY last_login_at DESC LIMIT 6"))) {
        while (q.next()) {
            list.append(q.value(0).toString());
        }
    }
    return list;
}

void PlayerProfile::save() const {
    if (!isLoggedIn || username.isEmpty()) {
        return;
    }
    ensureDatabaseInitialized();
    QSqlDatabase db = QSqlDatabase::database(QLatin1String(kDbConnName));
    if (!db.isOpen()) {
        return;
    }

    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "UPDATE users SET "
        "  coins = :coins, "
        "  owned_cars = :oc, "
        "  owned_engines = :oe, "
        "  selected_car = :sc, "
        "  selected_engine = :se, "
        "  races_completed = :rc, "
        "  wins = :w, "
        "  podiums = :p, "
        "  total_earned = :te, "
        "  relay_server = :relay, "
        "  car_upgrades = :up, "
        "  owned_liveries = :ol, "
        "  car_liveries = :cl "
        "WHERE username = :u COLLATE NOCASE"));
    q.bindValue(QStringLiteral(":up"), joinInts(&carUpgradeLevel[0][0], kCarCount * kUpgradePartCount));
    q.bindValue(QStringLiteral(":ol"), ownedLiveries);
    q.bindValue(QStringLiteral(":cl"), joinInts(carLivery, kCarCount));
    q.bindValue(QStringLiteral(":coins"), coins);
    q.bindValue(QStringLiteral(":oc"), ownedCars);
    q.bindValue(QStringLiteral(":oe"), ownedEngines);
    q.bindValue(QStringLiteral(":sc"), selectedCar);
    q.bindValue(QStringLiteral(":se"), selectedEngine);
    q.bindValue(QStringLiteral(":rc"), racesCompleted);
    q.bindValue(QStringLiteral(":w"), wins);
    q.bindValue(QStringLiteral(":p"), podiums);
    q.bindValue(QStringLiteral(":te"), totalEarned);
    q.bindValue(QStringLiteral(":relay"), relayServer.isEmpty() ? QStringLiteral("") : relayServer);
    q.bindValue(QStringLiteral(":u"), username);
    q.exec();
}

bool PlayerProfile::buyCar(int idx) {
    if (idx < 0 || idx >= kCarCount || ownsCar(idx)) {
        return false;
    }
    if (wins < kCars[idx].unlockWins || coins < kCars[idx].price) {
        return false;
    }
    coins -= kCars[idx].price;
    ownedCars |= (1u << idx);
    save();
    return true;
}

bool PlayerProfile::buyEngine(int idx) {
    if (idx < 0 || idx >= kEngineCount || ownsEngine(idx)) {
        return false;
    }
    if (coins < kEngines[idx].price) {
        return false;
    }
    coins -= kEngines[idx].price;
    ownedEngines |= (1u << idx);
    save();
    return true;
}

int PlayerProfile::upgradeLevel(int car, int part) const {
    if (car < 0 || car >= kCarCount || part < 0 || part >= kUpgradePartCount) {
        return 0;
    }
    return carUpgradeLevel[car][part];
}

CarUpgrades PlayerProfile::upgradesFor(int car) const {
    CarUpgrades u;
    for (int part = 0; part < kUpgradePartCount; ++part) {
        u.levels[part] = upgradeLevel(car, part);
    }
    return u;
}

int PlayerProfile::nextUpgradePrice(int car, int part) const {
    const int lv = upgradeLevel(car, part);
    return lv >= kUpgradeLevels ? 0 : upgradePrice(part, lv + 1);
}

bool PlayerProfile::buyUpgrade(int car, int part) {
    if (car < 0 || car >= kCarCount || part < 0 || part >= kUpgradePartCount || !ownsCar(car)) {
        return false;
    }
    const int price = nextUpgradePrice(car, part);
    if (price <= 0 || coins < price) {
        return false;
    }
    coins -= price;
    ++carUpgradeLevel[car][part];
    save();
    return true;
}

bool PlayerProfile::ownsLivery(int car, int idx) const {
    if (car < 0 || car >= kCarCount || idx < 0 || idx >= kLiveriesPerCar) {
        return false;
    }
    return (ownedLiveries >> (car * kLiveriesPerCar + idx)) & 1u;
}

bool PlayerProfile::liveryUnlocked(int car, int idx) const {
    if (ownsLivery(car, idx)) {
        return true;
    }
    if (car < 0 || car >= kCarCount || idx < 0 || idx >= kLiveriesPerCar) {
        return false;
    }
    const LiverySpec& l = kCars[car].liveries[idx];
    return ownsCar(car) && l.price == 0 && wins >= l.unlockWins;
}

bool PlayerProfile::buyLivery(int car, int idx) {
    if (car < 0 || car >= kCarCount || idx < 0 || idx >= kLiveriesPerCar || ownsLivery(car, idx) || !ownsCar(car)) {
        return false;
    }
    const LiverySpec& l = kCars[car].liveries[idx];
    if (wins < l.unlockWins || coins < l.price) {
        return false;
    }
    coins -= l.price;
    ownedLiveries |= quint64(1) << (car * kLiveriesPerCar + idx);
    save();
    return true;
}

bool PlayerProfile::equipLivery(int car, int idx) {
    if (!ownsLivery(car, idx)) {
        return false;
    }
    carLivery[car] = idx;
    save();
    return true;
}

void PlayerProfile::addCoins(int amount) {
    if (amount <= 0) {
        return;
    }
    coins += amount;
    totalEarned += amount;
}

void PlayerProfile::recordRace(int position, int coinsEarned) {
    racesCompleted++;
    if (position == 1) {
        wins++;
    }
    if (position >= 1 && position <= 3) {
        podiums++;
    }
    addCoins(coinsEarned);
    save();

    if (isLoggedIn && !username.isEmpty()) {
        QSqlDatabase db = QSqlDatabase::database(QLatin1String(kDbConnName));
        if (db.isOpen()) {
            QSqlQuery ins(db);
            ins.prepare(QStringLiteral(
                "INSERT INTO race_history (username, position, coins_earned, car_id, engine_id, played_at) "
                "VALUES (:u, :pos, :coins, :car, :eng, :now)"));
            ins.bindValue(QStringLiteral(":u"), username);
            ins.bindValue(QStringLiteral(":pos"), position);
            ins.bindValue(QStringLiteral(":coins"), coinsEarned);
            ins.bindValue(QStringLiteral(":car"), selectedCar);
            ins.bindValue(QStringLiteral(":eng"), selectedEngine);
            ins.bindValue(QStringLiteral(":now"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
            ins.exec();
        }
    }
}
