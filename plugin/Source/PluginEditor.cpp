#include "PluginEditor.h"
#include <groan/Equations.h>
#include <groan/Filter.h>
#include <groan/Lfo.h>

using namespace GgStyle;
using Kind = GgSegments::Kind;
using J = juce::Justification;

namespace
{
    // The pictures' boxes (panel units; the numbers are the approved draft's)
    const juce::Rectangle<float> kBox[GroanPanel::kNumPictures] = {
        { 26, 114, 158, 74 }, { 594, 114, 100, 52 }, { 594, 203, 100, 52 }, { 26, 318, 190, 76 }, { 594, 318, 100, 60 } };
    constexpr int kOscTicks = 600;                   // how much of the drone its picture shows, in ticks of its clock
    constexpr int kLampBit[4] = { 8, 4, 2, 1 };
    constexpr float kOutThresholds[5] = { -36.0f, -24.0f, -12.0f, -6.0f, -1.5f };     // dB

    // The frame of a section with its title set into the top line.
    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 10.0f, 0.9f);
        const float tw = widthOf (title, capsFont());
        const float tx = x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, y - 5.0f, tw + 10.0f, 10.0f);
        textIn (g, title, capsFont(), tx, y + 4.0f, goldText(), J::centredLeft);
    }
    void dot (juce::Graphics& g, float x, float y)
    {
        g.setColour (gold());
        g.fillEllipse (x - 1.8f, y - 1.8f, 3.6f, 3.6f);
    }
    void stroke (juce::Graphics& g, float x1, float y1, float x2, float y2)
    {
        g.setColour (gold());
        if (x1 == x2) g.fillRect (x1 - 0.45f, juce::jmin (y1, y2), 0.9f, std::fabs (y2 - y1));
        else          g.fillRect (juce::jmin (x1, x2), y1 - 0.45f, std::fabs (x2 - x1), 0.9f);
    }
    void arrow (juce::Graphics& g, float x, float y, char towards = 'd')
    {
        juce::Path p;
        if (towards == 'd') { p.startNewSubPath (x - 3.0f, y - 5.0f); p.lineTo (x, y); p.lineTo (x + 3.0f, y - 5.0f); }
        else                { p.startNewSubPath (x - 5.0f, y - 3.0f); p.lineTo (x, y); p.lineTo (x - 5.0f, y + 3.0f); }
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (0.9f));
    }
    void dashed (juce::Graphics& g, std::initializer_list<juce::Point<float>> points)
    {
        const float dashes[2] = { 3.0f, 3.0f };
        g.setColour (gold());
        const auto* p = points.begin();
        for (size_t i = 0; i + 1 < points.size(); ++i)
            g.drawDashedLine ({ p[i], p[i + 1] }, dashes, 2, 0.9f);
    }
    void smallText (juce::Graphics& g, const juce::String& s, float x, float y, float size, float spacing, J j, juce::Colour c)
    {
        textIn (g, s, font (size, false, spacing), x, y, c, j);
    }
    void pictureBox (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xFF0F0F11));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (gold().withAlpha (0.45f));
        g.drawRoundedRectangle (r.reduced (0.4f), 4.0f, 0.8f);
    }
}

// ================================================================================================ panel

