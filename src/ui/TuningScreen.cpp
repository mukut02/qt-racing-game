#include "GameWindow.h"
#include "GarageStats.h"
#include <QFont>
#include <QPainter>
#include <QtMath>

// Tuning & Paint (plan D13): a turntable of the previewed car, four stat bars that show what the next upgrade would add,
// the four upgrade parts to buy level by level, and the liveries. Reached from the Garage; Esc comes back.

namespace {
enum TuningItem { kCarPick, kStage, kTyres, kBrakes, kAero, kEngine, kLivery, kRace, kBack };
const char* kPartNames[kUpgradePartCount] = {"TYRES", "BRAKES", "AERODYNAMICS", "ENGINE TUNE"};
const char* kPartEffects[kUpgradePartCount] = {"cornering grip", "braking power", "top speed", "acceleration"};

QString coinText(int n) {
    return QLocale(QLocale::English).toString(n);
}
} // namespace

void GameWindow::openTuning() {
    m_tuningOpen = true;
    setMenuScreen(buildTuningScreen(QRect(0, 0, width(), height())), -1); // focus opens on the tyres row
    update();
}

void GameWindow::closeTuning() {
    m_tuningOpen = false;
    showMenuTab(1);
}

void GameWindow::tuningBuyUpgrade(int part) {
    PlayerProfile& prof = m_engine.getProfileMutable();
    const int car = qBound(0, m_previewCarIdx, kCarCount - 1);
    const char* name = kPartNames[part];
    if (!prof.ownsCar(car)) {
        m_garageBannerText = QString("UNLOCK %1 FIRST: UPGRADES ARE FOR CARS YOU OWN").arg(QString::fromUtf8(kCars[car].name));
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.0;
    } else if (prof.upgradeLevel(car, part) >= kUpgradeLevels) {
        m_garageBannerText = QString("%1 IS ALREADY AT LEVEL %2 (MAX)").arg(name).arg(kUpgradeLevels);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 3.0;
    } else {
        const int price = prof.nextUpgradePrice(car, part);
        if (prof.buyUpgrade(car, part)) {
            m_engine.syncGarageFromProfile();
            m_garageBannerText = QString("%1 LEVEL %2 FITTED (-%3 COINS)").arg(name).arg(prof.upgradeLevel(car, part)).arg(coinText(price));
            m_garageBannerIsError = false;
            m_garageBannerTimer = 4.0;
            m_audio.playBeep(1500.0, 0.08);
        } else {
            m_garageBannerText = QString("%1 LEVEL %2 COSTS %3 COINS (NEED %4 MORE)")
                                     .arg(name).arg(prof.upgradeLevel(car, part) + 1).arg(coinText(price)).arg(coinText(price - prof.coins));
            m_garageBannerIsError = true;
            m_garageBannerTimer = 4.5;
        }
    }
    update();
}

void GameWindow::tuningActivateLivery(int idx) {
    PlayerProfile& prof = m_engine.getProfileMutable();
    const int car = qBound(0, m_previewCarIdx, kCarCount - 1);
    const LiverySpec& l = kCars[car].liveries[idx];
    if (!prof.ownsCar(car)) {
        m_garageBannerText = QString("UNLOCK %1 FIRST: PAINT IS FOR CARS YOU OWN").arg(QString::fromUtf8(kCars[car].name));
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.0;
    } else if (prof.ownsLivery(car, idx)) {
        prof.equipLivery(car, idx);
        m_garageBannerText = QString("PAINT APPLIED: %1").arg(QString::fromUtf8(l.name));
        m_garageBannerIsError = false;
        m_garageBannerTimer = 3.0;
    } else if (prof.wins < l.unlockWins) {
        m_garageBannerText = QString("%1 IS EARNED, NOT BOUGHT: WIN %2 RACES (YOU HAVE %3)").arg(QString::fromUtf8(l.name)).arg(l.unlockWins).arg(prof.wins);
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.5;
    } else if (prof.buyLivery(car, idx)) {
        prof.equipLivery(car, idx);
        m_garageBannerText = l.price > 0 ? QString("PAINTED: %1 (-%2 COINS)").arg(QString::fromUtf8(l.name)).arg(coinText(l.price))
                                         : QString("UNLOCKED & PAINTED: %1").arg(QString::fromUtf8(l.name));
        m_garageBannerIsError = false;
        m_garageBannerTimer = 4.0;
        m_audio.playBeep(1500.0, 0.08);
    } else {
        m_garageBannerText = QString("%1 COSTS %2 COINS (NEED %3 MORE)").arg(QString::fromUtf8(l.name)).arg(coinText(l.price)).arg(coinText(l.price - prof.coins));
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.5;
    }
    update();
}

