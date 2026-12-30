#include "groan/Engine.h"

#include <algorithm>
#include <cmath>

namespace groan
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr float kOscGain = 0.6f, kNoiseGain = 0.6f;       // into the filter, at full Level
    constexpr float kOutGain = 0.7f;                          // at Volume 0 dB (first load: about -19 LUFS, like the approved samples)
    constexpr float kModOctaves = 4.0f, kCvOctaves = 3.0f;
    constexpr double kMaxTicks = 80000.0;                     // the oscillator's clock never runs faster (Hz)
    constexpr float kDipSeconds = 0.004f;

    inline float smoothing (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (seconds * rate))); }
    inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
    inline float ease (float x) { return x * x * (3.0f - 2.0f * x); }
    // 4-point cubic between s[1] and s[2]
    inline float cubic (const float* s, float x)
    {
        const float a = 0.5f * (s[3] - s[0]) + 1.5f * (s[1] - s[2]);
        const float b = s[0] - 2.5f * s[1] + 2.0f * s[2] - 0.5f * s[3];
        return ((a * x + b) * x + 0.5f * (s[2] - s[0])) * x + s[1];
    }
}

Engine::Engine()
{
    for (auto& s : scopes) for (auto& v : s) v.store (0.0f, std::memory_order_relaxed);
    for (auto& a : scopeAt) a.store (0, std::memory_order_relaxed);
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (int k = 0; k < 3; ++k) decim[k].prepare (sr, 1 << (k + 1));
    limiter.prepare (sr);
    knobC = smoothing (0.015, sr);
    wheelC = smoothing (0.010, sr);
    lfoC = smoothing (0.0007, sr);
    choiceStep = (float) (1.0 / (0.020 * sr));
    dipStep = (float) (1.0 / (kDipSeconds * sr));
    dcR = 1.0 - 2.0 * kPi * 5.0 / sr;
    setFactor (params.quality);
    playing = offline = false;
    fresh = true;
    reset();
}

void Engine::reset()
{
    stackSize = 0;
    wheel = bend = 0.0f;
    gate = params.sounds == SoundsAlways ? 1.0f : 0.0f;     // (Fade is for the other two choices)
    dip = 0.0f;
    dipHold = 0;
    restartWanted = false;
    idle = 0;
    sleeping = false;
    limiter.reset();
    restartAll();
}

void Engine::setFactor (int q)
{
    quality = std::clamp (q, 0, 2);
    factor = factorFor (quality);
    decimIdx = quality;
    decim[decimIdx].reset();
    crossStep = (float) (1.0 / (0.012 * sr * factor));
    hpR = 1.0 - 2.0 * kPi * 8.0 / (sr * factor);
}

int Engine::latencySamples() const { return (int) std::lround (decim[decimIdx].latency()) + limiter.latency(); }

Drone::Setting Engine::wantedSetting() const
{
    Drone::Setting s;
    s.equation = std::clamp (params.equation, 0, kNumEquations - 1);
    for (int k = 0; k < 3; ++k) s.a[k] = (uint32_t) std::clamp (params.a[k], 0, 255);
    return s;
}

