#ifndef FIXEDSTEPPER_H
#define FIXEDSTEPPER_H

#include <algorithm>

// Fixed-timestep accumulator ("Fix Your Timestep"). Real frame time goes in; a whole number of
// fixed simulation steps comes out, plus the leftover fraction used for render interpolation.
// It has no Qt dependency so it can be unit tested on its own.
class FixedStepper {
public:
    static constexpr double kSimDt = 1.0 / 120.0;   // simulation step, seconds
    static constexpr int kMaxStepsPerFrame = 8;     // spiral-of-death guard

    // Adds `frameDt` seconds and returns how many simulation steps to run this frame (0..kMaxStepsPerFrame).
    // Time beyond the cap is dropped, so a long stall slows the game down instead of freezing it.
    int advance(double frameDt) {
        m_accumulator += std::max(0.0, frameDt);
        int steps = 0;
        while (m_accumulator >= kSimDt && steps < kMaxStepsPerFrame) {
            m_accumulator -= kSimDt;
            ++steps;
        }
        if (steps == kMaxStepsPerFrame && m_accumulator >= kSimDt) {
            m_accumulator = 0.0;
        }
        return steps;
    }

    // Fraction (0..1) of a step the render clock is ahead of the last simulated state.
    double alpha() const { return m_accumulator / kSimDt; }

    // Used while paused: nothing is stepped and no time is banked for later.
    void reset() { m_accumulator = 0.0; }

private:
    double m_accumulator = 0.0;
};

#endif // FIXEDSTEPPER_H