std::unique_ptr<UiScreen> GameWindow::buildTuningScreen(const QRect& area) {
    const int w = area.width();
    auto s = std::make_unique<UiScreen>();
    s->title = "TUNING";
    s->onBack = [this] { m_menuDeferred = [this] { closeTuning(); }; };
    const int contentW = qMin(1160, w - 48);
    const int contentX = (w - contentW) / 2;
    const int rx = contentX + 640, rw = contentW - 640;

    addMenuTabBar(*s, QRect((w - 878) / 2, 53, 878, 28));
    auto* banner = s->add<UiCustom>(false, [this](QPainter& p, const QRect& r, bool) { paintGarageBanner(p, r); });
    banner->rect = QRect(contentX, 90, contentW, 28);

    // The widgets after the banner, in the order of TuningItem (the banner and the tab bar are not counted by it).
    const int base = s->count();
    QStringList carNames;
    for (int i = 0; i < kCarCount; ++i) {
        carNames << QString::fromUtf8(kCars[kCarDisplayOrder[i]].name);
    }
    int pos = 0;
    for (int i = 0; i < kCarCount; ++i) {
        if (kCarDisplayOrder[i] == m_previewCarIdx) {
            pos = i;
        }
    }
    auto* pick = s->add<UiSegmented>("CAR", carNames, pos, [this](int i) { m_previewCarIdx = kCarDisplayOrder[i]; });
    pick->rect = QRect(rx, 150, rw, 34);
    pick->maxVisible = 3; // 14 cars: a sliding window of three names fits the column

    // The turntable: Left and Right turn it by hand, it keeps turning by itself after a pause.
    auto* stage = s->add<UiCustom>(
        true, [this](QPainter& p, const QRect& r, bool focused) { paintTuningStage(p, r, focused); },
        [this](int k, const QString&) {
            if (k == Qt::Key_Left || k == Qt::Key_A) { m_tuningTurn -= 30.0; m_tuningHold = 3.0; return true; }
            if (k == Qt::Key_Right || k == Qt::Key_D) { m_tuningTurn += 30.0; m_tuningHold = 3.0; return true; }
            return false;
        },
        [this](const QPoint&) { m_tuningTurn += 30.0; m_tuningHold = 3.0; return true; });
    stage->label = QStringLiteral("TURNTABLE");
    stage->rect = QRect(contentX, 130, 620, 420);

    for (int part = 0; part < kUpgradePartCount; ++part) {
        auto* b = s->add<UiButton>(QString(), [this, part] { tuningBuyUpgrade(part); });
        b->rect = QRect(rx, 330 + part * 44, rw, 38);
    }
    QStringList liveryNames;
    for (int i = 0; i < kLiveriesPerCar; ++i) {
        liveryNames << QString();
    }
    auto* livery = s->add<UiSegmented>("PAINT", liveryNames, m_engine.getProfile().equippedLivery(m_previewCarIdx));
    livery->rect = QRect(rx, 530, rw, 34);
    livery->onActivate = [this, livery] { tuningActivateLivery(livery->index); };

    auto* race = s->add<UiButton>("RACE WITH THIS BUILD", [this] { startTransitionToRace(false); });
    race->rect = QRect(rx, 600, (rw - 14) / 2, 40);
    auto* back = s->add<UiButton>("BACK TO GARAGE", [this] { m_menuDeferred = [this] { closeTuning(); }; });
    back->rect = QRect(rx + (rw - 14) / 2 + 14, 600, (rw - 14) / 2, 40);
    Q_ASSERT(s->count() - base == kBack - kCarPick + 1);
    Q_UNUSED(base);

    // The stat panel sits between the car picker and the upgrade rows. Not focusable.
    auto* stats = s->add<UiCustom>(false, [this](QPainter& p, const QRect& r, bool) { paintTuningStats(p, r); });
    stats->rect = QRect(rx, 196, rw, 122);
    s->setFocus(base + kTyres);
    return s;
}