GroanPanel::GroanPanel (GroanAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace GgParams;
    const auto left = J (J::centredLeft), right = J (J::centredRight);

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Zoom; the Preset and Quality menus
    for (int i = 0; i < GroanAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("ZOOM " + juce::String (juce::roundToInt (GroanAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (604, 14, 96, 22);
    zoomMenu.setName ("Zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);
    presetMenu.setName ("Preset");
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetMenu.addItem (proc.getProgramName (i), i + 1);
    presetMenu.setBounds (30, 59, 460, 22);
    presetMenu.onChange = [this]
    {
        const int id = presetMenu.getSelectedId();
        if (id > 0) { proc.setCurrentProgram (id - 1); shownPreset = id - 1; }
    };
    addAndMakeVisible (presetMenu);
    qualityMenu = &menu (quality, "Quality", { 590, 59, 100, 22 });
    qualityMenu->changeItemText (3, "8x heavy");

    // Drone oscillator
    {
        auto* eq = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (equation));
        jassert (eq != nullptr);
        keep ("down", std::make_unique<GgStepButton> (*eq, -1, groan::kNumEquations), { 30, 199, 26, 26 });
        keep ("up", std::make_unique<GgStepButton> (*eq, 1, groan::kNumEquations), { 154, 199, 26, 26 });
    }
    knob (a0, 232, 138, 19, "A0", 170, numberText);
    knob (a1, 300, 138, 19, "A1", 170, numberText);
    knob (a2, 368, 138, 19, "A2", 170, numberText);
    knob (rate, 462, 142, 26, "SAMPLE RATE", 180, hzText);
    menu (cvFrom, "CV In", { 200, 224, 92, 20 });
    knob (cv, 318, 227, 14, "AMOUNT", 250, percentText);
    segs (keys, { "KEYS" }, { 348, 220, GgSegments::optionWidth ("KEYS"), 14 }, Kind::Option);
    knob (glide, 426, 227, 14, "GLIDE", 250, timeText);
    knob (oscLevel, 484, 227, 14, "LEVEL", 250, percentText);

    // Noise, side chain
    knob (noiseLevel, 564, 134, 17, "LEVEL", 161, percentText);
    knob (sideGain, 564, 223, 17, "GAIN", 250, gainText);

    // Filter
    segs (filterIn, { "MIX", "BOTH", "SIDE" }, { 68, 407, 156, 20 }, Kind::Pill);
    knob (cut, 260, 356, 26, "CUT", 398, hzText);
    knob (res, 334, 352, 20, "RESONANCE", 390, percentText);
    knob (mod1, 406, 352, 20, "MOD 1", 390, percentText);
    knob (mod2, 474, 352, 20, "MOD 2", 390, percentText);
    menu (mod2From, "Mod 2 From", { 424, 411, 86, 18 });

    // LFO
    knob (lfoRate, 564, 346, 18, "RATE", 376, lfoText);
    menu (lfoShape, "LFO Shape", { 560, 404, 134, 20 });

    // Play, output
    segs (sounds, { "ALWAYS", "PLAYING", "NOTE HELD" }, { 28, 505, 252, 20 }, Kind::Pill);
    segs (restart, { "RESTART ON PLAY" }, { 29, 533, GgSegments::optionWidth ("RESTART ON PLAY"), 14 }, Kind::Option);
    knob (fade, 326, 506, 16, "FADE", 533, timeText);
    segs (listen, { "FILTER", "MIX", "OSC", "NOISE" }, { 390, 505, 248, 20 }, Kind::Pill);
    knob (volume, 671, 506, 18, "VOLUME", 535, volumeText);

    // ---------------------------------------------------------------- the live parts
    for (int k = 0; k < kNumPictures; ++k) picture (k);

    // The equation: its number, its name and the four binary lamps
    auto P = [this] { return proc.readParams(); };
    lives.push_back ({ equation, { 60, 191, 90, 37 },
                       [P] { return juce::String (P().equation); },
                       [] (juce::Graphics& g, const juce::String& s)
                       {
                           const int e = s.getIntValue();
                           textIn (g, juce::String (e + 1), numberFont(), 105.0f, 211.0f, goldText(), J::centred);
                           smallText (g, juce::String (groan::equationName (e)).toUpperCase(), 105.0f, 225.0f, 9.5f, 1.5f, J::centred, muted());
                       }, {} });
    lives.push_back ({ "lamps", { 66, 231, 78, 18 },
                       [P] { return juce::String (P().equation); },
                       [] (juce::Graphics& g, const juce::String& s)
                       {
                           for (int k = 0; k < 4; ++k)
                           {
                               const bool on = (s.getIntValue() & kLampBit[k]) != 0;
                               drawLamp (g, 75.0f + 20.0f * (float) k, 240.0f, on, on ? 3.2f : 3.0f);
                           }
                       }, {} });
    // The output level lamps
    lives.push_back ({ "output", { 390, 533, 84, 16 },
                       [this]
                       {
                           const float db = juce::Decibels::gainToDecibels (outLevel, -100.0f);
                           int n = 0;
                           while (n < 5 && db > kOutThresholds[n]) ++n;
                           return juce::String (n);
                       },
                       [] (juce::Graphics& g, const juce::String& s)
                       {
                           for (int i = 0; i < 5; ++i)
                               drawLamp (g, 398.0f + 17.0f * (float) i, 541.0f, i < s.getIntValue(), 2.6f);
                       }, {} });
    caption (cvFrom, "CV IN", 204, 214, left, 10.0f, 1.2f, goldText());
    caption (filterIn, "INPUT", 28, 421, left, 10.0f, 1.2f, goldText());
    caption (mod2From, "MOD 2 FROM", 416, 423.5f, right, 9.0f, 0.8f, goldText());

    updateDimming();
    proc.getEngine().setScopeActive (true);          // the engine records the pictures while the panel is open
    timerCallback();
    startTimerHz (30);
}

GroanPanel::~GroanPanel()
{
    proc.getEngine().setScopeActive (false);
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Component* GroanPanel::findControl (const juce::String& id) const
{
    for (const auto& [name, c] : byId)
        if (name == id) return c;
    return nullptr;
}

juce::String GroanPanel::shownText (const juce::String& id) const
{
    for (const auto& l : lives)
        if (l.id == id) return l.shown;
    return {};
}

void GroanPanel::keep (const juce::String& name, std::unique_ptr<juce::Component> c, juce::Rectangle<float> r)
{
    c->setBounds (r.toNearestInt());
    c->setName (name);
    addAndMakeVisible (*c);
    byId.push_back ({ name, c.get() });
    owned.push_back (std::move (c));
}

// A knob with its name (baseline at labelY) and its value 12 units below; both dim with it.
void GroanPanel::knob (const char* id, float cx, float cy, float ring, const char* label, float labelY,
                       juce::String (*textOf) (float), float size)
{
    auto k = std::make_unique<GgKnob> (proc.getValueTreeState(), id);
    // the bounds hold the gold range arc too (it is drawn by the knob, so it dims with it)
    keep (id, std::move (k), { cx - ring - 2.0f, cy - ring - 2.0f, 2.0f * ring + 4.0f, 2.0f * ring + 4.0f });
    caption (id, label, cx, labelY, J (J::centred), size, 1.2f, text());
    const juce::String name (id);
    auto* value = proc.getValueTreeState().getRawParameterValue (id);
    lives.push_back ({ name, { cx - 26.0f, labelY + 3.0f, 52.0f, 12.0f },
                       [this, name, value, textOf] { return textOf (value->load()) + (isDimmed (name) ? "\n" : ""); },
                       [cx, labelY] (juce::Graphics& g, const juce::String& s)
                       {
                           const bool dim = s.endsWithChar ('\n');
                           smallText (g, dim ? s.dropLastCharacters (1) : s, cx, labelY + 12.0f, 9.5f, 0.3f, J::centred,
                                      muted().withMultipliedAlpha (dim ? dimAlpha : 1.0f));
                       }, {} });
}

void GroanPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r, Kind kind)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (p != nullptr);
    keep (id, std::make_unique<GgSegments> (*p, std::move (labels), kind), r);
}

GgMenu& GroanPanel::menu (const char* id, const juce::String& name, juce::Rectangle<float> r)
{
    auto m = std::make_unique<GgMenu> (proc.getValueTreeState(), id, name);
    auto& ref = *m;
    keep (id, std::move (m), r);
    ref.setName (name);
    return ref;
}

// A control's name with its baseline at y, dimmed with its control. x is its centre, start or end, as 'just' says.
void GroanPanel::caption (const char* id, const char* words, float x, float y, J just, float size, float spacing, juce::Colour colour)
{
    const juce::String owner (id), s_ (words);
    const float w = std::ceil (textWidth (s_, size, false, spacing)) + 4.0f;
    const float left = just == J (J::centred) ? x - w * 0.5f : (just == J (J::centredRight) ? x - w + 2.0f : x - 2.0f);
    lives.push_back ({ owner + "/name", { left, y - size, w, size + 3.0f },
                       [this, owner] { return juce::String (isDimmed (owner) ? "d" : "l"); },
                       [x, y, s_, just, size, spacing, colour] (juce::Graphics& g, const juce::String& s)
                       {
                           textIn (g, s_, font (size, false, spacing), x, y, colour.withMultipliedAlpha (s == "d" ? dimAlpha : 1.0f), just);
                       }, {} });
}

void GroanPanel::attachPopups (juce::Component* parent)
{
    for (auto& c : owned)
        if (auto* k = dynamic_cast<juce::Slider*> (c.get()))
            k->setPopupDisplayEnabled (true, true, parent);
}

bool GroanPanel::isDimmed (const juce::String& id) const
{
    auto* c = findControl (id);
    return c != nullptr && dimOf (*c) < 1.0f;
}

// A control that does nothing at the moment is dimmed (it still works, so it can be set up in advance).
void GroanPanel::updateDimming()
{
    const auto P = proc.readParams();
    auto dim = [this] (const juce::String& id, bool off) { if (auto* c = findControl (id)) setDim (*c, off); };
    using namespace GgParams;
    using namespace groan;
    const bool filterHeard = P.listen == ListenFilter, mixHeard = filterHeard || P.listen == ListenMix;
    const bool droneIn = P.filterIn != InSide;
    const bool oscHeard = (mixHeard && droneIn) || P.listen == ListenOsc, noiseHeard = (mixHeard && droneIn) || P.listen == ListenNoise;
    dim (cv, P.cvFrom == CvOff || std::fabs (P.cv) < 0.005f);
    dim (glide, ! P.keys && ! (P.mod2From == Mod2Keys && std::fabs (P.mod2) >= 0.005f));
    dim (sideGain, ! usesSide (P));
    dim (oscLevel, ! oscHeard);
    dim (noiseLevel, ! noiseHeard);
    dim (filterIn, ! mixHeard);
    for (const char* id : { cut, res, mod1, mod2From }) dim (id, ! filterHeard);
    dim (mod2, ! filterHeard || P.mod2From == Mod2Off || std::fabs (P.mod2) < 0.005f);
    const bool lfoUsed = (filterHeard && P.mod1 > 0.004f) || (P.cvFrom == CvLfo && std::fabs (P.cv) >= 0.005f);
    dim (lfoRate, ! lfoUsed);
    dim (lfoShape, ! lfoUsed);
    dim (fade, P.sounds == SoundsAlways);
}

// ------------------------------------------------------------------------------------------------ pictures

void GroanPanel::picture (int which)
{
    const auto box = kBox[which];
    lives.push_back ({ "picture" + juce::String (which), box.expanded (1.0f), [] { return juce::String(); },
        [this, which, box] (juce::Graphics& g, const juce::String&)
        {
            const auto& t = lines[(size_t) which];
            if (t.size() < 2) return;
            const float x0 = box.getX() + 4.0f, w = box.getWidth() - 8.0f;
            const float a = (which == PicSide && isDimmed (GgParams::sideGain)) || (which == PicLfo && isDimmed (GgParams::lfoRate))
                            || (which == PicFilter && isDimmed (GgParams::cut)) || (which == PicNoise && isDimmed (GgParams::noiseLevel)) ? dimAlpha : 1.0f;
            juce::Path path;
            if (which == PicOsc)                       // steps, as the equation makes them
            {
                const float dx = w / (float) t.size(), cy = box.getCentreY();
                for (size_t i = 0; i < t.size(); ++i)
                {
                    const float x = x0 + dx * (float) i, y = cy - 30.0f * juce::jlimit (-1.1f, 1.1f, t[i]);
                    if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
                    path.lineTo (x + dx, y);
                }
            }
            else
                for (size_t i = 0; i < t.size(); ++i)
                {
                    const juce::Point<float> pt (x0 + w * (float) i / (float) (t.size() - 1), t[i]);
                    if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
                }
            if (which == PicFilter)
            {
                const float dashes[2] = { 2.0f, 3.0f };
                g.setColour (GgStyle::lamp().withAlpha (0.8f * a));
                g.drawDashedLine ({ cutLineX, box.getY() + 2.0f, cutLineX, box.getBottom() - 2.0f }, dashes, 2, 0.8f);
            }
            g.setColour (text().withAlpha (0.85f * a));
            g.strokePath (path, juce::PathStrokeType (which == PicOsc ? 1.0f : 1.2f));
            if (which == PicLfo)
            {
                g.setColour (GgStyle::lamp().withMultipliedAlpha (a));
                g.fillEllipse (lfoDotX - 2.4f, lfoDotY - 2.4f, 4.8f, 4.8f);
            }
        }, {} });
}

void GroanPanel::updatePictures()
{
    auto& e = proc.getEngine();
    const auto P = proc.readParams();

    // The drone: of all the places in the newest recording, the one that looks most like the last picture, so a steady
    // tone stands still.
    {
        constexpr int N = groan::Engine::kScopeSize;
        float raw[N];
        e.scopeCopy (groan::Engine::ScopeOsc, raw, N);
        auto& line = lines[PicOsc];
        int best = N - kOscTicks;
        if ((int) line.size() == kOscTicks)
        {
            float least = 1.0e30f;
            for (int s = N - kOscTicks; s >= 0; --s)
            {
                float d = 0.0f;
                for (int i = 0; i < kOscTicks && d < least; i += 5) { const float x = raw[s + i] - line[(size_t) i]; d += x * x; }
                if (d < least * 0.999f) { least = d; best = s; }
            }
        }
        line.assign (raw + best, raw + best + kOscTicks);
    }
    // Noise and side chain: the newest samples
    auto wave = [&] (int which, int scope, int n)
    {
        std::vector<float> raw ((size_t) n);
        e.scopeCopy (scope, raw.data(), n);
        const auto box = kBox[which];
        for (float& v : raw) v = box.getCentreY() - juce::jlimit (-1.0f, 1.0f, v) * (box.getHeight() * 0.5f - 4.0f);
        lines[(size_t) which] = std::move (raw);
    };
    wave (PicNoise, groan::Engine::ScopeNoise, 185);
    wave (PicSide, groan::Engine::ScopeSide, 740);
    // The filter's curve as it is now (it moves with the LFO and Mod 2)
    {
        const auto box = kBox[PicFilter];
        auto& line = lines[PicFilter];
        line.resize (183);
        const double fc = juce::jlimit (20.0, 20000.0, (double) e.cutNow());
        const double K = std::min (1.97, groan::Filter::feedback (P.res));
        for (int i = 0; i < 183; ++i)
        {
            const double f = 20.0 * std::pow (10.0, (double) i / 182.0 * 3.0) / fc;
            const double re = 1.0 - f * f, im = (2.0 - K) * f;
            const double db = -10.0 * std::log10 (re * re + im * im);
            line[(size_t) i] = juce::jlimit (box.getY() + 2.0f, box.getBottom() - 3.0f, (float) (358.0 - db * 1.55));
        }
        cutLineX = box.getX() + 4.0f + 182.0f * (float) (std::log10 (fc / 20.0) / 3.0);
    }
    // The LFO: one cycle of its shape with a dot where it is; the random shapes: what it did in the last seconds
    {
        const auto box = kBox[PicLfo];
        auto yOf = [&box] (float v) { return box.getCentreY() - 20.0f * v; };
        auto& line = lines[PicLfo];
        const float at = e.lfoPosition(), now = groan::lfoWave (P.lfoShape, at, e.lfoFrom(), e.lfoTo());
        const bool random = P.lfoShape >= groan::LfoRandomLevels;
        lfoDotY = yOf (now);
        if (random)
        {
            if (line.size() != 93) line.assign (93, yOf (0.0f));
            std::rotate (line.begin(), line.begin() + 1, line.end());
            line.back() = lfoDotY;
            lfoDotX = box.getRight() - 4.0f;
        }
        else
        {
            line.resize (185);
            for (int i = 0; i < 185; ++i)
                line[(size_t) i] = yOf (groan::lfoWave (P.lfoShape, juce::jmin (0.9999f, (float) i / 184.0f), 0.0f, 0.0f));
            lfoDotX = box.getX() + 4.0f + at * (box.getWidth() - 8.0f);
        }
    }
}

juce::Array<juce::Rectangle<int>> GroanPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (const auto& l : lives) a.add (l.area.getSmallestIntegerContainer());
    return a;
}

void GroanPanel::timerCallback()
{
    if (proc.getCurrentProgram() != shownPreset)
    {
        shownPreset = proc.getCurrentProgram();
        presetMenu.setSelectedId (shownPreset + 1, juce::dontSendNotification);
    }
    {
        // "8x heavy" also on the closed menu (the control's own link puts in the plain name)
        const auto t = qualityMenu->getItemText (proc.readParams().quality);
        if (qualityMenu->getText() != t) qualityMenu->setText (t, juce::dontSendNotification);
    }
    updateDimming();
    outLevel = std::max (proc.getEngine().takeOutputPeak(), outLevel * 0.82f);
    updatePictures();
    tickAreas.clearQuick();
    for (auto& l : lives)
    {
        const auto now = l.state();
        if (l.id.startsWith ("picture") || now != l.shown)
        {
            l.shown = now;
            tickAreas.add (l.area.getSmallestIntegerContainer());
            repaint (tickAreas.getLast());
        }
    }
}

void GroanPanel::paintOverChildren (juce::Graphics& g)
{
    for (const auto& l : lives)
        if (g.clipRegionIntersects (l.area.getSmallestIntegerContainer()))
            l.draw (g, l.shown);
}

// ------------------------------------------------------------------------------------------------ fixed artwork

std::vector<juce::Rectangle<float>> GroanPanel::textBoxes()
{
    std::vector<juce::Rectangle<float>> boxes;
    textLog() = &boxes;
    juce::Image img (juce::Image::ARGB, panelW, panelH, true);
    juce::Graphics g (img);
    paintArt (g);
    for (const auto& l : lives)
        l.draw (g, l.shown);
    textLog() = nullptr;
    return boxes;
}

void GroanPanel::paintArt (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (0.0f, 0.0f, (float) panelW, (float) panelH, 14.0f);

    // Header: the title between two gold ornament lines
    textIn (g, "GROWN TO GROAN", titleFont(), 362.0f, titleBaseline, goldText(), J::centred);
    g.setColour (gold());
    g.fillRect (128.0f, 25.6f, ornamentLeftEnd - 128.0f, 0.8f);
    g.fillRect (ornamentRightStart, 25.6f, 596.0f - ornamentRightStart, 0.8f);
    for (float x : { ornamentLeftEnd, ornamentRightStart })
    {
        juce::Path diamond;
        diamond.addQuadrilateral (x, 22.5f, x + 3.5f, 26.0f, x, 29.5f, x - 3.5f, 26.0f);
        g.fillPath (diamond);
    }
    smallText (g, "PARTICLEDOTS", 22.0f, 30.0f, 9.5f, 2.0f, J::centredLeft, muted());

    frame (g, 14.5f, 52, 691, 36, juce::String::fromUTF8 ("PRESET \xc2\xb7 QUALITY"));
    smallText (g, "QUALITY", 578, 74, 10.0f, 1.2f, J::centredRight, goldText());

    // Drone oscillator
    frame (g, 14.5f, 100, 505, 166, "DRONE OSCILLATOR");
    smallText (g, "DOWN", 43, 236, 9.0f, 0.8f, J::centred, muted());
    smallText (g, "UP", 167, 236, 9.0f, 0.8f, J::centred, muted());
    for (int k = 0; k < 4; ++k)
        smallText (g, juce::String (kLampBit[k]), 75.0f + 20.0f * (float) k, 257, 9.0f, 0.0f, J::centred, muted());

    frame (g, 528, 100, 177.5f, 78, "NOISE");
    frame (g, 528, 190, 177.5f, 76, "SIDE CHAIN");

    // The mix: drone and noise run down into the filter; the side chain can join them
    stroke (g, 484, 266, 484, 284);
    stroke (g, 528, 139, 523.7f, 139);
    stroke (g, 523.7f, 139, 523.7f, 284);
    stroke (g, 120, 284, 523.7f, 284);
    stroke (g, 120, 284, 120, 302);
    arrow (g, 120, 301.5f);
    dot (g, 484, 284);
    dot (g, 523.7f, 284);
    dashed (g, { { 616, 266 }, { 616, 284 }, { 523.7f, 284 } });

    frame (g, 14.5f, 302, 505, 136, "FILTER");
    frame (g, 528, 302, 177.5f, 136, "LFO");
    stroke (g, 406, 312, 528, 312);
    stroke (g, 406, 312, 406, 329);
    arrow (g, 406, 329);

    // The filter runs into the output, which Play opens
    stroke (g, 260, 438, 260, 456);
    stroke (g, 260, 456, 540, 456);
    stroke (g, 540, 456, 540, 474);
    arrow (g, 540, 473.5f);
    frame (g, 14.5f, 474, 352, 80, "PLAY");
    smallText (g, "SOUNDS", 30, 498, 10.0f, 1.2f, J::centredLeft, goldText());
    frame (g, 376, 474, 329.5f, 80, "OUTPUT");
    smallText (g, "LISTEN TO", 392, 498, 10.0f, 1.2f, J::centredLeft, goldText());
    smallText (g, "LIMITER ALWAYS ON", 488, 544.5f, 9.0f, 0.8f, J::centredLeft, muted());
    stroke (g, 366.5f, 514, 376, 514);
    arrow (g, 375.5f, 514, 'r');

    for (const auto& b : kBox) pictureBox (g, b);
}

// ================================================================================================ editor

GroanAudioProcessorEditor::GroanAudioProcessorEditor (GroanAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.attachPopups (this);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void GroanAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = GroanAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void GroanAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void GroanAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
