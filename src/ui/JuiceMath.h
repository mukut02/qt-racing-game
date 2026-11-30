#ifndef JUICEMATH_H
#define JUICEMATH_H

#include "GameData.h"
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>
#include <QtMath>

// Game-feel maths (plan G7): the speed field-of-view curve, the kerb test, and the announcement queue that keeps one
// centre banner on screen and sends everything else to a small ticker. Pure functions and plain data: no Qt GUI, so
// the tests link the simulation only. Presentation only; nothing here touches the simulation.
namespace juice {

inline qreal clamp01(qreal t) { return qBound(0.0, t, 1.0); }

inline qreal smooth01(qreal t) {
    t = clamp01(t);
    return t * t * (3.0 - 2.0 * t);
}

// Scale applied to the road's projection: 1 is the normal lens. Above fovSpeedStartKmh it widens smoothly to
// fovSpeedMax at fovSpeedFullKmh; a boost adds fovBoostKick; a near-miss adds fovNearMissPulse that fades over
// fovPulseSeconds (pulseAge < 0 means no pulse). Capped at 1 + fovMax.
inline qreal fovFactor(qreal kmh, bool boostOn, qreal pulseAge, const FeelData::Juice& j) {
    const qreal span = qMax(1e-6, j.fovSpeedFullKmh - j.fovSpeedStartKmh);
    qreal f = 1.0 + smooth01((kmh - j.fovSpeedStartKmh) / span) * j.fovSpeedMax;
    if (boostOn) {
        f += j.fovBoostKick;
    }
    if (pulseAge >= 0.0 && pulseAge < j.fovPulseSeconds) {
        f += j.fovNearMissPulse * (1.0 - pulseAge / j.fovPulseSeconds);
    }
    return qMin(f, 1.0 + j.fovMax);
}

// Frame-rate independent easing of a value towards its target.
inline qreal approach(qreal current, qreal target, qreal dt, qreal perSecond) {
    return current + (target - current) * (1.0 - qExp(-perSecond * qMax(0.0, dt)));
}

// The kerb band: the car's wheels are on the rumble strip beside the road (same band as the surface sound).
inline bool kerbContact(qreal laneX) {
    const qreal a = qAbs(laneX);
    return a > 0.88 && a <= 1.04;
}

// Ticker row animation (plan G7): a row slides in from the right and fades in over tickerInSeconds, holds, and fades out
// over the last tickerOutSeconds of its tickerSeconds. Reduced motion has no slide and no fade (alpha 1 until gone).
struct TickerAnim {
    qreal alpha = 1.0;
    qreal slidePx = 0.0; // how far to the right of its resting place the row is drawn
};
inline TickerAnim tickerAnim(qreal age, bool reducedMotion, const FeelData::Juice& j) {
    TickerAnim a;
    if (reducedMotion) return a;
    if (age < j.tickerInSeconds) {
        const qreal t = smooth01(age / qMax(1e-6, j.tickerInSeconds));
        a.alpha = t;
        a.slidePx = (1.0 - t) * j.tickerSlidePx;
    } else if (age > j.tickerSeconds - j.tickerOutSeconds) {
        a.alpha = clamp01((j.tickerSeconds - age) / qMax(1e-6, j.tickerOutSeconds));
    }
    return a;
}

// The overtake chime (plan G7): three rising notes from data/feel.json. Passing more than one car raises the whole
// phrase by a semitone-ish step per extra position (capped at three), so a double pass sounds bigger.
inline QVector<qreal> overtakeNotes(int gained, const FeelData::Juice& j) {
    const int extra = qBound(0, gained - 1, 3);
    const qreal lift = qPow(1.06, extra);
    QVector<qreal> notes;
    for (qreal hz : j.overtakeChimeHz) notes.append(hz * lift);
    return notes;
}

// 1 at the moment of the pass, falling to 0 over overtakePulseSeconds (age < 0: none).
inline qreal overtakePulse(qreal age, const FeelData::Juice& j) {
    if (age < 0.0 || age >= j.overtakePulseSeconds) return 0.0;
    return 1.0 - smooth01(age / j.overtakePulseSeconds);
}

// How hard the tyres sing in a slide, 0..1 (plan G7): silent below driftSquealMinSlipDeg, full at driftSquealFullSlipDeg,
// and quiet below 40 km/h where a slide is a spin, not a drift.
inline qreal driftSquealLevel(qreal slipRad, qreal speedKmh, const FeelData::Juice& j) {
    const qreal deg = qRadiansToDegrees(qAbs(slipRad));
    const qreal span = qMax(1e-6, j.driftSquealFullSlipDeg - j.driftSquealMinSlipDeg);
    const qreal speed = clamp01((speedKmh - 40.0) / 60.0);
    return clamp01((deg - j.driftSquealMinSlipDeg) / span) * speed;
}

// Tyre smoke opacity behind the rear wheels, 0..driftSmokeMaxAlpha: it follows the squeal level.
inline qreal driftSmokeAlpha(qreal slipRad, qreal speedKmh, const FeelData::Juice& j) {
    return driftSquealLevel(slipRad, speedKmh, j) * j.driftSmokeMaxAlpha;
}

// Priority of an announcement text (plan G7). 5 full-screen finish and wreck, 4 penalties and warnings, 3 race events
// that get the centre banner, 2 ticker only (close calls, pit and checkpoint notes, radio), 1 ticker only (settings
// and toggles). Anything unknown is 2.
inline int classify(const QString& raw) {
    struct Rule {
        const char* prefix;
        int prio;
    };
    static const Rule kRules[] = {
        {"TOTAL WRECK", 5}, {"FINISH LINE", 5}, {"CHECKERED FLAG", 5},
        {"TRACK LIMITS", 4}, {"PIT LANE SPEEDING", 4}, {"AT-FAULT", 4}, {"FALSE START", 4}, {"FUEL EMPTY", 4},
        {"TYRES WORN", 4}, {"ELIMINATED", 4}, {"AUTH FAILED", 4}, {"ALERT:", 4},
        {"FINAL SECTOR", 3}, {"GREEN LIGHT", 3}, {"CRASH IMPACT", 3}, {"HARD LANDING", 3}, {"OVERTAKE!", 3},
        {"RACE LEADER", 3}, {"PIT LANE:", 3},
        {"NEAR MISS", 2}, {"ONCOMING CLOSE CALL", 2}, {"CHECKPOINT", 2}, {"PIT STOP", 2}, {"ON-SPOT", 2},
        {"RADIO", 2}, {"DRIVER [P", 2}, {"STATUS:", 2},
        {"MODE:", 1}, {"DIFFICULTY:", 1}, {"STARTING GRID", 1}, {"CHASSIS:", 1}, {"ENGINE INSTALLED", 1},
        {"ADAS", 1}, {"3D AR", 1}, {"FULL-DEPTH", 1}, {"CLASSIC 2.5D", 1}, {"RETRO PIXEL", 1}, {"RETRO CRT", 1},
        {"IGNITION", 1},
    };
    const QString text = raw.trimmed();
    for (const Rule& r : kRules) {
        if (text.startsWith(QLatin1String(r.prefix))) {
            return r.prio;
        }
    }
    if (text.endsWith(QLatin1String("HOME RESETS"))) {
        return 1; // the on-spot toggles add this suffix
    }
    return 2;
}

// One centre banner at a time, plus a ticker of up to tickerRows small rows (newest on top, each tickerSeconds long).
// A new banner of equal or higher priority takes over the centre once the current one has been up bannerMinSeconds;
// until then it waits (one pending slot). Lower-priority banners and everything at priority 2 or below go to the ticker.
// Pushing the same text again refreshes it rather than adding a duplicate.
class BannerQueue {
public:
    explicit BannerQueue(const FeelData::Juice& j = feel().juice) : m_j(j) {}

