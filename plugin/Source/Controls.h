// The panel's own controls: knobs, switches (pill rows, option lamps), menus, and the look. Copied from TZULATOR.
// New here: the round up / down buttons that choose the equation.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Style.h"

class GgLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GgLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return GgStyle::menuFont(); }
    juce::Font getPopupMenuFont() override { return GgStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return GgStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return GgStyle::menuFont(); }

    // The room a closed menu has for its text (panel units): the text is centred left of the arrow and must not reach it.
    static float menuTextRoom (const juce::ComboBox& box) { return (float) box.getWidth() - 20.0f; }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line, inside its gold range arc.
// The bounds are the arc's square plus 2 units, so the whole ring can be grabbed.
class GgKnob : public juce::Slider
{
public:
    GgKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A switch bound to one parameter, drawn in one of three ways:
//   Pill:   a row of choices in a gold pill; the chosen one is lit by a blue lamp. Segments are as wide as their labels need.
//   List:   choices stacked with a lamp each.
//   Option: one on/off lamp with its label.
class GgSegments : public juce::Component
{
public:
    enum class Kind { Pill, List, Option };
    GgSegments (juce::RangedAudioParameter&, juce::StringArray labels, Kind kind, float rowHeight = 15.0f);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    const juce::StringArray& getLabels() const { return labels; }
    // True when every label fits its segment / row (for the check program).
    bool labelsFit() const;
    // The width a pill needs at least for its labels; the width an Option needs.
    static float pillMinWidth (const juce::StringArray&);
    static float optionWidth (const juce::String& label);

private:
    std::vector<float> pillEdges() const;      // x of every segment border, 0 .. width
    juce::RangedAudioParameter& param;
    juce::StringArray labels;
    Kind kind;
    float rowH;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

// A drop-down menu bound to a choice parameter.
class GgMenu : public juce::ComboBox
{
public:
    GgMenu (juce::AudioProcessorValueTreeState&, const char* paramId, const juce::String& name);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

// A round button that moves a choice one step up or down (from the last back to the first).
class GgStepButton : public juce::Component
{
public:
    GgStepButton (juce::RangedAudioParameter&, int step, int choices);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { down = true; press(); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { down = false; repaint(); }
    void press();                    // what a click does (also used by the check program)
private:
    int dir, count, value = 0;
    bool down = false;
    juce::ParameterAttachment attachment;
};

juce::Font numberFont();             // the big equation number: the title's font at 20 units
