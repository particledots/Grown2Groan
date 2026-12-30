// Groan engine: the safety limiter, always on. Nothing leaves the plugin above -1 dB (0.891). It looks 1.5 ms ahead and
// turns the level down smoothly before a peak arrives; sounds below the ceiling pass unchanged. Header only; reusable.

#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace groan
{
    class Limiter
    {
    public:
        static constexpr float kCeiling = 0.8913f;

        void prepare (double sampleRate)
        {
            n = std::max (8, (int) (0.0015 * sampleRate));
            release = (float) (1.0 - std::exp (-1.0 / (0.08 * sampleRate)));
            reset();
        }
        void reset()
        {
            sound.assign ((size_t) n, 0.0f);
            want.assign ((size_t) n, 1.0f);
            gain.assign ((size_t) n, 1.0f);
            pos = 0; sum = n; level = 1.0f; lowest = 1.0f;
        }
        int latency() const { return n; }

        float next (float x)
        {
            const float w = std::min (1.0f, kCeiling / std::max (1.0e-9f, std::fabs (x)));
            const float leaving = want[(size_t) pos];
            want[(size_t) pos] = w;
            if (w <= lowest) lowest = w;
            else if (leaving <= lowest) lowest = *std::min_element (want.begin(), want.end());
            level = lowest < level ? lowest : level + (lowest - level) * release;
            sum += (double) level - (double) gain[(size_t) pos];
            gain[(size_t) pos] = level;
            const float out = sound[(size_t) pos] * (float) (sum / n);
            sound[(size_t) pos] = x;
            if (++pos == n) { pos = 0; sum = 0.0; for (float g : gain) sum += g; }     // (summed afresh: no rounding builds up)
            return std::clamp (out, -kCeiling, kCeiling);
        }
        float reduction() const { return level; }     // 1 = not limiting

    private:
        int n = 72, pos = 0;
        std::vector<float> sound, want, gain;
        float release = 0.001f, level = 1.0f, lowest = 1.0f;
        double sum = 72.0;
    };
} // namespace groan