    // engineTtl: how long the engine will keep the text (seconds, 999 = until it changes). Priority 5 is not capped.
    void push(const QString& text, int prio, qreal engineTtl) {
        if (text.isEmpty()) {
            return;
        }
        const qreal ttl = prio >= 5 ? engineTtl : qMin(engineTtl, m_j.bannerMaxSeconds);
        if (prio <= 2) {
            addTicker(text);
            return;
        }
        Item item;
        item.text = text;
        item.prio = prio;
        item.ttl = ttl;
        if (m_hasCentre && m_centre.text == text) {
            m_centre.ttl = ttl;
            m_centre.age = 0;
            return;
        }
        if (m_hasPending && m_pending.text == text) {
            m_pending.ttl = ttl;
            return;
        }
        if (!m_hasCentre) {
            setCentre(item);
            return;
        }
        if (prio < m_centre.prio) {
            addTicker(text);
            return;
        }
        if (m_centre.age >= m_j.bannerMinSeconds) {
            setCentre(item);
            return;
        }
        if (m_hasPending && prio < m_pending.prio) {
            addTicker(text);
            return;
        }
        m_pending = item;
        m_hasPending = true;
    }

    void tick(qreal dt) {
        if (m_hasCentre) {
            m_centre.age += dt;
            m_centre.ttl -= dt;
            if (m_centre.ttl <= 0.0) {
                m_hasCentre = false;
            }
        }
        if (m_hasPending) {
            m_pending.ttl -= dt;
            if (m_pending.ttl <= 0.0) {
                m_hasPending = false;
            }
        }
        if (m_hasPending && (!m_hasCentre || m_centre.age >= m_j.bannerMinSeconds)) {
            if (m_hasCentre) {
                addTicker(m_centre.text);
            }
            m_centre = m_pending;
            m_centre.age = 0.0;
            m_hasCentre = true;
            m_hasPending = false;
        }
        for (int i = m_ticker.size() - 1; i >= 0; --i) {
            m_ticker[i].age += dt;
            if (m_ticker[i].age >= m_j.tickerSeconds) {
                m_ticker.removeAt(i);
            }
        }
    }

