// Self-test of the Groan engine. The build fails if any check fails.
//
//   1. Equations: none falls silent and every knob changes the sound over its whole travel, from the first second to two
//      hours in; the O_C ones and the new ones alike.
//   2. The clock: Sample Rate, Keys, bend and CV In set the pitch exactly.
//   3. Knobs, the equation buttons and every menu do not click.
//   4. The filter: slope, where it starts to sing, its tuning, and how loud it can get.
//   5. The LFO's eight shapes and its speed; Mod 1 and Mod 2.
//   6. Listen To, the filter's input and the side chain.
//   7. Sounds (Always / Playing / Note held), Fade, Restart on Play and bouncing: the same result every time, whatever
//      the block size.
//   8. Safety: heavy random settings stay finite and at or below the limiter's ceiling; Quality changes.
//   9. Presets: every one sounds, equal loudness, none touches the player's own settings.
//  10. CPU limits: 2x 8 %, 4x 12 %, 8x 22 % of one core.

#include "groan/Engine.h"
#include "groan/Equations.h"
#include "groan/Presets.h"
#include "loudness.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>

using namespace groan;

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr double kPi = 3.14159265358979323846;
using Buf = std::vector<float>;

static double rms (const Buf& v, size_t from = 0, size_t to = 0)
{
    if (to == 0) to = v.size();
    double m = 0.0, e = 0.0;
    for (size_t i = from; i < to; ++i) m += v[i];
    m /= (double) (to - from);
    for (size_t i = from; i < to; ++i) e += (v[i] - m) * (v[i] - m);
    return std::sqrt (e / (double) (to - from));
}
static double peakOf (const Buf& v, size_t from = 0) { double m = 0; for (size_t i = from; i < v.size(); ++i) m = std::max (m, (double) std::fabs (v[i])); return m; }
static double dB (double x) { return 20.0 * std::log10 (x + 1.0e-12); }
// Level of one frequency (Hann window, Goertzel)
static double toneAt (const Buf& v, double hz, double sr, size_t from = 0)
{
    double re = 0, im = 0, w = 0;
    const size_t n = v.size() - from;
    for (size_t i = 0; i < n; ++i)
    {
        const double h = 0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) n), a = 2 * kPi * hz * (double) i / sr;
        re += h * v[from + i] * std::cos (a); im += h * v[from + i] * std::sin (a); w += h;
    }
    return 2.0 * std::sqrt (re * re + im * im) / w;
}

struct Rig
{
    Engine e;
    Params p;
    double sr;
    int block;
    bool playing = false, offline = false;
    std::function<float (long)> side;
    long clock = 0;
    explicit Rig (const Params& start, double rate = 48000.0, int blockSize = 256) : p (start), sr (rate), block (blockSize)
    {
        e.setParams (p);
        e.prepare (sr, block);
    }
    void run (Buf& out, double seconds, const std::function<void (long, Params&)>& move = {})
    {
        long n = std::lround (seconds * sr);
        Buf s ((size_t) block);
        while (n > 0)
        {
            const int m = (int) std::min<long> (n, block);
            if (move) move (clock, p);
            e.setParams (p);
            e.setTransport (playing, offline);
            const size_t at = out.size();
            out.resize (at + (size_t) m);
            if (side) for (int i = 0; i < m; ++i) s[(size_t) i] = side (clock + i);
            float* o[1] = { out.data() + at };
            e.process (o, 1, m, side ? s.data() : nullptr);
            n -= m; clock += m;
        }
    }
    Buf take (double seconds) { Buf b; run (b, seconds); return b; }
};

// A plain set-up: the bare oscillator, no filter movement
static Params plain()
{
    Params p;
    p.mod1 = 0.0f;
    p.listen = ListenOsc;
    return p;
}

// ------------------------------------------------------------------------------------------------ 1. equations

static Buf ticks (int e, uint32_t t0, const uint32_t* a, int n)
{
    EqState s;
    s.t = t0;
    Buf v ((size_t) n);
    for (int i = 0; i < 64; ++i) tick (e, s, a[0], a[1], a[2]);
    for (auto& x : v) x = tick (e, s, a[0], a[1], a[2]);
    return v;
}
// The size of every partial (16384-point FFT, Hann window): changes in pitch, detuning or tone colour all show.
static std::vector<double> spectrum (const Buf& v)
{
    const size_t n = v.size();
    std::vector<double> re (n), im (n, 0.0);
    double mean = 0; for (float x : v) mean += x; mean /= (double) n;
    for (size_t i = 0, r = 0; i < n; ++i)
    {
        re[r] = (v[i] - mean) * (0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) n));
        size_t bit = n >> 1;
        while (bit != 0 && (r & bit) != 0) { r ^= bit; bit >>= 1; }
        r |= bit;
    }
    for (size_t len = 2; len <= n; len <<= 1)
        for (size_t k = 0; k < len / 2; ++k)
        {
            const double c = std::cos (-2 * kPi * (double) k / (double) len), d = std::sin (-2 * kPi * (double) k / (double) len);
            for (size_t a = k; a < n; a += len)
            {
                const size_t b = a + len / 2;
                const double x = re[b] * c - im[b] * d, y = re[b] * d + im[b] * c;
                re[b] = re[a] - x; im[b] = im[a] - y; re[a] += x; im[a] += y;
            }
        }
    std::vector<double> m (n / 2);
    for (size_t i = 0; i < n / 2; ++i) m[i] = std::sqrt (re[i] * re[i] + im[i] * im[i]);
    return m;
}

