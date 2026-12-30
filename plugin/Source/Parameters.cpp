#include "Parameters.h"
#include <groan/Equations.h>
#include <groan/Params.h>

namespace GgParams
{

juce::StringArray lfoShapes()
{
    return { "Ramp up", "Ramp down", "Square", "Triangle", "Sine", "Sweep", "Random levels", "Random slopes" };
}
juce::StringArray mod2Choices() { return { "Off", "Mod wheel", "Keys", "Drift", "Oscillator", "Noise", "Side chain" }; }
juce::StringArray cvChoices()   { return { "Off", "LFO", "Mod wheel", "Drift", "Noise", "Side chain" }; }

juce::String numberText (float v)  { return juce::String (juce::roundToInt (v)); }
juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String hzText (float hz)
{
    if (hz < 999.5f) return juce::String (juce::roundToInt (hz)) + " Hz";
    return juce::String (hz * 0.001f, hz < 9995.0f ? 2 : 1) + " kHz";
}
juce::String lfoText (float hz)  { return juce::String (hz, hz < 9.995f ? 2 : 1) + " Hz"; }
juce::String gainText (float db) { return juce::String (db, db < 0.05f ? 0 : 1) + " dB"; }
juce::String volumeText (float v)
{
    const float g = v * v;                                        // same mapping as the engine
    if (g < 1.0e-4f) return "silent";
    const float d = juce::Decibels::gainToDecibels (g);
    return d > -0.05f ? juce::String ("0 dB") : juce::String (d, 1) + " dB";
}
juce::String timeText (float s)
{
    if (s < 0.0005f) return "off";
    if (s < 0.9995f) return juce::String (juce::roundToInt (s * 1000.0f)) + " ms";
    return juce::String (s, s < 9.995f ? 2 : 1) + " s";
}

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using Range = juce::NormalisableRange<float>;

    // Equal steps of the knob are equal ratios (octaves).
    Range logRange (float lo, float hi)
    {
        return { lo, hi,
                 [] (float a, float b, float x) { return juce::jlimit (a, b, a * std::pow (b / a, x)); },
                 [] (float a, float b, float v) { return juce::jlimit (0.0f, 1.0f, std::log (v / a) / std::log (b / a)); },
                 [] (float a, float b, float v) { return juce::jlimit (a, b, v); } };
    }
    void addRange (Layout& l, const char* id, const juce::String& name, Range range, float def, juce::String (*text) (float))
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, std::move (range), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); })));
    }
    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, juce::String (*text) (float))
    {
        addRange (l, id, name, Range (lo, hi, 0.0f), def, text);
    }
    void addNumber (Layout& l, const char* id, const juce::String& name, int def)
    {
        l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, 0, 255, def));
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout l;
    const groan::Params d;                 // the engine's defaults are the first-load sound

    juce::StringArray equations;
    for (int e = 0; e < groan::kNumEquations; ++e)
        equations.add (juce::String (e + 1) + " " + groan::equationName (e));

    addChoice (l, equation, "Equation", equations, d.equation);
    addNumber (l, a0, "A0", d.a[0]);
    addNumber (l, a1, "A1", d.a[1]);
    addNumber (l, a2, "A2", d.a[2]);
    addRange  (l, rate, "Sample Rate", logRange (groan::kRateMin, groan::kRateMax), d.rate, hzText);
    addFloat  (l, oscLevel, "Osc Level", 0.0f, 1.0f, d.oscLevel, percentText);
    addFloat  (l, noiseLevel, "Noise Level", 0.0f, 1.0f, d.noiseLevel, percentText);
    addRange  (l, cut, "Cut", logRange (groan::kCutMin, groan::kCutMax), d.cut, hzText);
    addFloat  (l, res, "Resonance", 0.0f, 1.0f, d.res, percentText);
    addFloat  (l, mod1, "Mod 1", 0.0f, 1.0f, d.mod1, percentText);
    addChoice (l, mod2From, "Mod 2 From", mod2Choices(), d.mod2From);
    addFloat  (l, mod2, "Mod 2", -1.0f, 1.0f, d.mod2, percentText);
    addChoice (l, cvFrom, "CV In From", cvChoices(), d.cvFrom);
    addFloat  (l, cv, "CV In Amount", -1.0f, 1.0f, d.cv, percentText);
    addChoice (l, filterIn, "Filter Input", { "Mix", "Both", "Side" }, d.filterIn);
    addFloat  (l, sideGain, "Side Chain Gain", 0.0f, 24.0f, d.sideGain, gainText);
    addRange  (l, lfoRate, "LFO Rate", logRange (groan::kLfoMin, groan::kLfoMax), d.lfoRate, lfoText);
    addChoice (l, lfoShape, "LFO Shape", lfoShapes(), d.lfoShape);
    addChoice (l, listen, "Listen To", { "Filter", "Mix", "Osc", "Noise" }, d.listen);
    addFloat  (l, volume, "Volume", 0.0f, 1.0f, d.volume, volumeText);
    addChoice (l, sounds, "Sounds", { "Always", "Playing", "Note held" }, d.sounds);
    addRange  (l, fade, "Fade", logRange (groan::kFadeMin, groan::kFadeMax), d.fade, timeText);
    addBool   (l, keys, "Keys", d.keys);
    {
        Range r (0.0f, groan::kGlideMax, 0.0f);
        r.setSkewForCentre (0.25f);
        addRange (l, glide, "Glide", r, d.glide, timeText);
    }
    addBool   (l, restart, "Restart on Play", d.restart);
    addChoice (l, quality, "Quality", { "2x", "4x", "8x" }, d.quality);
    return l;
}

} // namespace GgParams
