#ifndef PLAYERPROFILE_H
#define PLAYERPROFILE_H

#include <QString>
#include <QStringList>
#include <QtGlobal>
#include "GameData.h"

// =====================================================================
//  APEX VELOCITY - User Account & SQLite Database Profile Manager
//  Stores user accounts (username, PBKDF2-HMAC-SHA256 password hash, coins,
//  unlocked cars, unlocked engines, and race history) in a real SQLite
//  relational database (apex_accounts.db).
// =====================================================================
class PlayerProfile {
public:
    static constexpr int kStartingCoins = 500;

    static QString databaseFilePath();

    void load();
    void save() const;
    void resetToDefaults();

    // User Account Authentication (SQLite Database backed)
    bool registerAccount(const QString& user, const QString& password, QString& outError);
    bool loginAccount(const QString& user, const QString& password, QString& outError);
    void logout();

    // Guest play (plan G2): a reserved local account ("Guest") so progress is kept without registering. It cannot
    // be signed in to or registered through the normal forms, and it never goes online.
    static constexpr const char* kGuestName = "Guest";
    bool loginGuest();
    bool isGuest() const { return isLoggedIn && username.compare(QLatin1String(kGuestName), Qt::CaseInsensitive) == 0; }
    QStringList listRegisteredUsernames() const;

    bool ownsCar(int idx) const { return idx >= 0 && idx < 32 && (ownedCars & (1u << idx)); }
    bool ownsEngine(int idx) const { return idx >= 0 && idx < 32 && (ownedEngines & (1u << idx)); }

    // Returns true on success (deducts coins, unlocks item, and updates SQLite DB)
    bool buyCar(int idx);
    bool buyEngine(int idx);

    // Garage (plan D13). Upgrades are bought one level at a time, only for cars the player owns, and never go back.
    // Liveries are bought (or earned with wins) once and can then be switched freely.
    int upgradeLevel(int car, int part) const;
    CarUpgrades upgradesFor(int car) const;
    int nextUpgradePrice(int car, int part) const; // 0 when maxed out or invalid
    bool buyUpgrade(int car, int part);
    bool ownsLivery(int car, int idx) const;
    bool liveryUnlocked(int car, int idx) const; // owned, or free to claim: enough wins and no price
    bool buyLivery(int car, int idx);            // pays the price when there is one; false when not allowed or not affordable
    bool equipLivery(int car, int idx);          // owned liveries only
    int equippedLivery(int car) const { return (car >= 0 && car < kCarCount) ? carLivery[car] : 0; }

    void addCoins(int amount);
    void recordRace(int position, int coinsEarned);

    bool isLoggedIn = false;
    QString username; // Logged-in account username
    int coins = kStartingCoins;
    quint32 ownedCars = 1u;    // bit 0 = APEX GT-R
    quint32 ownedEngines = 1u; // bit 0 = STREET I4
    int selectedCar = 0;
    int selectedEngine = 0;
    int carUpgradeLevel[kCarCount][kUpgradePartCount] = {};
    quint64 ownedLiveries = 0u; // bit car * kLiveriesPerCar + livery; the factory bits are always set (see load)
    int carLivery[kCarCount] = {}; // the equipped livery of each car
    int racesCompleted = 0;
    int wins = 0;
    int podiums = 0;
    qint64 totalEarned = 0;
    QString driverName;
    QString relayServer; // "host:port" of the online relay server

private:
    bool m_guestLoginInProgress = false;
    static void ensureDatabaseInitialized();
    void loadGarage(const QString& user);
    // Legacy salted single-round SHA-256 (rows created before PBKDF2). Only used to verify and upgrade.
    static QString hashPasswordWithSalt(const QString& salt, const QString& password);
    // "pbkdf2_sha256$<iterations>$<salt_b64>$<hash_b64>", the same format the relay server uses.
    static QString encodePbkdf2(const QString& password);
    static bool verifyPassword(const QString& stored, const QString& legacySalt, const QString& password);
    static bool needsUpgrade(const QString& stored);
    static int pbkdf2Iterations();
};

#endif // PLAYERPROFILE_H
