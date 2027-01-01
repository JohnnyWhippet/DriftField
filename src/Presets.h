#pragma once
#include <juce_core/juce_core.h>
#include <vector>

// Factory sounds, written as changes from the default patch, and the folder for the user's own.
namespace df::presets
{
inline juce::File& root()    // under %TMP%, like the wavetable library; change it here
{
    static juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("DriftfieldPresets");
    return folder;
}
constexpr const char* extension = ".dfpreset";

inline juce::Array<juce::File> userPresets()
{
    auto found = root().findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension);
    found.sort();
    return found;
}

struct Setting { const char* id; float value; };
struct Factory { const char* name; std::vector<Setting> settings; };

// Layers: no prefix = Pad, l2_ Drone, l3_ Atmos, l4_ Sample, l5_ Grain. Matrix ids are mx_source_destination.
// Waves: 0 Velvet Saw, 1 Hollow, 2 Organ Mist, 3 Vowel, 4 Glass, 5 Reed, 6 Chime, 7 Choir.
// Only built-in material is used, so these work on any machine. Names are stored in projects.
inline const std::vector<Factory>& factory()
{
    static const std::vector<Factory> list {
        { "Init", {} },
        { "Slow Tide", {
            { "harmonic", 0.3f }, { "cutoff", 2400 }, { "ampA", 3.5f }, { "ampR", 8 },
            { "l2_on", 1 }, { "l2_level", -10 } } },
        { "Glass Cathedral", {
            { "wave", 4 }, { "harmonic", 0.55f }, { "detune", 6 }, { "cutoff", 7000 }, { "ampA", 2.5f }, { "ampR", 12 },
            { "l3_on", 1 }, { "l3_wave", 6 }, { "l3_level", -12 }, { "l3_ampR", 14 } } },
        { "Deep Harbour", {
            { "on", 0 },
            { "l2_on", 1 }, { "l2_level", -2 }, { "l2_wave", 1 }, { "l2_cutoff", 600 },
            { "l4_on", 1 }, { "l4_level", -10 }, { "l4_generator", 3 }, { "l4_cutoff", 900 } } },
        { "Distant Choir", {
            { "wave", 7 }, { "harmonic", 0.4f }, { "detune", 14 }, { "cutoff", 3800 }, { "ampA", 4 }, { "ampR", 10 },
            { "l5_on", 1 }, { "l5_level", -8 }, { "l5_size", 0.35f }, { "l5_density", 22 }, { "l5_spray", 0.25f },
            { "l5_cutoff", 5000 }, { "l5_ampR", 10 } } },
        { "Paper Lanterns", {
            { "wave", 6 }, { "harmonic", 0.3f }, { "detune", 4 }, { "cutoff", 5500 },
            { "ampA", 0.02f }, { "ampD", 2.5f }, { "ampS", 0.15f }, { "ampR", 6 },
            { "l3_on", 1 }, { "l3_level", -16 } } },
        { "Low Organ", {
            { "wave", 2 }, { "harmonic", 0.45f }, { "detune", 5 }, { "octave", 1 }, { "cutoff", 1800 }, { "ampA", 1.2f }, { "ampR", 6 },
            { "l2_on", 1 }, { "l2_level", -8 }, { "l2_octave", 0 } } },
        { "Breathing Reeds", {
            { "wave", 5 }, { "harmonic", 0.35f }, { "cutoff", 2000 }, { "reso", 0.3f }, { "lfo1Rate", 0.16f },
            { "mx_2_2", 18 }, { "mx_2_3", 10 }, { "ampA", 2 }, { "ampR", 5 },
            { "l4_on", 1 }, { "l4_level", -18 }, { "l4_filterType", 2 }, { "l4_cutoff", 1600 } } },
        { "Rain on Glass", {
            { "on", 0 },
            { "l3_on", 1 }, { "l3_level", -6 }, { "l3_harmonic", 0.7f },
            { "l4_on", 1 }, { "l4_level", -14 }, { "l4_generator", 1 }, { "l4_filterType", 1 }, { "l4_cutoff", 3500 },
            { "l5_on", 1 }, { "l5_level", -8 }, { "l5_size", 0.04f }, { "l5_density", 9 }, { "l5_jitter", 1 },
            { "l5_spray", 0.5f }, { "l5_scatter", 0.8f }, { "l5_scale", 3 }, { "l5_octave", 3 }, { "l5_spread", 1 } } },
        { "Frozen Lake", {
            { "on", 0 },
            { "l5_on", 1 }, { "l5_freeze", 1 }, { "l5_harmonic", 0.35f }, { "l5_size", 0.6f }, { "l5_density", 30 },
            { "l5_scatter", 0.25f }, { "l5_scale", 2 }, { "l5_spread", 1 }, { "l5_ampA", 3 }, { "l5_ampR", 12 },
            { "l2_on", 1 }, { "l2_level", -12 }, { "l2_wave", 4 } } },
        { "Pulse Garden", {
            { "wave", 1 }, { "harmonic", 0.4f }, { "cutoff", 2800 }, { "ampA", 1 }, { "ampR", 6 },
            { "lfo1Sync", 6 }, { "lfo1Shape", 1 }, { "mx_2_2", 22 },
            { "l5_on", 1 }, { "l5_level", -10 }, { "l5_grainSync", 10 }, { "l5_size", 0.12f }, { "l5_scatter", 0.6f }, { "l5_scale", 1 } } },
        { "Northern Drone", {
            { "on", 0 },
            { "l2_on", 1 }, { "l2_wave", 0 }, { "l2_harmonic", 0.2f }, { "l2_detune", 12 }, { "l2_cutoff", 750 }, { "l2_reso", 0.35f },
            { "l3_on", 1 }, { "l3_level", -14 }, { "l3_wave", 3 } } },
        { "Five Weathers", {
            { "level", -6 }, { "l2_on", 1 }, { "l2_level", -12 }, { "l3_on", 1 }, { "l3_level", -16 },
            { "l4_on", 1 }, { "l4_level", -20 }, { "l5_on", 1 }, { "l5_level", -12 } } },
    };
    return list;
}
}
