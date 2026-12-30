// GroanCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the stored one (golden/layout-0.1.0.txt: ids, order, version, ranges, defaults,
//      menu lists). From 0.1.0 on nothing may be renamed, reordered, re-ranged or removed; new controls only at the end.
//   2. Saved projects: this version's state comes back exactly (with the zoom), and a project saved by every earlier
//      version (golden/state-<version>.xml, written once by that version) loads with every control as it was saved.
//   3. The programs (Preset menu): each sets exactly what the engine's Presets.h says; none touches Quality, Sounds or
//      Restart on Play; the chosen preset is saved with the project.
//   4. First load: it drones with no note and Logic stopped. The transport: Playing, Restart on Play, bouncing twice gives
//      the same samples.
//   5. MIDI and side chain through the plugin: notes start where they are in the block; bend and wheel arrive; the side
//      chain is read before the output overwrites it.
//   6. The panel: opens at every zoom with the right window size; the title fits between its ornaments at every zoom
//      (measured in the drawn pixels); every text fits, none touches another or a control; no controls overlap; every
//      menu entry and switch label fits; the right things are dimmed; the equation buttons, lamps, menus and pictures work.
//   7. Drawing: the fixed artwork is a stored picture; the live update costs much less than drawing the whole panel.
//   8. Heavy random automation through the plugin stays finite and below the limiter's ceiling.
//   9. CPU of the whole plugin layer.
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes panel pictures.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <groan/Presets.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <random>
#include <vector>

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

static constexpr int kShippedControls = 26;                   // 0.1.0
static const char* const kVersions[] = { "0.1.0" };           // every version whose saved state is stored in golden/
static constexpr int kGoldenPreset = 9;                       // the preset chosen in state-0.1.0.xml (then every control moved)

static std::vector<juce::RangedAudioParameter*> allParams (GroanAudioProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}

