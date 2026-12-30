// Groan engine: the LFO (eight shapes, in the module's order) and the slow random source "Drift". Header only; reusable.
// Everything random comes from a fixed seed, so it is the same after every reset.

#pragma once
#include "Params.h"
#include <cmath>
#include <cstdint>

namespace groan
{
    struct Random        // xorshift32
    {
        uint32_t s;
        explicit Random (uint32_t seed) : s (seed) {}
        float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 8388608.0f) - 1.0f; }   // -1 .. 1
    };

    // One cycle of a shape (phase 0 .. 1), -1 .. +1. from / to: the last and next random levels.
    inline float lfoWave (int shape, float p, float from, float to)
    {
        switch (shape)
        {
            case LfoRampUp:       return 2.0f * p - 1.0f;
            case LfoRampDown:     return 1.0f - 2.0f * p;
            case LfoSquare:       return p < 0.5f ? 1.0f : -1.0f;
            case LfoTriangle:     return 1.0f - 4.0f * std::fabs (p - 0.5f);
            case LfoSine:         return std::sin (6.28318531f * p);
            case LfoSweep:        return 1.0f - 2.0f * std::fabs (std::sin (3.14159265f * p));   // lingers low, peaks sharply
            case LfoRandomLevels: return from;
            default:              return from + (to - from) * p;                                 // random slopes
        }
    }

    class Lfo
    {
    public:
        void reset (int shape)
        {
            *this = Lfo();
            from = random.next();
            to = random.next();
            now = before = shape;
            smooth = lfoWave (shape, 0.0f, from, to);
        }
        // step = rate / sample rate; smoothing rounds the corners (no clicks); a new shape cross-fades.
        float next (double step, int shape, float smoothing, float fadeStep)
        {
            phase += step;
            if (phase >= 1.0) { phase -= std::floor (phase); from = to; to = random.next(); }
            if (shape != now && fade >= 1.0f) { before = now; now = shape; fade = 0.0f; }
            float v = lfoWave (now, (float) phase, from, to);
            if (fade < 1.0f)
            {
                fade += fadeStep;
                if (fade < 1.0f) v = lfoWave (before, (float) phase, from, to) * (1.0f - fade) + v * fade;
            }
            smooth += smoothing * (v - smooth);
            return smooth;
        }
        float position() const { return (float) phase; }
        float randomFrom() const { return from; }
        float randomTo() const { return to; }

    private:
        double phase = 0.0;
        Random random { 0x1234567u };
        float from = 0.0f, to = 0.0f, smooth = 0.0f, fade = 1.0f;
        int now = LfoSine, before = LfoSine;
    };

    // A slow random wander (-1 .. 1), a new goal every five seconds, eased in and out.
    class Drift
    {
    public:
        void reset() { *this = Drift(); from = 0.0f; to = random.next(); }
        float next (double sampleRate)
        {
            phase += 0.2 / sampleRate;
            if (phase >= 1.0) { phase -= 1.0; from = to; to = random.next(); }
            const float p = (float) phase;
            return from + (to - from) * p * p * (3.0f - 2.0f * p);
        }
    private:
        double phase = 0.0;
        Random random { 0x51F15EEDu };
        float from = 0.0f, to = 0.0f;
    };
} // namespace groan
