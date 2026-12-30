#include "groan/Equations.h"

namespace groan
{
namespace
{
    using u32 = uint32_t;
    using u64 = uint64_t;

    // Division and remainder as the module chip of O_C does them: by zero gives 0, and the number itself.
    inline u32 rem (u32 a, u32 b) { return b != 0 ? a % b : a; }
    // Shifts of 32 or more give 0.
    inline u32 shr (u32 a, u32 n) { return n > 31 ? 0 : a >> n; }
    // x divided by 2 to the power (p / steps), in small steps between the whole shifts: a knob that would pick one of a
    // few shifts then moves smoothly. Exact at every multiple of 'steps'.
    inline u32 glideShift (u32 x, u32 p, u32 steps)
    {
        const u32 k = p / steps, f = p % steps;
        return (u32) (((u64) x * (2 * steps - f) / (2 * steps)) >> k);
    }
    // Folds a counter into a triangle, 0 .. 255.
    inline u32 tri (u32 x) { return (x & 256) != 0 ? 255 - (x & 255) : (x & 255); }

    // Each equation's loudness, so changing the equation keeps the level (measured over random settings).
    constexpr float kTrim[16] = { 0.98f, 0.84f, 0.80f, 0.91f, 0.83f, 1.60f, 1.27f, 1.05f,
                                  1.24f, 0.79f, 0.77f, 0.99f, 0.78f, 1.10f, 0.81f, 0.80f };
}

const char* equationName (int e)
{
    static const char* const names[16] = { "Hope", "Love", "Life", "Tichy", "Slab", "Swarm", "Choir", "Engine",
                                           "Throat", "Gears", "Drift", "Ladder", "Signal", "Whistlers", "Glass", "Rust" };
    return e >= 0 && e < 16 ? names[e] : "";
}

float tick (int e, EqState& s, u32 p0, u32 p1, u32 p2)
{
    const u32 t = ++s.t;
    u32 v = 0;

    if (e < 4)          // ---------------------------------------- from O_C (see the notice in Equations.h), repaired
    {
        switch (e)
        {
            case 0:     // "hope": from royal-paw.com/2012/01/bytebeats-in-c-and-python-generative-symphonies-...
            {
                const u32 T = t * 2;
                v = ((T * 3) & (t >> 10)) | ((T * p0) & (t >> 10))
                    | ((u32) (((u64) t * (33 + p2)) >> 4) & ((t >> 8) * (p1 + 1)) & (p2 | 1));
                break;
            }
            case 1:     // "love": by stephth, via youtube.com/watch?v=tCRPUv8V22o at 3:38
                v = ((t * (p0 != 0 ? p0 : 1)) & (t >> 4)) | ((t * p2) & (t >> 7)) | ((t * p1) & (t >> 10));
                break;
            case 2:     // "life": the second one listed at xifeng.weebly.com/bytebeats.html
                v = (((glideShift (t, p0, 24) | t) * p2) & ((5 * t) | shr (t, p2))) | (t ^ rem (t, p1 - (p1 >> 4) + 2));
                break;
            default:    // "Tichy": no credit given in O_C
                v = (((t * (p0 + 1)) >> 5) & glideShift (t >> 2, p1, 48)) | glideShift (t >> 4, p2, 48);
                break;
        }
        s.last = v & 0xFFFF;
        return (float) (int8_t) (uint8_t) (v & 255) * (1.0f / 128.0f) * kTrim[e];
    }

    // ------------------------------------------------------------------------------------------------ original
    auto count = [&s] (int i, u64 step) { s.c[i] += step; return (u32) (s.c[i] >> 12); };              // 4096 = the clock's speed
    auto slower = [&count] (int i, u32 p, u32 steps) { return count (i, glideShift (4096u, p, steps)); }; // halves every 'steps'
    auto ramp = [&s] (int i, u32 length) { if (++s.m[i] >= length) s.m[i] = 0; return s.m[i]; };

    switch (e)
    {
        case 4:         // Slab: two triangles a hair apart; A2 grinds their product into them
        {
            const u32 a = count (0, (64 + p0) * 128), b = count (1, (65 + p1) * 128);
            v = ((tri (a) + tri (b)) >> 1) ^ ((((a & 0xFFFF) * (b & 0xFFFF)) >> 10) & (p2 >> 1));
            break;
        }
        case 5:         // Swarm: four detuned saws, crossed with a slower one, and a second voice
        {
            const u32 d = p0 * p0 / 24 + 1, g = slower (4, p1, 28);
            u32 x = 0;
            for (u32 k = 0; k < 4; ++k) x += (count ((int) k, 8192 + k * d) ^ g) & 63;
            v = (x * 5 >> 3) + ((count (5, (128 + p2) * 16) & 127) * 3 >> 2);
            break;
        }
        case 6:         // Choir: three saws in intervals, the third crossed with a slower one
            v = (2 * t & 127) + (count (0, (64 + p0) * 64) & 63) + ((count (1, (64 + p1) * 32) ^ slower (2, p2, 32)) & 63);
            break;
        case 7:         // Engine: a hard-synced, fading ramp whose tone A2 sways
        {
            const u32 n = 96 + 2 * p0, m = ramp (0, n);
            v = ((m * (16 + p1 + (tri (t >> 8) * p2 >> 8)) >> 4) & 255) * (n - m) / n;
            break;
        }
        case 8:         // Throat: two formants inside one cycle
        {
            const u32 n = 80 + 2 * p0, m = ramp (0, n);
            v = ((((m * (8 + p1)) >> 3) & 127) + (((m * (8 + p2)) >> 2) & 127)) * (n - m) / n;
            break;
        }
        case 9:         // Gears: the product of two ramps of different lengths
        {
            const u32 a = ramp (0, 40 + p0), b = ramp (1, 43 + p1);
            v = glideShift (a * b >> 1, p2, 44);
            break;
        }
        case 10:        // Drift: two counters sliding past each other, and a third against them
        {
            const u32 a = count (0, 4096 + (p0 * p0 >> 9)), b = count (1, 4096 - (p0 >> 2)), c = count (2, (64 + p2) * 32);
            v = ((a ^ b) & 255) + ((slower (3, p1, 40) ^ c) & 127);
            break;
        }
        case 11:        // Ladder: two voices stepping through harmonics
        {
            const u32 c = count (0, glideShift (8 * 32, p2, 40));
            v = ((t * (1 + (c * (1 + (p0 >> 3)) % 8))) & 127) + ((t * (1 + ((c >> 1) * (1 + (p1 >> 2))) % 12)) & 127);
            break;
        }
        case 12:        // Signal: a pitch switched by crossed slow counters
        {
            const u32 k = 1 + ((count (0, glideShift (32 * 32, p0, 40)) ^ (t >> 13)) & (p1 >> 3));
            v = (t * k) ^ (slower (1, p2, 32) / 2);
            break;
        }
        case 13:        // Whistlers: two rising sweeps that fold over, and a tone across one of them
        {
            const u32 x = t & 0xFFFFF;
            v = (count (0, ((u64) x * (p0 + 1)) >> 9) & 127)
                + ((count (1, ((u64) x * (p1 + 1)) >> 7) & 127) ^ (count (2, (p2 + 1) * 64) & 127));
            break;
        }
        case 14:        // Glass: crossed counters, wrapped at an odd length
            v = ((t ^ count (0, glideShift (2048, p0, 28))) * (3 + (p1 >> 2))) % (129 + p2);
            break;
        default:        // Rust: feeds back into itself
            v = (3 * t + ((s.last * p0) >> 8)) ^ (slower (0, p1, 32) + ((s.last * p2) >> 8));
            break;
    }
    s.last = v & 255;
    return (float) (int8_t) (uint8_t) ((v ^ 128) & 255) * (1.0f / 128.0f) * kTrim[e];
}
} // namespace groan