static void testEquations()
{
    std::mt19937 g (7u);
    auto any = [&g] { return (uint32_t) std::uniform_int_distribution<int> (0, 255) (g); };
    const uint32_t starts[5] = { EqState::kStart, 600000u, 4800000u, 57600000u, 400000000u };
    int silent = 0, tried = 0;
    double worstTrim = 0.0;
    int weakest = 0;
    for (int e = 0; e < kNumEquations; ++e)
    {
        std::vector<double> levels;
        for (uint32_t t0 : starts)
            for (int k = 0; k < 60; ++k)
            {
                uint32_t a[3];
                for (auto& x : a) { const int c = std::uniform_int_distribution<int> (0, 5) (g); x = c == 0 ? 0u : (c == 1 ? 255u : any()); }
                const double r = rms (ticks (e, t0, a, 16384));
                levels.push_back (r);
                ++tried;
                if (r < 0.02) { ++silent; std::printf ("  silent: equation %d at %u %u %u, clock %u\n", e + 1, a[0], a[1], a[2], t0); }
            }
        std::sort (levels.begin(), levels.end());
        worstTrim = std::max (worstTrim, std::fabs (dB (levels[levels.size() / 2] / 0.45)));

        // (Equations 1 and 2 change slowly: a knob can be faint for a few seconds and strong the next, so the clock is
        // taken at six places along their half-minute cycle, some of them hours in.)
        // Every knob: from each eighth of its travel to the next, the samples always change, and for most settings the
        // tone colour clearly does too.
        for (int knob = 0; knob < 3; ++knob)
        {
            int same = 0, faint = 0, steps = 0;
            for (int k = 0; k < 6; ++k)
            {
                uint32_t a[3] = { 20 + any() % 216, 20 + any() % 216, 20 + any() % 216 };
                Buf before; std::vector<double> bb;
                for (int s = 0; s <= 8; ++s)
                {
                    a[knob] = (uint32_t) std::min (255, 3 + s * 31);        // (odd steps too: not only multiples of 32)
                    const Buf now = ticks (e, starts[k % 4] + 45000u * (uint32_t) (k + 1), a, 16384);
                    const auto b = spectrum (now);
                    if (s > 0)
                    {
                        double d = 0, size = 0, bd = 0, bs = 0;
                        for (size_t i = 0; i < now.size(); ++i) { d += std::fabs (now[i] - before[i]); size += std::fabs (now[i]); }
                        for (size_t i = 0; i < b.size(); ++i) { bd += (b[i] - bb[i]) * (b[i] - bb[i]); bs += bb[i] * bb[i]; }
                        if (d < 0.01 * size) ++same;
                        if (std::sqrt (bd / (bs + 1e-12)) < 0.05) ++faint;
                        ++steps;
                    }
                    before = now; bb = b;
                }
            }
            CHECK (same <= 1, "equation %d, A%d: %d of %d eighths of its travel change nothing", e + 1, knob, same, steps);
            weakest = std::max (weakest, faint);
            CHECK (faint * 4 <= steps, "equation %d, A%d: %d of %d eighths of its travel barely change the tone", e + 1, knob, faint, steps);
        }
    }
    CHECK (silent == 0, "%d of %d settings are silent", silent, tried);
    CHECK (worstTrim < 2.5, "equations are level matched (worst %.2f dB)", worstTrim);
    std::printf ("equations: 16, %d settings from the start to hours in, %d silent; level matched within %.1f dB; every knob changes the sound (faint in at most %d of 48 steps)\n", tried, silent, worstTrim, weakest);
}

// ------------------------------------------------------------------------------------------------ 2. pitch

// Engine (equation 8) repeats every 96 + 2 x A0 ticks when A2 is 0, so its pitch is known exactly.
static double measuredHz (const Buf& v, double sr, double expect)
{
    // phase advance of the fundamental between two halves
    const size_t n = v.size() / 2;
    auto phase = [&] (size_t from)
    {
        double re = 0, im = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const double h = 0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) n), a = 2 * kPi * expect * (double) (from + i) / sr;
            re += h * v[from + i] * std::cos (a); im -= h * v[from + i] * std::sin (a);
        }
        return std::atan2 (im, re);
    };
    double d = phase (n) - phase (0);
    while (d > kPi) d -= 2 * kPi;
    while (d < -kPi) d += 2 * kPi;
    return expect + d / (2 * kPi) * sr / (double) n;
}

