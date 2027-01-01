#include "Layer.h"

namespace df
{
bool SampleSlot::load (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 64 || reader->sampleRate <= 0)
    {
        publish (nullptr, (file.existsAsFile() ? "Can't read " : "Missing: ") + file.getFileName());
        return false;
    }

    auto s = std::make_shared<Sample>();
    const auto frames = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 300));   // 5 minutes
    s->rate = reader->sampleRate;
    s->audio.setSize (std::min (2, (int) reader->numChannels), frames);
    reader->read (&s->audio, 0, frames, 0, true, true);

    s->findPeaks();
    publish (std::move (s), file.getFileName() + (reader->lengthInSamples > frames ? "  (first 5 minutes)" : ""));
    return true;
}

void Sample::findPeaks()
{
    const int frames = audio.getNumSamples();
    peaks.resize (256);
    for (int i = 0; i < 256; ++i)
    {
        const int from = (int) ((juce::int64) frames * i / 256), to = (int) ((juce::int64) frames * (i + 1) / 256);
        peaks[(size_t) i] = audio.getMagnitude (from, std::max (1, to - from));
    }
}

void SampleSlot::clear() { publish (nullptr, "No file loaded"); }

juce::String SampleSlot::describe() const { const juce::ScopedLock l (textLock); return text; }

void SampleSlot::publish (std::shared_ptr<const Sample> next, const juce::String& description)
{
    {
        const juce::SpinLock::ScopedLockType l (lock);
        current.swap (next);
    }   // the old recording is freed here, off the audio thread
    const juce::ScopedLock l (textLock);
    text = description;
}

std::unique_ptr<juce::AudioFormatReader> openWavetable (const juce::File& file, juce::String& problem)
{
    // one cycle every kSize samples, the layout most wavetable synths export
    constexpr int maxFrames = 256;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        problem = (file.existsAsFile() ? "Can't read " : "Missing: ") + file.getFileName();
        return nullptr;
    }
    const auto length = reader->lengthInSamples;
    if (length < kSize || length % kSize != 0 || length > (juce::int64) kSize * maxFrames)
    {
        problem = "Not a wavetable: " + file.getFileName();
        return nullptr;
    }
    return reader;
}

bool WaveSlot::load (const juce::File& file)
{
    juce::String problem;
    const auto reader = openWavetable (file, problem);
    if (reader == nullptr)
    {
        say (problem);
        return false;
    }
    const auto length = reader->lengthInSamples;

    juce::AudioBuffer<float> audio (1, (int) length);
    reader->read (&audio, 0, (int) length, 0, true, false);

    auto next = std::make_shared<UserWave>();
    next->frames = (int) length / kSize;
    next->data.assign ((size_t) next->frames * kMips * (kSize + 1), 0.0f);

    // band-limit: each mip keeps only the harmonics that will not alias at its pitches
    juce::dsp::FFT fft (11);
    static_assert (kSize == 1 << 11, "FFT order must match the table size");
    std::vector<float> spectrum (kSize * 2), work (kSize * 2);
    float peak = 0;
    for (int f = 0; f < next->frames; ++f)
    {
        std::fill (spectrum.begin(), spectrum.end(), 0.0f);
        const float* in = audio.getReadPointer (0) + f * kSize;
        for (int i = 0; i < kSize; ++i) spectrum[(size_t) i] = std::isfinite (in[i]) ? in[i] : 0.0f;
        fft.performRealOnlyForwardTransform (spectrum.data());

        for (int mip = 0; mip < kMips; ++mip)
        {
            const int limit = std::min ((kSize / 2) >> mip, kSize / 2 - 1);
            work = spectrum;
            for (int k = 0; k < kSize; ++k)
                if (k == 0 || (k > limit && k < kSize - limit)) work[(size_t) k * 2] = work[(size_t) k * 2 + 1] = 0.0f;
            fft.performRealOnlyInverseTransform (work.data());
            float* out = next->data.data() + (size_t) (f * kMips + mip) * (kSize + 1);
            std::copy (work.begin(), work.begin() + kSize, out);
            out[kSize] = out[0];
            if (mip == 0)
                for (int i = 0; i < kSize; ++i) peak = std::max (peak, std::abs (out[i]));
        }
    }
    if (! std::isfinite (peak) || peak < 1.0e-4f)
    {
        say ("Silent or damaged: " + file.getFileName());
        return false;
    }
    for (auto& v : next->data) v /= peak;    // one gain for the whole table keeps the frames' balance

    say (file.getFileNameWithoutExtension() + "  (" + juce::String (next->frames) + (next->frames == 1 ? " frame)" : " frames)"));
    publish (std::move (next));
    return true;
}

