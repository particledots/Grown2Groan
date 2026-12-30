// The plugin wrapper. It talks to Logic, reads the control values, the MIDI, the transport and the side chain and passes
// them to the engine. It contains no sound-making code.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <groan/Engine.h>
#include <groan/Presets.h>
#include "Parameters.h"

class GroanAudioProcessor : public juce::AudioProcessor
{
public:
    GroanAudioProcessor();
    ~GroanAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return (double) readParams().fade + 0.1; }   // the fade-out

    // Programs = the Preset menu: 0 is "Init" (the first-load sound), then one preset for each equation (engine
    // Presets.h). A preset never changes Quality, Sounds or Restart on Play.
    int getNumPrograms() override { return groan::presets::kNumPresets; }
    int getCurrentProgram() override { return programIndex.load(); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int i) override { return groan::presets::name (juce::jlimit (0, getNumPrograms() - 1, i)); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    groan::Params readParams() const;                                 // what the engine is given
    groan::Engine& getEngine() { return engine; }

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

private:
    void handleMidi (const juce::MidiMessage&);

    juce::AudioProcessorValueTreeState apvts;
    groan::Engine engine;
    std::atomic<int> zoom { kDefaultZoom };
    std::atomic<int> programIndex { 0 };                 // the chosen preset (saved with the project)
    juce::AudioBuffer<float> sidechainCopy;              // the side chain, mixed to mono, before the output is written

    // Fast access to the current control values (audio thread).
    std::atomic<float> *equation {}, *a[3] {}, *rate {}, *oscLevel {}, *noiseLevel {}, *cut {}, *res {}, *mod1 {}, *mod2From {},
                       *mod2 {}, *cvFrom {}, *cv {}, *filterIn {}, *sideGain {}, *lfoRate {}, *lfoShape {}, *listen {}, *volume {},
                       *sounds {}, *fade {}, *keys {}, *glide {}, *restart {}, *quality {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GroanAudioProcessor)
};
