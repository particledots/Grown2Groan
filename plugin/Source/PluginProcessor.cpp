#include "PluginProcessor.h"
#include "PluginEditor.h"

GroanAudioProcessor::GroanAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "Parameters", GgParams::createLayout())
{
    auto p = [this] (const char* id) { auto* v = apvts.getRawParameterValue (id); jassert (v != nullptr); return v; };
    namespace id = GgParams;
    equation = p (id::equation); a[0] = p (id::a0); a[1] = p (id::a1); a[2] = p (id::a2); rate = p (id::rate);
    oscLevel = p (id::oscLevel); noiseLevel = p (id::noiseLevel); cut = p (id::cut); res = p (id::res); mod1 = p (id::mod1);
    mod2From = p (id::mod2From); mod2 = p (id::mod2); cvFrom = p (id::cvFrom); cv = p (id::cv); filterIn = p (id::filterIn);
    sideGain = p (id::sideGain); lfoRate = p (id::lfoRate); lfoShape = p (id::lfoShape); listen = p (id::listen);
    volume = p (id::volume); sounds = p (id::sounds); fade = p (id::fade); keys = p (id::keys); glide = p (id::glide);
    restart = p (id::restart); quality = p (id::quality);
}

groan::Params GroanAudioProcessor::readParams() const
{
    auto f = [] (const std::atomic<float>* v) { return v->load (std::memory_order_relaxed); };
    auto i = [] (const std::atomic<float>* v) { return juce::roundToInt (v->load (std::memory_order_relaxed)); };
    groan::Params P;
    P.equation = i (equation);
    for (int k = 0; k < 3; ++k) P.a[k] = i (a[k]);
    P.rate = f (rate); P.oscLevel = f (oscLevel); P.noiseLevel = f (noiseLevel);
    P.cut = f (cut); P.res = f (res); P.mod1 = f (mod1); P.mod2From = i (mod2From); P.mod2 = f (mod2);
    P.cvFrom = i (cvFrom); P.cv = f (cv); P.filterIn = i (filterIn); P.sideGain = f (sideGain);
    P.lfoRate = f (lfoRate); P.lfoShape = i (lfoShape); P.listen = i (listen); P.volume = f (volume);
    P.sounds = i (sounds); P.fade = f (fade); P.keys = f (keys) > 0.5f; P.glide = f (glide);
    P.restart = f (restart) > 0.5f; P.quality = i (quality);
    return P;
}

void GroanAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    const auto P = groan::presets::get (index);
    namespace id = GgParams;
    auto set = [this] (const char* name, float value)
    {
        if (auto* p = apvts.getParameter (name))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    // Everything that makes the sound; Quality, Sounds and Restart on Play stay as the player has them.
    set (id::equation, (float) P.equation);
    set (id::a0, (float) P.a[0]);          set (id::a1, (float) P.a[1]);         set (id::a2, (float) P.a[2]);
    set (id::rate, P.rate);                set (id::oscLevel, P.oscLevel);       set (id::noiseLevel, P.noiseLevel);
    set (id::cut, P.cut);                  set (id::res, P.res);                 set (id::mod1, P.mod1);
    set (id::mod2From, (float) P.mod2From);                                      set (id::mod2, P.mod2);
    set (id::cvFrom, (float) P.cvFrom);    set (id::cv, P.cv);
    set (id::filterIn, (float) P.filterIn);                                      set (id::sideGain, P.sideGain);
    set (id::lfoRate, P.lfoRate);          set (id::lfoShape, (float) P.lfoShape);
    set (id::listen, (float) P.listen);    set (id::volume, P.volume);
    set (id::fade, P.fade);                set (id::keys, P.keys ? 1.0f : 0.0f); set (id::glide, P.glide);
    programIndex = index;
}

void GroanAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latencySamples());
    sidechainCopy.setSize (1, juce::jmax (samplesPerBlock, 8192), false, false, true);
}

bool GroanAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.inputBuses.isEmpty())
        return true;
    const auto in = layouts.getChannelSet (true, 0);
    return in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void GroanAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                          engine.noteOn (m.getNoteNumber());
    else if (m.isNoteOff())                    engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())                 engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
    else if (m.isControllerOfType (1))         engine.modWheel ((float) m.getControllerValue() / 127.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void GroanAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.setParams (readParams());
    bool playing = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            playing = position->getIsPlaying();
    engine.setTransport (playing, isNonRealtime());

    auto out = getBusBuffer (buffer, false, 0);
    const int numCh = out.getNumChannels();
    const int n = buffer.getNumSamples();
    if (numCh == 0 || n == 0)
    {
        for (const auto meta : midi) handleMidi (meta.getMessage());
        midi.clear();
        return;
    }

    // The side chain shares memory with the output, so it is mixed to mono and put aside first.
    const float* side = nullptr;
    if (getBusCount (true) > 0 && getBus (true, 0)->isEnabled())
    {
        auto in = getBusBuffer (buffer, true, 0);
        const int inCh = in.getNumChannels();
        if (inCh > 0)
        {
            if (sidechainCopy.getNumSamples() < n) sidechainCopy.setSize (1, n, false, false, true);
            float* d = sidechainCopy.getWritePointer (0);
            juce::FloatVectorOperations::copy (d, in.getReadPointer (0), n);
            if (inCh > 1)
            {
                juce::FloatVectorOperations::add (d, in.getReadPointer (1), n);
                juce::FloatVectorOperations::multiply (d, 0.5f, n);
            }
            side = d;
        }
    }

    float* chans[2] = { out.getWritePointer (0), out.getWritePointer (numCh > 1 ? 1 : 0) };
    const int useCh = numCh > 1 ? 2 : 1;

    // Render up to each MIDI event, then apply it, so notes start exactly where they are in the bar.
    auto render = [&] (int from, int to)
    {
        float* seg[2] = { chans[0] + from, chans[1] + from };
        engine.process (seg, useCh, to - from, side != nullptr ? side + from : nullptr);
    };
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos) { render (pos, at); pos = at; }
        handleMidi (meta.getMessage());
    }
    if (pos < n) render (pos, n);
    for (int c = 2; c < numCh; ++c)
        out.clear (c, 0, n);
    midi.clear();
}

juce::AudioProcessorEditor* GroanAudioProcessor::createEditor()
{
    return new GroanAudioProcessorEditor (*this);
}

void GroanAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("preset", programIndex.load(), nullptr);       // which Preset menu entry was chosen last
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void GroanAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            programIndex = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("preset", 0));
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GroanAudioProcessor();
}