static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
// Equal, allowing for the rounding of a control stored as 0..1
static bool nearly (float a, float b) { return std::fabs (a - b) <= 1.0e-4f + 1.0e-4f * std::fabs (b); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (GroanAudioProcessor& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}
static void set (GroanAudioProcessor& proc, const char* id, float v) { setReal (param (proc, id), v); }

// ------------------------------------------------------------------------------------------------ 1. the control list

// (values stored as 0..1 come back with a rounding error in the last digits, which differs between computers)
static juce::String shortNumber (float v) { return juce::String (v, std::fabs (v) >= 100.0f ? 1 : 4); }

static juce::StringArray dumpLayout (GroanAudioProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " skew " << juce::String (r.skew, 4)
             << " | default " << shortNumber (p->convertFrom0to1 (p->getDefaultValue()));
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static void testControlList (GroanAudioProcessor& proc, const juce::File& goldenDir)
{
    const auto now = dumpLayout (proc);
    juce::StringArray old;
    old.addLines (goldenDir.getChildFile ("layout-0.1.0.txt").loadFileAsString());
    old.removeEmptyStrings();
    CHECK (old.size() == kShippedControls, "reference list has %d controls", old.size());
    CHECK (now.size() >= old.size(), "control count %d is smaller than the shipped %d", now.size(), old.size());
    int same = 0;
    for (int i = 0; i < old.size() && i < now.size(); ++i)
    {
        if (old[i] == now[i]) ++same;
        else std::printf ("control %d differs:\n   shipped: %s\n   now:     %s\n", i, old[i].toRawUTF8(), now[i].toRawUTF8());
    }
    CHECK (same == old.size(), "%d of %d controls identical to 0.1.0 (ids, order, version, range, default, menus)", same, old.size());
    for (int i = old.size(); i < now.size(); ++i)
        CHECK (now[i].contains (" v2 "), "control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
    // ids: no hyphens, spaces or accents
    for (auto* p : allParams (proc))
        CHECK (p->paramID.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"), "id %s", p->paramID.toRawUTF8());
    std::printf ("control list: %d controls, first %d identical to 0.1.0\n", now.size(), same);
}

// Written once per version (an existing file is never replaced): the control list of 0.1.0, and a saved state in the
// shape this version writes, a preset chosen and then every control at a random value.
static void writeGolden (const juce::File& goldenDir)
{
    goldenDir.createDirectory();
    const auto list = goldenDir.getChildFile ("layout-0.1.0.txt");
    if (! list.existsAsFile() && juce::String (JucePlugin_VersionString) == "0.1.0")
    {
        GroanAudioProcessor proc;
        list.replaceWithText (dumpLayout (proc).joinIntoString ("\n") + "\n", false, false, "\n");
        std::printf ("wrote %s\n", list.getFullPathName().toRawUTF8());
    }
    const auto f = goldenDir.getChildFile (juce::String ("state-") + JucePlugin_VersionString + ".xml");
    if (f.existsAsFile()) { std::printf ("%s exists: not replaced\n", f.getFullPathName().toRawUTF8()); return; }
    GroanAudioProcessor proc;
    proc.setCurrentProgram (kGoldenPreset);
    std::mt19937 g (2026u);
    for (auto* p : allParams (proc))
        p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
    proc.setZoom (3);
    juce::MemoryBlock block;
    proc.getStateInformation (block);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
    {
        xml->writeTo (f);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
    }
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (GroanAudioProcessor& a, GroanAudioProcessor& b, const char* what)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
        if (! nearly (realValue (pa[i]), realValue (pb[i])))
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pa[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    // This version: every control random, a zoom chosen
    {
        GroanAudioProcessor a;
        std::mt19937 g (31u);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        GroanAudioProcessor b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version");
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
    }
    // Every earlier version: its stored state file, loaded control by control
    for (const char* version : kVersions)
    {
        const auto f = goldenDir.getChildFile (juce::String ("state-") + version + ".xml");
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr, "stored state of %s exists (%s)", version, f.getFullPathName().toRawUTF8());
        if (xml == nullptr) continue;
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*xml, block);
        GroanAudioProcessor loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        int checked = 0, wrong = 0;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        {
            auto* p = param (loaded, e->getStringAttribute ("id").toRawUTF8());
            if (p == nullptr) { ++wrong; std::printf ("  %s: control %s is gone\n", version, e->getStringAttribute ("id").toRawUTF8()); continue; }
            ++checked;
            const float want = (float) e->getDoubleAttribute ("value");
            if (! nearly (realValue (p), want)) { ++wrong; std::printf ("  %s: %s is %g, saved %g\n", version, p->paramID.toRawUTF8(), realValue (p), want); }
        }
        CHECK (checked >= kShippedControls && wrong == 0, "project saved by %s: %d controls restored, %d wrong", version, checked, wrong);
        CHECK (loaded.getZoom() == (xml->hasAttribute ("zoom") ? xml->getIntAttribute ("zoom") : GroanAudioProcessor::kDefaultZoom), "%s: zoom", version);
        // the Preset menu shows the preset that was chosen
        CHECK (loaded.getCurrentProgram() == kGoldenPreset, "%s: the Preset menu shows %d (%d)", version, kGoldenPreset, loaded.getCurrentProgram());
        std::printf ("saved project of %s: %d controls restored exactly\n", version, checked);
    }
    // A fresh instance plays at 4x and opens at 100 %
    GroanAudioProcessor fresh;
    CHECK (fresh.readParams().quality == 1 && Engine::factorFor (fresh.readParams().quality) == 4, "default Quality is 4x");
    CHECK (fresh.getZoom() == GroanAudioProcessor::kDefaultZoom && GroanAudioProcessor::kZooms[fresh.getZoom()] == 1.0f, "default zoom 100%%");
}

// ------------------------------------------------------------------------------------------------ 3. presets

static bool sameSettings (const Params& a, const Params& b)
{
    return a.equation == b.equation && a.a[0] == b.a[0] && a.a[1] == b.a[1] && a.a[2] == b.a[2] && nearly (a.rate, b.rate)
        && nearly (a.oscLevel, b.oscLevel) && nearly (a.noiseLevel, b.noiseLevel) && nearly (a.cut, b.cut) && nearly (a.res, b.res)
        && nearly (a.mod1, b.mod1) && a.mod2From == b.mod2From && nearly (a.mod2, b.mod2) && a.cvFrom == b.cvFrom && nearly (a.cv, b.cv)
        && a.filterIn == b.filterIn && nearly (a.sideGain, b.sideGain) && nearly (a.lfoRate, b.lfoRate) && a.lfoShape == b.lfoShape
        && a.listen == b.listen && nearly (a.volume, b.volume) && a.sounds == b.sounds && nearly (a.fade, b.fade) && a.keys == b.keys
        && nearly (a.glide, b.glide) && a.restart == b.restart && a.quality == b.quality;
}

static void testPresets()
{
    GroanAudioProcessor fresh;
    CHECK (sameSettings (Params(), fresh.readParams()), "the control defaults are the engine's first-load settings");
    CHECK (fresh.getNumPrograms() == presets::kNumPresets && fresh.getCurrentProgram() == 0 && fresh.getProgramName (0) == "Init",
           "%d programs, Init chosen at first", fresh.getNumPrograms());
    int wrong = 0;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        GroanAudioProcessor proc;
        std::mt19937 g (200u + (unsigned) i);
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        const Params before = proc.readParams();
        proc.setCurrentProgram (i);
        const Params got = proc.readParams();
        Params want = presets::get (i);
        const bool kept = got.quality == before.quality && got.sounds == before.sounds && got.restart == before.restart;
        want.quality = got.quality; want.sounds = got.sounds; want.restart = got.restart;
        if (! sameSettings (want, got) || ! kept || proc.getCurrentProgram() != i || fresh.getProgramName (i) != presets::name (i))
            if (++wrong < 5) std::printf ("  preset %d (%s): values %s, player's settings %s\n", i, presets::name (i),
                                          sameSettings (want, got) ? "right" : "WRONG", kept ? "kept" : "CHANGED");
    }
    CHECK (wrong == 0, "%d presets set the wrong values or touch Quality / Sounds / Restart", wrong);
    GroanAudioProcessor a;
    a.setCurrentProgram (4);
    set (a, "a1", 5.0f);
    juce::MemoryBlock block;
    a.getStateInformation (block);
    GroanAudioProcessor b;
    b.setStateInformation (block.getData(), (int) block.getSize());
    CHECK (b.getCurrentProgram() == 4 && b.readParams().a[1] == 5, "the chosen preset and an edit after it are saved with the project");
    std::printf ("presets: %d programs (Init + %d), each sets its values, none touches Quality / Sounds / Restart, saved with the project\n",
                 presets::kNumPresets, presets::kNumPresets - 1);
}

// ------------------------------------------------------------------------------------------------ audio helpers

struct Transport : public juce::AudioPlayHead
{
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (playing); return i; }
};

struct Runner
{
    Transport transport;
    GroanAudioProcessor proc;
    double rate;
    int block;
    int channels = 2;
    bool side = false;
    juce::AudioBuffer<float> buffer { 2, 1 };
    juce::MidiBuffer midi;
    std::vector<float> out;
    std::function<float (long)> sideSignal;
    long clock = 0;

    explicit Runner (double sr = 48000.0, int blockSize = 256, bool withSidechain = false)
        : rate (sr), block (blockSize), side (withSidechain)
    {
        if (side)
        {
            auto layout = proc.getBusesLayout();
            layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            proc.setBusesLayout (layout);
        }
        proc.setPlayHead (&transport);
        proc.setRateAndBufferSizeDetails (sr, blockSize);
        proc.prepareToPlay (sr, blockSize);
        channels = std::max (proc.getTotalNumInputChannels(), proc.getTotalNumOutputChannels());
        buffer.setSize (channels, blockSize);
    }
    void noteOn (int note, int sample = 0, int vel = 100) { midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), sample); }
    void noteOff (int note, int sample = 0) { midi.addEvent (juce::MidiMessage::noteOff (1, note), sample); }
    void run (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            if (side && sideSignal)
                for (int i = 0; i < block; ++i)
                {
                    const float v = sideSignal (clock + i);
                    buffer.setSample (0, i, v);                 // the side chain shares these channels with the output
                    buffer.setSample (1, i, v);
                }
            proc.processBlock (buffer, midi);
            midi.clear();
            clock += block;
            const float* l = buffer.getReadPointer (0);
            out.insert (out.end(), l, l + block);
        }
    }
};

