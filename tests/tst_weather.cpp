#include <QImage>
#include <QPixmap>
#include <QtTest>

#include "GameWindow.h"

// D9: rain lowers grip and brings the wipers, fog changes the picture, and clear weather changes nothing.
class TstWeather : public QObject {
    Q_OBJECT

    static GameEngine* engine(Weather w) {
        auto* e = new GameEngine;
        e->setTrackTheme(THEME_SUNSET_COAST);
        e->setSeed(1);
        e->setWeather(w);
        e->resetPlayer();
        e->getTrafficMutable().clear();
        e->getPlayerMutable().adasEnabled = false;
        return e;
    }
    static qreal sidewaysAfterHoldingRight(Weather w) {
        QScopedPointer<GameEngine> e(engine(w));
        for (int i = 0; i < 60; ++i) {
            InputFrame f;
            f.set(InputFrame::SteerRight, true);
            e->setInput(f);
            e->getPlayerMutable().speed = 125.0;
            e->update(GameEngine::kSimDt);
        }
        return e->getPlayer().x;
    }
    static qreal speedAfterBraking(Weather w) {
        QScopedPointer<GameEngine> e(engine(w));
        e->getPlayerMutable().speed = 200.0;
        for (int i = 0; i < 120; ++i) {
            InputFrame f;
            f.set(InputFrame::Brake, true);
            e->setInput(f);
            e->update(GameEngine::kSimDt);
        }
        return e->getPlayer().speed;
    }
    static QImage shot(Weather w, bool thirdPerson = false) {
        GameWindow win;
        win.skipOnboarding();
        win.resize(1280, 720);
        win.setShowMainMenu(false);
        win.getEngine().setTrackTheme(THEME_SUNSET_COAST);
        win.getEngine().setTimeOfDay(TIME_DAY);
        win.getEngine().setWeather(w);
        PlayerCar& p = win.getEngine().getPlayerMutable();
        p.thirdPersonView = thirdPerson;
        p.worldZ = 9000.0;
        p.speed = 140.0;
        QPixmap px(1280, 720);
        win.render(&px);
        const QImage img = px.toImage();
        if (qEnvironmentVariableIsSet("APEX_SHOT_DIR")) img.save(QString("%1/weather_%2_%3.png").arg(qEnvironmentVariable("APEX_SHOT_DIR")).arg(int(w)).arg(thirdPerson ? "chase" : "cockpit"));
        return img;
    }
    static qreal differingFraction(const QImage& a, const QImage& b) {
        int diff = 0, total = 0;
        for (int y = 60; y < a.height() - 60; y += 3) {
            for (int x = 0; x < a.width(); x += 3) {
                ++total;
                const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
                if (qAbs(qRed(p) - qRed(q)) + qAbs(qGreen(p) - qGreen(q)) + qAbs(qBlue(p) - qBlue(q)) > 24) ++diff;
            }
        }
        return qreal(diff) / total;
    }

private slots:
    void clearWeatherChangesNothing() {
        QScopedPointer<GameEngine> e(engine(WEATHER_CLEAR));
        QCOMPARE(e->weatherGrip(), 1.0);
        QVERIFY(!e->getPlayer().wipersActive);
    }

    // The steering term is scaled by 0.8; the small sideways push from the slip angle is not, so the total is a bit above 0.8.
    void rainCutsSteeringAuthority() {
        const qreal clear = sidewaysAfterHoldingRight(WEATHER_CLEAR);
        const qreal rain = sidewaysAfterHoldingRight(WEATHER_RAIN);
        QVERIFY(clear > 0.2);
        QVERIFY2(rain / clear > 0.78 && rain / clear < 0.90, qPrintable(QString::number(rain / clear)));
    }

    void rainLengthensBraking() {
        QVERIFY2(speedAfterBraking(WEATHER_RAIN) > speedAfterBraking(WEATHER_CLEAR) + 5.0, "braking should be weaker on a wet road");
    }

    void wipersComeOnWithRainAndGoOffWithout() {
        QScopedPointer<GameEngine> e(engine(WEATHER_CLEAR));
        e->setWeather(WEATHER_RAIN);
        QVERIFY(e->getPlayer().wipersActive);
        e->setWeather(WEATHER_FOG);
        QVERIFY(!e->getPlayer().wipersActive);
        e->setWeather(WEATHER_RAIN);
        e->resetPlayer(); // a new race in the rain keeps them on
        QVERIFY(e->getPlayer().wipersActive);
    }

    void fogChangesTheCockpitPicture() {
        QVERIFY2(differingFraction(shot(WEATHER_CLEAR), shot(WEATHER_FOG)) > 0.05, "fog should visibly thicken the distance");
    }

    void rainChangesTheCockpitAndTheChasePictures() {
        QVERIFY(differingFraction(shot(WEATHER_CLEAR), shot(WEATHER_RAIN)) > 0.004);
        QVERIFY(differingFraction(shot(WEATHER_CLEAR, true), shot(WEATHER_RAIN, true)) > 0.001); // spray behind the car
    }
};

QTEST_MAIN(TstWeather)
#include "tst_weather.moc"