void WaveSlot::clear() { say ({}); publish (nullptr); }

void WaveSlot::publish (std::shared_ptr<const UserWave> next)
{
    const juce::SpinLock::ScopedLockType l (lock);
    current.swap (next);
}   // the lock goes first, so the old table is freed outside it

void Layer::attach (juce::AudioProcessorValueTreeState& state, int layerIndex)
{
    index = layerIndex;
    const auto pre = prefix (index);
    auto g = [&] (const juce::String& id) { auto* v = state.getRawParameterValue (pre + id); jassert (v != nullptr); return v; };

    p.on = g ("on"); p.level = g ("level"); p.pan = g ("pan"); p.low = g ("low"); p.high = g ("high");
    p.channel = g ("channel"); p.hold = g ("hold");
    p.harmonic = g ("harmonic"); p.octave = g ("octave"); p.cutoff = g ("cutoff"); p.reso = g ("reso");
    p.filterType = g ("filterType"); p.filterSlope = g ("filterSlope");
    const char* env[2] = { "amp", "mod" };
    const char* stage[4] = { "A", "D", "S", "R" };
    for (int e = 0; e < 2; ++e)
        for (int s = 0; s < 4; ++s) p.env[e][s] = g (juce::String (env[e]) + stage[s]);
    for (int i = 0; i < 2; ++i)
    {
        const auto id = "lfo" + juce::String (i + 1);
        p.lfoRate[i] = g (id + "Rate"); p.lfoShape[i] = g (id + "Shape"); p.lfoSync[i] = g (id + "Sync");
    }
    for (int s = 0; s < kSources; ++s)
        for (int d = 0; d < kDests; ++d) p.amount[s][d] = g (amountId (s, d));
    for (int i = 0; i < kDests - kFixed; ++i) p.assign[i] = g (assignId (i));

    for (auto& d : grainDots) d.store (-1.0f);
    if (isGrain (index))
    {
        p.track = g ("track"); p.scan = g ("scan"); p.freeze = g ("freeze"); p.spray = g ("spray"); p.size = g ("size");
        p.density = g ("density"); p.grainSync = g ("grainSync"); p.jitter = g ("jitter"); p.scatter = g ("scatter");
        p.scale = g ("scale"); p.reverse = g ("reverse"); p.shape = g ("shape"); p.spread = g ("spread");
        sample.useBuiltIn();
    }
    else if (isSample (index)) { p.generator = g ("generator"); p.track = g ("track"); }
    else                  { p.wave = g ("wave"); p.detune = g ("detune"); p.mirror = g ("mirror"); }
}

void Layer::prepare (double sampleRate)
{
    sr = sampleRate;
    for (auto& v : voices) v = Voice();
    pedal = wasHold = false;
    wheel = channelPressure = bend = 0;
    lastChannel = (int) p.channel->load();
    targetGains (gainL, gainR);
    sounding.store (false);
}

void Layer::targetGains (float& l, float& r) const
{
    const float g = p.on->load() > 0.5f ? juce::Decibels::decibelsToGain (p.level->load(), -48.0f) : 0.0f;
    const float pan = p.pan->load();
    l = g * std::min (1.0f, 1.0f - pan);
    r = g * std::min (1.0f, 1.0f + pan);
}

void Layer::block (double hostBpm)
{
    bpm = hostBpm;
    const int channel = (int) p.channel->load();
    if (channel != lastChannel) { releaseAll(); pedal = false; bend = wheel = channelPressure = 0; }   // or notes could stick
    lastChannel = channel;

    const bool hold = p.hold->load() > 0.5f;
    if (wasHold && ! hold && ! pedal) releaseSustained();
    wasHold = hold;
}

void Layer::releaseSustained()
{
    for (auto& v : voices) if (v.sustained) { v.sustained = false; v.amp.off(); v.mod.off(); }
}

void Layer::releaseAll()
{
    for (auto& v : voices) { v.keyDown = v.sustained = false; v.amp.off(); v.mod.off(); }
}