static void testPitch()
{
    double worst = 0.0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int q : { 0, 1, 2 })
            for (float rate : { 4000.0f, 8000.0f, 32000.0f })
            {
                Params p = plain();
                p.a[0] = 50; p.a[2] = 0; p.rate = rate; p.quality = q;
                Rig r (p, sr);
                Buf v = r.take (0.3); v = r.take (1.0);
                const double want = rate / 196.0, hz = measuredHz (v, sr, want), cents = 1200.0 * std::log2 (hz / want);
                worst = std::max (worst, std::fabs (cents));
                CHECK (std::fabs (cents) < 1.0, "Sample Rate %.0f at %.0f Hz, quality %d: %.3f Hz, %.2f cents off", rate, sr, q, hz, cents);
            }
    // Keys, bend, CV In
    auto pitched = [&] (const std::function<void (Rig&)>& set, double octaves, const char* what)
    {
        Params p = plain();
        p.a[0] = 50; p.a[2] = 0; p.rate = 8000.0f;
        Rig r (p);
        set (r);
        Buf v = r.take (0.8); v = r.take (1.0);
        const double want = 8000.0 / 196.0 * std::exp2 (octaves), hz = measuredHz (v, 48000.0, want), cents = 1200.0 * std::log2 (hz / want);
        CHECK (std::fabs (cents) < 2.0, "%s: %.2f cents off", what, cents);
        worst = std::max (worst, std::fabs (cents));
    };
    pitched ([] (Rig& r) { r.p.keys = true; r.e.noteOn (72); }, 1.0, "Keys, C5");
    pitched ([] (Rig& r) { r.p.keys = true; r.e.noteOn (55); r.e.noteOff (55); }, -5.0 / 12.0, "Keys: the last note stays after it is let go");
    pitched ([] (Rig& r) { r.e.noteOn (72); }, 0.0, "Keys off: notes do not move the pitch");
    pitched ([] (Rig& r) { r.p.keys = true; r.e.noteOn (60); r.e.pitchBend (2.0f); }, 2.0 / 12.0, "bend");
    pitched ([] (Rig& r) { r.p.keys = true; r.p.glide = 0.3f; r.e.noteOn (60); r.e.noteOn (67); }, 7.0 / 12.0, "Glide arrives");
    pitched ([] (Rig& r) { r.p.cvFrom = CvWheel; r.p.cv = 0.5f; r.e.modWheel (1.0f); }, 1.5, "CV In from the wheel");
    pitched ([] (Rig& r) { r.p.cvFrom = CvSide; r.p.cv = -1.0f; r.side = [] (long) { return 0.5f; }; }, -1.5, "CV In from the side chain");
    std::printf ("pitch: Sample Rate, Keys, bend, Glide and CV In within %.2f cents\n", worst);
}

// ------------------------------------------------------------------------------------------------ 3. clicks

// The sharpest bend in the sound (second difference): a click stands out against the sound's own edges.
static double sharpest (const Buf& v, size_t from, size_t to)
{
    double m = 0.0;
    for (size_t i = std::max<size_t> (from, 2); i < to; ++i) m = std::max (m, (double) std::fabs (v[i] - 2 * v[i - 1] + v[i - 2]));
    return m;
}