static double rmsOf (const std::vector<float>& v, size_t from, size_t to)
{
    double a = 0.0;
    for (size_t i = from; i < to && i < v.size(); ++i) a += (double) v[i] * v[i];
    return std::sqrt (a / (double) std::max<size_t> (1, to - from));
}
static double diffOf (const std::vector<float>& a, const std::vector<float>& b, size_t from)
{
    double d = 0.0;
    size_t n = std::min (a.size(), b.size());
    for (size_t i = from; i < n; ++i) d += (double) (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt (d / (double) std::max<size_t> (1, n - from));
}
static bool finiteAndBounded (const std::vector<float>& v, double limit, double& maxAbs)
{
    maxAbs = 0.0;
    for (float x : v) { if (! std::isfinite (x)) return false; maxAbs = std::max (maxAbs, (double) std::fabs (x)); }
    return maxAbs < limit;
}

// ------------------------------------------------------------------------------------------------ 4. first load, transport

static bool sameSamples (const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
}

static void testPlaying()
{
    {
        Runner r;
        r.run (100);
        const double lv = rmsOf (r.out, 4000, r.out.size());
        std::printf ("first load: no note, Logic stopped: %.1f dB RMS\n", 20.0 * std::log10 (lv));
        CHECK (lv > 0.02, "first load drones at once (rms %.4f)", lv);
        // both sides carry the same sound
        CHECK (juce::approximatelyEqual (r.buffer.getSample (0, 100), r.buffer.getSample (1, 100)) && r.buffer.getMagnitude (1, 0, 256) > 0.0f, "both sides sound");
        CHECK (r.proc.getLatencySamples() > 0 && r.proc.getLatencySamples() < 200, "latency %d samples", r.proc.getLatencySamples());
        CHECK (r.proc.getTailLengthSeconds() > 0.1 && r.proc.getTailLengthSeconds() < 21.0, "tail %.2f s", r.proc.getTailLengthSeconds());
    }
    {
        Runner r;
        set (r.proc, "sounds", 1.0f);                  // (set after the plugin was started, as when a project loads)
        r.run (40);
        double mx;
        CHECK (finiteAndBounded (r.out, 1.0, mx) && mx < 1.0e-12, "Playing: silent while Logic is stopped (%g)", mx);
        r.transport.playing = true;
        r.out.clear(); r.run (100);
        CHECK (rmsOf (r.out, 12000, r.out.size()) > 0.02, "Playing: sounds when Logic plays");
        r.transport.playing = false;
        r.run (40); r.out.clear(); r.run (40);
        CHECK (finiteAndBounded (r.out, 1.0, mx) && mx < 1.0e-6, "Playing: silent again after Logic stops (%g)", mx);
    }
    // Bouncing the same thing twice from one instance, with playing around in between; and from another block size
    std::vector<float> takes[3];
    Runner one;
    one.proc.setCurrentProgram (13);
    for (int k = 0; k < 2; ++k)
    {
        one.transport.playing = false;
        one.proc.setNonRealtime (false);
        one.noteOn (45 + k, 10); one.run (37 + 20 * k); one.noteOff (45 + k); one.run (3);
        one.proc.setNonRealtime (true);
        one.transport.playing = true;
        one.out.clear(); one.run (400);
        takes[k] = one.out;
    }
    Runner two (48000.0, 1024);
    two.proc.setCurrentProgram (13);
    two.proc.setNonRealtime (true);
    two.transport.playing = true;
    two.run (100);
    takes[2] = two.out;
    CHECK (sameSamples (takes[0], takes[1]), "two bounces are the same, sample for sample");
    CHECK (sameSamples (takes[0], takes[2]), "and so is a bounce with another buffer size");
    std::printf ("bounce: repeated bounces identical, sample for sample\n");
}

// ------------------------------------------------------------------------------------------------ 5. MIDI and side chain

static void testMidiAndSidechain()
{
    // Note held: the sound starts at the note's place in the block
    {
        Runner r (48000.0, 512);
        set (r.proc, "sounds", 2.0f);
        set (r.proc, "fade", 0.005f);
        r.run (20);
        r.out.clear();
        r.noteOn (60, 300);
        r.run (2);
        int first = 0;
        while (first < (int) r.out.size() && std::fabs (r.out[(size_t) first]) < 1.0e-7f) ++first;
        const int latency = r.proc.getLatencySamples();
        CHECK (first >= 300 && first < 300 + latency + 30, "a note at sample 300 sounds from %d (latency %d)", first, latency);
        std::printf ("midi: a note at sample 300 starts at %d (latency %d)\n", first, latency);
    }
    // Keys, bend and wheel change the sound; without Keys, notes do not
    auto take = [] (const std::function<void (Runner&)>& f)
    {
        Runner r;
        f (r);
        r.run (100);
        return r.out;
    };
    const auto ref = take ([] (Runner&) {});
    CHECK (sameSamples (ref, take ([] (Runner& r) { r.noteOn (67); })), "Keys off: a note changes nothing");
    CHECK (diffOf (ref, take ([] (Runner& r) { set (r.proc, "keys", 1.0f); r.noteOn (67); }), 4000) > 0.02, "Keys on: a note sets the pitch");
    CHECK (diffOf (ref, take ([] (Runner& r) { set (r.proc, "mod2", 0.5f); r.midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, 127), 0); }), 4000) > 0.005, "the mod wheel reaches Mod 2");
    CHECK (diffOf (take ([] (Runner& r) { set (r.proc, "keys", 1.0f); r.noteOn (60); }),
                   take ([] (Runner& r) { set (r.proc, "keys", 1.0f); r.noteOn (60); r.midi.addEvent (juce::MidiMessage::pitchWheel (1, 16383), 0); }), 4000) > 0.02, "pitch bend arrives");
    // The side chain through the filter, read before the output overwrites it
    {
        Runner r (48000.0, 256, true);
        r.sideSignal = [] (long i) { return 0.5f * (float) std::sin (2.0 * 3.14159265358979 * 200.0 * (double) i / 48000.0); };
        set (r.proc, "filterInput", 2.0f); set (r.proc, "mod1", 0.0f); set (r.proc, "resonance", 0.0f); set (r.proc, "cut", 10000.0f);
        r.run (200);
        const double lv = rmsOf (r.out, 9600, r.out.size()), want = 0.5 / std::sqrt (2.0) * 0.5012 * 0.7;
        CHECK (std::fabs (20.0 * std::log10 (lv / want)) < 0.3, "the side chain comes through the filter at its level (%.4f, expected %.4f)", lv, want);
    }
    {
        Runner a (48000.0, 256, false), b (48000.0, 256, true);
        b.sideSignal = [] (long i) { return i % 2 == 0 ? 0.9f : -0.9f; };
        a.run (60); b.run (60);
        CHECK (sameSamples (a.out, b.out), "with Input on Mix the side chain is ignored");
    }
}

