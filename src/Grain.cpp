#include "Layer.h"

// The granular layer: each note sprays short windowed slices of a recording.
namespace df
{
namespace
{
const float* window()    // half a raised cosine, 0 up to 1
{
    static const auto table = []
    {
        std::array<float, 513> t {};
        for (int i = 0; i <= 512; ++i) t[(size_t) i] = 0.5f - 0.5f * std::cos (3.14159265f * (float) i / 512.0f);
        return t;
    }();
    return table.data();
}

float random01 (uint32_t& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return (float) (seed >> 8) / 16777216.0f;
}

// semitones for one grain: free detune, or now and then a jump onto the chosen intervals
float scatterPitch (int scale, float amount, uint32_t& seed)
{
    const float chance = random01 (seed), pick = random01 (seed);
    if (amount <= 0) return 0;
    if (scale == 0) return (pick * 2 - 1) * amount * amount * 12.0f;
    if (chance >= amount) return 0;

    static constexpr int octaves[] = { -12, 12, 24, -12 }, fifths[] = { -12, -5, 7, 12 },
                         major[] = { -12, -8, -5, 4, 7, 12, 16, 19 }, minor[] = { -12, -9, -5, 3, 7, 12, 15, 19 };
    const int* set = scale == 1 ? octaves : scale == 2 ? fifths : scale == 3 ? major : minor;
    const int count = scale <= 2 ? 4 : 8;
    return (float) set[std::min (count - 1, (int) (pick * (float) count))];
}
}

// something to granulate before the player loads a file: a slowly changing choir-like C4
std::shared_ptr<const Sample> builtInRecording()
{
    static const auto made = []
    {
        auto s = std::make_shared<Sample>();
        s->rate = 48000;
        const int frames = 48000 * 6;
        s->audio.setSize (2, frames);
        const auto& tables = Wavetables::get();
        for (int c = 0; c < 2; ++c)
        {
            double phase = c * 0.37;
            const double inc = 261.6256 * (c == 0 ? 0.998 : 1.002) / s->rate;
            auto* out = s->audio.getWritePointer (c);
            for (int i = 0; i < frames; ++i)
            {
                const float t = (float) i / (float) frames;
                const float morph = 0.5f - 0.45f * std::cos (6.2831853f * t);
                out[i] = 0.45f * (tables.read (7, morph, phase, inc) * (1.0f - t)
                                  + tables.read (3, morph, phase, inc) * t);
                phase += inc; if (phase >= 1) phase -= 1;
            }
        }
        s->findPeaks();
        return s;
    }();
    return made;
}

void Layer::renderGrain (Voice& v, const Sample* recording, float* l, float* r, int n,
                         const float* extra, const float* fixed, bool isNewest)
{
    if (recording == nullptr) return;
    auto& cloud = clouds[(size_t) (&v - voices.data())];
    const int frames = recording->audio.getNumSamples();
    const float* left = recording->audio.getReadPointer (0);
    const float* right = recording->audio.getReadPointer (recording->audio.getNumChannels() - 1);
    const float* shapeTable = window();

    if (v.needsStart)
    {
        for (auto& g : cloud) g.length = 0;
        v.position = 0; v.untilGrain = 0; v.needsStart = false;
    }

    const float size = juce::jlimit (0.01f, 1.5f, p.size->load() * std::pow (2.0f, extra[toSize] * 3.0f));
    const int sync = (int) p.grainSync->load();
    const float rate = sync == 0 ? p.density->load() : (float) (bpm / 60.0 / syncBeats[sync]);
    const float density = juce::jlimit (0.1f, 200.0f, rate * std::pow (2.0f, extra[toDensity] * 3.0f));
    const float spray = clamp01 (p.spray->load() + extra[toSpray]);
    const float jitter = p.jitter->load();
    const float scatter = clamp01 (p.scatter->load() + extra[toScatter]);
    const float spread = clamp01 (p.spread->load() + extra[toSpread]);
    const float reverse = p.reverse->load();
    const float peakAt = 0.02f + 0.96f * clamp01 (p.shape->load() + extra[toShape]);
    const int scale = (int) p.scale->load();
    const float position = p.harmonic->load() + fixed[0];
    const float semis = (float) ((p.track->load() > 0.5f ? v.note - 60 : 0) + 12 * ((int) p.octave->load() - 2))
                        + bend + fixed[1] * 12.0f;
    const double speed = recording->rate / sr;
    const double scan = p.freeze->load() > 0.5f ? 0.0 : p.scan->load() * speed;
    const float overlap = 1.0f / std::sqrt (std::max (1.0f, density * size));    // thick clouds stay level

    // the recording may have been swapped for a shorter one since these grains started
    for (auto& g : cloud)
        if (g.length != 0 && g.at >= frames) g.length = 0;

    for (int i = 0; i < n; ++i)
    {
        if (--v.untilGrain <= 0)
        {
            v.untilGrain = std::max (1.0f, (float) sr / density * (1.0f + jitter * (random01 (v.seed) * 2 - 1)));
            for (auto& g : cloud)
                if (g.length == 0)
                {
                    const double pitch = std::pow (2.0, (semis + scatterPitch (scale, scatter, v.seed)) / 12.0);
                    g.step = std::min (16.0, pitch * speed);
                    g.length = std::max (32, (int) (size * (float) sr));
                    g.age = 0;
                    g.peak = peakAt;

                    double at = position * (double) frames + v.position + (random01 (v.seed) - 0.5) * spray * frames;
                    at = std::fmod (at, (double) frames); if (at < 0) at += frames;
                    g.at = at;
                    if (random01 (v.seed) < reverse) { g.at = std::fmod (at + g.length * g.step, (double) frames); g.step = -g.step; }

                    const float pan = spread * (random01 (v.seed) * 2 - 1);
                    g.gainL = overlap * std::min (1.0f, 1.0f - pan);
                    g.gainR = overlap * std::min (1.0f, 1.0f + pan);
                    break;
                }
        }

        for (auto& g : cloud)
        {
            if (g.length == 0) continue;
            const float x = (float) g.age / (float) g.length;
            const float ramp = x < g.peak ? x / g.peak : (1.0f - x) / (1.0f - g.peak);
            const float w = shapeTable[(int) (clamp01 (ramp) * 512.0f)];

            const int a = (int) g.at, b = a + 1 < frames ? a + 1 : 0;
            const float t = (float) (g.at - a);
            l[i] += (left[a] + t * (left[b] - left[a])) * w * g.gainL * 1.8f;
            r[i] += (right[a] + t * (right[b] - right[a])) * w * g.gainR * 1.8f;

            g.at += g.step;
            if (g.at >= frames) g.at -= frames;
            if (g.at < 0) g.at += frames;
            if (g.at < 0 || g.at >= frames) g.at = 0;     // very short recordings
            if (++g.age >= g.length) g.length = 0;
        }
        v.position = std::fmod (v.position + scan, (double) frames);
    }

    if (isNewest)    // for the display
    {
        double head = std::fmod (position * (double) frames + v.position, (double) frames);
        shownPosition.store ((float) ((head < 0 ? head + frames : head) / frames), std::memory_order_relaxed);
        for (size_t i = 0; i < grainDots.size(); ++i)
            grainDots[i].store (cloud[i].length == 0 ? -1.0f : (float) (cloud[i].at / frames), std::memory_order_relaxed);
    }
}
}