void Layer::noteOn (int note, float velocity)
{
    if (p.on->load() < 0.5f || note < (int) p.low->load() || note > (int) p.high->load()) return;

    Voice* v = nullptr;
    for (auto& c : voices) if (c.active() && c.note == note) { v = &c; break; }
    if (v == nullptr) for (auto& c : voices) if (! c.active()) { v = &c; break; }
    if (v == nullptr)   // steal: oldest released voice first, then oldest
    {
        v = &voices[0];
        for (auto& c : voices)
        {
            const bool cr = c.amp.stage == Envelope::release, vr = v->amp.stage == Envelope::release;
            if ((cr && ! vr) || (cr == vr && c.age < v->age)) v = &c;
        }
    }
    const bool fresh = ! v->active();
    if (fresh)
    {
        juce::Random r ((juce::int64) (note * 7919 + (int) clock + index * 104729));
        for (auto& ph : v->phase) ph = r.nextDouble();
        v->seed = (uint32_t) r.nextInt() | 1u;
        v->filter[0].reset(); v->filter[1].reset(); v->level = 0;
        v->needsStart = true;
        v->morph[0] = v->morph[1] = -1;
    }
    v->note = note; v->velocity = velocity; v->pressure = 0; v->keyDown = true; v->sustained = false; v->age = ++clock;
    v->amp.on(); v->mod.on();
    if (fresh)    // a voice that is still sounding keeps its LFOs running, or the tone would jump
    {
        v->lfo[0].reset ((uint32_t) (clock * 2654435761u) + (uint32_t) index);
        v->lfo[1].reset ((uint32_t) (clock * 40503u + 17u) + (uint32_t) index);
        v->lastLfo[0] = v->lastLfo[1] = 0;
    }
}

void Layer::noteOff (int note)
{
    for (auto& v : voices)
        if (v.note == note && v.keyDown)
        {
            v.keyDown = false;
            if (pedal || p.hold->load() > 0.5f) v.sustained = true;
            else { v.amp.off(); v.mod.off(); }
        }
}

void Layer::handle (const juce::MidiMessage& m)
{
    const int channel = (int) p.channel->load();     // 0 means all
    if (channel != 0 && m.getChannel() != 0 && m.getChannel() != channel) return;

    if (m.isNoteOn())                     noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())               noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())            bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;
    else if (m.isChannelPressure())       channelPressure = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isAftertouch())            { for (auto& v : voices) if (v.note == m.getNoteNumber()) v.pressure = (float) m.getAfterTouchValue() / 127.0f; }
    else if (m.isController() && m.getControllerNumber() == 1)   wheel = (float) m.getControllerValue() / 127.0f;
    else if (m.isController() && m.getControllerNumber() == 64)
    {
        pedal = m.getControllerValue() >= 64;
        if (! pedal && p.hold->load() < 0.5f) releaseSustained();
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        releaseAll();
        if (m.isAllSoundOff()) for (auto& v : voices) v.amp = Envelope();
        pedal = false;
    }
}

