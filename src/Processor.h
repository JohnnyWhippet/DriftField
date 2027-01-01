#pragma once
#include "Layer.h"

class DriftfieldProcessor : public juce::AudioProcessor
{
public:
    DriftfieldProcessor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Driftfield"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 55.0; }   // longest amp release
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // message thread; the path is saved with the project, the audio itself is not
    bool loadSample (int layer, const juce::File&);    // the sample or grain layer
    void useBuiltInGrain();
    bool loadWavetable (int layer, const juce::File&);    // the synth layers
    void useBuiltInWave (int layer);
    bool deleteFromLibrary (const juce::File&);    // a table or a group; layers using it report it missing
    df::Layer& layer (int i) { return layers[(size_t) i]; }

    // presets; message thread. The master volume is left as it is.
    void loadFactoryPreset (int index);
    bool loadPreset (const juce::File&);    // false, changing nothing, if it can't be read
    bool savePreset (const juce::File&);
    juce::String presetName() const { return state.state.getProperty ("preset", "Init").toString(); }
    juce::File presetFile() const;          // empty for a factory preset

    juce::AudioProcessorValueTreeState state;
    juce::MidiKeyboardState keyboard;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void render (juce::AudioBuffer<float>&, int start, int num);
    void restore (const juce::ValueTree&);
    void loadFiles();    // bring the recordings and wavetables in line with the saved paths

    std::array<df::Layer, df::kLayers> layers;
    std::atomic<float>* volume = nullptr;
    double bpm = 120;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DriftfieldProcessor)
};
