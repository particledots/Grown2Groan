// Every control of Grown to Groan, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists are fixed from the first build (0.1.0) and must never
// change. Saved projects and automation refer to them. GroanCheck keeps a copy of the list and fails if it differs.
// If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace GgParams
{
    inline constexpr const char* equation   = "equation";
    inline constexpr const char* a0         = "a0";
    inline constexpr const char* a1         = "a1";
    inline constexpr const char* a2         = "a2";
    inline constexpr const char* rate       = "sampleRate";
    inline constexpr const char* oscLevel   = "oscLevel";
    inline constexpr const char* noiseLevel = "noiseLevel";
    inline constexpr const char* cut        = "cut";
    inline constexpr const char* res        = "resonance";
    inline constexpr const char* mod1       = "mod1";
    inline constexpr const char* mod2From   = "mod2From";
    inline constexpr const char* mod2       = "mod2";
    inline constexpr const char* cvFrom     = "cvFrom";
    inline constexpr const char* cv         = "cvAmount";
    inline constexpr const char* filterIn   = "filterInput";
    inline constexpr const char* sideGain   = "sideGain";
    inline constexpr const char* lfoRate    = "lfoRate";
    inline constexpr const char* lfoShape   = "lfoShape";
    inline constexpr const char* listen     = "listenTo";
    inline constexpr const char* volume     = "volume";
    inline constexpr const char* sounds     = "sounds";
    inline constexpr const char* fade       = "fade";
    inline constexpr const char* keys       = "keys";
    inline constexpr const char* glide      = "glide";
    inline constexpr const char* restart    = "restartOnPlay";
    inline constexpr const char* quality    = "quality";

    juce::StringArray lfoShapes();
    juce::StringArray mod2Choices();
    juce::StringArray cvChoices();

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // How values are written, in Logic and on the panel.
    juce::String numberText (float v);
    juce::String percentText (float v);
    juce::String hzText (float hz);           // Sample Rate and Cut
    juce::String lfoText (float hz);
    juce::String gainText (float db);
    juce::String volumeText (float knob);
    juce::String timeText (float seconds);    // Fade and Glide
}
