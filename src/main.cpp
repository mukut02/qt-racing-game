#include <QApplication>
#include <QCoreApplication>
#include "GameWindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("ApexVelocityRacing");
    app.setOrganizationName("AntigravityGames");

    GameWindow window;
    // --benchmark [seconds] [file.csv]: run a fixed seeded race, write a frame-time summary and exit.
    const QStringList args = QCoreApplication::arguments();
    const int bi = args.indexOf(QStringLiteral("--benchmark"));
    if (bi >= 0) {
        const double seconds = (bi + 1 < args.size()) ? args[bi + 1].toDouble() : 10.0;
        const QString path = (bi + 2 < args.size()) ? args[bi + 2] : QStringLiteral("benchmark.csv");
        window.startBenchmark(seconds > 0 ? seconds : 10.0, path);
    }
    window.show();

    return app.exec();
}