// Everything that makes the sound goes back to the same starting point, with the controls where they are now.
void Engine::restartAll (bool keepNote)
{
    drone.reset (wantedSetting());
    filter.reset();
    lfo.reset (std::clamp (params.lfoShape, 0, (int) kNumLfoShapes - 1));
    drift.reset();
    noise = Random (0x9E3779B9u);
    decim[decimIdx].reset();
    hpIn = hpOut = dcIn = dcOut = 0.0;
    oscLast = 0.0f;
    std::fill (std::begin (sideHist), std::end (sideHist), 0.0f);

    if (! keepNote)
    {
        lastNote = stackSize > 0 ? stack[stackSize - 1] : 60;
        notePlayed = stackSize > 0;
    }
    glidePitch = (float) (lastNote - 60);

    sRate.v = std::log2 (params.rate);
    sOsc.v = params.oscLevel;
    sNoise.v = params.noiseLevel;
    sCut.v = std::log2 (params.cut);
    sRes.v = params.res;
    sMod1.v = params.mod1;
    sMod2.v = params.mod2;
    sCv.v = params.cv;
    sSide.v = dbToGain (params.sideGain);
    sVol.v = params.volume * params.volume;
    sWheel.v = wheel;
    sBend.v = bend;
    sKeys.v = params.keys ? 1.0f : 0.0f;
    cMod2.start (params.mod2From);
    cCv.start (params.cvFrom);
    cIn.start (params.filterIn);
    cListen.start (params.listen);
    lastG = std::tan (kPi * std::clamp ((double) params.cut, 16.0, std::min (20000.0, 0.45 * sr)) / (sr * factor));
}

void Engine::setTransport (bool nowPlaying, bool nowOffline)
{
    const bool starts = nowPlaying && ! playing;
    const bool bounceBegins = nowOffline && ! offline;
    if (nowOffline && (starts || bounceBegins))
        reset();                                       // a bounce: exactly the same start every time, nothing left over
    else if (starts && params.restart && ! fresh)
        restartWanted = true;                          // (live: a 4 ms dip hides the jump)
    playing = nowPlaying;
    offline = nowOffline;
}

void Engine::noteOn (int note)
{
    note = std::clamp (note, 0, 127);
    noteOff (note);
    if (stackSize < 128) stack[stackSize++] = note;
    lastNote = note;
    if (! notePlayed) { glidePitch = (float) (note - 60); notePlayed = true; }       // the first note starts without glide
}

void Engine::noteOff (int note)
{
    int k = 0;
    for (int i = 0; i < stackSize; ++i) if (stack[i] != note) stack[k++] = stack[i];
    stackSize = k;
    if (stackSize > 0) lastNote = stack[stackSize - 1];                               // back to the note still held
}

void Engine::allNotesOff() { stackSize = 0; }

bool Engine::gateWanted() const
{
    if (params.sounds == SoundsPlaying) return playing;
    if (params.sounds == SoundsNoteHeld) return stackSize > 0;
    return true;
}

void Engine::record (int which, float v)
{
    const int at = scopeAt[which].load (std::memory_order_relaxed);
    scopes[which][(size_t) at].store (v, std::memory_order_relaxed);
    scopeAt[which].store ((at + 1) % kScopeSize, std::memory_order_release);
}

void Engine::scopeCopy (int which, float* dst, int n) const
{
    const int end = scopeAt[which].load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        dst[i] = scopes[which][(size_t) ((end - n + i + 2 * kScopeSize) % kScopeSize)].load (std::memory_order_relaxed);
}

