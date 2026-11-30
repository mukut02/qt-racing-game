#include "GameWindow.h"
#include "GarageStats.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QFont>
#include <QRandomGenerator>
#include <QInputDialog>
#include <QtMath>

void GameWindow::selectTrack(TrackTheme theme) {
    m_engine.setTrackTheme(theme);
    NetworkManager::instance().notifyTrackChange(
        static_cast<int>(theme),
        static_cast<int>(m_engine.getTimeOfDay()));
    if (NetworkManager::instance().isConnected()) {
        NetworkManager::instance().resetPeersToStartingGrid(m_engine);
    }
}

void GameWindow::handleCarSelectionOrPurchase(int carIdx) {
    carIdx = qBound(0, carIdx, kCarCount - 1);
    m_previewCarIdx = carIdx;
    PlayerProfile& prof = m_engine.getProfileMutable();
    const CarSpec& spec = kCars[carIdx];

    if (prof.ownsCar(carIdx)) {
        m_engine.setSelectedCar(carIdx);
        NetworkManager::instance().notifyCarChange(carIdx);
        m_garageBannerText = QString("CHASSIS EQUIPPED: %1  —  %2").arg(spec.name).arg(spec.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 4.0;
    } else if (prof.buyCar(carIdx)) {
        m_engine.setSelectedCar(carIdx);
        NetworkManager::instance().notifyCarChange(carIdx);
        m_garageBannerText = QString("UNLOCKED & EQUIPPED: %1 (-%2 COINS)!  %3")
                                 .arg(spec.name)
                                 .arg(spec.price)
                                 .arg(spec.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 5.0;
    } else if (prof.wins < spec.unlockWins) {
        m_garageBannerText = QString("LOCKED SUPERCAR: %1 NEEDS %2 CAREER WINS (YOU HAVE %3) AND %4 COINS")
                                 .arg(spec.name)
                                 .arg(spec.unlockWins)
                                 .arg(prof.wins)
                                 .arg(spec.price);
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.5;
    } else {
        int needed = spec.price - prof.coins;
        m_garageBannerText = QString("LOCKED SUPERCAR: %1 REQUIRES %2 COINS (NEED %3 MORE COINS — RACE TO EARN!)")
                                 .arg(spec.name)
                                 .arg(spec.price)
                                 .arg(needed);
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.5;
    }
    update();
}

void GameWindow::handleEngineSelectionOrPurchase(int engineIdx) {
    engineIdx = qBound(0, engineIdx, kEngineCount - 1);
    m_previewEngineIdx = engineIdx;
    PlayerProfile& prof = m_engine.getProfileMutable();
    const EngineSpec& eng = kEngines[engineIdx];

    if (prof.ownsEngine(engineIdx)) {
        m_engine.setSelectedEngine(engineIdx);
        m_garageBannerText = QString("POWERTRAIN INSTALLED: %1 (%2 HP)  —  %3")
                                 .arg(eng.name)
                                 .arg(eng.horsepower)
                                 .arg(eng.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 4.0;
    } else if (prof.buyEngine(engineIdx)) {
        m_engine.setSelectedEngine(engineIdx);
        m_garageBannerText = QString("UNLOCKED & INSTALLED: %1 (%2 HP, -%3 COINS)!  %4")
                                 .arg(eng.name)
                                 .arg(eng.horsepower)
                                 .arg(eng.price)
                                 .arg(eng.feature);
        m_garageBannerIsError = false;
        m_garageBannerTimer = 5.0;
    } else {
        int needed = eng.price - prof.coins;
        m_garageBannerText = QString("LOCKED POWERTRAIN: %1 REQUIRES %2 COINS (NEED %3 MORE COINS!)")
                                 .arg(eng.name)
                                 .arg(eng.price)
                                 .arg(needed);
        m_garageBannerIsError = true;
        m_garageBannerTimer = 4.5;
    }
    update();
}

namespace {
constexpr int kCardGap = 8;
// The car row shows kCarRowCards of the kCarCount cars at a time, sliding so the previewed car is always on screen
// (stateless: the first card shown depends only on where the preview sits in the display order).
constexpr int kCarRowCards = 4;
int carRowFirst(int previewCarIdx) { return garage::carWindowFirst(previewCarIdx, kCarRowCards); }

// Card i of `n` across the area (the car row shows 4 at a time, the engine row 5).
QRect garageCardRect(const QRect& area, int i, int n) {
    const int cw = (area.width() - (n - 1) * kCardGap) / n;
    return QRect(area.left() + i * (cw + kCardGap), area.top(), cw, area.height());
}
} // namespace

// The Garage (plan G3, B2): the car lineup and the engine lineup, the showroom preview between them, and the actions.
// Left and Right move the preview, Enter equips or buys what is previewed, a click does the same to the card clicked.
std::unique_ptr<UiScreen> GameWindow::buildGarageScreen(const QRect& area) {
    const int w = area.width();
    auto s = std::make_unique<UiScreen>();
    s->title = "GARAGE";
    s->onBack = [this] { m_menuDeferred = [this] { openHome(); }; }; // Esc: back to Home (plan G3)
    const int contentW = qMin(1160, w - 48);
    const int contentX = (w - contentW) / 2;

    addMenuTabBar(*s, QRect((w - 878) / 2, 53, 878, 28));

    auto* banner = s->add<UiCustom>(false, [this](QPainter& p, const QRect& r, bool) { paintGarageBanner(p, r); });
    banner->rect = QRect(contentX, 90, contentW, 28);

    // Car row: 4 cards, Left and Right follow the display order.
    const int carsIndex = s->count(); // the widget about to be added (the banner before it is not focusable)
    const QRect carArea(contentX, 140, contentW, 84);
    auto carRect = std::make_shared<QRect>(carArea);
    auto* cars = s->add<UiCustom>(
        true,
        [this](QPainter& p, const QRect& r, bool focused) { paintCarRow(p, r, focused); },
        [this](int k, const QString&) {
            int pos = 0;
            for (int i = 0; i < kCarCount; ++i) {
                if (kCarDisplayOrder[i] == m_previewCarIdx) {
                    pos = i;
                }
            }
            if (k == Qt::Key_Left || k == Qt::Key_A) {
                m_previewCarIdx = kCarDisplayOrder[qMax(0, pos - 1)];
                return true;
            }
            if (k == Qt::Key_Right || k == Qt::Key_D) {
                m_previewCarIdx = kCarDisplayOrder[qMin(kCarCount - 1, pos + 1)];
                return true;
            }
            if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
                handleCarSelectionOrPurchase(m_previewCarIdx);
                return true;
            }
            return false;
        },
        [this, carRect](const QPoint& pos) {
            const int first = carRowFirst(m_previewCarIdx);
            for (int i = 0; i < kCarRowCards; ++i) {
                if (garageCardRect(*carRect, i, kCarRowCards).contains(pos)) {
                    handleCarSelectionOrPurchase(kCarDisplayOrder[first + i]);
                    return true;
                }
            }
            return false;
        });
    cars->label = QStringLiteral("CARS");
    cars->rect = carArea;

    // The showroom: the car and engine previewed, with their dyno numbers and the prize purse. Not focusable.
    auto* preview = s->add<UiCustom>(false, [this](QPainter& p, const QRect& r, bool) { paintGaragePreview(p, r); });
    preview->rect = QRect(contentX, 234, contentW, 240);

    // Engine row: 5 cards. Left and Right move the preview, Enter installs or buys it.
    const QRect engArea(contentX, 496, contentW, 80);
    auto engRect = std::make_shared<QRect>(engArea);
    auto* engines = s->add<UiCustom>(
        true,
        [this](QPainter& p, const QRect& r, bool focused) { paintEngineRow(p, r, focused); },
        [this](int k, const QString&) {
            if (k == Qt::Key_Left || k == Qt::Key_A) {
                m_previewEngineIdx = qMax(0, m_previewEngineIdx - 1);
                return true;
            }
            if (k == Qt::Key_Right || k == Qt::Key_D) {
                m_previewEngineIdx = qMin(kEngineCount - 1, m_previewEngineIdx + 1);
                return true;
            }
            if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) {
                handleEngineSelectionOrPurchase(m_previewEngineIdx);
                return true;
            }
            return false;
        },
        [this, engRect](const QPoint& pos) {
            for (int e = 0; e < kEngineCount; ++e) {
                if (garageCardRect(*engRect, e, kEngineCount).contains(pos)) {
                    handleEngineSelectionOrPurchase(e);
                    return true;
                }
            }
            return false;
        });
    engines->label = QStringLiteral("ENGINES");
    engines->rect = engArea;

    // The actions: race with this build, back to the circuits, the lighting, and back to Home.
    const int actY = 590, actH = 40, primaryW = 280, sideW = 200, backW = 120, gap = 12;
    const int actX = (w - (primaryW + 3 * sideW + backW + 4 * gap)) / 2;
    auto* race = s->add<UiButton>("RACE WITH THIS BUILD", [this] { startTransitionToRace(false); });
    race->rect = QRect(actX, actY, primaryW, actH);
    auto* tuning = s->add<UiButton>("TUNING & PAINT", [this] { m_menuDeferred = [this] { openTuning(); }; });
    tuning->rect = QRect(actX + primaryW + gap, actY, sideW, actH);
    auto* circuits = s->add<UiButton>("BACK TO CIRCUITS", [this] { m_menuDeferred = [this] { showMenuTab(0); }; });
    circuits->rect = QRect(actX + primaryW + sideW + 2 * gap, actY, sideW, actH);
    auto* light = s->add<UiButton>("AMBIENCE  [N]", [this] {
        m_engine.cycleTimeOfDay();
        NetworkManager::instance().notifyTrackChange(static_cast<int>(m_engine.getCurrentTheme()), static_cast<int>(m_engine.getTimeOfDay()));
    });
    light->rect = QRect(actX + primaryW + 2 * sideW + 3 * gap, actY, sideW, actH);
    auto* back = s->add<UiButton>("BACK", [this] { m_menuDeferred = [this] { openHome(); }; });
    back->rect = QRect(actX + primaryW + 3 * sideW + 4 * gap, actY, backW, actH);

    // Focus opens on the car row, so the arrows move the preview straight away.
    s->setFocus(carsIndex);
    return s;
}

void GameWindow::paintGarageBanner(QPainter& p, const QRect& r) {
    p.save();
    p.setFont(QFont("Arial", 9, QFont::Bold));
    if (m_garageBannerTimer > 0.0 && !m_garageBannerText.isEmpty()) {
        p.setBrush(m_garageBannerIsError ? QColor(125, 22, 32, 235) : QColor(14, 58, 42, 235));
        p.setPen(QPen(m_garageBannerIsError ? QColor(255, 85, 95) : QColor(45, 240, 135), 1.5));
        p.drawRoundedRect(r, 6, 6);
        p.setPen(Qt::white);
        p.drawText(r, Qt::AlignCenter, m_garageBannerText);
    } else {
        p.setBrush(QColor(13, 20, 32, 230));
        p.setPen(QPen(QColor(46, 64, 90), 1.0));
        p.drawRoundedRect(r, 6, 6);
        p.setPen(QColor(255, 218, 85));
        p.drawText(r, Qt::AlignCenter,
                   "SHOWROOM: pick any owned car or engine to equip it, or any locked one to unlock it with coins");
    }
    p.restore();
}

void GameWindow::paintCarRow(QPainter& p, const QRect& area, bool focused) {
    const PlayerProfile& prof = m_engine.getProfile();
    const int equipped = m_engine.getPlayer().selectedCar;
    p.save();
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(0, 230, 255));
    p.drawText(QRect(area.left(), area.top() - 18, 400, 14), Qt::AlignLeft | Qt::AlignVCenter, QString("01  •  SUPERCAR LINEUP (%1 CHASSIS  •  %2-%3 SHOWN, ←/→ SCROLLS)").arg(kCarCount).arg(carRowFirst(m_previewCarIdx) + 1).arg(carRowFirst(m_previewCarIdx) + kCarRowCards));
    if (focused) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 235, 255), 2.0));
        p.drawRoundedRect(area.adjusted(-4, -4, 4, 4), 8, 8);
    }
    const int firstShown = carRowFirst(m_previewCarIdx);
    for (int i = firstShown; i < firstShown + kCarRowCards; ++i) {
        const int cIdx = kCarDisplayOrder[i];
        const CarSpec& cs = kCars[cIdx];
        const QColor accent(cs.accentRgb);
        const bool owned = prof.ownsCar(cIdx);
        const bool isEquipped = (equipped == cIdx);
        const bool previewed = (m_previewCarIdx == cIdx);
        const bool winsMissing = prof.wins < cs.unlockWins;
        const bool canAfford = (prof.coins >= cs.price) && !winsMissing;
        const QRect card = garageCardRect(area, i - firstShown, kCarRowCards);

        QLinearGradient cg(card.topLeft(), card.bottomRight());
        if (isEquipped) {
            cg.setColorAt(0.0, QColor(22, 38, 60, 248));
            cg.setColorAt(1.0, QColor(12, 22, 36, 248));
        } else {
            cg.setColorAt(0.0, owned ? QColor(14, 21, 32, 235) : QColor(14, 15, 22, 230));
            cg.setColorAt(1.0, QColor(9, 10, 16, 235));
        }
        p.setBrush(cg);
        p.setPen(QPen(isEquipped ? accent : (previewed ? QColor(255, 215, 75) : QColor(40, 56, 78)), isEquipped ? 2.0 : (previewed ? 1.8 : 1.2)));
        p.drawRoundedRect(card, 7, 7);
        p.fillRect(QRect(card.x(), card.y() + 6, 4, card.height() - 12), owned ? accent : QColor(110, 120, 138));

        const QImage& spr = RasterAssets::instance().getLiveryVehicle(cIdx, prof.equippedLivery(cIdx), true, false, false, false);
        p.drawImage(QRect(card.x() + 10, card.y() + (card.height() - 44) / 2, 58, 44), spr);

        const int tx = card.x() + 74, tw = card.width() - 82;
        // Long names (BUGATTI CHIRON SS 300+) shrink to fit beside the badge instead of running under it.
        QFont nameFont("Arial", 8, QFont::Black);
        while (nameFont.pointSize() > 5 && QFontMetrics(nameFont).horizontalAdvance(QString::fromUtf8(cs.name)) > tw - 104) {
            nameFont.setPointSize(nameFont.pointSize() - 1);
        }
        p.setFont(nameFont);
        p.setPen(owned ? Qt::white : QColor(195, 205, 220));
        p.drawText(QRect(tx, card.y() + 5, tw - 100, 16), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(cs.name));

        const QRect badge(card.right() - 98, card.y() + 5, 92, 17);
        p.setFont(QFont("Arial", 6, QFont::Black));
        if (isEquipped) {
            p.setBrush(QColor(40, 235, 130, 50));
            p.setPen(QPen(QColor(40, 235, 130), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setPen(QColor(60, 250, 145));
            p.drawText(badge, Qt::AlignCenter, "EQUIPPED");
        } else if (owned) {
            p.setBrush(QColor(0, 210, 255, 35));
            p.setPen(QPen(QColor(0, 215, 255, 160), 1.0));
            p.drawRoundedRect(badge, 4, 4);
            p.setPen(QColor(130, 235, 255));
            p.drawText(badge, Qt::AlignCenter, "OWNED  •  EQUIP");
        } else {
            p.setBrush(canAfford ? QColor(255, 195, 35, 55) : QColor(45, 30, 36, 180));
            p.setPen(QPen(canAfford ? QColor(255, 210, 60) : QColor(165, 75, 85), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setPen(canAfford ? QColor(255, 225, 85) : QColor(255, 130, 135));
            p.drawText(badge, Qt::AlignCenter, winsMissing ? QString("LOCKED  %1 WINS").arg(cs.unlockWins) : QString("LOCKED  %1 COINS").arg(cs.price));
        }

        p.setFont(QFont("Arial", 7, QFont::Bold));
        p.setPen(accent);
        p.drawText(QRect(tx, card.y() + 24, tw, 14), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("%1 KM/H BASE  •  GRIP %2%  •  ARMOR %3%").arg((int)cs.maxSpeed).arg(qRound(cs.grip * 100)).arg(qRound(cs.armor * 100)));

        p.setFont(QFont("Arial", 6, QFont::Normal));
        p.setPen(QColor(160, 180, 205));
        p.drawText(QRect(tx, card.y() + 41, tw, card.height() - 44), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, QString::fromUtf8(cs.feature));
    }
    p.restore();
}

void GameWindow::paintEngineRow(QPainter& p, const QRect& area, bool focused) {
    const PlayerProfile& prof = m_engine.getProfile();
    const int equipped = m_engine.getPlayer().selectedEngine;
    p.save();
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(255, 205, 55));
    p.drawText(QRect(area.left(), area.top() - 18, 400, 14), Qt::AlignLeft | Qt::AlignVCenter, "02  •  ENGINE POWERTRAINS (5 BLOCKS)");
    if (focused) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 235, 255), 2.0));
        p.drawRoundedRect(area.adjusted(-4, -4, 4, 4), 8, 8);
    }
    for (int e = 0; e < kEngineCount; ++e) {
        const EngineSpec& es = kEngines[e];
        const QColor eCol(es.accentRgb);
        const bool owned = prof.ownsEngine(e);
        const bool isEquipped = (equipped == e);
        const bool previewed = (m_previewEngineIdx == e);
        const bool canAfford = (prof.coins >= es.price);
        const QRect card = garageCardRect(area, e, kEngineCount);

        p.setBrush(isEquipped ? QColor(22, 36, 54, 248) : QColor(13, 19, 30, 235));
        p.setPen(QPen(isEquipped ? eCol : (previewed ? QColor(255, 215, 75) : QColor(40, 56, 78)), isEquipped ? 2.0 : (previewed ? 1.8 : 1.1)));
        p.drawRoundedRect(card, 7, 7);
        p.fillRect(QRect(card.x(), card.y() + 5, 4, card.height() - 10), owned ? eCol : QColor(110, 120, 138));

        const QRect hpBox(card.x() + 10, card.y() + 6, 46, card.height() - 12);
        p.setBrush(QColor(18, 26, 40));
        p.setPen(QPen(eCol, 1.2));
        p.drawRoundedRect(hpBox, 4, 4);
        p.setFont(QFont("Arial", 9, QFont::Black));
        p.setPen(eCol);
        p.drawText(hpBox.adjusted(0, 3, 0, -14), Qt::AlignCenter, QString::number(es.horsepower));
        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(QColor(185, 205, 225));
        p.drawText(hpBox.adjusted(0, 18, 0, -2), Qt::AlignCenter, "HP");

        const int tx = card.x() + 66, tw = card.width() - 72;
        p.setFont(QFont("Arial", 8, QFont::Black));
        p.setPen(owned ? Qt::white : QColor(195, 205, 220));
        p.drawText(QRect(tx, card.y() + 4, tw, 15), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(es.name));

        const QRect badge(tx, card.y() + 38, 104, 15);
        p.setFont(QFont("Arial", 6, QFont::Black));
        if (isEquipped) {
            p.setBrush(QColor(40, 235, 130, 50));
            p.setPen(QPen(QColor(40, 235, 130), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setPen(QColor(60, 250, 145));
            p.drawText(badge, Qt::AlignCenter, "INSTALLED");
        } else if (owned) {
            p.setBrush(QColor(0, 210, 255, 35));
            p.setPen(QPen(QColor(0, 215, 255, 160), 1.0));
            p.drawRoundedRect(badge, 4, 4);
            p.setPen(QColor(130, 235, 255));
            p.drawText(badge, Qt::AlignCenter, "OWNED  •  INSTALL");
        } else {
            p.setBrush(canAfford ? QColor(255, 195, 35, 55) : QColor(45, 30, 36, 180));
            p.setPen(QPen(canAfford ? QColor(255, 210, 60) : QColor(165, 75, 85), 1.2));
            p.drawRoundedRect(badge, 4, 4);
            p.setPen(canAfford ? QColor(255, 225, 85) : QColor(255, 130, 135));
            p.drawText(badge, Qt::AlignCenter, QString("LOCKED  %1 COINS").arg(es.price));
        }

        p.setFont(QFont("Arial", 6, QFont::Bold));
        p.setPen(eCol);
        p.drawText(QRect(tx, card.y() + 20, tw, 13), Qt::AlignLeft | Qt::AlignVCenter,
                   QString("+%1 KM/H  •  +%2 ACCEL").arg((int)es.topSpeedBonus).arg((int)es.accelBonus));
        p.setFont(QFont("Arial", 6, QFont::Normal));
        p.setPen(QColor(155, 175, 200));
        p.drawText(QRect(tx, card.y() + 55, tw, card.height() - 57), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, QString::fromUtf8(es.feature));
    }
    p.restore();
}

// The showroom panel: the stage with the previewed car on it, the dyno bars for the car with the engine, and the prize.
void GameWindow::paintGaragePreview(QPainter& p, const QRect& R) {
    const PlayerProfile& prof = m_engine.getProfile();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor(11, 16, 26, 246));
    p.setPen(QPen(QColor(0, 220, 255, 150), 1.5));
    p.drawRoundedRect(R, 8, 8);
    p.fillRect(QRect(R.x() + 2, R.y() + 2, R.width() - 4, 3), QColor(255, 210, 65));

    const int pCarIdx = qBound(0, m_previewCarIdx, kCarCount - 1);
    const int pEngIdx = qBound(0, m_previewEngineIdx, kEngineCount - 1);
    const CarSpec& cSpec = kCars[pCarIdx];
    const EngineSpec& eSpec = kEngines[pEngIdx];
    const QColor cAccent(cSpec.accentRgb);

    // Left: the stage
    const QRect stage(R.x() + 12, R.y() + 64, 470, R.height() - 76);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(255, 220, 80));
    p.drawText(QRect(R.x() + 14, R.y() + 8, 460, 16), Qt::AlignLeft | Qt::AlignVCenter, "SHOWROOM STAGE  •  PREVIEW");
    p.setFont(QFont("Arial", 11, QFont::Black));
    p.setPen(Qt::white);
    p.drawText(QRect(stage.x(), R.y() + 26, stage.width(), 20), Qt::AlignCenter,
               QString("%1  +  %2").arg(QString::fromUtf8(cSpec.name), QString::fromUtf8(eSpec.name)));
    p.setFont(QFont("Arial", 8, QFont::Bold));
    p.setPen(QColor(255, 215, 70));
    const qreal combSpeed = cSpec.maxSpeed + eSpec.topSpeedBonus;
    p.drawText(QRect(stage.x(), R.y() + 46, stage.width(), 16), Qt::AlignCenter,
               QString("POWER: %1 HP   •   MAX SPEED: %2 KM/H").arg(eSpec.horsepower).arg((int)combSpeed));

    QRadialGradient glow(stage.center().x(), stage.bottom() - 16, stage.width() * 0.54);
    glow.setColorAt(0.0, QColor(cAccent.red(), cAccent.green(), cAccent.blue(), 82));
    glow.setColorAt(0.6, QColor(0, 195, 255, 24));
    glow.setColorAt(1.0, QColor(8, 12, 20, 0));
    p.setBrush(glow);
    p.setPen(QPen(QColor(42, 60, 86), 1));
    p.drawRoundedRect(stage, 7, 7);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 38));
    p.drawRoundedRect(QRect(stage.x() + 24, stage.y() + 5, stage.width() - 48, 3), 1, 1);
    p.setBrush(QColor(14, 24, 38, 195));
    p.setPen(QPen(cAccent, 1.8));
    p.drawEllipse(QPointF(stage.center().x(), stage.bottom() - 16), stage.width() * 0.40, 12);
    p.setPen(QPen(QColor(255, 220, 85, 130), 1.0));
    p.drawEllipse(QPointF(stage.center().x(), stage.bottom() - 16), stage.width() * 0.32, 8);

    const int pLivery = prof.equippedLivery(pCarIdx);
    const QImage& sideImg = RasterAssets::instance().getLiverySide(pCarIdx, pLivery, true);
    const QImage& rearImg = RasterAssets::instance().getLiveryVehicle(pCarIdx, pLivery, true, true, false, false);
    p.drawImage(QRect(stage.x() + 12, stage.y() + 14, 250, 104), sideImg);
    p.drawImage(QRect(stage.right() - 170, stage.y() + 18, 150, 100), rearImg);

    // Middle: four dyno bars for the car with the engine fitted
    const int bx = R.x() + 500, bw = R.width() - 500 - 300;
    const qreal combAccel = cSpec.accel + eSpec.accelBonus + (eSpec.lowSpeedTorque + eSpec.highSpeedBoost) * 0.35;
    const qreal combGrip = cSpec.grip * eSpec.gripMod;
    const qreal combArmor = cSpec.armor * eSpec.armorMod;
    auto drawDynoBar = [&](int by, const QString& label, const QString& valText, qreal baseFrac, qreal totalFrac, const QColor& col) {
        p.setFont(QFont("Arial", 8, QFont::Bold));
        p.setPen(QColor(175, 195, 220));
        p.drawText(QRect(bx, by, bw, 16), Qt::AlignLeft | Qt::AlignVCenter, label);
        p.setPen(col);
        p.drawText(QRect(bx, by, bw, 16), Qt::AlignRight | Qt::AlignVCenter, valText);
        const QRect track(bx, by + 19, bw, 9);
        p.fillRect(track, QColor(20, 28, 42));
        const int baseW = qRound(bw * qBound(0.05, baseFrac, 1.0));
        const int totW = qRound(bw * qBound(0.05, totalFrac, 1.0));
        p.fillRect(QRect(bx, by + 19, qMin(baseW, totW), 9), col);
        if (totW > baseW) {
            p.fillRect(QRect(bx + baseW, by + 19, totW - baseW, 9), QColor(45, 245, 135));
        }
    };
    const int barY = R.y() + 26;
    drawDynoBar(barY, "TOP SPEED", QString("%1 KM/H (+%2)").arg((int)combSpeed).arg((int)eSpec.topSpeedBonus),
                (cSpec.maxSpeed - 180.0) / 60.0, (combSpeed - 180.0) / 60.0, QColor(0, 225, 255));
    drawDynoBar(barY + 50, "ACCELERATION", QString("%1 RATING (%2 HP)").arg(qRound(combAccel)).arg(eSpec.horsepower),
                (cSpec.accel - 75.0) / 65.0, (combAccel - 75.0) / 65.0, QColor(255, 195, 45));
    drawDynoBar(barY + 100, "CORNERING GRIP", QString("%1%").arg(qRound(combGrip * 100)), cSpec.grip / 1.40, combGrip / 1.40, QColor(175, 125, 255));
    drawDynoBar(barY + 150, "ARMOR DURABILITY", QString("%1%").arg(qRound(combArmor * 100)), cSpec.armor / 1.65, combArmor / 1.65, QColor(50, 235, 140));

    // Right: the prize purse
    const QRect prize(R.right() - 284, R.y() + 26, 272, 200);
    p.setBrush(QColor(16, 24, 36, 225));
    p.setPen(QPen(QColor(255, 205, 60, 145), 1));
    p.drawRoundedRect(prize, 6, 6);
    p.setFont(QFont("Arial", 8, QFont::Black));
    p.setPen(QColor(255, 220, 80));
    p.drawText(QRect(prize.x(), prize.y() + 10, prize.width(), 16), Qt::AlignCenter, "CHAMPIONSHIP PRIZE PURSE");
    p.setFont(QFont("Arial", 7, QFont::Bold));
    p.setPen(QColor(195, 215, 235));
    p.drawText(QRect(prize.x() + 12, prize.y() + 40, prize.width() - 24, 150), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
               "1st: 500 COINS\n2nd: 350 COINS\n3rd: 250 COINS\nClean race: +100 COINS\n\n"
               "Difficulty multiplier:\nRookie 1.0x   Pro 1.5x   Championship 2.5x");
    p.restore();
}
