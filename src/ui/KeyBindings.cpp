#include "KeyBindings.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QSettings>
#include <QtGlobal>

namespace {

// Actions the driving switch in InputHandling.cpp handles by a single default key. Everything else is listed in the
// Controls page only as a fixed key, or not at all (see plan G10).
const char* const kRebindableIds[] = {"throttle", "brake", "steer_left", "steer_right", "handbrake", "camera",
                                      "look_back", "look_left", "look_right", "horn", "nitro", "wipers", "steering_assist",
                                      "racing_line", "broadcast_panels", "lighting", "music", "mute", "repair",
                                      "quick_chat"};

// Keys the menus, the developer features and the non-JSON shortcuts use. A rebind cannot take them.
const int kReservedKeys[] = {Qt::Key_Escape, Qt::Key_Return, Qt::Key_Enter, Qt::Key_Backspace, Qt::Key_Tab,
                             Qt::Key_M,      Qt::Key_T,      Qt::Key_O,     Qt::Key_R,         Qt::Key_I,
                             Qt::Key_1,      Qt::Key_2,      Qt::Key_3,     Qt::Key_4,         Qt::Key_5,
                             Qt::Key_6,      Qt::Key_7,      Qt::Key_8,     Qt::Key_9,         Qt::Key_J,
                             Qt::Key_K,      Qt::Key_L,      Qt::Key_Z,     Qt::Key_P,         Qt::Key_Plus,
                             Qt::Key_Minus,  Qt::Key_Equal,  Qt::Key_PageUp, Qt::Key_PageDown, Qt::Key_Home,
                             Qt::Key_BracketLeft, Qt::Key_BracketRight, Qt::Key_F1, Qt::Key_F2, Qt::Key_F3,
                             Qt::Key_F4,     Qt::Key_F11,    Qt::Key_F12};

QJsonObject readDefaults() {
    const QString dir = qEnvironmentVariable("APEX_DATA_DIR");
    const QString path = dir.isEmpty() ? QStringLiteral(":/data/keybindings.json") : QStringLiteral("%1/keybindings.json").arg(dir);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("KeyBindings: cannot open %s", qPrintable(path));
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        qFatal("KeyBindings: %s is not a JSON object", qPrintable(path));
    }
    return doc.object();
}

bool isRebindable(const QString& id) {
    for (const char* r : kRebindableIds) {
        if (id == QLatin1String(r)) {
            return true;
        }
    }
    return false;
}

} // namespace

QString KeyBindings::keyName(int qtKey) {
    return QKeySequence(qtKey).toString(QKeySequence::PortableText);
}

int KeyBindings::keyCode(const QString& name) {
    const QKeySequence seq = QKeySequence::fromString(name.trimmed(), QKeySequence::PortableText);
    if (seq.isEmpty() || seq.count() != 1) {
        return 0;
    }
    return int(seq[0].key()); // the key without modifiers
}

KeyBindings::KeyBindings() {
    const QJsonArray arr = readDefaults().value("actions").toArray();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        KeyAction a;
        a.id = o.value("id").toString();
        a.label = o.value("action").toString();
        for (const QJsonValue& k : o.value("desktop").toArray()) {
            a.keys << k.toString();
        }
        a.rebindable = isRebindable(a.id) && !a.keys.isEmpty();
        // Keys such as "5-9" or "[" that are not one key are kept in the list for the doc, but skipped here.
        a.defaultPrimary = a.keys.isEmpty() ? 0 : keyCode(a.keys.first());
        a.primary = a.defaultPrimary;
        if (a.rebindable && a.defaultPrimary == 0) {
            a.rebindable = false;
        }
        m_actions.push_back(a);
    }
    // Saved overrides, "keys/<id>" in QSettings.
    QSettings s;
    for (KeyAction& a : m_actions) {
        if (!a.rebindable) {
            continue;
        }
        const QString saved = s.value(QStringLiteral("keys/%1").arg(a.id)).toString();
        const int code = saved.isEmpty() ? 0 : keyCode(saved);
        if (code) {
            a.primary = code;
        }
    }
    // Keys that are not free: every fixed key of every action, and the keys the menus use.
    for (const KeyAction& a : m_actions) {
        for (int i = a.rebindable ? 1 : 0; i < a.keys.size(); ++i) {
            const int code = keyCode(a.keys[i]);
            if (code) {
                m_reserved.push_back(code);
            }
        }
    }
    for (int k : kReservedKeys) {
        m_reserved.push_back(k);
    }
}

