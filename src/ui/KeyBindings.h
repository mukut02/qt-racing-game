#ifndef KEYBINDINGS_H
#define KEYBINDINGS_H

#include <QString>
#include <QStringList>
#include <QVector>

// Desktop key bindings (plan G10 and G17). The defaults are read from data/keybindings.json, embedded as the
// resource :/data/keybindings.json. Only the primary key (the first desktop key) of a rebindable action can be
// changed; the other keys stay as they are. Changes are saved in QSettings as "keys/<action id>".
//
// The driving code in InputHandling.cpp switches on the default keys. canonicalKey() translates a pressed key into
// the default key of the action it is now bound to, so that switch does not need to know about rebinding.

struct KeyAction {
    QString id;                 // "throttle"
    QString label;              // "Accelerate"
    QStringList keys;           // the desktop keys from the JSON; keys[0] is the primary
    bool rebindable = false;    // driving and gameplay keys that the input handler translates
    int defaultPrimary = 0;     // Qt key of keys[0] as shipped
    int primary = 0;            // current Qt key
};

class KeyBindings {
public:
    KeyBindings(); // reads the defaults and the saved overrides; never touches the network or the disk for writing

    const QVector<KeyAction>& actions() const { return m_actions; }
    int indexOf(const QString& id) const;

    // Names are the Qt portable names used in the JSON ("W", "Up", "Space", "Esc", "F5", "[").
    static QString keyName(int qtKey);
    static int keyCode(const QString& name); // 0 when the name is not one key

    // What a new key for action `index` would collide with.
    struct Conflict {
        bool any = false;
        int actionIndex = -1; // the other action, -1 for a game key with no action row
        QString label;        // shown to the player
        bool swappable = false; // true when the other action is rebindable and the two can trade primaries
    };
    Conflict conflictFor(int index, int qtKey) const;

    // Sets the primary key. A swappable conflict is applied only when `swap` is true. Returns false when refused.
    bool setPrimary(int index, int qtKey, bool swap = false);
    void resetDefaults(); // restores every primary and removes the saved overrides
    bool isDefault() const;

    // The key the driving code should see for a physical key. `dropped` is set when the key was moved away from its
    // action and so does nothing now.
    int canonicalKey(int qtKey, bool* dropped = nullptr) const;

private:
    void save() const;
    QVector<KeyAction> m_actions;
    QVector<int> m_reserved; // keys that belong to menus or developer features and cannot be taken
};

#endif // KEYBINDINGS_H