// Keeps the labels in step with the profile and the previewed car.
void GameWindow::syncTuning(UiScreen* top) {
    if (!top || top->title != "TUNING") {
        return;
    }
    const PlayerProfile& prof = m_engine.getProfile();
    const int car = qBound(0, m_previewCarIdx, kCarCount - 1);
    // Find widgets by type and order: the picker is the first segmented widget, the livery row the second.
    int btnIndex = 0;
    for (int i = 0; i < top->count(); ++i) {
        if (auto* seg = dynamic_cast<UiSegmented*>(top->widget(i))) {
            if (seg->label == QLatin1String("CAR")) {
                QStringList names;
                for (int k = 0; k < kCarCount; ++k) {
                    names << QString::fromUtf8(kCars[kCarDisplayOrder[k]].name);
                }
                seg->options = names;
                for (int k = 0; k < kCarCount; ++k) {
                    if (kCarDisplayOrder[k] == car) {
                        seg->setIndex(k);
                    }
                }
            } else if (seg->label == QLatin1String("PAINT")) {
                QStringList names;
                for (int l = 0; l < kLiveriesPerCar; ++l) {
                    const LiverySpec& ls = kCars[car].liveries[l];
                    QString state;
                    if (prof.ownsLivery(car, l)) {
                        state = prof.equippedLivery(car) == l ? QStringLiteral("ON") : QStringLiteral("OWN");
                    } else if (ls.price == 0 && ls.unlockWins > 0) {
                        state = prof.wins >= ls.unlockWins ? QStringLiteral("FREE") : QStringLiteral("%1 WINS").arg(ls.unlockWins);
                    } else {
                        state = coinText(ls.price);
                    }
                    names << QString::fromUtf8(ls.name) + QStringLiteral("  ") + state;
                }
                seg->options = names;
            }
        } else if (auto* b = dynamic_cast<UiButton*>(top->widget(i))) {
            if (btnIndex < kUpgradePartCount) {
                const int part = btnIndex;
                const int lv = prof.upgradeLevel(car, part);
                QString text = QString::fromLatin1(kPartNames[part]) + QStringLiteral("   LV %1/%2").arg(lv).arg(kUpgradeLevels);
                if (!prof.ownsCar(car)) {
                    text += QStringLiteral("   (LOCKED CAR)");
                } else if (lv >= kUpgradeLevels) {
                    text += QStringLiteral("   MAX");
                } else {
                    text += QStringLiteral("   NEXT: %1 COINS").arg(coinText(prof.nextUpgradePrice(car, part)));
                }
                b->label = text;
            }
            ++btnIndex;
        }
    }
}

namespace {
// The part whose next level the stat bars preview: the focused upgrade row, or none.
int focusedPart(const UiScreen* top) {
    if (!top) {
        return -1;
    }
    int btn = 0;
    for (int i = 0; i < top->count(); ++i) {
        if (dynamic_cast<UiButton*>(top->widget(i))) {
            if (btn < kUpgradePartCount && top->focusIndex() == i) {
                return btn;
            }
            ++btn;
        }
    }
    return -1;
}
} // namespace

void GameWindow::paintTuningStats(QPainter& p, const QRect& R) {
    const PlayerProfile& prof = m_engine.getProfile();
    const int car = qBound(0, m_previewCarIdx, kCarCount - 1);
    const int engine = prof.ownsCar(car) && car == m_engine.getPlayer().selectedCar ? m_engine.getPlayer().selectedEngine : m_previewEngineIdx;
    const CarUpgrades up = prof.upgradesFor(car);
    const qreal stockBrake = PlayerCar().brakeRate;
    const int part = focusedPart(m_menuUi.top());
    const garage::CarStats now = garage::statsFor(car, engine, up, stockBrake);
    const garage::CarStats next = part >= 0 ? garage::statsAfterNext(car, engine, up, part, stockBrake) : now;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor(11, 16, 26, 240));
    p.setPen(QPen(QColor(0, 220, 255, 120), 1.2));
    p.drawRoundedRect(R, 8, 8);
    struct Row { const char* label; QString value; qreal frac, nextFrac; QColor col; const char* gain; };
    const Row rows[4] = {
        {"TOP SPEED", QString("%1 KM/H").arg(qRound(now.topSpeed)), (now.topSpeed - 170.0) / 70.0, (next.topSpeed - 170.0) / 70.0, QColor(0, 225, 255), "+%1 KM/H"},
        {"ACCELERATION", QString("%1").arg(qRound(now.accel)), (now.accel - 75.0) / 70.0, (next.accel - 75.0) / 70.0, QColor(255, 195, 45), "+%1"},
        {"HANDLING", QString("%1%").arg(qRound(now.handling * 100)), now.handling / 1.5, next.handling / 1.5, QColor(175, 125, 255), "+%1%"},
        {"BRAKING", QString("%1").arg(qRound(now.braking)), now.braking / 120.0, next.braking / 120.0, QColor(255, 120, 110), "+%1"}};
    const qreal gains[4] = {next.topSpeed - now.topSpeed, next.accel - now.accel, (next.handling - now.handling) * 100.0, next.braking - now.braking};
    for (int i = 0; i < 4; ++i) {
        const int y = R.y() + 8 + i * 25;
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(175, 195, 220));
        p.drawText(QRect(R.x() + 14, y, 130, 14), Qt::AlignLeft | Qt::AlignVCenter, rows[i].label);
        const QRect track(R.x() + 150, y + 3, R.width() - 150 - 150, 9);
        p.fillRect(track, QColor(20, 28, 42));
        const int baseW = qRound(track.width() * qBound(0.04, rows[i].frac, 1.0));
        const int nextW = qRound(track.width() * qBound(0.04, rows[i].nextFrac, 1.0));
        p.fillRect(QRect(track.x(), track.y(), baseW, track.height()), rows[i].col);
        if (nextW > baseW) {
            p.fillRect(QRect(track.x() + baseW, track.y(), nextW - baseW, track.height()), QColor(45, 245, 135));
        }
        p.setPen(rows[i].col);
        p.drawText(QRect(track.right() + 8, y, 70, 14), Qt::AlignLeft | Qt::AlignVCenter, rows[i].value);
        if (gains[i] > 0.0005) {
            p.setPen(QColor(60, 250, 145));
            p.drawText(QRect(track.right() + 72, y, 70, 14), Qt::AlignLeft | Qt::AlignVCenter, QString(rows[i].gain).arg(gains[i], 0, 'f', (i == 0 || i == 2) ? 0 : 1));
        }
    }
    if (part >= 0) {
        p.setFont(QFont("Arial", 7));
        p.setPen(QColor(150, 175, 205));
        p.drawText(QRect(R.x() + 14, R.bottom() - 16, R.width() - 28, 14), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("Green is what the next %1 level adds to %2.").arg(QString::fromLatin1(kPartNames[part]).toLower(), kPartEffects[part]));
    }
    p.restore();
}