static void testClicks()
{
    // Through a low, closed filter the sound has no edges of its own, so any click shows. All 16 equations.
    double worst = 0.0;
    auto quiet = [] (int e) { Params p; p.equation = e; p.cut = 300.0f; p.res = 0.2f; p.mod1 = 0.0f; p.a[0] = 90; p.a[1] = 110; p.a[2] = 100; return p; };
    for (int e = 0; e < kNumEquations; ++e)
    {
        double own = 0.0;
        for (int k : { 0, 1 })
        {
            Params p = quiet ((e + k) % 16);
            Rig still (p);
            Buf a = still.take (1.0);
            own = std::max (own, sharpest (a, 4800, a.size()));
        }
        for (int knob = 0; knob < 4; ++knob)
        {
            Rig r (quiet (e));
            Buf b;
            r.run (b, 0.5);
            r.run (b, 1.0, [&] (long n, Params& p)
            {
                const float x = (float) (n - 24000) / 48000.0f;
                if (knob < 3) p.a[knob] = (int) (255.0f * std::fabs (1.0f - 2.0f * x));
                else if (n > 36000) p.equation = (e + 1) % 16;
            });
            // the sound also changes its own edges on the way: compare with the sharpest anywhere on the knob's travel
            double reference = own;
            if (knob < 3)
                for (int s = 0; s <= 6; ++s)
                {
                    Params p = quiet (e); p.a[knob] = std::min (255, s * 43);
                    Rig still (p); Buf a = still.take (0.4);
                    reference = std::max (reference, sharpest (a, 4800, a.size()));
                }
            const double ratio = sharpest (b, 4800, b.size()) / std::max (reference, 1.0e-4);
            worst = std::max (worst, ratio);
            CHECK (ratio < 2.0, "equation %d, %s: %.2f times the sound's own sharpest edge", e + 1, knob < 3 ? "turning a knob" : "next equation", ratio);
        }
    }
    std::printf ("clicks: turning A0 to A2 and changing the equation: at most %.2f times the sound's own edges\n", worst);

    // Every other control jumping from end to end, over a dark steady tone
    struct Jump { const char* name; std::function<void (Params&)> to; };
    const std::vector<Jump> jumps = {
        { "Osc Level", [] (Params& p) { p.oscLevel = 0.0f; } },        { "Volume", [] (Params& p) { p.volume = 0.0f; } },
        { "Cut", [] (Params& p) { p.cut = 60.0f; } },                  { "Resonance", [] (Params& p) { p.res = 0.0f; } },
        { "Mod 1", [] (Params& p) { p.mod1 = 0.5f; } },                { "LFO shape", [] (Params& p) { p.lfoShape = LfoRampDown; } },
        { "CV In", [] (Params& p) { p.cvFrom = CvLfo; } },             { "Mod 2 From", [] (Params& p) { p.mod2From = Mod2Drift; } },
        { "Filter Input", [] (Params& p) { p.filterIn = InSide; } },   { "Keys", [] (Params& p) { p.keys = true; } },
        { "Restart", [] (Params&) {} },                                { "Quality", [] (Params& p) { p.quality = 0; } },
        { "Quality 8x", [] (Params& p) { p.quality = 2; } },           { "Listen To", [] (Params& p) { p.listen = ListenNoise; } } };
    double worstJump = 0.0;
    for (const auto& j : jumps)
    {
        Params p = quiet (6);
        p.mod1 = 0.1f; p.cv = 0.2f; p.mod2 = 0.3f;
        Rig still (p); const Buf a = still.take (1.5);
        Params after = p; j.to (after);                       // the sound may have sharper edges of its own afterwards
        Rig later (after); const Buf c = later.take (1.5);
        Rig r (p); Buf b;
        r.run (b, 0.7);
        j.to (r.p);
        if (std::strcmp (j.name, "Restart") == 0) r.playing = true;
        r.run (b, 0.8);
        const double own = std::max (sharpest (a, 9600, a.size()), sharpest (c, 9600, c.size())), now = sharpest (b, 9600, b.size());
        // (a level going to zero in 15 ms bends the sound a little; 0.004 is far below what is heard as a click)
        CHECK (now < 2.0 * own + 0.004, "%s jumps: sharpest edge %.5f, the sound's own %.5f", j.name, now, own);
        worstJump = std::max (worstJump, now - own);
    }
    std::printf ("clicks: every other control jumping: at most %.4f above the sound's own edges\n", worstJump);
}

// ------------------------------------------------------------------------------------------------ 4. filter

static double response (double cut, float res, double hz, double amp = 0.01)
{
    const double sr = 192000.0;
    Filter f;
    const double g = std::tan (kPi * cut / sr), K = Filter::feedback (res);
    Buf v;
    for (int i = 0; i < 96000; ++i) { const double y = f.next (amp * std::sin (2 * kPi * hz * i / sr), g, K); if (i >= 48000) v.push_back ((float) y); }
    return dB (toneAt (v, hz, sr) / amp);
}

static void testFilter()
{
    const double slope = response (500.0, 0.0f, 4000.0) - response (500.0, 0.0f, 8000.0);
    CHECK (std::fabs (response (1000.0, 0.0f, 30.0)) < 0.3, "low notes pass unchanged (%.2f dB)", response (1000.0, 0.0f, 30.0));
    CHECK (std::fabs (slope - 12.0) < 0.6, "12 dB per octave (%.2f)", slope);
    double last = -100.0;
    for (float r : { 0.0f, 0.2f, 0.4f, 0.6f, 0.8f })
    {
        const double peak = response (1000.0, r, 1000.0);
        CHECK (peak > last + 1.0, "the peak grows with Resonance (%.1f dB at %.1f)", peak, r);
        last = peak;
    }
    // Singing by itself: silent below 0.88, a steady tone from 0.92, in tune, and bounded
    double worstCents = 0.0, loudest = 0.0;
    for (float cut : { 110.0f, 440.0f, 1760.0f })
        for (float res : { 0.86f, 0.92f, 1.0f })
        {
            Params p;
            p.oscLevel = 0.0f; p.noiseLevel = 0.5f; p.cut = cut; p.res = res; p.mod1 = 0.0f;
            Rig r (p);
            r.take (0.2);
            r.p.noiseLevel = 0.0f;
            r.take (2.5);
            const Buf v = r.take (1.0);
            if (res < 0.9f) { CHECK (rms (v) < 1.0e-3, "Resonance %.2f at %.0f Hz dies away (%.5f)", res, cut, rms (v)); continue; }
            CHECK (rms (v) > 0.03, "Resonance %.2f at %.0f Hz sings (%.4f)", res, cut, rms (v));
            const double cents = 1200.0 * std::log2 (measuredHz (v, 48000.0, cut) / cut);
            worstCents = std::max (worstCents, std::fabs (cents));
            loudest = std::max (loudest, peakOf (v));
        }
    CHECK (worstCents < 25.0, "the singing tone is within %.1f cents of Cut", worstCents);
    CHECK (loudest < 0.45, "at -6 dB Volume the singing filter peaks at %.2f", loudest);
    std::printf ("filter: %.1f dB per octave; sings from 90%% within %.0f cents of Cut, peak %.2f at the default Volume\n", slope, worstCents, loudest);
}

