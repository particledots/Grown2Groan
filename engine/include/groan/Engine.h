// Groan engine: the whole voice. Plain C++17, no plugin code.
//
//   drone oscillator x Level --+
//                              +--> mix --> filter --> Listen To --> Fade (Sounds) --> Volume --> safety limiter --> out
//   white noise x Level -------+     ^        ^ cut: knob + LFO x Mod 1 + chosen source x Mod 2
//                       side chain --+
//
// The oscillator, the filter and Listen To run at 2x, 4x (the default) or 8x the project's sample rate and are brought
// back down with one steep filter. Everything else runs at the project's rate. One mono voice, the same on both sides.
//
// Repeatable: every start (Restart on Play, and always when bouncing) puts every part back to the same point: the
// oscillator's clock, the LFO, Drift, the noise, the filter and the pitch set by notes. The result does not depend on
// the block size.

#pragma once
#include "Decimator.h"
#include "Drone.h"
#include "Filter.h"
#include "Lfo.h"
#include "Limiter.h"
#include "Params.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace groan
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 8;
        static constexpr int kScopeSize = 2048;
        enum Scope { ScopeOsc = 0, ScopeNoise, ScopeSide, kNumScopes };      // the panel's three pictures

        Engine();
        void prepare (double sampleRate, int maxBlockSize);
        void reset();                                        // back to the starting point, silent

        // Audio thread only, in time order.
        void setParams (const Params& p) { params = p; }
        // Once per block, before process(). playing: Logic's transport runs. offline: Logic is bouncing.
        void setTransport (bool playing, bool offline);
        void noteOn (int note);
        void noteOff (int note);
        void allNotesOff();
        void pitchBend (float semitones) { bend = semitones; }       // -2 .. +2
        void modWheel (float v) { wheel = v; }                       // 0 .. 1
        // side: the side chain, mono, n samples, or nullptr.
        void process (float* const* out, int numChannels, int n, const float* side = nullptr);

        int latencySamples() const;
        int oversampling() const { return factor; }
        static int factorFor (int quality) { return quality <= 0 ? 2 : (quality == 1 ? 4 : 8); }
        bool asleep() const { return sleeping; }                     // silent and costing nothing

        // For the panel (any thread).
        float cutNow() const      { return shownCut.load (std::memory_order_relaxed); }
        float lfoPosition() const { return shownLfoPos.load (std::memory_order_relaxed); }
        float lfoFrom() const     { return shownFrom.load (std::memory_order_relaxed); }
        float lfoTo() const       { return shownTo.load (std::memory_order_relaxed); }
        float takeOutputPeak()    { return outPeak.exchange (0.0f, std::memory_order_relaxed); }
        void setScopeActive (bool on) { scopeActive.store (on, std::memory_order_relaxed); }
        // The newest n samples, oldest first. The oscillator's picture holds one entry per tick of its clock.
        void scopeCopy (int which, float* dst, int n) const;

    private:
        struct Smooth
        {
            float v = 0.0f;
            float next (float target, float c) { v += c * (target - v); if (std::fabs (target - v) < 1.0e-6f) v = target; return v; }
        };
        // A menu: when its choice changes, the new one fades in over the old one.
        struct Choice
        {
            int now = 0, before = 0;
            float w = 1.0f;
            void start (int c) { now = before = c; w = 1.0f; }
            void step (int want, float s)
            {
                if (want != now && w >= 1.0f) { before = now; now = want; w = 0.0f; }
                else if (w < 1.0f) { w += s; if (w > 1.0f) w = 1.0f; }
            }
            float weight (int c) const { return (c == now ? w : 0.0f) + (c == before ? 1.0f - w : 0.0f); }
            bool uses (int c) const { return c == now || (w < 1.0f && c == before); }
        };

        void restartAll (bool keepNote = false);
        void setFactor (int quality);
        Drone::Setting wantedSetting() const;
        bool gateWanted() const;
        float notePitch() const;
        void record (int which, float v);

        Params params;
        double sr = 48000.0;
        int factor = 4, decimIdx = 1, quality = 1;

        Drone drone;
        Filter filter;
        Lfo lfo;
        Drift drift;
        Random noise { 0x9E3779B9u };
        Decimator decim[3];
        Limiter limiter;

        // smoothed controls
        Smooth sRate, sOsc, sNoise, sCut, sRes, sMod1, sMod2, sCv, sSide, sVol, sWheel, sBend, sKeys;
        Choice cMod2, cCv, cIn, cListen;
        float knobC = 0.001f, wheelC = 0.002f, lfoC = 0.02f, choiceStep = 0.001f, crossStep = 0.0001f;
        double lastG = 0.1;
        double hpIn = 0.0, hpOut = 0.0, hpR = 0.9999;          // the oscillator's DC blocker (oversampled)
        double dcIn = 0.0, dcOut = 0.0, dcR = 0.9999;          // the output's
        float oscLast = 0.0f;
        float sideHist[4] = {};

        // Fade (Sounds) and the short dip that hides a restart or a change of Quality
        float gate = 0.0f;
        float dip = 1.0f, dipStep = 0.005f;
        int dipHold = 0;
        bool restartWanted = false;
        int idle = 0;
        bool sleeping = false;

        // transport and notes
        bool playing = false, offline = false, fresh = true;
        int stack[128] = {};
        int stackSize = 0;
        int lastNote = 60;
        bool notePlayed = false;
        float glidePitch = 0.0f;
        float bend = 0.0f, wheel = 0.0f;

        std::atomic<float> shownCut { 1000.0f }, shownLfoPos { 0.0f }, shownFrom { 0.0f }, shownTo { 0.0f }, outPeak { 0.0f };
        std::atomic<bool> scopeActive { false };
        std::array<std::atomic<float>, kScopeSize> scopes[kNumScopes];
        std::atomic<int> scopeAt[kNumScopes];
    };
} // namespace groan
