// The Grown to Groan panel in the "gold sections" look. Laid out at 720 x 566 units like the approved draft (2026-12-29)
// and scaled to the window by the Zoom menu (75% to 200%, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in TZULATOR):
//   - the fixed artwork (frames, titles, flow lines) is a child component drawn once into a stored picture (again only
//     when the window opens or the zoom changes);
//   - 30 times a second only the live parts are redrawn: the pictures, the lamps, and any text that has changed.
//     Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"
#include <array>

class GroanPanel : public juce::Component, private juce::Timer
{
public:
    explicit GroanPanel (GroanAudioProcessor&);
    ~GroanPanel() override;

    void paintOverChildren (juce::Graphics&) override;
    void attachPopups (juce::Component* parent);

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }
    juce::ComboBox& getPresetMenu() { return presetMenu; }

    // For the check program.
    void tickNow() { timerCallback(); }                                 // what the timer does 30 times a second
    juce::Component& getBackdrop() { return backdrop; }
    juce::Array<juce::Rectangle<int>> liveAreas() const;                // areas that can be redrawn (panel units)
    const juce::Array<juce::Rectangle<int>>& lastTickAreas() const { return tickAreas; }
    std::vector<juce::Rectangle<float>> textBoxes();                    // the box of every text drawn now
    juce::Component* findControl (const juce::String& id) const;        // a control by its parameter id
    juce::String shownText (const juce::String& id) const;              // what a live part shows now
    enum Picture { PicOsc = 0, PicNoise, PicSide, PicFilter, PicLfo, kNumPictures };
    const std::vector<float>& pictureLine (int which) const { return lines[(size_t) which]; }

private:
    struct Backdrop : public juce::Component
    {
        void paint (juce::Graphics& g) override { GroanPanel::paintArt (g); }
    };
    // One live part: where it is, how to draw it, and what it depends on (redrawn when that changes).
    struct Live
    {
        juce::String id;                                    // the control it belongs to
        juce::Rectangle<float> area;
        std::function<juce::String()> state;                // what is shown now
        std::function<void (juce::Graphics&, const juce::String&)> draw;
        juce::String shown;
    };

    static void paintArt (juce::Graphics&);
    void timerCallback() override;
    void keep (const juce::String& name, std::unique_ptr<juce::Component>, juce::Rectangle<float>);
    void knob (const char* id, float cx, float cy, float ring, const char* label, float labelY, juce::String (*text) (float), float size = 10.0f);
    void segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r, GgSegments::Kind kind);
    GgMenu& menu (const char* id, const juce::String& name, juce::Rectangle<float> r);
    void caption (const char* id, const char* words, float x, float y, juce::Justification, float size, float spacing, juce::Colour);
    void picture (int which);
    void updatePictures();
    void updateDimming();
    bool isDimmed (const juce::String& id) const;

    GroanAudioProcessor& proc;
    GgLookAndFeel lnf;
    Backdrop backdrop;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::pair<juce::String, juce::Component*>> byId;
    std::vector<Live> lives;
    juce::Array<juce::Rectangle<int>> tickAreas;
    juce::ComboBox presetMenu, zoomMenu;
    GgMenu* qualityMenu = nullptr;
    int shownPreset = -1;
    std::array<std::vector<float>, kNumPictures> lines;     // each picture's line
    float cutLineX = 0.0f, lfoDotX = 0.0f, lfoDotY = 0.0f;
    float outLevel = 0.0f;                                  // the output lamps' level (rises at once, falls gently)
};

class GroanAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit GroanAudioProcessorEditor (GroanAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    GroanPanel& getPanel() { return panel; }

private:
    void applyZoom (int zoomIndex);
    GroanAudioProcessor& proc;
    GroanPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GroanAudioProcessorEditor)
};