// ------------------------------------------------------------------------------------------------ 5. LFO

static void testLfo()
{
    for (int shape = 0; shape < kNumLfoShapes; ++shape)
    {
        Lfo l, again;
        l.reset (shape); again.reset (shape);
        double lo = 1, hi = -1, step = 0, last = 0;
        bool same = true;
        int wraps = 0; float pos = 0;
        for (int i = 0; i < 480000; ++i)
        {
            const float v = l.next (2.0 / 48000.0, shape, 0.03f, 0.001f);
            if (v != again.next (2.0 / 48000.0, shape, 0.03f, 0.001f)) same = false;
            if (i > 0) step = std::max (step, std::fabs (v - last));
            last = v; lo = std::min (lo, (double) v); hi = std::max (hi, (double) v);
            if (l.position() < pos) ++wraps;
            pos = l.position();
        }
        CHECK (same, "LFO shape %d repeats exactly after a reset", shape);
        CHECK (lo < -0.75 && lo >= -1.0001 && hi > 0.75 && hi <= 1.0001, "LFO shape %d spans %.2f .. %.2f", shape, lo, hi);
        CHECK (step < 0.07, "LFO shape %d has no sudden jumps (%.3f)", shape, step);
        CHECK (wraps >= 19 && wraps <= 20, "LFO shape %d runs at its rate (%d cycles in 10 s at 2 Hz)", shape, wraps);
    }
    // Mod 1 moves the cutoff by the LFO, Mod 2 by its source
    auto range = [] (const std::function<void (Rig&)>& set)
    {
        Params p; p.cut = 1000.0f; p.mod1 = 0.0f; p.lfoRate = 2.0f;
        Rig r (p, 48000.0, 64);
        set (r);
        Buf b; r.run (b, 0.3);
        double lo = 1e9, hi = 0;
        for (int i = 0; i < 1500; ++i) { r.run (b, 64.0 / 48000.0); lo = std::min (lo, (double) r.e.cutNow()); hi = std::max (hi, (double) r.e.cutNow()); }
        return std::make_pair (std::log2 (lo / 1000.0), std::log2 (hi / 1000.0));
    };
    auto a = range ([] (Rig& r) { r.p.mod1 = 0.5f; });
    CHECK (std::fabs (a.first + 2.0) < 0.05 && std::fabs (a.second - 2.0) < 0.05, "Mod 1 at 50%%: %.2f .. %.2f octaves", a.first, a.second);
    a = range ([] (Rig& r) { r.p.mod2From = Mod2Wheel; r.p.mod2 = -0.5f; r.e.modWheel (1.0f); });
    CHECK (std::fabs (a.first + 2.0) < 0.02 && std::fabs (a.second + 2.0) < 0.02, "Mod 2 from the wheel: %.2f octaves", a.first);
    a = range ([] (Rig& r) { r.p.mod2From = Mod2Keys; r.p.mod2 = 1.0f; r.e.noteOn (72); });
    CHECK (std::fabs (a.first - 1.0) < 0.02, "Mod 2 from Keys at 100%% follows the notes: %.2f octaves", a.first);
    a = range ([] (Rig& r) { r.p.mod2From = Mod2Drift; r.p.mod2 = 1.0f; });
    CHECK (a.second - a.first > 0.2, "Mod 2 from Drift moves (%.2f .. %.2f)", a.first, a.second);
    a = range ([] (Rig& r) { r.p.mod2From = Mod2Side; r.p.mod2 = 1.0f; r.side = [] (long) { return 0.25f; }; });
    CHECK (std::fabs (a.first - 1.0) < 0.02, "Mod 2 from the side chain: %.2f octaves", a.first);
    for (int src : { (int) Mod2Osc, (int) Mod2Noise })
    {
        Params p; p.mod1 = 0.0f; Rig x (p); p.mod2From = src; p.mod2 = 0.5f; Rig y (p);
        const Buf u = x.take (0.5), v = y.take (0.5);
        double d = 0; for (size_t i = 0; i < u.size(); ++i) d += (u[i] - v[i]) * (u[i] - v[i]);
        CHECK (std::sqrt (d / (double) u.size()) > 0.1 * rms (u), "Mod 2 source %d changes the sound", src);
    }
    std::printf ("lfo: eight shapes, right speed, no jumps, repeatable; Mod 1 and Mod 2 reach the right distance\n");
}

// ------------------------------------------------------------------------------------------------ 6. routing