// ------------------------------------------------------------------------------------------------ 6. panel

static void collect (juce::Component& c, std::vector<juce::Component*>& out)
{
    out.push_back (&c);
    for (auto* child : c.getChildren()) collect (*child, out);
}

static std::vector<juce::Component*> controlsOf (GroanPanel& panel)
{
    std::vector<juce::Component*> controls;
    for (auto* c : panel.getChildren())
        if (c != &panel.getBackdrop())
            controls.push_back (c);
    return controls;
}

// Texts: on the panel, none touching another, none on a control. Returns how many texts there are.
static int checkTexts (GroanPanel& panel, const char* what)
{
    using namespace GgStyle;
    const auto boxes = panel.textBoxes();
    int outside = 0, touching = 0, onControl = 0;
    auto show = [] (const juce::Rectangle<float>& r) { return r.toString(); };
    for (size_t i = 0; i < boxes.size(); ++i)
    {
        const auto& b = boxes[i];
        if (b.getX() < 4.0f || b.getRight() > (float) panelW - 4.0f || b.getY() < 0.0f || b.getBottom() > (float) panelH) ++outside;
        for (size_t j = i + 1; j < boxes.size(); ++j)
            if (b.reduced (0.3f).intersects (boxes[j].reduced (0.3f)))
                if (++touching < 8) std::printf ("  %s: texts touch: %s and %s\n", what, show (b).toRawUTF8(), show (boxes[j]).toRawUTF8());
        for (auto* c : controlsOf (panel))
        {
            const auto r = c->getBounds().toFloat();
            bool hit;
            if (dynamic_cast<GgKnob*> (c) != nullptr)
            {
                const auto m = r.getCentre();
                const float ring = r.getWidth() * 0.5f - 2.0f;
                const auto near = b.getConstrainedPoint (m);
                hit = near.getDistanceFrom (m) < ring - 0.5f;
            }
            else
                hit = b.reduced (0.3f).intersects (r.reduced (1.0f));
            if (hit && ++onControl < 8)
                std::printf ("  %s: text %s lies on control %s %s\n", what, show (b).toRawUTF8(), c->getName().toRawUTF8(), c->getBounds().toString().toRawUTF8());
        }
    }
    CHECK (outside == 0 && touching == 0 && onControl == 0, "%s: %d texts: %d off the panel, %d pairs touching, %d on a control",
           what, (int) boxes.size(), outside, touching, onControl);
    return (int) boxes.size();
}

