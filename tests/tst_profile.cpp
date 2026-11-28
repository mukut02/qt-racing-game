#include <QtTest>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QCryptographicHash>
#include <QDateTime>
#include "PlayerProfile.h"
#include "GameData.h"

// PlayerProfile: accounts, purchases, persistence and password-hash migration.
class TstProfile : public QObject {
    Q_OBJECT

    static QString uniqueUser() {
        static int n = 0;
        return QStringLiteral("prof_%1_%2").arg(QDateTime::currentMSecsSinceEpoch() % 100000000).arg(++n);
    }

    // Reads a column straight from the database file through a separate connection.
    static QString dbValue(const QString& user, const QString& column) {
        const QString conn = QStringLiteral("tst_profile_reader");
        QString value;
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
            db.setDatabaseName(PlayerProfile::databaseFilePath());
            if (db.open()) {
                QSqlQuery q(db);
                q.prepare(QStringLiteral("SELECT %1 FROM users WHERE username = :u COLLATE NOCASE").arg(column));
                q.bindValue(QStringLiteral(":u"), user);
                if (q.exec() && q.next()) value = q.value(0).toString();
            }
        }
        QSqlDatabase::removeDatabase(conn);
        return value;
    }

    static void insertLegacyUser(const QString& user, const QString& password, const QString& salt) {
        const QString conn = QStringLiteral("tst_profile_writer");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
            db.setDatabaseName(PlayerProfile::databaseFilePath());
            QVERIFY(db.open());
            const QByteArray payload = (salt + QStringLiteral(":APEX_AUTH_v1:") + password).toUtf8();
            const QString legacyHash = QString::fromLatin1(
                QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
            QSqlQuery q(db);
            q.prepare(QStringLiteral(
                "INSERT INTO users (username, password_salt, password_hash, coins, created_at, last_login_at) "
                "VALUES (:u, :s, :h, 321, 'x', 'x')"));
            q.bindValue(QStringLiteral(":u"), user);
            q.bindValue(QStringLiteral(":s"), salt);
            q.bindValue(QStringLiteral(":h"), legacyHash);
            QVERIFY2(q.exec(), "legacy row insert failed");
        }
        QSqlDatabase::removeDatabase(conn);
    }

