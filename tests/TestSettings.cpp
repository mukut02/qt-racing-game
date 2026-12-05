// Built into every test. The tests have no organisation name of their own, and without one QSettings stores nothing on
// Windows (its native store is the registry). An INI file under a throw-away folder behaves the same on every system and
// never touches the player's real settings.
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>

static void useThrowAwaySettings() {
    static QTemporaryDir dir;
    QCoreApplication::setOrganizationName(QStringLiteral("ApexTest"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
}
Q_COREAPP_STARTUP_FUNCTION(useThrowAwaySettings)
