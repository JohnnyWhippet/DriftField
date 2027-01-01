#include "Processor.h"
#include "Library.h"
#include "Presets.h"
using namespace df;
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;

namespace
{
// starting patch for each layer
struct Patch
{
    bool on; float level; int wave; float harmonic, detune; int octave; float cutoff;
    float attack, release, rate1, rate2; int shape1;
};
const Patch patches[kLayers] = {
    { true,   0.0f, 0, 0.35f,  9.0f, 2,  3200.0f, 1.8f,  5.0f, 0.08f, 0.21f, 0 },   // pad
    { false, -6.0f, 2, 0.25f,  6.0f, 1,   900.0f, 6.0f, 12.0f, 0.03f, 0.05f, 0 },   // drone
    { false, -9.0f, 4, 0.50f, 18.0f, 3,  6000.0f, 4.0f,  9.0f, 0.06f, 0.13f, 4 },   // atmos
    { false,  0.0f, 0, 0.00f,  0.0f, 2, 12000.0f, 3.0f,  6.0f, 0.05f, 0.17f, 0 },   // sample
    { false,  0.0f, 0, 0.20f,  0.0f, 2,  9000.0f, 2.0f,  6.0f, 0.04f, 0.11f, 0 },   // grain
};

float defaultAmount (int layer, int s, int d)
{
    struct Cell { int layer, s, d; float amount; };
    static constexpr Cell cells[] = {
        { 0, 2, 0, 30 }, { 0, 3, 0, 15 }, { 0, 1, 2, 20 }, { 0, 5, 2, 30 },
        { 1, 2, 0, 40 }, { 1, 3, 2, 10 }, { 1, 5, 2, 30 },
        { 2, 2, 0, 50 }, { 2, 3, 3, 15 }, { 2, 5, 2, 30 },
        { 3, 2, 0, 30 }, { 3, 3, 2, 8 },  { 3, 5, 2, 30 },
        { 4, 2, 0, 8 },  { 4, 3, 2, 8 },  { 4, 5, 2, 30 },
    };
    for (const auto& c : cells) if (c.layer == layer && c.s == s && c.d == d) return c.amount;
    return 0;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout DriftfieldProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    juce::StringArray waves, notes, channels { "All" };
    for (int i = 0; i < kWaves; ++i) waves.add (waveName (i));
    for (int i = 0; i < 128; ++i) notes.add (juce::MidiMessage::getMidiNoteName (i, true, true, 4));
    for (int i = 1; i <= 16; ++i) channels.add (juce::String (i));

    for (int n = 0; n < kLayers; ++n)
    {
        const auto& patch = patches[n];
        const auto pre = prefix (n), who = layerNames[n] + " ";
        auto f = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float def, float skew = 1.0f)
        { l.add (std::make_unique<APF> (juce::ParameterID { pre + id, 1 }, who + name, juce::NormalisableRange<float> (lo, hi, 0.0f, skew), def)); };
        auto c = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
        { l.add (std::make_unique<APC> (juce::ParameterID { pre + id, 1 }, who + name, items, def)); };
        auto b = [&] (const juce::String& id, const juce::String& name, bool def)
        { l.add (std::make_unique<APB> (juce::ParameterID { pre + id, 1 }, who + name, def)); };

        b ("on", "On", patch.on);
        f ("level", "Level", -48, 6, patch.level, 2.0f);
        f ("pan", "Pan", -1, 1, 0);
        c ("low", "Lowest Key", notes, 0);
        c ("high", "Highest Key", notes, 127);
        c ("channel", "MIDI Channel", channels, 0);
        b ("hold", "Note Hold", false);

        f ("harmonic", isSample (n) ? "Start" : isGrain (n) ? "Position" : "Harmonic", 0, 1, patch.harmonic);
        c ("octave", "Octave", { "-2", "-1", "0", "+1", "+2" }, patch.octave);
        if (isGrain (n))
        {
            b ("track", "Follow Keys", true);
            f ("scan", "Scan Speed", -2, 2, 0.1f);
            b ("freeze", "Freeze", false);
            f ("spray", "Spray", 0, 1, 0.1f);
            f ("size", "Grain Size", 0.01f, 1.0f, 0.18f, 0.4f);
            f ("density", "Density", 1, 100, 18, 0.4f);
            c ("grainSync", "Grain Sync", grainSyncNames, 0);
            f ("jitter", "Jitter", 0, 1, 0.5f);
            f ("scatter", "Scatter", 0, 1, 0.15f);
            c ("scale", "Scatter Scale", scaleNames, 0);
            f ("reverse", "Reverse", 0, 1, 0);
            f ("shape", "Shape", 0, 1, 0.5f);
            f ("spread", "Spread", 0, 1, 0.7f);
        }
        else if (isSample (n))
        {
            c ("generator", "Source", generatorNames, 2);
            b ("track", "Follow Keys", false);
        }
        else
        {
            c ("wave", "Wave", waves, patch.wave);
            f ("detune", "Detune", 0, 50, patch.detune);
            f ("mirror", "Mirror", 0, 1, 1);
        }
        f ("cutoff", "Cutoff", 40, 18000, patch.cutoff, 0.3f);
        f ("reso", "Resonance", 0, 1, 0.15f);
        c ("filterType", "Filter Type", { "Low-pass", "High-pass", "Band-pass" }, 0);
        c ("filterSlope", "Filter Slope", { "6 dB", "12 dB", "24 dB", "48 dB" }, 1);

        const char* env[2] = { "amp", "mod" };
        const char* envName[2] = { "Amp", "Mod" };
        for (int e = 0; e < 2; ++e)
        {
            const juce::String id (env[e]), name (envName[e]);
            f (id + "A", name + " Attack", 0.005f, 20, e == 0 ? patch.attack : 4.0f, 0.35f);
            f (id + "D", name + " Decay", 0.02f, 20, 4, 0.35f);
            f (id + "S", name + " Sustain", 0, 1, e == 0 ? 0.8f : 0.5f);
            f (id + "R", name + " Release", 0.02f, 30, e == 0 ? patch.release : 5.0f, 0.35f);
        }
        for (int i = 1; i <= 2; ++i)
        {
            const juce::String id = "lfo" + juce::String (i), name = "LFO " + juce::String (i);
            f (id + "Rate", name + " Rate", 0.01f, 12, i == 1 ? patch.rate1 : patch.rate2, 0.35f);
            c (id + "Shape", name + " Shape", shapeNames, i == 1 ? patch.shape1 : 4);
            c (id + "Sync", name + " Sync", syncNames, 0);
        }

        const auto fixed = fixedNames (n);
        for (int s = 0; s < kSources; ++s)
            for (int d = 0; d < kDests; ++d)
                f (amountId (s, d), sourceNames[s] + " > " + (d < kFixed ? fixed[d] : "Assign " + juce::String (d - kFixed + 1)),
                   -100, 100, defaultAmount (n, s, d));
        for (int i = 0; i < kDests - kFixed; ++i)
        {
            const int synthDefault[] = { 0, 1, 5, 2 }, sampleDefault[] = { 0, 1, 2, 0 }, grainDefault[] = { 0, 1, 2, 3 };
            c (assignId (i), "Assign " + juce::String (i + 1), assignNames (n), isSample (n) ? sampleDefault[i] : isGrain (n) ? grainDefault[i] : synthDefault[i]);
        }
    }
    l.add (std::make_unique<APF> (juce::ParameterID { "volume", 1 }, "Master Volume", juce::NormalisableRange<float> (-36, 6), -6.0f));
    return l;
}

