// Offline checks and panel screenshots. Opens no audio or MIDI device.
#include "Editor.h"
#include "Library.h"
#include "Presets.h"
#include "Presets.h"
#include <chrono>
#include <cstdio>

using namespace df;

namespace
{
int failures = 0;
void check (bool ok, const char* what) { failures += ok ? 0 : 1; std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); }

void set (DriftfieldProcessor& p, const juce::String& id, float value)
{
    auto* param = p.state.getParameter (id);
    jassert (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

// run for a while, returning the loudest sample; MIDI goes in with the first block
float run (DriftfieldProcessor& p, double seconds, juce::MidiBuffer midi = {})
{
    juce::AudioBuffer<float> block (2, 512);
    float peak = 0;
    for (int done = 0; done < (int) (seconds * 48000); done += 512)
    {
        p.processBlock (block, midi);
        midi.clear();
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
                if (! std::isfinite (block.getSample (c, i))) return 1000.0f;
        peak = std::max (peak, block.getMagnitude (0, 512));
    }
    return peak;
}

juce::MidiBuffer notes (std::initializer_list<int> list, int channel = 1, bool on = true)
{
    juce::MidiBuffer m;
    for (int n : list)
        m.addEvent (on ? juce::MidiMessage::noteOn (channel, n, 0.8f) : juce::MidiMessage::noteOff (channel, n), 0);
    return m;
}

std::unique_ptr<DriftfieldProcessor> fresh()
{
    auto p = std::make_unique<DriftfieldProcessor>();
    p->setPlayConfigDetails (0, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    return p;
}

// only the given layer switched on
std::unique_ptr<DriftfieldProcessor> solo (int layer)
{
    auto p = fresh();
    for (int i = 0; i < kLayers; ++i) set (*p, prefix (i) + "on", i == layer ? 1.0f : 0.0f);
    set (*p, prefix (layer) + "ampA", 0.05f);
    set (*p, prefix (layer) + "ampR", 0.2f);
    p->prepareToPlay (48000, 512);
    return p;
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "out"));
    out.createDirectory();
    library::root() = out.getChildFile ("library");    // never touch the real one
    library::root().deleteRecursively();
    presets::root() = out.getChildFile ("presets");
    presets::root().deleteRecursively();

    // a short stereo recording for the sample layer
    const auto recording = out.getChildFile ("test_recording.wav");
    {
        juce::AudioBuffer<float> audio (2, 44100 * 2);
        juce::Random random (1);
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const float swell = 0.3f + 0.25f * std::sin (i * 0.0003f);
            audio.setSample (0, i, swell * std::sin (i * 0.031f) + 0.05f * random.nextFloat());
            audio.setSample (1, i, swell * std::sin (i * 0.047f) + 0.05f * random.nextFloat());
        }
        recording.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (recording), 44100, 2, 16, {}, 0));
        w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }

    for (int layer = 0; layer < kLayers; ++layer)
    {
        auto p = solo (layer);
        const float held = run (*p, 1.0, notes ({ 48, 60, 67 }));
        run (*p, 2.0, notes ({ 48, 60, 67 }, 1, false));
        const float after = run (*p, 0.5);
        std::printf ("%s: peak %.3f, after release %.5f\n", layerNames[layer].toRawUTF8(), held, after);
        check (held > 0.02f && held <= 1.0f && after < 0.001f, "layer sounds and then releases");
    }

    for (int generator = 0; generator < 4; ++generator)
    {
        auto p = solo (kSampleLayer);
        if (generator == 0) check (p->loadSample (kSampleLayer, recording), "recording loads");
        else set (*p, "l4_generator", (float) generator);
        const float peak = run (*p, 6.0, notes ({ 60 }));   // longer than the recording, so it loops
        std::printf ("source %s: peak %.3f\n", generatorNames[generator].toRawUTF8(), peak);
        check (peak > 0.02f && peak <= 1.0f, "source plays");
    }

    {
        auto p = fresh();
        set (*p, "low", 60); set (*p, "high", 72);
        check (run (*p, 1.0, notes ({ 48, 84 })) == 0.0f, "keys outside the range are ignored");
        check (run (*p, 3.0, notes ({ 64 })) > 0.02f, "keys inside the range play");
    }
    {
        auto p = solo (1);
        set (*p, "l2_channel", 3);
        p->prepareToPlay (48000, 512);
        check (run (*p, 0.5, notes ({ 60 }, 1)) == 0.0f, "other MIDI channels are ignored");
        check (run (*p, 1.0, notes ({ 60 }, 3)) > 0.02f, "its own MIDI channel plays");
    }
    {
        auto p = solo (2);
        set (*p, "l3_hold", 1);
        run (*p, 0.2, notes ({ 60 }));
        run (*p, 0.5, notes ({ 60 }, 1, false));
        check (run (*p, 1.0) > 0.02f && p->layer (2).sounding.load(), "Note Hold keeps the note");
        set (*p, "l3_hold", 0);
        run (*p, 2.0);
        check (run (*p, 0.5) < 0.001f && ! p->layer (2).sounding.load(), "and lets it go");
    }
    {
        auto p = solo (0);
        run (*p, 0.5, notes ({ 60 }));
        set (*p, "on", 0);
        run (*p, 0.5);
        check (run (*p, 0.5) == 0.0f, "switching a layer off silences it");
    }
    {
        auto p = fresh();
        p->loadSample (kSampleLayer, recording);
        p->loadSample (kGrainLayer, recording);
        set (*p, "harmonic", 0.7f); set (*p, "l2_level", -12.0f);
        juce::MemoryBlock saved; p->getStateInformation (saved);
        auto q = fresh();
        q->setStateInformation (saved.getData(), (int) saved.getSize());
        check (std::abs (q->state.getRawParameterValue ("harmonic")->load() - 0.7f) < 0.001f
               && std::abs (q->state.getRawParameterValue ("l2_level")->load() + 12.0f) < 0.01f, "settings restore");
        check (q->layer (kSampleLayer).sample.get() != nullptr, "recording reloads with the project");
        check (q->layer (kGrainLayer).sample.describe() == recording.getFileName(), "grain recording reloads too");
    }
    {
        auto p = fresh();
        for (int i = 0; i < kLayers; ++i) set (*p, prefix (i) + "on", 1);
        p->loadSample (kSampleLayer, recording);
        p->loadSample (kGrainLayer, recording);
        p->prepareToPlay (48000, 512);
        const auto t0 = std::chrono::steady_clock::now();
        const float peak = run (*p, 10.0, notes ({ 36, 43, 48, 55, 60, 64, 67, 71, 74, 79 }));
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("all layers, 10 notes: peak %.3f, %.2fs to render 10s\n", peak, secs);
        check (peak <= 1.0f && secs < 5.0, "everything at once runs at better than twice real time");

        run (*p, 1.0);    // notes still down, so the grain display has something to show
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        for (int i : { 0, kSampleLayer, kGrainLayer })
        {
            dynamic_cast<DriftfieldEditor&> (*ed).showLayer (i);
            juce::MessageManager::getInstance();
            auto png = out.getChildFile ("panel_" + layerNames[i] + ".png"); png.deleteFile();
            juce::FileOutputStream stream (png);
            juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), stream);
        }
    }

    {
        auto p = solo (kGrainLayer);
        check (p->layer (kGrainLayer).sample.get() != nullptr, "grain layer has built-in material");
        for (auto* id : { "l5_scatter", "l5_reverse", "l5_spray", "l5_jitter", "l5_spread" }) set (*p, id, 1.0f);
        set (*p, "l5_density", 100); set (*p, "l5_size", 1.0f); set (*p, "l5_scan", -2); set (*p, "l5_octave", 4);
        for (int scale = 0; scale < 5; ++scale)
        {
            set (*p, "l5_scale", (float) scale);
            const float peak = run (*p, 1.0, notes ({ 36, 43, 48, 55, 60, 64, 67, 72, 79, 96 }));
            check (peak > 0.02f && peak <= 1.0f, "grain extremes stay finite and audible");
        }
        const auto t0 = std::chrono::steady_clock::now();
        run (*p, 10.0);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("thickest cloud, 10 notes: %.2fs to render 10s\n", secs);
        set (*p, "l5_freeze", 1);
        check (run (*p, 1.0) > 0.02f, "freeze keeps sounding");
        run (*p, 3.0, notes ({ 36, 43, 48, 55, 60, 64, 67, 72, 79, 96 }, 1, false));
        check (run (*p, 0.5) < 0.001f, "and releases");
    }

    {
        check (syncNames.size() == (int) std::size (syncBeats) && grainSyncNames.size() == syncNames.size()
               && syncNames[7] == "1/16" && syncBeats[7] == 0.25 && syncNames[15] == "1/16 T"
               && syncNames[16] == "1/32" && syncBeats[16] == 0.125, "sync lists match, old entries unmoved");

        auto p = fresh();
        set (*p, "lfo1Sync", 7); set (*p, "l5_grainSync", 15);
        juce::MemoryBlock saved; p->getStateInformation (saved);
        auto q = fresh();
        q->setStateInformation (saved.getData(), (int) saved.getSize());
        check ((int) q->state.getRawParameterValue ("lfo1Sync")->load() == 7
               && (int) q->state.getRawParameterValue ("l5_grainSync")->load() == 15, "sync choices restore");

        auto g = solo (kGrainLayer);
        bool allPlay = true;
        for (int sync = 1; sync < grainSyncNames.size(); ++sync)
        {
            set (*g, "l5_grainSync", (float) sync); set (*g, "l5_lfo1Sync", (float) sync);
            const float peak = run (*g, 9.0, notes ({ 60 }));    // 4 bars is a grain every 8 s here
            std::printf ("sync %s: peak %.3f\n", grainSyncNames[sync].toRawUTF8(), peak);
            allPlay = allPlay && peak > 0.0f && peak <= 1.0f;
        }
        check (allPlay, "every synced grain rate plays");
    }

    {
        // swapping to a much shorter recording while grains are still playing the long one
        const auto tiny = out.getChildFile ("tiny.wav");
        {
            juce::AudioBuffer<float> audio (1, 100);
            audio.clear();
            tiny.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (tiny), 44100, 1, 16, {}, 0));
            w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }
        auto p = solo (kGrainLayer);
        set (*p, "l5_size", 1.0f); set (*p, "l5_harmonic", 0.9f);
        run (*p, 2.0, notes ({ 48, 60, 67 }));
        check (p->loadSample (kGrainLayer, tiny), "short recording loads");
        const float peak = run (*p, 0.2);    // the new file is silent, so only the filter tail should be left
        const float later = run (*p, 1.0);
        std::printf ("after swapping in a short silent file: peak %.3f, then %.5f\n", peak, later);
        check (peak < 0.5f && later < 0.001f, "grains stay inside a shorter recording");
    }

    {
        // a damaged recording must not take the other layers down with it
        const auto broken = out.getChildFile ("broken.wav");
        {
            juce::AudioBuffer<float> audio (1, 4800);
            for (int i = 0; i < audio.getNumSamples(); ++i) audio.setSample (0, i, std::numeric_limits<float>::quiet_NaN());
            broken.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (broken), 48000, 1, 32, {}, 0));
            w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }
        auto p = fresh();
        set (*p, "l5_on", 1); set (*p, "l5_hold", 1);
        p->loadSample (kGrainLayer, broken);
        p->prepareToPlay (48000, 512);
        const float peak = run (*p, 4.0, notes ({ 60 }));
        check (peak > 0.02f && peak <= 1.0f, "a bad recording leaves the other layers playing");
    }

    {
        // wavetables from files: a sine frame then a saw frame
        const auto table = out.getChildFile ("test_table.wav");
        {
            juce::AudioBuffer<float> audio (1, kSize * 2);
            for (int i = 0; i < kSize; ++i)
            {
                audio.setSample (0, i, (float) std::sin (kTwoPi * i / kSize));
                audio.setSample (0, kSize + i, 2.0f * (float) i / kSize - 1.0f);
            }
            table.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (table), 44100, 1, 32, {}, 0));
            w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }
        auto p = solo (0);
        check (p->loadWavetable (0, table) && p->layer (0).wave.get()->frames == 2, "wavetable loads");
        const auto wave = p->layer (0).wave.get();
        float worst = 0;
        for (int i = 0; i < 64; ++i)    // the sine frame comes back as a sine, at any pitch
        {
            const double ph = i / 64.0;
            const float a = wave->read (0.0f, ph, 0.001), b = wave->read (0.0f, ph, 0.2);
            worst = std::max (worst, std::abs (a - b));
        }
        check (worst < 0.01f, "band-limiting leaves a sine alone");
        const float peak = run (*p, 1.0, notes ({ 36, 60, 96 }));
        check (peak > 0.02f && peak <= 1.0f, "loaded wavetable plays");
        check (! p->loadWavetable (0, recording) && p->layer (0).wave.get() == wave, "a file that isn't a wavetable is refused");

        juce::MemoryBlock saved; p->getStateInformation (saved);
        auto q = fresh();
        q->setStateInformation (saved.getData(), (int) saved.getSize());
        check (q->layer (0).wave.get() != nullptr && q->layer (1).wave.get() == nullptr, "wavetable reloads with the project");
        q->useBuiltInWave (0);
        check (q->layer (0).wave.get() == nullptr, "and can be put back to built-in");

        // the library
        const auto source = out.getChildFile ("Source");
        source.deleteRecursively(); source.createDirectory();
        table.copyFileTo (source.getChildFile ("one.wav"));
        recording.copyFileTo (source.getChildFile ("not_a_table.wav"));
        source.getChildFile ("empty.wav").create();
        source.getChildFile ("junk.wav").replaceWithText ("not audio at all");

        auto made = library::import ({ source });
        check (made.files.size() == 1 && made.refused.size() == 3 && library::tables().size() == 1, "folder import takes tables and skips the rest");
        check (library::import ({ source.getChildFile ("one.wav") }).files.size() == 1 && library::tables().size() == 2, "a single file imports");
        library::import ({ source.getChildFile ("one.wav") });
        check (library::tables().size() == 2, "importing it again adds no duplicate");
        check (library::import ({ source.getChildFile ("gone.wav") }).refused.size() == 1, "a file that has vanished is reported");
        check (! library::remove (source.getChildFile ("one.wav")) && source.getChildFile ("one.wav").existsAsFile(), "nothing outside the library is deleted");

        const auto copy = made.files[0];
        auto a = solo (0);
        a->loadWavetable (0, copy);
        juce::MemoryBlock kept; a->getStateInformation (kept);
        check (a->deleteFromLibrary (copy) && ! copy.existsAsFile(), "a table can be deleted");
        check (a->layer (0).wave.get() == nullptr && a->layer (0).wave.describe().startsWith ("Missing"), "the layer using it says it is missing");
        check (run (*a, 1.0, notes ({ 60 })) > 0.02f, "and plays the built-in wave");

        // a project whose files have all gone
        auto b = fresh();
        const auto lost = out.getChildFile ("lost.wav");
        recording.copyFileTo (lost);
        b->loadSample (kSampleLayer, lost); b->loadSample (kGrainLayer, lost);
        table.copyFileTo (source.getChildFile ("temp.wav"));
        b->loadWavetable (0, source.getChildFile ("temp.wav"));
        for (int i = 0; i < kLayers; ++i) set (*b, prefix (i) + "on", 1);
        juce::MemoryBlock orphaned; b->getStateInformation (orphaned);
        lost.deleteFile(); source.getChildFile ("temp.wav").deleteFile();
        auto c = fresh();
        c->setStateInformation (orphaned.getData(), (int) orphaned.getSize());
        c->prepareToPlay (48000, 512);
        const float heard = run (*c, 2.0, notes ({ 48, 60 }));
        check (heard > 0.02f && heard <= 1.0f, "a project with every file missing still plays");
        check (c->layer (0).wave.describe().startsWith ("Missing") && c->layer (kSampleLayer).sample.describe().startsWith ("Missing")
               && c->layer (kGrainLayer).sample.describe().startsWith ("Missing"), "and names what is missing");
        juce::MemoryBlock again; c->getStateInformation (again);
        check (again == orphaned, "and keeps the paths for when the files come back");
        std::unique_ptr<juce::AudioProcessorEditor> broken_ (c->createEditor());
        check (broken_ != nullptr, "and its window opens");
        {
            auto png = out.getChildFile ("panel_missing.png"); png.deleteFile();
            juce::FileOutputStream stream (png);
            juce::PNGImageFormat().writeImageToStream (broken_->createComponentSnapshot (broken_->getLocalBounds()), stream);
        }

        // a library folder that cannot be made
        const auto keep = library::root();
        library::root() = table.getChildFile ("impossible");
        const auto refused = library::import ({ table });
        check (refused.files.isEmpty() && refused.refused.size() == 1 && library::tables().isEmpty(), "an unusable library folder is reported");
        library::root() = keep;

        // every file in a folder of real tables, if one was given
        if (argc > 2)
        {
            int total = 0, bad = 0;
            for (const auto& f : juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])
                                     .findChildFiles (juce::File::findFiles, true, "*.wav"))
            {
                ++total;
                if (! p->loadWavetable (0, f)) { ++bad; std::printf ("refused %s\n", f.getFileName().toRawUTF8()); }
            }
            std::printf ("%d tables, %d refused\n", total, bad);
            check (total > 0 && bad == 0, "every table in the folder loads");

            library::root().deleteRecursively();
            const auto t0 = std::chrono::steady_clock::now();
            const auto all = library::import ({ juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]) });
            std::printf ("imported %d, skipped %d, in %.1fs\n", all.files.size(), all.refused.size(),
                         std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
            check (all.files.size() == total && library::tables().size() == total, "the whole folder imports");
            p->loadWavetable (0, library::tables()[library::tables().size() - 1]);

            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
            auto png = out.getChildFile ("panel_wavetable.png"); png.deleteFile();
            juce::FileOutputStream stream (png);
            juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), stream);
        }
    }

    {
        // playing a note again while it is still fading must not click
        auto p = solo (0);
        set (*p, "cutoff", 18000); set (*p, "harmonic", 0.4f); set (*p, "ampR", 5.0f);
        p->prepareToPlay (48000, 512);
        std::vector<float> out_;
        juce::AudioBuffer<float> block (2, 512);
        for (int b = 0; b < 400; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0 || b == 300) midi = notes ({ 48 });
            if (b == 200) midi = notes ({ 48 }, 1, false);
            p->processBlock (block, midi);
            out_.insert (out_.end(), block.getReadPointer (0), block.getReadPointer (0) + 512);
        }
        auto sharpest = [&out_] (int from, int to)
        {
            float worst = 0;
            for (int i = from * 512; i < to * 512; ++i)
                worst = std::max (worst, std::abs (out_[(size_t) i + 1] - 2.0f * out_[(size_t) i] + out_[(size_t) i - 1]));
            return worst;
        };
        const float ratio = sharpest (300, 302) / sharpest (100, 200);
        std::printf ("replaying a fading note: %.2fx the held note's sharpest point\n", ratio);
        check (ratio < 1.5f, "replaying a fading note does not click");
    }

    {
        // factory presets: every setting names a real parameter and is in range, and every one can be heard
        auto p = fresh();
        bool valid = true;
        for (const auto& preset : presets::factory())
            for (const auto& s : preset.settings)
            {
                auto* param = p->state.getParameter (s.id);
                if (param == nullptr || std::abs (param->convertFrom0to1 (param->convertTo0to1 (s.value)) - s.value) > 0.001f + 1.0e-5f * std::abs (s.value))
                {
                    valid = false;
                    std::printf ("bad setting in %s: %s\n", preset.name, s.id);
                }
            }
        check (valid, "factory settings are all real and in range");

        set (*p, "volume", -12.0f);
        for (int i = 0; i < (int) presets::factory().size(); ++i)
        {
            p->loadFactoryPreset (i);
            p->prepareToPlay (48000, 512);
            const float peak = run (*p, 8.0, notes ({ 48, 55, 64 }));
            std::printf ("preset %-16s peak %.3f\n", presets::factory()[(size_t) i].name, peak);
            check (peak > 0.02f && peak < 0.95f, "preset plays at a sensible level");
        }
        check (std::abs (p->state.getRawParameterValue ("volume")->load() + 12.0f) < 0.01f, "presets leave the master volume alone");

        // the user's own
        const auto file = presets::root().getChildFile (juce::String ("Mine") + presets::extension);
        p->loadFactoryPreset (2);
        set (*p, "harmonic", 0.77f);
        check (p->savePreset (file) && presets::userPresets().size() == 1 && p->presetName() == "Mine", "a preset saves");
        p->loadFactoryPreset (0);
        check (p->presetName() == "Init" && p->presetFile() == juce::File() && std::abs (p->state.getRawParameterValue ("harmonic")->load() - 0.35f) < 0.001f, "Init resets");
        check (p->loadPreset (file) && std::abs (p->state.getRawParameterValue ("harmonic")->load() - 0.77f) < 0.001f, "and loads again");

        juce::MemoryBlock saved; p->getStateInformation (saved);
        auto q = fresh();
        q->setStateInformation (saved.getData(), (int) saved.getSize());
        check (q->presetName() == "Mine" && q->presetFile() == file, "the project remembers the preset");

        const auto junk = presets::root().getChildFile (juce::String ("Junk") + presets::extension);
        junk.replaceWithText ("not a preset");
        check (! p->loadPreset (junk) && ! p->loadPreset (presets::root().getChildFile ("gone.dfpreset")) && p->presetName() == "Mine",
               "a damaged or missing preset changes nothing");
        junk.deleteFile();

        // one that points at files which have gone
        const auto lost = out.getChildFile ("lost2.wav");
        recording.copyFileTo (lost);
        p->loadSample (kSampleLayer, lost);
        p->savePreset (file);
        lost.deleteFile();
        p->loadFactoryPreset (0);
        check (p->loadPreset (file) && p->layer (kSampleLayer).sample.describe().startsWith ("Missing"), "a preset with a missing recording still loads");
        p->loadFactoryPreset (1);
        check (p->layer (kSampleLayer).sample.get() == nullptr && p->layer (kSampleLayer).sample.describe() == "No file loaded", "and the next preset clears it");

        p->loadPreset (file);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto png = out.getChildFile ("panel_presets.png"); png.deleteFile();
        juce::FileOutputStream stream (png);
        juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), stream);
    }

    {
        juce::Slider slider; slider.setRange (-2, 2); slider.setValue (1.5);
        NameLabel label; label.control (slider); label.setText ("Scan", juce::dontSendNotification);
        label.setBounds (0, 0, 60, 18); label.addToDesktop (0); label.setVisible (true);
        auto type = [&label] (const char* what)
        {
            label.showEditor();
            if (auto* editor = label.getCurrentTextEditor()) editor->setText (what, false);
            label.hideEditor (false);
        };
        type ("-0.25"); check (slider.getValue() == -0.25 && label.getText() == "Scan", "typed value is applied");
        type ("99");    check (slider.getValue() == 2.0, "out of range is clamped");
        type ("-");     check (slider.getValue() == 2.0 && label.getText() == "Scan", "a non-number is ignored");
    }

    std::printf ("%d failure(s)\n", failures);
    return failures;
}
