#ifndef CAPTIONMATH_H
#define CAPTIONMATH_H

#include <QString>
#include <QVector>
#include <QtGlobal>

// Sound-cue captions (plan G15): short text with an icon for the cues a deaf or hard-of-hearing player would miss.
// Pure functions and plain data, no Qt GUI, so the tests link nothing else. Presentation only: nothing here touches
// the simulation.
namespace captions {

enum class Cue { RivalLeft, RivalRight, RivalAhead, RivalBehind, Horn, Crash, Kerb, Squeal, GearShift };

struct Caption {
    Cue cue = Cue::Horn;
    QString icon;  // one glyph
    QString text;  // short, upper case
    qreal age = 0; // seconds since it appeared
};

constexpr qreal kHoldSeconds = 1.6;      // how long a caption stays
constexpr qreal kCooldownSeconds = 1.2;  // the same cue is not repeated sooner than this (gear shifts are shorter)
constexpr qreal kShiftCooldown = 0.6;
constexpr int kMaxVisible = 3;           // the newest few; older ones are dropped
constexpr qreal kNearRivalDz = 260.0;    // world units along the road: closer than this is "nearby" (a segment is 200)
constexpr qreal kNearRivalDx = 1.3;      // lanes across the road
constexpr qreal kCentredDx = 0.12;       // closer than this sideways: ahead or behind instead of a side
constexpr qreal kSquealOn = 0.35, kSquealOff = 0.2; // tyre slip, with hysteresis

inline QString iconFor(Cue c) {
    switch (c) {
    case Cue::RivalLeft: return QStringLiteral("◀");
    case Cue::RivalRight: return QStringLiteral("▶");
    case Cue::RivalAhead: return QStringLiteral("▲");
    case Cue::RivalBehind: return QStringLiteral("▼");
    case Cue::Horn: return QStringLiteral("♪");
    case Cue::Crash: return QStringLiteral("!");
    case Cue::Kerb: return QStringLiteral("≡");
    case Cue::Squeal: return QStringLiteral("∿");
    case Cue::GearShift: return QStringLiteral("⚙");
    }
    return QString();
}

inline QString textFor(Cue c) {
    switch (c) {
    case Cue::RivalLeft: return QStringLiteral("RIVAL ON YOUR LEFT");
    case Cue::RivalRight: return QStringLiteral("RIVAL ON YOUR RIGHT");
    case Cue::RivalAhead: return QStringLiteral("RIVAL CLOSE AHEAD");
    case Cue::RivalBehind: return QStringLiteral("RIVAL CLOSE BEHIND");
    case Cue::Horn: return QStringLiteral("HORN");
    case Cue::Crash: return QStringLiteral("CRASH");
    case Cue::Kerb: return QStringLiteral("KERB RUMBLE");
    case Cue::Squeal: return QStringLiteral("TYRES SQUEALING");
    case Cue::GearShift: return QStringLiteral("GEAR SHIFT");
    }
    return QString();
}

// The nearest rival within earshot, as a cue: left or right by the sideways offset, or ahead / behind when it sits
// right in your line. dx and dz are rival minus player (lanes, world units). Returns false when none is near.
struct Rival {
    qreal dx = 0, dz = 0;
};

inline bool nearestRivalCue(const QVector<Rival>& rivals, Cue* out) {
    const Rival* best = nullptr;
    for (const Rival& r : rivals) {
        if (qAbs(r.dz) > kNearRivalDz || qAbs(r.dx) > kNearRivalDx) continue;
        if (!best || qAbs(r.dz) < qAbs(best->dz)) best = &r;
    }
    if (!best) return false;
    if (qAbs(best->dx) < kCentredDx) *out = best->dz >= 0 ? Cue::RivalAhead : Cue::RivalBehind;
    else *out = best->dx < 0 ? Cue::RivalLeft : Cue::RivalRight;
    return true;
}

// Per-frame inputs. The caller fills these from the player and the traffic; crashes arrive through trigger().
struct Inputs {
    bool racing = false;   // a race is on screen
    qreal kmh = 0;
    bool horn = false;
    bool kerb = false;     // wheels on the rumble strip
    int gear = 1;
    qreal slip = 0;        // tyre slip 0..1 (the value the audio mixer uses for the squeal)
    QVector<Rival> rivals;
};

// Edge detection, cooldowns and the list of captions on screen (newest last).
class Tracker {
public:
    void trigger(Cue c) { push(c, kCooldownSeconds); }

    void update(qreal dt, const Inputs& in) {
        dt = qMax(0.0, dt);
        for (Caption& c : m_list) c.age += dt;
        for (qreal& t : m_cool) t = qMax(0.0, t - dt);
        for (int i = m_list.size() - 1; i >= 0; --i)
            if (m_list[i].age >= kHoldSeconds) m_list.removeAt(i);
        if (!in.racing) {
            m_list.clear();
            m_horn = m_kerb = m_squeal = m_rival = false;
            m_gear = in.gear;
            return;
        }
        if (in.horn && !m_horn) push(Cue::Horn, kCooldownSeconds);
        m_horn = in.horn;
        if (in.kerb && !m_kerb) push(Cue::Kerb, kCooldownSeconds);
        m_kerb = in.kerb;
        const bool squeal = in.slip >= (m_squeal ? kSquealOff : kSquealOn);
        if (squeal && !m_squeal) push(Cue::Squeal, kCooldownSeconds);
        m_squeal = squeal;
        if (in.gear != m_gear && in.gear > 0 && m_gear > 0) push(Cue::GearShift, kShiftCooldown);
        m_gear = in.gear;
        Cue rc{};
        const bool rival = nearestRivalCue(in.rivals, &rc);
        if (rival && (!m_rival || rc != m_rivalCue)) push(rc, kCooldownSeconds);
        m_rival = rival;
        m_rivalCue = rc;
    }

    const QVector<Caption>& visible() const { return m_list; }
    void clear() { m_list.clear(); }

    // Fade 1 -> 0 over the last 0.4 s. Reduced motion: no fade, the caption simply goes.
    static qreal alpha(const Caption& c, bool reducedMotion) {
        if (reducedMotion) return 1.0;
        const qreal left = kHoldSeconds - c.age;
        return left >= 0.4 ? 1.0 : qBound(0.0, left / 0.4, 1.0);
    }

private:
    void push(Cue c, qreal cooldown) {
        qreal& t = m_cool[int(c)];
        if (t > 0.0) return;
        t = cooldown;
        for (int i = 0; i < m_list.size(); ++i) // the same cue again just refreshes the existing line
            if (m_list[i].cue == c) {
                m_list[i].age = 0;
                return;
            }
        Caption cap;
        cap.cue = c;
        cap.icon = iconFor(c);
        cap.text = textFor(c);
        m_list.append(cap);
        while (m_list.size() > kMaxVisible) m_list.removeFirst();
    }

    QVector<Caption> m_list;
    qreal m_cool[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    bool m_horn = false, m_kerb = false, m_squeal = false, m_rival = false;
    int m_gear = 1;
    Cue m_rivalCue = Cue::RivalLeft;
};

} // namespace captions

#endif