static void testRouting()
{
    auto level = [] (int listen, float osc, float noise, int in, bool sideOn)
    {
        Params p; p.mod1 = 0.0f; p.cut = 18000.0f; p.res = 0.0f; p.listen = listen; p.oscLevel = osc; p.noiseLevel = noise; p.filterIn = in; p.sideGain = 6.0f;
        Rig r (p);
        if (sideOn) r.side = [] (long i) { return 0.25f * (float) std::sin (2 * kPi * 1000.0 * (double) i / 48000.0); };
        r.take (0.2);
        return rms (r.take (0.5));
    };
    const double silent = 1.0e-4;
    CHECK (level (ListenFilter, 0.8f, 0, InMix, false) > 0.02 && level (ListenOsc, 0.8f, 0, InMix, false) > 0.02 && level (ListenMix, 0.8f, 0, InMix, false) > 0.02, "the oscillator is heard");
    CHECK (level (ListenNoise, 0.8f, 0, InMix, false) < silent && level (ListenNoise, 0, 0.8f, InMix, false) > 0.02, "Listen To Noise is the noise alone");
    CHECK (level (ListenOsc, 0, 0.8f, InMix, false) < silent, "Listen To Osc is the oscillator alone");
    CHECK (level (ListenMix, 0, 0.8f, InMix, false) > 0.02 && level (ListenFilter, 0, 0.8f, InMix, false) > 0.02, "the noise reaches the mix and the filter");
    CHECK (level (ListenFilter, 0, 0, InMix, true) < silent, "Input Mix ignores the side chain");
    CHECK (level (ListenFilter, 0, 0, InSide, true) > 0.05 && level (ListenFilter, 0, 0, InBoth, true) > 0.05, "the side chain reaches the filter");
    CHECK (level (ListenFilter, 0.8f, 0.8f, InSide, false) < silent, "Input Side leaves the drone out");
    CHECK (level (ListenFilter, 0.8f, 0.8f, InBoth, false) > 0.02, "Input Both keeps the drone");
    // the side chain comes through clean and at its level (+6 dB gain, Volume -6 dB, output gain 0.7)
    Params p; p.oscLevel = 0; p.cut = 18000.0f; p.res = 0.0f; p.mod1 = 0.0f; p.filterIn = InSide; p.listen = ListenMix; p.sideGain = 6.0f;
    Rig r (p);
    r.side = [] (long i) { return 0.25f * (float) std::sin (2 * kPi * 1000.0 * (double) i / 48000.0); };
    r.take (0.2);
    const Buf v = r.take (0.5);
    const double got = toneAt (v, 1000.0, 48000.0), want = 0.25 * std::pow (10.0, 0.3) * 0.5012 * 0.7;
    CHECK (std::fabs (dB (got / want)) < 0.1, "side chain level %.2f dB off", dB (got / want));
    std::printf ("routing: Listen To, Filter Input and the side chain all as labelled\n");
}

// ------------------------------------------------------------------------------------------------ 7. playing and repeating

static bool same (const Buf& a, const Buf& b) { return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0; }

static void testPlaying()
{
    // Always: sounds at once, with no note and Logic stopped
    {
        Rig r { Params() };
        const Buf v = r.take (0.2);
        CHECK (rms (v, 2400) > 0.02, "it drones as soon as it loads (%.4f)", rms (v, 2400));
    }
    // Playing: silent until Logic plays, fades out after, then costs nothing
    {
        Params p; p.sounds = SoundsPlaying; p.fade = 0.2f;
        Rig r (p);
        CHECK (peakOf (r.take (0.5)) == 0.0 && r.e.asleep(), "Playing: silent and asleep while Logic is stopped");
        r.playing = true;
        const Buf on = r.take (1.0);
        CHECK (rms (on, 0, 2400) < 0.3 * rms (on, 24000) && rms (on, 24000) > 0.02, "Playing: fades in when Logic starts");
        r.playing = false;
        const Buf off = r.take (1.0);
        CHECK (rms (off, 0, 2400) > 0.02 && peakOf (off, 14400) < 1.0e-6 && r.e.asleep(), "Playing: fades out over 0.2 s when Logic stops (%g)", peakOf (off, 14400));
    }
    // Note held
    {
        Params p; p.sounds = SoundsNoteHeld; p.fade = 0.01f;
        Rig r (p);
        CHECK (peakOf (r.take (0.3)) == 0.0, "Note held: silent without a note");
        r.e.noteOn (60); r.e.noteOn (64); r.e.noteOff (60);
        CHECK (rms (r.take (0.3), 4800) > 0.02, "Note held: sounds while any note is held");
        r.e.noteOff (64);
        r.take (0.1);
        CHECK (peakOf (r.take (0.3)) < 1.0e-6, "Note held: silent again");
    }
    // Fade time: half way after half the time
    for (float f : { 0.05f, 2.0f })
    {
        Params p; p.sounds = SoundsPlaying; p.fade = f; p.oscLevel = 0; p.noiseLevel = 1.0f; p.listen = ListenNoise;
        Rig r (p);
        r.take (0.2); r.playing = true;
        const Buf v = r.take (f * 1.5);
        const size_t w = (size_t) (f * 0.1 * 48000), mid = (size_t) (f * 0.5 * 48000) + 100;
        const double half = rms (v, mid - w / 2, mid + w / 2) / rms (v, v.size() - w * 3);
        CHECK (half > 0.35 && half < 0.65, "Fade %.2f s is half way at half time (%.2f)", f, half);
    }

    // Bouncing: the same result every time, whatever was happening before, for every preset, and every block size
    int different = 0;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        Buf ref;
        for (int take = 0; take < 3; ++take)
        {
            Params p = presets::get (i);
            Rig r (p, 48000.0, take == 0 ? 512 : (take == 1 ? 64 : 1000));
            if (take > 0) { r.e.noteOn (40 + take); r.e.modWheel (0.7f); r.take (0.37 * take + 0.01); }        // some history
            r.playing = take == 2;                                                                             // even while playing
            if (take == 2) r.take (0.2);
            r.playing = true; r.offline = true;
            const Buf v = r.take (2.0);
            if (take == 0) ref = v; else if (! same (ref, v)) ++different;
        }
    }
    CHECK (different == 0, "%d of %d repeated bounces differ", different, 2 * (presets::kNumPresets));

    // Playing live with Restart on Play: after the 4 ms dip, the same every time; without it, it runs on
    for (bool restart : { true, false })
    {
        Params p; p.restart = restart;
        Buf take[2];
        for (int k = 0; k < 2; ++k)
        {
            Rig r (p);
            r.take (0.5 + 0.333 * k);
            r.playing = true;
            take[k] = r.take (1.0);
            take[k].erase (take[k].begin(), take[k].begin() + 2400);
        }
        double d = 0; for (size_t i = 0; i < take[0].size(); ++i) d = std::max (d, (double) std::fabs (take[0][i] - take[1][i]));
        if (restart) CHECK (d < 1.0e-3, "Restart on Play starts from the same point (%.5f)", d);
        else         CHECK (d > 0.02, "Restart off: the drone runs on (%.5f)", d);
    }
    std::printf ("playing: Always, Playing and Note held; %d bounces of every preset identical, any block size, any history\n", 3 * presets::kNumPresets);
}

