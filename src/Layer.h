#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include "Dsp.h"

namespace df
{
constexpr int kLayers = 5, kSampleLayer = 3, kGrainLayer = 4;
constexpr int kSources = 8, kDests = 8, kFixed = 4, kVoices = 10;
constexpr int kGrains = 40;    // per voice

inline const juce::StringArray layerNames { "Pad", "Drone", "Atmos", "Sample", "Grain" };
inline const juce::StringArray sourceNames { "Amp Env", "Mod Env", "LFO 1", "LFO 2", "Velocity", "Pressure", "Mod Wheel", "Key Track" };
inline const juce::StringArray shapeNames { "Sine", "Triangle", "Saw", "Square", "Drift" };
// D is dotted, T is triplet. Saved projects store the position in the list, so only ever add to the end.
inline const juce::StringArray syncNames { "Free", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16",
                                           "1/2 D", "1/4 D", "1/8 D", "1/16 D", "1/2 T", "1/4 T", "1/8 T", "1/16 T",
                                           "1/32", "1/32 D", "1/32 T" };
// quarter-note beats for each entry above; 0 means not synced
inline constexpr double syncBeats[] = { 0, 16, 8, 4, 2, 1, 0.5, 0.25,
                                        3, 1.5, 0.75, 0.375, 4.0 / 3, 2.0 / 3, 1.0 / 3, 1.0 / 6,
                                        0.125, 0.1875, 1.0 / 12 };
inline const juce::StringArray generatorNames { "File", "White", "Pink", "Brown" };
inline const juce::StringArray grainSyncNames = []
{
    auto names = syncNames;    // the same note values, so both share syncBeats
    names.set (0, "Free rate");
    return names;
}();
inline const juce::StringArray scaleNames { "Any pitch", "Octaves", "Fifths", "Major", "Minor" };

// where an assignable matrix column can point
enum Target { toReso, toDetune, toRate1, toRate2, toMirror, toPan, toSize, toDensity, toSpray, toScatter, toSpread, toShape, numTargets };

inline bool isSample (int layer) { return layer == kSampleLayer; }
inline bool isGrain (int layer)  { return layer == kGrainLayer; }
inline bool usesFile (int layer) { return isSample (layer) || isGrain (layer); }

// the sample layer has no wave to move, so its first column pans instead
inline juce::StringArray fixedNames (int layer)
{
    return { isSample (layer) ? "Pan" : isGrain (layer) ? "Position" : "Harmonic", "Pitch", "Cutoff", "Level" };
}
inline juce::StringArray assignNames (int layer)
{
    if (isSample (layer)) return { "Resonance", "LFO 1 Rate", "LFO 2 Rate" };
    if (isGrain (layer))  return { "Resonance", "Size", "Density", "Spray", "Scatter", "Spread", "Shape", "Pan", "LFO 1 Rate", "LFO 2 Rate" };
    return { "Resonance", "Detune", "LFO 1 Rate", "LFO 2 Rate", "Mirror", "Pan" };
}

// layer 1 has no prefix, so projects saved before there were layers still load
inline juce::String prefix (int layer) { return layer == 0 ? juce::String() : "l" + juce::String (layer + 1) + "_"; }
inline juce::String amountId (int s, int d) { return "mx_" + juce::String (s) + "_" + juce::String (d); }
inline juce::String assignId (int slot) { return "assign" + juce::String (slot); }

// A loaded recording. Never changed once built, only swapped for another.
struct Sample
{
    juce::AudioBuffer<float> audio;
    double rate = 48000;
    std::vector<float> peaks;    // outline for the display
    void findPeaks();
};

std::shared_ptr<const Sample> builtInRecording();    // the granular layer's starting material

class SampleSlot
{
public:
    bool load (const juce::File&);    // never call from the audio thread
    void clear();
    void useBuiltIn() { publish (builtInRecording(), "Built-in choir"); }
    juce::String describe() const;
    std::shared_ptr<const Sample> get() const { const juce::SpinLock::ScopedLockType l (lock); return current; }

