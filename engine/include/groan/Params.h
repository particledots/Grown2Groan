// Groan engine: every setting the engine reads. Plain values, no plugin code.
//
// The list matches the plugin's full control list, which is fixed from the first build (0.1.0) so that saved projects
// never change. The order of every menu below is part of that list: new entries could only ever be added at the end.

#pragma once

namespace groan
{
    constexpr int kNumEquations = 16;

    enum LfoShape { LfoRampUp = 0, LfoRampDown, LfoSquare, LfoTriangle, LfoSine, LfoSweep, LfoRandomLevels, LfoRandomSlopes, kNumLfoShapes };
    enum Mod2From { Mod2Off = 0, Mod2Wheel, Mod2Keys, Mod2Drift, Mod2Osc, Mod2Noise, Mod2Side, kNumMod2 };
    enum CvFrom   { CvOff = 0, CvLfo, CvWheel, CvDrift, CvNoise, CvSide, kNumCv };
    enum FilterIn { InMix = 0, InBoth, InSide, kNumFilterIn };
    enum ListenTo { ListenFilter = 0, ListenMix, ListenOsc, ListenNoise, kNumListen };
    enum Sounds   { SoundsAlways = 0, SoundsPlaying, SoundsNoteHeld, kNumSounds };

    constexpr float kRateMin = 250.0f, kRateMax = 32000.0f;      // Sample Rate, Hz
    constexpr float kCutMin = 20.0f, kCutMax = 18000.0f;         // Cut, Hz
    constexpr float kLfoMin = 0.02f, kLfoMax = 30.0f;            // LFO rate, Hz
    constexpr float kFadeMin = 0.005f, kFadeMax = 20.0f;         // Fade, seconds
    constexpr float kGlideMax = 2.0f;                            // Glide, seconds (0 = off)

    struct Params     // the defaults are the first-load sound
    {
        // Drone oscillator
        int equation = 7;                       // 0 .. 15 (shown as 1 .. 16; the four lamps show this number in binary)
        int a[3] = { 47, 97, 86 };              // 0 .. 255
        float rate = 14000.0f;                  // the counter's speed in Hz: pitch and speed together
        float oscLevel = 0.8f;                  // 0 .. 1
        float noiseLevel = 0.0f;                // 0 .. 1
        // Filter
        float cut = 1200.0f;                    // Hz
        float res = 0.62f;                      // 0 .. 1
        float mod1 = 0.35f;                     // 0 .. 1: the LFO, up to +-4 octaves
        int mod2From = Mod2Wheel;
        float mod2 = 0.0f;                      // -1 .. 1: up to +-4 octaves
        // The oscillator's CV input
        int cvFrom = CvOff;
        float cv = 0.0f;                        // -1 .. 1: up to +-3 octaves
        // Side chain
        int filterIn = InMix;
        float sideGain = 0.0f;                  // dB, 0 .. 24
        // LFO
        float lfoRate = 0.2f;                   // Hz
        int lfoShape = LfoSine;
        // Output
        int listen = ListenFilter;
        float volume = 0.7079f;                 // 0 .. 1; the gain is its square (0.7079 = -6 dB, 1 = 0 dB)
        // Playing
        int sounds = SoundsAlways;
        float fade = 0.05f;                     // seconds
        bool keys = false;                      // notes set the pitch (middle C = the Sample Rate knob's own pitch)
        float glide = 0.0f;                     // seconds
        bool restart = true;                    // start from the same point whenever Logic starts playing
        int quality = 1;                        // 0 = 2x, 1 = 4x, 2 = 8x
    };

    // True if the side chain is used by anything (the panel dims its gain otherwise).
    inline bool usesSide (const Params& p) { return p.filterIn != InMix || p.mod2From == Mod2Side || p.cvFrom == CvSide; }
} // namespace groan