// ------------------------------------------------------------------------------------------------ 8. safety

static void testSafety()
{
    double worst = 0.0;
    bool finite = true;
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        std::mt19937 g (11u + (unsigned) sr);
        auto u = [&g] { return std::uniform_real_distribution<float> (0.0f, 1.0f) (g); };
        Rig r (Params(), sr, 97);
        r.side = [&g] (long) { return std::uniform_real_distribution<float> (-3.0f, 3.0f) (g); };
        Buf v;
        r.run (v, sr > 100000.0 ? 4.0 : 12.0, [&] (long, Params& p)
        {
            switch ((int) (u() * 24.0f))
            {
                case 0: p.equation = (int) (u() * 16.0f); break;
                case 1: case 2: p.a[0] = (int) (u() * 256.0f); break;
                case 3: p.a[1] = (int) (u() * 256.0f); break;
                case 4: p.a[2] = (int) (u() * 256.0f); break;
                case 5: p.rate = 250.0f * std::exp2 (7.0f * u()); break;
                case 6: p.oscLevel = u(); p.volume = 0.5f + 0.5f * u(); break;
                case 7: p.noiseLevel = u(); break;
                case 8: p.cut = 20.0f * std::exp2 (9.8f * u()); break;
                case 9: case 10: p.res = u(); break;
                case 11: p.mod1 = u(); break;
                case 12: p.mod2From = (int) (u() * 7.0f); p.mod2 = 2.0f * u() - 1.0f; break;
                case 13: p.cvFrom = (int) (u() * 6.0f); p.cv = 2.0f * u() - 1.0f; break;
                case 14: p.filterIn = (int) (u() * 3.0f); p.sideGain = 24.0f * u(); break;
                case 15: p.lfoRate = 0.02f + 30.0f * u(); p.lfoShape = (int) (u() * 8.0f); break;
                case 16: p.listen = (int) (u() * 4.0f); break;
                case 17: p.quality = (int) (u() * 3.0f); break;
                case 18: p.keys = u() > 0.5f; p.glide = u(); break;
                case 19: r.e.noteOn ((int) (u() * 128.0f)); break;
                case 20: r.e.allNotesOff(); r.e.modWheel (u()); r.e.pitchBend (4.0f * u() - 2.0f); break;
                case 21: r.playing = ! r.playing; break;
                case 22: p.sounds = u() > 0.7f ? 1 + (int) (u() * 2.0f) : 0; p.fade = 0.01f; break;
                default: p.restart = u() > 0.5f; break;
            }
        });
        for (float x : v) if (! std::isfinite (x)) finite = false;
        worst = std::max (worst, peakOf (v));
    }
    CHECK (finite, "no bad numbers");
    CHECK (worst <= 0.8914, "never above the limiter's ceiling (%.4f)", worst);
    // The worst case on purpose: everything up, resonance full
    Params p; p.oscLevel = 1; p.noiseLevel = 1; p.res = 1; p.volume = 1; p.cut = 200; p.filterIn = InBoth; p.sideGain = 24;
    Rig r (p);
    r.side = [] (long i) { return (float) std::sin (0.026 * (double) i); };
    const Buf v = r.take (3.0);
    CHECK (peakOf (v) <= 0.8914, "everything at full: %.4f", peakOf (v));
    // Quiet sounds pass the limiter untouched
    Limiter l; l.prepare (48000.0);
    double off = 0.0;
    std::vector<float> in;
    for (int i = 0; i < 20000; ++i) { in.push_back (0.5f * (float) std::sin (0.05 * i)); const float y = l.next (in.back()); if (i >= l.latency()) off = std::max (off, (double) std::fabs (y - in[(size_t) (i - l.latency())])); }
    CHECK (off < 1.0e-6, "below its ceiling the limiter changes nothing (%g)", off);
    // a side chain with bad numbers does not get in
    Params q; q.filterIn = InSide;
    Rig bad (q);
    bad.side = [] (long i) { return i % 3 == 0 ? NAN : (i % 3 == 1 ? INFINITY : 1.0e30f); };
    const Buf w = bad.take (0.3);
    bool ok = true; for (float x : w) ok = ok && std::isfinite (x);
    CHECK (ok && peakOf (w) <= 0.8914, "bad numbers from the side chain are stopped");

    // Quality: the same loudness at 2x, 4x and 8x
    double lev[3];
    for (int k = 0; k < 3; ++k) { Params z; z.quality = k; Rig x (z); const Buf b = x.take (4.0); lev[k] = loudness (b, 48000.0, 4800); }
    CHECK (std::fabs (lev[0] - lev[1]) < 0.3 && std::fabs (lev[2] - lev[1]) < 0.3, "Quality levels %.2f %.2f %.2f", lev[0], lev[1], lev[2]);
    std::printf ("safety: heavy random settings with a loud side chain peak at %.3f (ceiling 0.891)\n", worst);
}