void Engine::process (float* const* out, int numChannels, int n, const float* side)
{
    if (fresh)
    {
        // Controls or notes may have arrived since prepare(), as when a project loads: start from them, nothing fading out.
        if (params.quality != quality) setFactor (params.quality);
        gate = params.sounds == SoundsAlways ? 1.0f : 0.0f;
        restartAll (true);
        fresh = false;
    }
    const bool scopesOn = scopeActive.load (std::memory_order_relaxed);
    const auto setting = wantedSetting();
    const float tRate = std::log2 (std::clamp (params.rate, kRateMin, kRateMax));
    const float tCut = std::log2 (std::clamp (params.cut, kCutMin, kCutMax));
    const float tSide = dbToGain (std::clamp (params.sideGain, 0.0f, 24.0f));
    const float tVol = params.volume * params.volume;
    const float fadeStep = (float) (1.0 / (std::clamp (params.fade, kFadeMin, kFadeMax) * sr));
    const float glideC = params.glide > 0.0005f ? smoothing (params.glide / 4.0, sr) : 1.0f;
    const double lfoStep = std::clamp (params.lfoRate, kLfoMin, kLfoMax) / sr;
    const int shape = std::clamp (params.lfoShape, 0, (int) kNumLfoShapes - 1);
    const double osRate = sr * factor;
    const double topHz = std::min (20000.0, 0.45 * sr);
    const int sleepAfter = (int) (0.1 * sr);
    float peak = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const bool gateOn = gateWanted();
        // Silent for a while and nothing to do: sleep (the sound waits where it is).
        if (! gateOn && gate <= 0.0f && ! restartWanted && quality == params.quality)
        {
            if (idle < sleepAfter) ++idle;
        }
        else idle = 0;
        sleeping = idle >= sleepAfter;
        if (sleeping)
        {
            for (int c = 0; c < numChannels; ++c) out[c][i] = 0.0f;
            continue;
        }

        // A restart or a change of Quality: a short dip, the change, and (for Quality) a wait while the new filter fills.
        const bool change = restartWanted || params.quality != quality;
        if (change)
        {
            dip = gate <= 0.0f ? 0.0f : std::max (0.0f, dip - dipStep);
            if (dip <= 0.0f)
            {
                if (params.quality != quality) { setFactor (params.quality); lastG = -1.0; }
                if (restartWanted) { restartAll(); restartWanted = false; }
                dipHold = decim[decimIdx].numTaps() / factor + 1;
            }
        }
        else if (dipHold > 0) --dipHold;
        else if (dip < 1.0f) dip = std::min (1.0f, dip + dipStep);

        gate = gateOn ? std::min (1.0f, gate + fadeStep) : std::max (0.0f, gate - fadeStep);

        // ---------------------------------------------------------------- controls and modulation (project rate)
        const float vRate = sRate.next (tRate, knobC), vOsc = sOsc.next (params.oscLevel, knobC);
        const float vNoise = sNoise.next (params.noiseLevel, knobC), vCut = sCut.next (tCut, knobC);
        const float vRes = sRes.next (params.res, knobC), vMod1 = sMod1.next (params.mod1, knobC);
        const float vMod2 = sMod2.next (params.mod2, knobC), vCv = sCv.next (params.cv, knobC);
        const float vSide = sSide.next (tSide, knobC), vVol = sVol.next (tVol, knobC);
        const float vWheel = sWheel.next (wheel, wheelC), vBend = sBend.next (bend, wheelC);
        cMod2.step (std::clamp (params.mod2From, 0, (int) kNumMod2 - 1), choiceStep);
        cCv.step (std::clamp (params.cvFrom, 0, (int) kNumCv - 1), choiceStep);
        cIn.step (std::clamp (params.filterIn, 0, (int) kNumFilterIn - 1), choiceStep);
        cListen.step (std::clamp (params.listen, 0, (int) kNumListen - 1), choiceStep);

        const float vLfo = lfo.next (lfoStep, shape, lfoC, choiceStep);
        const float vDrift = drift.next (sr);
        const float white = noise.next();

        for (int k = 0; k < 3; ++k) sideHist[k] = sideHist[k + 1];
        const float sideIn = side != nullptr && std::isfinite (side[i]) ? std::clamp (side[i], -4.0f, 4.0f) : 0.0f;
        sideHist[3] = std::clamp (sideIn * vSide, -4.0f, 4.0f);
        const float sideMod = std::clamp (sideHist[1], -1.0f, 1.0f);

        const float keyGoal = (float) (lastNote - 60);
        glidePitch += glideC * (keyGoal - glidePitch);

        // the oscillator's clock
        const float cvSum = cCv.weight (CvLfo) * vLfo + cCv.weight (CvWheel) * vWheel + cCv.weight (CvDrift) * vDrift
                            + cCv.weight (CvNoise) * white + cCv.weight (CvSide) * sideMod;
        float octaves = vRate + kCvOctaves * vCv * cvSum;
        const float keyed = sKeys.next (params.keys ? 1.0f : 0.0f, knobC);           // (Keys on / off slides, no jump)
        octaves += keyed * (glidePitch + vBend) * (1.0f / 12.0f);
        const double ticks = std::min ({ (double) std::exp2 (octaves), kMaxTicks, osRate }) / osRate;

        // the filter's cutoff, without the oscillator's own part
        const float mod2Sum = cMod2.weight (Mod2Wheel) * vWheel + cMod2.weight (Mod2Keys) * glidePitch * (1.0f / 48.0f)
                              + cMod2.weight (Mod2Drift) * vDrift + cMod2.weight (Mod2Noise) * white
                              + cMod2.weight (Mod2Side) * sideMod;
        const double cutOct = (double) (vCut + kModOctaves * (vMod1 * vLfo + vMod2 * mod2Sum));
        const double hz = std::clamp (std::exp2 (cutOct), 16.0, topHz);
        const double g = std::tan (kPi * hz / osRate);
        if (lastG < 0.0) lastG = g;
        const bool byOsc = cMod2.uses (Mod2Osc) && std::fabs (vMod2) > 1.0e-5f;
        const float oscMod = kModOctaves * vMod2 * cMod2.weight (Mod2Osc);
        const double K = Filter::feedback (vRes);

        const float wMixIn = cIn.weight (InMix) + cIn.weight (InBoth), wSideIn = cIn.weight (InBoth) + cIn.weight (InSide);
        const float wF = cListen.weight (ListenFilter), wM = cListen.weight (ListenMix), wO = cListen.weight (ListenOsc),
                    wN = cListen.weight (ListenNoise);
        const float noisePart = kNoiseGain * vNoise * white;

        // ---------------------------------------------------------------- the sound (oversampled)
        float over[kMaxFactor];
        for (int k = 0; k < factor; ++k)
        {
            const float raw = drone.next (ticks, setting, crossStep);
            if (scopesOn && drone.takeTick()) record (ScopeOsc, drone.value());
            hpOut = (double) raw - hpIn + hpR * hpOut;
            hpIn = raw;
            oscLast = (float) hpOut;
            const float oscPart = kOscGain * vOsc * oscLast;
            const float frac = (float) (k + 1) / (float) factor;
            float x = wMixIn * (oscPart + noisePart);
            if (wSideIn > 0.0f) x += wSideIn * cubic (sideHist, frac);
            const double gk = byOsc ? std::tan (kPi * std::clamp (std::exp2 (cutOct + (double) (oscMod * std::clamp (oscLast, -1.0f, 1.0f))),
                                                                  16.0, topHz) / osRate)
                                    : lastG + (g - lastG) * (double) frac;
            const float f = (float) filter.next (x, gk, K);
            over[k] = wF * f + wM * x + wO * oscPart + wN * noisePart;
        }
        lastG = g;
        if (! filter.healthy()) { filter.reset(); std::fill (over, over + factor, 0.0f); }

        double y = decim[decimIdx].process (over);
        dcOut = y - dcIn + dcR * dcOut;
        dcIn = y;
        float z = (float) dcOut * ease (gate) * dip * vVol * kOutGain;
        if (! std::isfinite (z)) { z = 0.0f; restartAll(); }
        z = limiter.next (z);
        for (int c = 0; c < numChannels; ++c) out[c][i] = z;
        peak = std::max (peak, std::fabs (z));

        if (scopesOn)
        {
            record (ScopeNoise, white * vNoise);
            record (ScopeSide, sideHist[1]);
        }
        if (i == n - 1)
        {
            shownCut.store ((float) hz, std::memory_order_relaxed);
            shownLfoPos.store (lfo.position(), std::memory_order_relaxed);
            shownFrom.store (lfo.randomFrom(), std::memory_order_relaxed);
            shownTo.store (lfo.randomTo(), std::memory_order_relaxed);
        }
    }
    if (peak > outPeak.load (std::memory_order_relaxed)) outPeak.store (peak, std::memory_order_relaxed);
}
} // namespace groan