static void testPanel()
{
    using namespace GgStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    std::printf ("title \"GROWN TO GROAN\": %.1f of %.0f panel units\n", w, titleRight - titleLeft);

    // Every zoom: window size, and the title in the drawn pixels
    for (int z = 0; z < GroanAudioProcessor::kNumZooms; ++z)
    {
        GroanAudioProcessor proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = GroanAudioProcessor::kZooms[z];
        CHECK (ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 4.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 4.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its ornaments (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    GroanAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<GroanAudioProcessorEditor*> (edBase.get());
    if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
    auto& panel = ed->getPanel();
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");
    const int texts = checkTexts (panel, "first load");

    // Controls: inside the panel, not overlapping, labels and menu entries fit
    std::vector<juce::Component*> all;
    collect (panel, all);
    int menus = 0, tooWide = 0, switches = 0, notFit = 0, outside = 0, overlapping = 0;
    const auto controls = controlsOf (panel);
    for (auto* c : controls)
    {
        if (c->getX() < 0 || c->getY() < 0 || c->getRight() > panelW || c->getBottom() > panelH) ++outside;
        if (auto* cb = dynamic_cast<juce::ComboBox*> (c))
        {
            ++menus;
            const float room = GgLookAndFeel::menuTextRoom (*cb);
            for (int i = 0; i < cb->getNumItems(); ++i)
            {
                const float t = widthOf (cb->getItemText (i), menuFont());
                if (t > room && ++tooWide < 4) std::printf ("  menu text too wide: %s (%.1f of %.1f)\n", cb->getItemText (i).toRawUTF8(), t, room);
            }
        }
        if (auto* sg = dynamic_cast<GgSegments*> (c))
        {
            ++switches;
            if (! sg->labelsFit() && ++notFit < 4) std::printf ("  switch labels do not fit: %s\n", sg->getLabels().joinIntoString (",").toRawUTF8());
        }
    }
    for (size_t i = 0; i < controls.size(); ++i)
        for (size_t j = i + 1; j < controls.size(); ++j)
            if (controls[i]->getBounds().intersects (controls[j]->getBounds()))
                if (++overlapping < 6) std::printf ("  controls overlap: %s (%s) and %s (%s)\n",
                    controls[i]->getName().toRawUTF8(), controls[i]->getBounds().toString().toRawUTF8(),
                    controls[j]->getName().toRawUTF8(), controls[j]->getBounds().toString().toRawUTF8());
    CHECK (outside == 0, "%d controls outside the panel", outside);
    CHECK (overlapping == 0, "%d pairs of controls overlap", overlapping);
    CHECK (tooWide == 0, "%d menu entries too wide (of %d menus)", tooWide, menus);
    CHECK (notFit == 0, "%d switches whose labels do not fit (of %d)", notFit, switches);
    std::printf ("panel: %d texts and %d controls, none touching or overlapping; %d menus and %d switches whose texts all fit\n",
                 texts, (int) controls.size(), menus, switches);

    // Every control of the list is on the panel
    int missing = 0;
    for (auto* p : allParams (proc))
    {
        const juce::String id = p->paramID;
        const bool found = id == "equation" ? panel.findControl ("up") != nullptr && panel.findControl ("down") != nullptr : panel.findControl (id) != nullptr;
        if (! found && ++missing < 5) std::printf ("  not on the panel: %s\n", id.toRawUTF8());
    }
    CHECK (missing == 0, "%d controls not on the panel", missing);

    // At first load these are dimmed
    auto dimmedNow = [&]
    {
        juce::StringArray d;
        for (const char* id : { "a0", "a1", "a2", "sampleRate", "oscLevel", "noiseLevel", "cut", "resonance", "mod1", "mod2From", "mod2",
                                "cvFrom", "cvAmount", "filterInput", "sideGain", "lfoRate", "lfoShape", "listenTo", "volume", "sounds", "fade",
                                "keys", "glide", "restartOnPlay", "quality" })
            if (GgStyle::dimOf (*panel.findControl (id)) < 0.99f) d.add (id);
        return d.joinIntoString (" ");
    };
    panel.tickNow();
    CHECK (dimmedNow() == "mod2 cvAmount sideGain fade glide", "dimmed at first load: %s", dimmedNow().toRawUTF8());
    auto dims = [&] (std::initializer_list<std::pair<const char*, float>> settings, const char* want)
    {
        std::vector<std::pair<const char*, float>> before;
        for (const auto& [id, v] : settings) { before.push_back ({ id, realValue (param (proc, id)) }); set (proc, id, v); }
        panel.tickNow();
        CHECK (dimmedNow() == want, "dimmed: %s (expected %s)", dimmedNow().toRawUTF8(), want);
        checkTexts (panel, want);
        for (const auto& [id, v] : before) set (proc, id, v);
        panel.tickNow();
    };
    dims ({ { "mod2", 0.5f }, { "keys", 1.0f }, { "sounds", 1.0f } }, "cvAmount sideGain");
    dims ({ { "cvFrom", 1.0f }, { "cvAmount", 0.5f }, { "mod1", 0.0f } }, "mod2 sideGain fade glide");
    dims ({ { "mod1", 0.0f } }, "mod2 cvAmount sideGain lfoRate lfoShape fade glide");
    dims ({ { "filterInput", 2.0f } }, "oscLevel noiseLevel mod2 cvAmount fade glide");
    dims ({ { "listenTo", 2.0f } }, "noiseLevel cut resonance mod1 mod2From mod2 cvAmount filterInput sideGain lfoRate lfoShape fade glide");

    // The equation buttons and the four lamps
    auto button = [&] (const char* id) { return dynamic_cast<GgStepButton*> (panel.findControl (id)); };
    CHECK (panel.shownText ("lamps") == "7", "first load is equation 8 (lamps 0111)");
    for (int k = 0; k < 8; ++k) button ("up")->press();
    panel.tickNow();
    CHECK (proc.readParams().equation == 15 && panel.shownText ("equation") == "15", "Up eight times: equation 16 (%d)", proc.readParams().equation + 1);
    checkTexts (panel, "equation 16");
    button ("up")->press();
    CHECK (proc.readParams().equation == 0, "Up from 16 goes to 1");
    button ("down")->press();
    CHECK (proc.readParams().equation == 15, "Down from 1 goes to 16");
    for (int e = 0; e < 16; ++e) { set (proc, "equation", (float) e); panel.tickNow(); checkTexts (panel, "each equation"); }
    set (proc, "equation", 7.0f);

    // The longest values still fit: every knob at each end and in between
    for (const float at : { 0.0f, 1.0f, 0.31f, 0.77f, 0.985f })
    {
        std::vector<float> before;
        for (auto* p : allParams (proc)) { before.push_back (p->getValue()); if (dynamic_cast<juce::AudioParameterChoice*> (p) == nullptr && dynamic_cast<juce::AudioParameterBool*> (p) == nullptr) p->setValueNotifyingHost (at); }
        panel.tickNow();
        checkTexts (panel, "every knob moved");
        size_t k = 0;
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (before[k++]);
    }

    // The menus: choosing a preset applies it; the menu follows a preset chosen in Logic; Quality; Zoom
    auto& pm = panel.getPresetMenu();
    panel.tickNow();
    CHECK (pm.getNumItems() == presets::kNumPresets && pm.getText() == "Init", "Preset menu: %d entries, shows %s", pm.getNumItems(), pm.getText().toRawUTF8());
    pm.setSelectedId (6, juce::sendNotificationSync);
    CHECK (proc.getCurrentProgram() == 5 && proc.readParams().equation == 4, "choosing Dark Slab in the Preset menu applies it");
    proc.setCurrentProgram (12);
    panel.tickNow();
    CHECK (pm.getText() == presets::name (12), "the Preset menu follows a preset chosen in Logic (%s)", pm.getText().toRawUTF8());
    for (int i = 0; i < presets::kNumPresets; ++i) { proc.setCurrentProgram (i); panel.tickNow(); checkTexts (panel, presets::name (i)); }
    proc.setCurrentProgram (0);
    auto* quality = dynamic_cast<juce::ComboBox*> (panel.findControl ("quality"));
    set (proc, "quality", 2.0f);
    panel.tickNow();
    CHECK (quality != nullptr && quality->getNumItems() == 3 && quality->getText() == "8x heavy", "closed Quality menu reads %s", quality->getText().toRawUTF8());
    set (proc, "quality", 1.0f);
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "ZOOM 100%", "Zoom menu: %d entries", zoom.getNumItems());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());

    // The pictures while it plays: the drone's shows a wave and stands still, the noise and the filter curve are alive
    {
        Runner r (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> open (r.proc.createEditor());
        auto& pn = dynamic_cast<GroanAudioProcessorEditor*> (open.get())->getPanel();
        set (r.proc, "noiseLevel", 0.5f);
        set (r.proc, "a2", 0.0f);                       // Engine without its sway: a steady wave
        set (r.proc, "lfoRate", 1.0f);
        auto play = [&] (int ticks) { for (int i = 0; i < ticks; ++i) { r.run (3); pn.tickNow(); } };
        play (30);
        const auto drone = pn.pictureLine (GroanPanel::PicOsc), curve = pn.pictureLine (GroanPanel::PicFilter);
        play (5);
        const auto& now = pn.pictureLine (GroanPanel::PicOsc);
        double moved = 0, size = 0;
        for (size_t i = 0; i < now.size(); ++i) { moved += std::fabs (now[i] - drone[i]); size += std::fabs (now[i]); }
        CHECK (size / (double) now.size() > 0.2 && moved < 0.05 * size, "the drone's picture shows a wave and stands still (%.3f, moved %.3f)", size / (double) now.size(), moved / size);
        CHECK (pn.pictureLine (GroanPanel::PicFilter) != curve, "the filter's curve follows the LFO");
        const auto& noise = pn.pictureLine (GroanPanel::PicNoise);
        CHECK (*std::max_element (noise.begin(), noise.end()) - *std::min_element (noise.begin(), noise.end()) > 15.0f, "the noise's picture is alive");
        CHECK (pn.shownText ("output").getIntValue() >= 2, "the output lamps are lit (%s)", pn.shownText ("output").toRawUTF8());
    }
}

// ------------------------------------------------------------------------------------------------ 7. drawing cost

// What is timed as "the live update" is exactly what the timer asks to have redrawn while it is playing: every
// picture, plus any lamp or value that changed since the tick before.
static void testDrawingCost()
{
    for (const int z : { 1, 4 })
    {
        Runner r (48000.0, 512);
        auto& proc = r.proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
        auto* ed = dynamic_cast<GroanAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = GroanAudioProcessor::kZooms[z];
        auto& panel = ed->getPanel();
        for (int note : { 48, 55, 60, 64 })
            r.noteOn (note);
        r.run (40);
        panel.tickNow();
        r.run (3);                      // about a thirtieth of a second later
        panel.tickNow();
        const auto areas = panel.lastTickAreas();
        const int all = panel.liveAreas().size();
        CHECK (areas.size() >= 5 && areas.size() <= 10 && areas.size() < all,
               "zoom %.0f%%: a tick while playing redraws the pictures and little else (%d of %d live parts)", s * 100.0f, areas.size(), all);

        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : areas)
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = panel.getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms (%d parts), whole panel every time %.2f ms\n",
                     s * 100.0f, tick, areas.size(), whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 6.0, "zoom %.0f%%: the live update takes %.2f ms (limit 6 ms; 30 updates a second)", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ 8. automation

static void testAutomation()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Runner r (rate, 512, true);
        std::mt19937 g (77u + (unsigned) rate);
        std::mt19937 noise (5u);
        r.sideSignal = [&noise] (long) { return std::uniform_real_distribution<float> (-1.0f, 1.0f) (noise); };
        auto ps = allParams (r.proc);
        for (int b = 0; b < 500; ++b)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 5) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
            if (b % 7 == 0) r.noteOn (36 + std::uniform_int_distribution<int> (0, 48) (g), 100);
            if (b % 11 == 0) r.noteOff (36 + std::uniform_int_distribution<int> (0, 48) (g), 200);
            if (b % 37 == 0) r.proc.setCurrentProgram ((b / 37) % presets::kNumPresets);
            if (b % 50 == 0) r.transport.playing = ! r.transport.playing;
            r.run (1);
        }
        double mx;
        CHECK (finiteAndBounded (r.out, 0.8914, mx), "automation at %.0f Hz: finite, max %g", rate, mx);
        std::printf ("heavy automation through the plugin, every control, %.0f Hz: max output %.2f\n", rate, mx);
    }
    // A block larger than the one announced, and an empty block
    {
        Runner r (48000.0, 64);
        juce::AudioBuffer<float> big (2, 9000);
        juce::MidiBuffer m;
        big.clear();
        r.proc.processBlock (big, m);
        juce::AudioBuffer<float> none (2, 0);
        r.proc.processBlock (none, m);
        CHECK (big.getMagnitude (0, 0, 9000) > 0.01f && std::isfinite (big.getSample (0, 8999)), "an over-long block plays");
    }
}