// ------------------------------------------------------------------------------------------------ 9. presets

static void testPresets()
{
    double ref = 0.0, worst = 0.0;
    bool shapes[kNumLfoShapes] = {};
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        const Params p = presets::get (i), d;
        Rig r (p);
        const Buf v = r.take (20.0);
        const double l = loudness (v, 48000.0);
        if (i == 0) ref = l;
        worst = std::max (worst, std::fabs (l - ref));
        CHECK (std::fabs (l - ref) < 1.0, "%s: %.2f dB from Init", presets::name (i), l - ref);
        double quietest = 100.0;
        for (int s = 0; s < 20; ++s) quietest = std::min (quietest, loudness (Buf (v.begin() + s * 48000, v.begin() + (s + 1) * 48000), 48000.0));
        CHECK (quietest > ref - 9.0, "%s never fades away (quietest second %.1f)", presets::name (i), quietest);
        CHECK (peakOf (v) < 0.89, "%s stays below the limiter (%.3f)", presets::name (i), peakOf (v));
        CHECK (p.quality == d.quality && p.sounds == d.sounds && p.restart == d.restart && p.filterIn == InMix && ! p.keys, "%s leaves the player's settings", presets::name (i));
        if (i > 0) { CHECK (p.equation == i - 1, "%s uses equation %d", presets::name (i), i); shapes[p.lfoShape] = true; }
        CHECK (p.volume <= 1.0f, "%s volume", presets::name (i));
    }
    for (int s = 0; s < kNumLfoShapes; ++s) CHECK (shapes[s], "LFO shape %d is used by a preset", s);
    CHECK (ref > -21.0 && ref < -17.0, "first load is at a sensible level (%.1f LUFS)", ref);
    std::printf ("presets: Init + %d, one per equation, within %.2f dB of each other; first load %.1f LUFS\n", presets::kNumPresets - 1, worst, ref);
}

// ------------------------------------------------------------------------------------------------ 10. CPU

static void testCpu()
{
    const double limits[3] = { 8.0, 12.0, 22.0 };
    for (int q = 0; q < 3; ++q)
    {
        Params p;
        p.quality = q; p.res = 0.95f; p.mod1 = 0.5f; p.mod2From = Mod2Osc; p.mod2 = 0.4f; p.noiseLevel = 0.5f; p.cvFrom = CvLfo; p.cv = 0.3f;
        Rig r (p, 48000.0, 256);
        r.take (0.2);
        double best = 1.0e9;
        for (int k = 0; k < 3; ++k)
        {
            const auto t0 = std::chrono::steady_clock::now();
            Buf v; r.run (v, 5.0, [] (long n, Params& x) { x.a[0] = (int) ((n / 512) % 256); x.equation = (int) ((n / 48000) % 16); });
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 5.0 * 100.0);
        }
        std::printf ("cpu: %dx: %.2f%% of one core (limit %.0f%%)\n", Engine::factorFor (q), best, limits[q]);
        CHECK (best < limits[q], "%dx costs %.2f%% (limit %.0f%%)", Engine::factorFor (q), best, limits[q]);
    }
}

int main()
{
    testEquations();
    testPitch();
    testClicks();
    testFilter();
    testLfo();
    testRouting();
    testPlaying();
    testSafety();
    testPresets();
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
