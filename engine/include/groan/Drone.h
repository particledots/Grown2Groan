// Groan engine: the drone oscillator. It reads one equation at its own clock rate and turns the steps into sound.
//
// The steps themselves (the bytebeat's grit) are kept. Each output sample is the exact average of the stepped signal over
// that sample, so the pitch is smooth at any clock rate. When a number or the equation changes, a second copy with the
// new setting takes over in a 12 ms cross-fade, so knobs and the up / down buttons do not click.

#pragma once
#include "Equations.h"

namespace groan
{
    class Drone
    {
    public:
        struct Setting
        {
            int equation = 0;
            uint32_t a[3] = { 0, 0, 0 };
            bool operator== (const Setting& o) const
            {
                return equation == o.equation && a[0] == o.a[0] && a[1] == o.a[1] && a[2] == o.a[2];
            }
        };

        void reset (const Setting& s) { *this = Drone(); now = s; }

        // ticks: how far the clock moves in this sample (at most 1). fadeStep: 1 / the cross-fade's length in samples.
        float next (double ticks, const Setting& want, float fadeStep)
        {
            if (! fading && ! (want == now))
            {
                coming = want;
                stateComing = state;
                fading = true;
                fade = 0.0f;
                heldComing = tick (coming.equation, stateComing, coming.a[0], coming.a[1], coming.a[2]);
            }
            if (fading)
            {
                fade += fadeStep;
                if (fade >= 1.0f) { now = coming; state = stateComing; held = heldComing; fading = false; }
            }
            float out = value();
            phase += ticks;
            if (phase >= 1.0)
            {
                phase -= 1.0;
                const float before = out;
                held = tick (now.equation, state, now.a[0], now.a[1], now.a[2]);
                if (fading) heldComing = tick (coming.equation, stateComing, coming.a[0], coming.a[1], coming.a[2]);
                const float part = ticks > 0.0 ? (float) (phase / ticks) : 0.0f;      // how much of this sample is after the step
                out = before + (value() - before) * part;
                ticked = true;
            }
            return out;
        }

        float value() const { return fading ? held + (heldComing - held) * fade : held; }
        bool takeTick() { const bool t = ticked; ticked = false; return t; }        // for the panel's picture

    private:
        Setting now, coming;
        EqState state, stateComing;
        float held = 0.0f, heldComing = 0.0f, fade = 0.0f;
        bool fading = false, ticked = false;
        double phase = 0.0;
    };
} // namespace groan