DriftfieldProcessor::DriftfieldProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "DRIFTFIELD", layout())
{
    volume = state.getRawParameterValue ("volume");
    for (int i = 0; i < kLayers; ++i) layers[(size_t) i].attach (state, i);
    Wavetables::get();   // build tables before audio starts
}

void DriftfieldProcessor::prepareToPlay (double sampleRate, int)
{
    for (auto& l : layers) l.prepare (sampleRate);
    keyboard.reset();
}

void DriftfieldProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
            if (auto t = pos->getBpm()) bpm = juce::jlimit (30.0, 300.0, *t);

    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    for (auto& l : layers) l.block (bpm);

    int done = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (done, buffer.getNumSamples(), meta.samplePosition);
        render (buffer, done, at - done);
        const auto message = meta.getMessage();
        for (auto& l : layers) l.handle (message);
        done = at;
    }
    render (buffer, done, buffer.getNumSamples() - done);
}

void DriftfieldProcessor::render (juce::AudioBuffer<float>& buffer, int start, int num)
{
    constexpr int kBlock = 32;
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    while (num > 0)
    {
        const int n = std::min (num, kBlock);
        for (auto& l : layers) l.render (L + start, R + start, n);

        const float gain = juce::Decibels::decibelsToGain (volume->load());
        for (int i = start; i < start + n; ++i)
        {
            L[i] = std::tanh (L[i] * gain);
            R[i] = std::tanh (R[i] * gain);
        }
        start += n; num -= n;
    }
}