int KeyBindings::indexOf(const QString& id) const {
    for (int i = 0; i < m_actions.size(); ++i) {
        if (m_actions[i].id == id) {
            return i;
        }
    }
    return -1;
}

KeyBindings::Conflict KeyBindings::conflictFor(int index, int qtKey) const {
    Conflict c;
    if (index < 0 || index >= m_actions.size() || qtKey == 0) {
        return c;
    }
    const KeyAction& self = m_actions[index];
    if (qtKey == self.primary) {
        return c; // keeping the same key is not a conflict
    }
    // Another action's primary: the two can swap when both are rebindable.
    for (int i = 0; i < m_actions.size(); ++i) {
        if (i == index) {
            continue;
        }
        const KeyAction& o = m_actions[i];
        if (o.rebindable && o.primary == qtKey) {
            c = {true, i, o.label, true};
            return c;
        }
    }
    // Fixed keys, secondary keys of any action (including this one), and the reserved keys.
    for (const KeyAction& o : m_actions) {
        for (int k = o.rebindable ? 1 : 0; k < o.keys.size(); ++k) {
            if (keyCode(o.keys[k]) == qtKey) {
                return {true, -1, o.label, false};
            }
        }
        if (!o.rebindable && o.primary == qtKey) {
            return {true, -1, o.label, false};
        }
    }
    for (int k : m_reserved) {
        if (k == qtKey) {
            return {true, -1, QStringLiteral("a fixed key"), false};
        }
    }
    return c;
}

bool KeyBindings::setPrimary(int index, int qtKey, bool swap) {
    if (index < 0 || index >= m_actions.size() || !m_actions[index].rebindable || qtKey == 0) {
        return false;
    }
    if (qtKey == m_actions[index].primary) {
        return true;
    }
    const Conflict c = conflictFor(index, qtKey);
    if (c.any) {
        if (!(swap && c.swappable)) {
            return false;
        }
        m_actions[c.actionIndex].primary = m_actions[index].primary; // the other action takes our old key
    }
    m_actions[index].primary = qtKey;
    save();
    return true;
}

void KeyBindings::resetDefaults() {
    for (KeyAction& a : m_actions) {
        a.primary = a.defaultPrimary;
    }
    QSettings s;
    for (const KeyAction& a : m_actions) {
        if (a.rebindable) {
            s.remove(QStringLiteral("keys/%1").arg(a.id));
        }
    }
}

bool KeyBindings::isDefault() const {
    for (const KeyAction& a : m_actions) {
        if (a.rebindable && a.primary != a.defaultPrimary) {
            return false;
        }
    }
    return true;
}

int KeyBindings::canonicalKey(int qtKey, bool* dropped) const {
    if (dropped) {
        *dropped = false;
    }
    // A key that an action now uses maps to that action's default key, which the switch understands.
    for (const KeyAction& a : m_actions) {
        if (a.rebindable && a.primary == qtKey) {
            return a.defaultPrimary;
        }
    }
    // The default key of an action that was moved to another key does nothing now.
    for (const KeyAction& a : m_actions) {
        if (a.rebindable && a.defaultPrimary == qtKey && a.primary != qtKey) {
            if (dropped) {
                *dropped = true;
            }
            return qtKey;
        }
    }
    return qtKey;
}

void KeyBindings::save() const {
    QSettings s;
    for (const KeyAction& a : m_actions) {
        if (!a.rebindable) {
            continue;
        }
        const QString name = QStringLiteral("keys/%1").arg(a.id);
        if (a.primary == a.defaultPrimary) {
            s.remove(name);
        } else {
            s.setValue(name, keyName(a.primary));
        }
    }
}
