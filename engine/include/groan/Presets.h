// Groan engine: the factory presets (the Preset menu). Plain C++, no plugin code. Header only.
//
// Entry 0 is Init (the first-load sound). Entries 1 to 16 are one preset for each equation, in the same order. Entries
// are only ever added at the END of the list: the chosen preset is saved with a project.
//
// A preset sets every control that makes the sound. It never changes Quality, Sounds or Restart on Play: those are the
// player's own set-up. None needs the side chain, and none needs a note (Keys is off in all of them).
//
// Level matched: each preset's Volume is chosen so that it is as loud as Init (K-weighted, as streaming services
// measure loudness, over its first 20 seconds; the engine test checks it).

#pragma once
#include "Params.h"

namespace groan
{
namespace presets
{
    constexpr int kNumPresets = 17;

    struct Row
    {
        const char* name;
        int a0, a1, a2;
        float rate, osc, noise, cut, res, mod1;
        int mod2From; float mod2;
        int cvFrom; float cv;
        float lfoRate; int lfoShape;
        float volume;
    };

    // The equation of entry i is i (1 .. 16).
    constexpr Row kRows[kNumPresets - 1] = {
        // name                 A0   A1   A2   rate    osc   noise cut     res   mod1  mod2             amount cv        amount rate  shape           volume
        { "First Light",        213, 246, 166,  7000.0f, 0.80f, 0.02f, 1500.0f, 0.45f, 0.30f, Mod2Drift,  0.20f, CvOff,    0.00f, 0.06f, LfoSine,         0.771f },
        { "Lantern Street",      22,  15, 236,  6000.0f, 0.80f, 0.00f, 1100.0f, 0.60f, 0.35f, Mod2Off,    0.00f, CvOff,    0.00f, 0.25f, LfoTriangle,     0.677f },
        { "Low Tide",            94,  51, 130,  9000.0f, 0.80f, 0.10f,  500.0f, 0.50f, 0.30f, Mod2Drift,  0.15f, CvOff,    0.00f, 0.08f, LfoSine,         0.840f },
        { "Night Signals",      209, 100,  49, 20000.0f, 0.80f, 0.00f, 2200.0f, 0.55f, 0.20f, Mod2Off,    0.00f, CvOff,    0.00f, 0.12f, LfoRandomSlopes, 0.842f },
        { "Dark Slab",           60,  62,  70, 13500.0f, 0.80f, 0.05f,  420.0f, 0.55f, 0.30f, Mod2Off,    0.00f, CvOff,    0.00f, 0.12f, LfoSine,         0.836f },
        { "Swarm at Dusk",       11,  98, 159, 10000.0f, 0.80f, 0.04f,  900.0f, 0.40f, 0.25f, Mod2Drift,  0.25f, CvOff,    0.00f, 0.10f, LfoTriangle,     0.756f },
        { "Stone Choir",        190,  56, 135,  8000.0f, 0.80f, 0.06f,  700.0f, 0.65f, 0.25f, Mod2Off,    0.00f, CvDrift,  0.02f, 0.07f, LfoSine,         0.694f },
        { "Engine Room",         24,  18, 112,  9000.0f, 0.90f, 0.08f,  650.0f, 0.70f, 0.45f, Mod2Off,    0.00f, CvOff,    0.00f, 1.50f, LfoRampDown,     0.740f },
        { "Throat Song",        241,  59, 183, 24000.0f, 0.80f, 0.03f, 1000.0f, 0.80f, 0.35f, Mod2Off,    0.00f, CvOff,    0.00f, 0.18f, LfoSweep,        0.790f },
        { "Slow Gears",         165,  59, 193, 10000.0f, 0.80f, 0.05f,  750.0f, 0.60f, 0.35f, Mod2Osc,    0.12f, CvOff,    0.00f, 0.50f, LfoSquare,       0.733f },
        { "Drifting Hull",       14, 116,  60,  7000.0f, 0.80f, 0.05f,  550.0f, 0.55f, 0.25f, Mod2Drift,  0.25f, CvDrift, -0.05f, 0.05f, LfoSine,         0.804f },
        { "Nowhere Ladder",      80,  35, 226,  7000.0f, 0.80f, 0.00f, 1400.0f, 0.50f, 0.30f, Mod2Off,    0.00f, CvOff,    0.00f, 0.30f, LfoRampUp,       0.723f },
        { "Lost Signal",        119,  19, 232, 14000.0f, 0.80f, 0.10f,  900.0f, 0.72f, 0.40f, Mod2Off,    0.00f, CvOff,    0.00f, 3.00f, LfoRandomLevels, 0.698f },
        { "Whistlers",           27, 243,  72,  6000.0f, 0.75f, 0.12f, 1800.0f, 0.55f, 0.30f, Mod2Drift,  0.20f, CvOff,    0.00f, 0.09f, LfoRandomSlopes, 0.697f },
        { "Glass Weather",      159,  62,  63,  6000.0f, 0.75f, 0.15f, 1300.0f, 0.78f, 0.35f, Mod2Drift,  0.20f, CvOff,    0.00f, 0.15f, LfoSine,         0.664f },
        { "Rust",                81, 211,  77,  5000.0f, 0.80f, 0.03f,  800.0f, 0.60f, 0.30f, Mod2Noise,  0.10f, CvOff,    0.00f, 0.20f, LfoTriangle,     0.830f },
    };

    inline const char* name (int i) { return i == 0 ? "Init" : (i > 0 && i < kNumPresets ? kRows[i - 1].name : ""); }

    inline Params get (int i)
    {
        Params p;                                   // Init: exactly the defaults
        if (i <= 0 || i >= kNumPresets) return p;
        const Row& r = kRows[i - 1];
        p.equation = i - 1;
        p.a[0] = r.a0; p.a[1] = r.a1; p.a[2] = r.a2;
        p.rate = r.rate; p.oscLevel = r.osc; p.noiseLevel = r.noise;
        p.cut = r.cut; p.res = r.res; p.mod1 = r.mod1;
        p.mod2From = r.mod2From; p.mod2 = r.mod2;
        p.cvFrom = r.cvFrom; p.cv = r.cv;
        p.lfoRate = r.lfoRate; p.lfoShape = r.lfoShape;
        p.volume = r.volume;
        return p;
    }
} // namespace presets
} // namespace groan