    void clear() {
        m_hasCentre = false;
        m_hasPending = false;
        m_ticker.clear();
    }

    bool hasCentre() const { return m_hasCentre; }
    QString centreText() const { return m_hasCentre ? m_centre.text : QString(); }
    int centrePriority() const { return m_hasCentre ? m_centre.prio : 0; }
    qreal centreAge() const { return m_hasCentre ? m_centre.age : 0.0; }
    bool hasPending() const { return m_hasPending; }
    QString pendingText() const { return m_hasPending ? m_pending.text : QString(); }
    QStringList ticker() const {
        QStringList out;
        for (const Row& r : m_ticker) {
            out.append(r.text);
        }
        return out;
    }
    int tickerCount() const { return m_ticker.size(); }
    // The rows with their ages, newest first, for the animation.
    struct TickerRow {
        QString text;
        qreal age = 0.0;
    };
    QVector<TickerRow> tickerRows() const {
        QVector<TickerRow> out;
        for (const Row& r : m_ticker) out.append({r.text, r.age});
        return out;
    }

private:
    struct Item {
        QString text;
        int prio = 0;
        qreal ttl = 0.0;
        qreal age = 0.0;
    };
    struct Row {
        QString text;
        qreal age = 0.0;
    };

    void setCentre(const Item& item) {
        if (m_hasCentre) {
            addTicker(m_centre.text); // a replaced banner keeps a place in the ticker
        }
        if (m_hasPending) {
            addTicker(m_pending.text);
        }
        m_hasPending = false;
        m_centre = item;
        m_centre.age = 0.0;
        m_hasCentre = true;
    }
    void addTicker(const QString& text) {
        for (Row& r : m_ticker) {
            if (r.text == text) {
                r.age = 0.0;
                return;
            }
        }
        Row row;
        row.text = text;
        m_ticker.prepend(row);
        while (m_ticker.size() > m_j.tickerRows) {
            m_ticker.removeLast();
        }
    }

    FeelData::Juice m_j;
    bool m_hasCentre = false;
    Item m_centre;
    bool m_hasPending = false;
    Item m_pending;
    QVector<Row> m_ticker;
};

} // namespace juice

#endif // JUICEMATH_H
