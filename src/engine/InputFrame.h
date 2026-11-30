#ifndef INPUTFRAME_H
#define INPUTFRAME_H

#include <QtGlobal>

// One tick of player input. The engine reads this struct, so a recorded sequence of InputFrames
// (plus the race seed) replays a race exactly (plan E5, replays in D7, lockstep netcode later).
struct InputFrame {
    enum Button : quint16 {
        Throttle = 1 << 0,
        Brake = 1 << 1,
        SteerLeft = 1 << 2,
        SteerRight = 1 << 3,
        Handbrake = 1 << 4,
        LookBack = 1 << 5,
        LookLeft = 1 << 6,
        LookRight = 1 << 7,
        Horn = 1 << 8,
        Nitro = 1 << 9, // the Alt boost (plan: nitro); recorded in replays like every other button
    };

    quint16 buttons = 0;
    // Analog steering from a gamepad or wheel: -127 (full left) to 127 (full right). 0 means "use the
    // SteerLeft/SteerRight buttons". Filled in by plan chunk G13.
    qint8 steer = 0;

    bool has(Button b) const { return (buttons & b) != 0; }
    void set(Button b, bool on) { buttons = on ? quint16(buttons | b) : quint16(buttons & ~b); }

    bool operator==(const InputFrame& o) const { return buttons == o.buttons && steer == o.steer; }
    bool operator!=(const InputFrame& o) const { return !(*this == o); }
};

#endif // INPUTFRAME_H