void Layer::render (float* left, float* right, int num)
{
    float wantL, wantR;
    targetGains (wantL, wantR);
    const bool off = p.on->load() < 0.5f;
    if (off && gainL < 1.0e-4f && gainR < 1.0e-4f)     // faded out: drop the notes and cost nothing
    {
        for (auto& v : voices) { v.amp = Envelope(); v.keyDown = v.sustained = false; }
        gainL = gainR = 0;
        sounding.store (false, std::memory_order_relaxed);
        return;
    }

    for (int e = 0; e < 2; ++e)
    {
        attack[e] = 1.0f / (float) (p.env[e][0]->load() * sr);
        decay[e] = Envelope::coeff (p.env[e][1]->load() * 0.33f, sr);
        sustain[e] = p.env[e][2]->load();
        release[e] = Envelope::coeff (p.env[e][3]->load() * 0.2f, sr);
    }

    // hold on to the recording for this block; if it is being swapped right now, skip one block
    const juce::SpinLock::ScopedTryLockType sampleLock (sample.lock);
    const Sample* recording = sampleLock.isLocked() ? sample.current.get() : nullptr;
    const juce::SpinLock::ScopedTryLockType waveLock (wave.lock);
    const UserWave* loaded = waveLock.isLocked() ? wave.current.get() : nullptr;

    const bool isFileLayer = isSample (index), isGrainLayer = isGrain (index);
    const double dt = num / sr;
    float mixL[32] {}, mixR[32] {};
    uint64_t newest = 0;

    for (auto& v : voices)
    {
        if (! v.active()) continue;

        // --- modulation, once per block ---
        float src[kSources] = { v.amp.value, v.mod.value, v.lastLfo[0], v.lastLfo[1], v.velocity,
                                std::max (v.pressure, channelPressure), wheel, (float) (v.note - 60) / 48.0f };
        // assignable destinations, from last block's sources
        static constexpr Target synthTargets[] = { toReso, toDetune, toRate1, toRate2, toMirror, toPan },
                                sampleTargets[] = { toReso, toRate1, toRate2 },
                                grainTargets[] = { toReso, toSize, toDensity, toSpray, toScatter, toSpread, toShape, toPan, toRate1, toRate2 };
        const Target* targets = isFileLayer ? sampleTargets : isGrainLayer ? grainTargets : synthTargets;
        float extra[numTargets] {};
        for (int slot = 0; slot < kDests - kFixed; ++slot)
        {
            const int target = targets[(int) p.assign[slot]->load()];
            for (int s = 0; s < kSources; ++s) extra[target] += src[s] * p.amount[s][kFixed + slot]->load() * 0.01f;
        }
        for (int i = 0; i < 2; ++i)
        {
            const int sync = (int) p.lfoSync[i]->load();
            double hz = sync == 0 ? p.lfoRate[i]->load() : (bpm / 60.0) / syncBeats[sync];
            hz *= std::pow (2.0, extra[toRate1 + i] * 4.0);
            v.lastLfo[i] = src[2 + i] = v.lfo[i].tick ((int) p.lfoShape[i]->load(), hz, dt);
        }
        float fixed[kFixed] {};
        for (int d = 0; d < kFixed; ++d)
            for (int s = 0; s < kSources; ++s) fixed[d] += src[s] * p.amount[s][d]->load() * 0.01f;

        const float cutoff = juce::jlimit (30.0f, 18000.0f, p.cutoff->load() * std::pow (2.0f, fixed[2] * 6.0f));
        const float reso = clamp01 (p.reso->load() + extra[toReso]);
        for (auto& f : v.filter) f.set ((int) p.filterType->load(), (int) p.filterSlope->load(), cutoff, reso, sr);

        float l[32] {}, r[32] {};
        if (isGrainLayer)     renderGrain (v, recording, l, r, num, extra, fixed, v.age == clock);
        else if (isFileLayer) renderSample (v, recording, l, r, num, fixed);
        else             renderSynth (v, loaded, l, r, num, extra, fixed);

        const float target = clamp01 (0.5f + 0.5f * v.velocity + fixed[3]);
        const float pan = juce::jlimit (-1.0f, 1.0f, isFileLayer ? fixed[0] : extra[toPan]);
        const float gl = std::min (1.0f, 1.0f - pan), gr = std::min (1.0f, 1.0f + pan);

        for (int i = 0; i < num; ++i)
        {
            const float a = v.amp.tick (attack[0], decay[0], sustain[0], release[0]);
            v.mod.tick (attack[1], decay[1], sustain[1], release[1]);
            v.level += (target - v.level) * 0.004f;
            const float g = a * v.level * 0.2f;
            mixL[i] += v.filter[0].tick (l[i]) * g * gl;
            mixR[i] += v.filter[1].tick (r[i]) * g * gr;
        }

        if (v.age >= newest)
        {
            newest = v.age;
            if (! isFileLayer && ! isGrainLayer) shownPosition.store (clamp01 (p.harmonic->load() + fixed[0]), std::memory_order_relaxed);
        }
    }
    sounding.store (newest > 0, std::memory_order_relaxed);

    // One bad number would silence the whole output, and a held note would keep producing it.
    // Drop this layer's notes instead, so the others carry on.
    float sum = 0;
    for (int i = 0; i < num; ++i) sum += mixL[i] + mixR[i];
    if (! std::isfinite (sum))
    {
        for (auto& v : voices) v = Voice();
        return;
    }

    for (int i = 0; i < num; ++i)
    {
        gainL += (wantL - gainL) * 0.002f;
        gainR += (wantR - gainR) * 0.002f;
        left[i] += mixL[i] * gainL;
        right[i] += mixR[i] * gainR;
    }
}