void GameWindow::paintTuningStage(QPainter& p, const QRect& R, bool focused) {
    const PlayerProfile& prof = m_engine.getProfile();
    const int car = qBound(0, m_previewCarIdx, kCarCount - 1);
    const CarSpec& spec = kCars[car];
    const int livery = prof.equippedLivery(car);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor(11, 16, 26, 246));
    p.setPen(QPen(focused ? QColor(0, 235, 255) : QColor(0, 220, 255, 130), focused ? 2.2 : 1.4));
    p.drawRoundedRect(R, 8, 8);
    p.fillRect(QRect(R.x() + 2, R.y() + 2, R.width() - 4, 3), QColor(255, 210, 65));

    p.setFont(QFont("Arial", 14, QFont::Black));
    p.setPen(Qt::white);
    p.drawText(QRect(R.x(), R.y() + 14, R.width(), 26), Qt::AlignCenter, QString::fromUtf8(spec.name));
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(QColor(255, 215, 70));
    p.drawText(QRect(R.x(), R.y() + 42, R.width(), 16), Qt::AlignCenter,
               QString("%1  •  PAINT: %2").arg(QString::fromUtf8(spec.tagline), QString::fromUtf8(spec.liveries[livery].name)));

    // The floor and its rings
    const QPointF c(R.center().x(), R.bottom() - 70);
    const QColor accent(spec.accentRgb);
    QRadialGradient glow(c, R.width() * 0.5);
    glow.setColorAt(0.0, QColor(accent.red(), accent.green(), accent.blue(), 96));
    glow.setColorAt(1.0, QColor(8, 12, 20, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(c, R.width() * 0.46, 46);
    p.setBrush(QColor(14, 24, 38, 210));
    p.setPen(QPen(accent, 1.8));
    p.drawEllipse(c, R.width() * 0.36, 26);
    p.setPen(QPen(QColor(255, 220, 85, 130), 1.0));
    p.drawEllipse(c, R.width() * 0.28, 17);

    // The car: side and end sprites, cross-faded by the turntable angle.
    const garage::TurntableView v = garage::turntable(m_tuningTurn);
    RasterAssets& assets = RasterAssets::instance();
    const QImage& side = assets.getLiverySide(car, livery, v.sideFacingLeft);
    const QImage& end = v.endIsRear ? assets.getLiveryVehicle(car, livery, true, false, false, false)
                                    : assets.getLiveryVehicle(car, livery, false, false, false, false);
    const qreal baseY = c.y() - 12;
    auto drawScaled = [&](const QImage& img, qreal fullW, qreal fullH, qreal scaleX, qreal alpha) {
        if (alpha <= 0.01 || scaleX <= 0.02) {
            return;
        }
        p.save();
        p.setOpacity(alpha);
        const qreal ww = fullW * scaleX;
        p.drawImage(QRectF(c.x() - ww / 2.0, baseY - fullH, ww, fullH), img);
        p.restore();
    };
    drawScaled(side, 420.0, 176.0, v.sideScale, qMax(v.sideAlpha, v.sideScale > 0.95 ? 1.0 : 0.0));
    drawScaled(end, 270.0, 212.0, v.endScale, v.endAlpha);

    p.setFont(QFont("Arial", 7));
    p.setPen(QColor(150, 175, 205));
    p.drawText(QRect(R.x(), R.bottom() - 26, R.width(), 16), Qt::AlignCenter, "LEFT / RIGHT turn the car   •   UP / DOWN choose upgrades and paint   •   ENTER buys or applies");
    p.restore();
}