private slots:
    void initTestCase() {
        PlayerProfile p;
        p.load();   // creates the schema
    }

    void registerThenLoginRoundTrip() {
        PlayerProfile p;
        const QString user = uniqueUser();
        QString err;
        QVERIFY2(p.registerAccount(user, "TurboPass99", err), qPrintable(err));
        p.logout();
        PlayerProfile again;
        QVERIFY2(again.loginAccount(user, "TurboPass99", err), qPrintable(err));
        QCOMPARE(again.coins, PlayerProfile::kStartingCoins);
    }

    void buyCarWithEnoughCoins() {
        PlayerProfile p;
        QString err;
        QVERIFY2(p.registerAccount(uniqueUser(), "TurboPass99", err), qPrintable(err));
        const int price = kCars[2].price;
        p.addCoins(price);
        const int before = p.coins;
        QVERIFY(p.buyCar(2));
        QVERIFY(p.ownsCar(2));
        QCOMPARE(p.coins, before - price);
    }

    void buyCarWithTooFewCoinsIsRejected() {
        PlayerProfile p;
        QString err;
        QVERIFY2(p.registerAccount(uniqueUser(), "TurboPass99", err), qPrintable(err));
        QVERIFY(kCars[1].price > p.coins);
        QVERIFY(!p.buyCar(1));
        QVERIFY(!p.ownsCar(1));
        QCOMPARE(p.coins, PlayerProfile::kStartingCoins);
    }

    void cannotBuyTheSameCarTwice() {
        PlayerProfile p;
        QString err;
        QVERIFY2(p.registerAccount(uniqueUser(), "TurboPass99", err), qPrintable(err));
        p.addCoins(kCars[2].price * 2);
        QVERIFY(p.buyCar(2));
        const int coins = p.coins;
        QVERIFY(!p.buyCar(2));
        QCOMPARE(p.coins, coins);
    }

    void unlockMaskPersistsAcrossReload() {
        const QString user = uniqueUser();
        QString err;
        quint32 cars = 0, engines = 0;
        {
            PlayerProfile p;
            QVERIFY2(p.registerAccount(user, "TurboPass99", err), qPrintable(err));
            p.addCoins(kCars[2].price + kEngines[1].price);
            QVERIFY(p.buyCar(2));
            QVERIFY(p.buyEngine(1));
            cars = p.ownedCars;
            engines = p.ownedEngines;
            p.logout();
        }
        PlayerProfile reloaded;
        QVERIFY2(reloaded.loginAccount(user, "TurboPass99", err), qPrintable(err));
        QCOMPARE(reloaded.ownedCars, cars);
        QCOMPARE(reloaded.ownedEngines, engines);
    }

    void newAccountsUsePbkdf2() {
        const QString user = uniqueUser();
        PlayerProfile p;
        QString err;
        QVERIFY2(p.registerAccount(user, "TurboPass99", err), qPrintable(err));
        const QString stored = dbValue(user, "password_hash");
        QVERIFY2(stored.startsWith("pbkdf2_sha256$"), qPrintable(stored));
        QCOMPARE(stored.split('$').size(), 4);
    }

    void legacySha256AccountLogsInAndIsUpgraded() {
        const QString user = uniqueUser();
        insertLegacyUser(user, "hunter22", "cafebabe");
        QCOMPARE(dbValue(user, "password_hash").size(), 64);

        PlayerProfile p;
        QString err;
        QVERIFY2(p.loginAccount(user, "hunter22", err), qPrintable(err));
        QCOMPARE(p.coins, 321);
        QVERIFY(dbValue(user, "password_hash").startsWith("pbkdf2_sha256$"));

        p.logout();
        QVERIFY2(p.loginAccount(user, "hunter22", err), qPrintable(err));   // still works afterwards
    }

    void legacyAccountWithWrongPasswordIsNotUpgraded() {
        const QString user = uniqueUser();
        insertLegacyUser(user, "hunter22", "cafebabe");
        PlayerProfile p;
        QString err;
        QVERIFY(!p.loginAccount(user, "not-it", err));
        QCOMPARE(dbValue(user, "password_hash").size(), 64);
    }

    void registrationRulesMatchTheServer_data() {
        QTest::addColumn<QString>("user");
        QTest::addColumn<QString>("password");
        QTest::addColumn<bool>("ok");
        QTest::newRow("valid")          << "Racer_1-x"          << "longenough1"   << true;
        QTest::newRow("short name")     << "ab"                 << "longenough1"   << false;
        QTest::newRow("long name")      << QString(21, 'a')     << "longenough1"   << false;
        QTest::newRow("space in name")  << "has space"          << "longenough1"   << false;
        QTest::newRow("short password") << "Racer_2"            << "1234567"       << false;
        QTest::newRow("long password")  << "Racer_3"            << QString(129, 'x') << false;
        QTest::newRow("max password")   << "Racer_4"            << QString(128, 'x') << true;
    }
    void registrationRulesMatchTheServer() {
        QFETCH(QString, user);
        QFETCH(QString, password);
        QFETCH(bool, ok);
        PlayerProfile p;
        QString err;
        // Make the valid rows unique across test runs that share a database file.
        if (ok) user += QString::number(QDateTime::currentMSecsSinceEpoch() % 100000);
        if (ok && user.size() > 20) user.truncate(20);
        QCOMPARE(p.registerAccount(user, password, err), ok);
        if (!ok) QVERIFY(!err.isEmpty());
    }

    void identicalPasswordsGetDifferentSalts() {
        PlayerProfile p;
        QString err;
        const QString a = uniqueUser();
        const QString b = uniqueUser();
        QVERIFY2(p.registerAccount(a, "SamePassword1", err), qPrintable(err));
        p.logout();
        QVERIFY2(p.registerAccount(b, "SamePassword1", err), qPrintable(err));
        QVERIFY(dbValue(a, "password_hash") != dbValue(b, "password_hash"));
    }
};

QTEST_MAIN(TstProfile)
#include "tst_profile.moc"