// three oscillators: the outer two move with the harmonic modulation, the middle one mirrors it
void Layer::renderSynth (Voice& v, const UserWave* loaded, float* l, float* r, int n, const float* extra, const float* fixed)
{
    const auto& tables = Wavetables::get();
    const int builtIn = (int) p.wave->load();
    const float mirror = clamp01 (p.mirror->load() + extra[4]);
    const float base = p.harmonic->load();
    const float up = clamp01 (base + fixed[0]);
    const float down = clamp01 (base + fixed[0] * (1.0f - 2.0f * mirror));
    // glide to the new position: it only changes once a block, and stepping through a table clicks
    float glide[2][32];
    const float want[2] = { up, down };
    for (int k = 0; k < 2; ++k)
    {
        if (v.morph[k] < 0) v.morph[k] = want[k];
        for (int i = 0; i < n; ++i) glide[k][i] = v.morph[k] += (want[k] - v.morph[k]) * 0.004f;
    }
    const float cents = std::max (0.0f, p.detune->load() + extra[1] * 50.0f);
    const float semis = (float) (v.note - 69 + 12 * ((int) p.octave->load() - 2)) + bend + fixed[1] * 12.0f;
    const double hz = 440.0 * std::pow (2.0, semis / 12.0);
    const float spread[3] = { -1.0f, 0.0f, 1.0f };
    const float panL[3] = { 0.9f, 0.6f, 0.25f }, panR[3] = { 0.25f, 0.6f, 0.9f };

    for (int o = 0; o < 3; ++o)
    {
        const double inc = std::min (0.45, hz * std::pow (2.0, spread[o] * cents / 1200.0) / sr);
        const float* position = glide[o == 1 ? 1 : 0];
        for (int i = 0; i < n; ++i)
        {
            const float s = loaded != nullptr ? loaded->read (position[i], v.phase[o], inc)
                                              : tables.read (builtIn, position[i], v.phase[o], inc);
            v.phase[o] += inc; if (v.phase[o] >= 1) v.phase[o] -= 1;
            l[i] += s * panL[o]; r[i] += s * panR[o];
        }
    }
}

// a looping recording with a crossfaded seam, or generated noise
void Layer::renderSample (Voice& v, const Sample* recording, float* l, float* r, int n, const float* fixed)
{
    const int generator = (int) p.generator->load();
    if (generator != 0)
    {
        float* out[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            auto* m = v.colour[c];
            for (int i = 0; i < n; ++i)
            {
                v.seed = v.seed * 1664525u + 1013904223u;
                const float white = (float) (v.seed >> 8) / 8388608.0f - 1.0f;
                if (generator == 1) out[c][i] = white * 0.6f;
                else if (generator == 2)
                {
                    m[0] = 0.99765f * m[0] + white * 0.0990460f;
                    m[1] = 0.96300f * m[1] + white * 0.2965164f;
                    m[2] = 0.57000f * m[2] + white * 1.0526913f;
                    out[c][i] = (m[0] + m[1] + m[2] + white * 0.1848f) * 0.22f;
                }
                else
                {
                    m[0] = (m[0] + 0.02f * white) / 1.02f;
                    out[c][i] = m[0] * 3.5f;
                }
            }
        }
        return;
    }

    if (recording == nullptr) return;
    const int frames = recording->audio.getNumSamples();
    const bool tracking = p.track->load() > 0.5f;
    const int start = (int) (p.harmonic->load() * 0.9f * (float) frames);
    const double length = frames - start;
    const double fade = std::max (1.0, std::min (length * 0.25, recording->rate));
    const double period = length - fade;

    if (v.needsStart)
    {
        // untracked notes begin at different points, so a chord doesn't just stack identical copies
        v.position = tracking ? 0.0 : period * (double) (v.seed >> 8) / 16777216.0;
        v.needsStart = false;
    }
    if (v.position >= length) v.position = std::fmod (v.position, period);

    const float semis = (float) ((tracking ? v.note - 60 : 0) + 12 * ((int) p.octave->load() - 2)) + bend + fixed[1] * 12.0f;
    const double step = std::min (16.0, std::pow (2.0, semis / 12.0) * recording->rate / sr);
    const float* left = recording->audio.getReadPointer (0);
    const float* right = recording->audio.getReadPointer (recording->audio.getNumChannels() - 1);

    auto read = [frames] (const float* data, double at)    // four-point interpolation
    {
        const int i = (int) at;
        const float t = (float) (at - i);
        const float a = data[std::max (0, i - 1)], b = data[std::min (frames - 1, i)];
        const float c = data[std::min (frames - 1, i + 1)], d = data[std::min (frames - 1, i + 2)];
        return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
    };

    for (int i = 0; i < n; ++i)
    {
        const double at = start + v.position;
        float sl = read (left, at), sr_ = read (right, at);
        if (v.position > period)    // fade the start of the loop in over its end
        {
            const float t = (float) ((v.position - period) / fade) * 1.5707963f;
            const float out = std::cos (t), in = std::sin (t);
            sl = sl * out + read (left, at - period) * in;
            sr_ = sr_ * out + read (right, at - period) * in;
        }
        l[i] = sl * 1.6f; r[i] = sr_ * 1.6f;
        v.position += step;
        while (v.position >= length) v.position -= period;
    }
}
}