bool DriftfieldProcessor::loadSample (int layer, const juce::File& file)
{
    jassert (usesFile (layer));
    state.state.setProperty (isGrain (layer) ? "grainPath" : "samplePath", file.getFullPathName(), nullptr);
    if (! layers[(size_t) layer].sample.load (file)) return false;
    if (isSample (layer))
        if (auto* source = state.getParameter (prefix (layer) + "generator"))
            source->setValueNotifyingHost (0.0f);    // switch from noise to the file
    return true;
}

bool DriftfieldProcessor::loadWavetable (int layer, const juce::File& file)
{
    jassert (! usesFile (layer));
    if (! layers[(size_t) layer].wave.load (file)) return false;
    state.state.setProperty (prefix (layer) + "wavePath", file.getFullPathName(), nullptr);
    return true;
}

void DriftfieldProcessor::useBuiltInWave (int layer)
{
    state.state.removeProperty (prefix (layer) + "wavePath", nullptr);
    layers[(size_t) layer].wave.clear();
}

bool DriftfieldProcessor::deleteFromLibrary (const juce::File& target)
{
    if (! library::remove (target)) return false;
    for (int i = 0; i < kLayers; ++i)
    {
        const auto path = state.state.getProperty (prefix (i) + "wavePath").toString();
        if (usesFile (i) || path.isEmpty()) continue;
        const juce::File used (path);
        if (used != target && ! used.isAChildOf (target)) continue;
        layers[(size_t) i].wave.clear();
        layers[(size_t) i].wave.load (used);    // fails, and leaves the "Missing" message
    }
    return true;
}

void DriftfieldProcessor::useBuiltInGrain()
{
    state.state.removeProperty ("grainPath", nullptr);
    layers[kGrainLayer].sample.useBuiltIn();
}

void DriftfieldProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void DriftfieldProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
            restore (juce::ValueTree::fromXml (*xml));
}

void DriftfieldProcessor::restore (const juce::ValueTree& tree)
{
    state.replaceState (tree);
    loadFiles();
}

void DriftfieldProcessor::loadFiles()
{
    const auto path = state.state.getProperty ("samplePath").toString();
    auto& slot = layers[kSampleLayer].sample;
    if (path.isNotEmpty()) slot.load (juce::File (path));
    else slot.clear();

    const auto grainPath = state.state.getProperty ("grainPath").toString();
    if (grainPath.isNotEmpty()) layers[kGrainLayer].sample.load (juce::File (grainPath));
    else layers[kGrainLayer].sample.useBuiltIn();

    for (int i = 0; i < kLayers; ++i)
    {
        if (usesFile (i)) continue;
        auto& wave = layers[(size_t) i].wave;
        wave.clear();
        const auto wavePath = state.state.getProperty (prefix (i) + "wavePath").toString();
        if (wavePath.isNotEmpty()) wave.load (juce::File (wavePath));    // if missing, the built-in wave plays
    }
}

void DriftfieldProcessor::loadFactoryPreset (int index)
{
    const auto& preset = presets::factory()[(size_t) index];
    for (auto* p : getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            if (param->paramID == "volume") continue;
            float value = param->getDefaultValue();
            for (const auto& s : preset.settings)
                if (param->paramID == s.id) value = param->convertTo0to1 (s.value);
            param->setValueNotifyingHost (value);
        }

    for (int i = 0; i < kLayers; ++i) state.state.removeProperty (prefix (i) + "wavePath", nullptr);
    for (auto* property : { "samplePath", "grainPath", "presetFile" }) state.state.removeProperty (property, nullptr);
    state.state.setProperty ("preset", preset.name, nullptr);
    loadFiles();
}

bool DriftfieldProcessor::loadPreset (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return false;

    const float keep = volume->load();
    auto tree = juce::ValueTree::fromXml (*xml);
    tree.setProperty ("preset", file.getFileNameWithoutExtension(), nullptr);
    tree.setProperty ("presetFile", file.getFullPathName(), nullptr);
    restore (tree);
    if (auto* param = state.getParameter ("volume")) param->setValueNotifyingHost (param->convertTo0to1 (keep));
    return true;
}

bool DriftfieldProcessor::savePreset (const juce::File& file)
{
    if (file.getParentDirectory().createDirectory().failed()) return false;
    const auto xml = state.copyState().createXml();
    if (xml == nullptr || ! xml->writeTo (file)) return false;
    state.state.setProperty ("preset", file.getFileNameWithoutExtension(), nullptr);
    state.state.setProperty ("presetFile", file.getFullPathName(), nullptr);
    return true;
}

juce::File DriftfieldProcessor::presetFile() const
{
    const auto path = state.state.getProperty ("presetFile").toString();
    return path.isEmpty() ? juce::File() : juce::File (path);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DriftfieldProcessor(); }
