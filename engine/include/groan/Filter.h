// Groan engine: the resonant low-pass filter, in the style of the MS20's (two poles, 12 dB per octave, the clipping
// inside the resonance path). Original code from the circuit's equations: a Sallen-Key low-pass whose output is fed back,
// through a soft clipper, to the foot of its first capacitor. Header only; reusable.
//
//   v1' = w (x - v1) + f'      f = K sat (y)      y' = w (v1 - y)
//
// Solved for each sample exactly (trapezoidal rule, Newton's method), so the feedback has no extra delay. Without the
// clipper the peak would grow without limit from K = 2; the clipper holds it, so the filter can sing but never run away.

#pragma once
#include <cmath>

namespace groan
{
    class Filter
    {
    public:
        static constexpr double kClip = 0.6;        // where the resonance path bends
        static constexpr double kBias = 0.12;       // a little lopsided, like diodes that do not match

        void reset() { s1 = s2 = y = 0.0; }

        // Resonance knob (0 .. 1) to feedback: at 0.9 it starts to sing by itself.
        static double feedback (double knob)
        {
            if (knob >= 0.9) return 2.0 + 3.5 * (knob - 0.9);
            return 2.0 * (1.0 - std::pow (1.0 - (knob > 0.0 ? knob : 0.0) / 0.9, 1.7));
        }

        // g = tan (pi * cutoff / sample rate), K from feedback().
        double next (double x, double g, double K)
        {
            const double offset = kTanhBias;
            const double B = g / ((1.0 + g) * (1.0 + g)) * K;
            const double A = (s2 + g / (1.0 + g) * (s1 + g * x)) / (1.0 + g);
            double th = 0.0;
            for (int i = 0; i < 4; ++i)
            {
                th = std::tanh (y / kClip + kBias);
                const double step = (y - A - B * kClip * kNorm * (th - offset)) / (1.0 - B * kNorm * (1.0 - th * th));
                y -= step;
                if (std::fabs (step) < 1.0e-7) break;
            }
            const double f = K * kClip * kNorm * (std::tanh (y / kClip + kBias) - offset);
            const double v1 = (s1 + g * x + f) / (1.0 + g);
            s1 += 2.0 * g * (x - v1);
            s2 += 2.0 * g * (v1 - y);
            return y;
        }

        bool healthy() const { return std::isfinite (y) && std::isfinite (s1) && std::isfinite (s2); }

    private:
        static constexpr double kTanhBias = 0.11942729853438588;          // tanh (kBias)
        static constexpr double kNorm = 1.0 / (1.0 - kTanhBias * kTanhBias);   // so that sat (y) = y for small y
        double s1 = 0.0, s2 = 0.0, y = 0.0;
    };
} // namespace groan