    juce::SpinLock lock;
    std::shared_ptr<const Sample> current;    // the audio thread reads this under a try-lock

private:
    void publish (std::shared_ptr<const Sample>, const juce::String&);
    juce::CriticalSection textLock;
    juce::String text { "No file loaded" };
};

// A wavetable loaded from a file. Never changed once built, only swapped for another.
struct UserWave
{
    int frames = 0;
    std::vector<float> data;    // the same layout as the built-in tables
    float read (float position, double phase, double inc) const { return Wavetables::readFrames (data.data(), frames, position, phase, inc); }
};

// opens a file only if it can be used as a wavetable, otherwise says why not
std::unique_ptr<juce::AudioFormatReader> openWavetable (const juce::File&, juce::String& problem);

class WaveSlot
{
public:
    bool load (const juce::File&);    // never call from the audio thread; on failure the old table stays
    void clear();                     // back to the built-in wave menu
    juce::String describe() const { const juce::ScopedLock l (textLock); return text; }
    std::shared_ptr<const UserWave> get() const { const juce::SpinLock::ScopedLockType l (lock); return current; }

    juce::SpinLock lock;
    std::shared_ptr<const UserWave> current;    // the audio thread reads this under a try-lock

private:
    void publish (std::shared_ptr<const UserWave>);
    void say (const juce::String& s) { const juce::ScopedLock l (textLock); text = s; }
    juce::CriticalSection textLock;
    juce::String text;
};

struct Voice
{
    int note = -1;
    bool keyDown = false, sustained = false;
    float velocity = 0, pressure = 0;
    uint64_t age = 0;
    Envelope amp, mod;
    Lfo lfo[2];
    Filter filter[2];
    double phase[3] {};
    float morph[2] { -1, -1 };    // synth layers: the smoothed wavetable positions; -1 = not started
    double position = 0;          // sample layer: frames into the loop; grain layer: scan offset
    float untilGrain = 0;
    bool needsStart = false;
    uint32_t seed = 1;
    float colour[2][3] {};        // pink and brown noise memory
    float level = 0, lastLfo[2] {};
    bool active() const { return amp.stage != Envelope::idle; }
};

struct Grain { double at = 0, step = 1; int age = 0, length = 0; float gainL = 0, gainR = 0, peak = 0.5f; };    // length 0 = free

class Layer
{
public:
    void attach (juce::AudioProcessorValueTreeState&, int layerIndex);
    void prepare (double sampleRate);
    void block (double hostBpm);                    // once per audio block, before any MIDI
    void handle (const juce::MidiMessage&);
    void render (float* left, float* right, int num);   // adds, num <= 32

    SampleSlot sample;                              // used by the sample and grain layers
    WaveSlot wave;                                  // used by the synth layers
    std::array<std::atomic<float>, kGrains> grainDots;    // newest voice's grains, 0..1, or -1
    std::atomic<float> shownPosition { 0.3f };
    std::atomic<bool> sounding { false };

private:
    using Param = std::atomic<float>*;
    struct Values
    {
        Param on, level, pan, low, high, channel, hold;
        Param harmonic, octave, cutoff, reso, filterType, filterSlope;
        Param env[2][4], lfoRate[2], lfoShape[2], lfoSync[2];
        Param amount[kSources][kDests], assign[kDests - kFixed];
        Param wave, detune, mirror;                 // synth layers
        Param generator, track;                     // sample layer (grain layer uses track too)
        Param scan, freeze, spray, size, density, grainSync, jitter, scatter, scale, reverse, shape, spread;
    } p {};

    void noteOn (int note, float velocity);
    void noteOff (int note);
    void releaseAll();
    void releaseSustained();
    void targetGains (float& l, float& r) const;
    void renderSynth (Voice&, const UserWave*, float* l, float* r, int n, const float* extra, const float* fixed);
    void renderSample (Voice&, const Sample*, float* l, float* r, int n, const float* fixed);
    void renderGrain (Voice&, const Sample*, float* l, float* r, int n, const float* extra, const float* fixed, bool isNewest);

    int index = 0, lastChannel = 0;
    std::array<Voice, kVoices> voices;
    std::array<std::array<Grain, kGrains>, kVoices> clouds;
    double sr = 48000, bpm = 120;
    float wheel = 0, channelPressure = 0, bend = 0, gainL = 0, gainR = 0;
    float attack[2] {}, decay[2] {}, sustain[2] {}, release[2] {};
    bool pedal = false, wasHold = false;
    uint64_t clock = 0;
};
}
