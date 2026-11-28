#ifndef FXRANDOM_H
#define FXRANDOM_H

#include <QRandomGenerator>

// Random sources by purpose (plan E3). Pick the right one:
//   simulation   -> GameEngine::m_rng (seeded per race, so races are reproducible)
//   cosmetic     -> fxRng()           (camera shake, flicker, smoke, UI shimmer; never affects the simulation)
//   asset build  -> assetRng()        (procedural textures and sprites; fixed seed so assets are reproducible)
//   security     -> QRandomGenerator::system() (salts, tokens, identifiers)
// None of these generators is thread-safe: fxRng() and assetRng() belong to the GUI thread.

inline QRandomGenerator& fxRng() {
    static QRandomGenerator generator(QRandomGenerator::system()->generate());
    return generator;
}

// Tests and the screenshot tool call this so cosmetic randomness (and therefore the rendered pixels) repeats.
inline void seedFxRng(quint32 seed) { fxRng().seed(seed); }

inline QRandomGenerator& assetRng() {
    static QRandomGenerator generator(0xA55E7u);
    return generator;
}

#endif // FXRANDOM_H