// ------------------------------------------------------------------------------------------------ 9. CPU

static void testCpu()
{
    for (int q = 0; q < 3; ++q)
    {
        Runner r (48000.0, 512);
        set (r.proc, "quality", (float) q);
        r.run (4);
        const auto t0 = std::chrono::steady_clock::now();
        const int blocks = (int) (6.0 * 48000.0 / 512.0);
        for (int b = 0; b < blocks; ++b) { r.buffer.clear(); r.proc.processBlock (r.buffer, r.midi); }
        const double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 6.0 * 100.0;
        std::printf ("plugin cpu (%% of one core, 48 kHz, 512 block), first-load sound, %dx: %.2f\n", Engine::factorFor (q), c);
        if (q == 1) CHECK (c < 12.0, "4x costs %.2f%% (limit 12%%)", c);
    }
}

// ------------------------------------------------------------------------------------------------ pictures

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (const juce::String& name, int zoom, const std::function<void (Runner&)>& f)
    {
        Runner r (48000.0, 512, true);
        r.sideSignal = [] (long i) { return 0.5f * (float) std::sin (2.0 * 3.14159265358979 * 130.0 * (double) i / 48000.0); };
        f (r);
        r.proc.setZoom (zoom);
        std::unique_ptr<juce::AudioProcessorEditor> editor (r.proc.createEditor());
        for (int b = 0; b < 120; ++b)
        {
            r.run (3);
            if (auto* e = dynamic_cast<GroanAudioProcessorEditor*> (editor.get())) e->getPanel().tickNow();
        }
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    shoot ("panel-first-load-100.png", 1, [] (Runner& r) { r.sideSignal = nullptr; });
    shoot ("panel-first-load-200.png", 4, [] (Runner& r) { r.sideSignal = nullptr; });
    shoot ("panel-dark-slab-150.png", 3, [] (Runner& r) { r.proc.setCurrentProgram (5); });
    shoot ("panel-lost-signal-125.png", 2, [] (Runner& r) { r.proc.setCurrentProgram (13); });
    shoot ("panel-everything-on-200.png", 4, [] (Runner& r)
    {
        for (const auto& [id, v] : std::initializer_list<std::pair<const char*, float>> {
                 { "equation", 15.0f }, { "noiseLevel", 0.4f }, { "mod2From", 6.0f }, { "mod2", -0.35f }, { "cvFrom", 5.0f }, { "cvAmount", 0.4f },
                 { "filterInput", 1.0f }, { "sideGain", 6.0f }, { "lfoShape", 6.0f }, { "lfoRate", 4.0f }, { "keys", 1.0f }, { "glide", 0.4f },
                 { "fade", 2.5f }, { "quality", 2.0f }, { "volume", 1.0f } }) set (r.proc, id, v);
    });
    shoot ("panel-listen-osc-75.png", 0, [] (Runner& r) { set (r.proc, "listenTo", 2.0f); });
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::File goldenDir (GROAN_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
        if (a == "--write-golden") { writeGolden (goldenDir); return 0; }
    }

    {
        GroanAudioProcessor proc;
        testControlList (proc, goldenDir);
    }
    testSavedProjects (goldenDir);
    testPresets();
    testPlaying();
    testMidiAndSidechain();
    testPanel();
    testDrawingCost();
    testAutomation();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
