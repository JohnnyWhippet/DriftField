#pragma once
#include <array>
#include <cmath>
#include <vector>
#include <algorithm>

// Original band-limited wavetables, built additively at start-up.
// Each wave has kFrames steps that morph from plain to harmonically rich.
namespace df
{
constexpr int kSize = 2048, kFrames = 16, kMips = 10, kWaves = 8;
constexpr double kTwoPi = 6.283185307179586;

inline const char* waveName (int i)
{
    static const char* n[kWaves] = { "Velvet Saw", "Hollow", "Organ Mist", "Vowel",
                                     "Glass", "Reed", "Chime", "Choir" };
    return n[i];
}

class Wavetables
{
public:
    static const Wavetables& get() { static const Wavetables w; return w; }

    const float* table (int wave, int frame, int mip) const
    {
        return data.data() + ((size_t) ((wave * kFrames + frame) * kMips + mip)) * (kSize + 1);
    }

    // position 0..1 morphs through frames; inc is cycles per sample
    float read (int wave, float position, double phase, double inc) const
    {
        return readFrames (table (wave, 0, 0), kFrames, position, phase, inc);
    }

    // any table laid out as frames x kMips x (kSize + 1); position 0..1 sweeps all its frames
    static float readFrames (const float* first, int frames, float position, double phase, double inc)
    {
        int mip = 0;
        double top = (kSize / 2) * inc;                  // highest harmonic in mip 0
        while (top > 0.45 && mip < kMips - 1) { top *= 0.5; ++mip; }

        const float fp = position * (float) (frames - 1);
        const int f0 = std::max (0, std::min ((int) fp, frames - 2));
        const float ft = fp - (float) f0;
        const double ip = phase * kSize;
        const int i = (int) ip;
        const float t = (float) (ip - i);

        const float* a = first + (size_t) (f0 * kMips + mip) * (kSize + 1);
        const float* b = frames > 1 ? a + (size_t) kMips * (kSize + 1) : a;
        const float va = a[i] + t * (a[i + 1] - a[i]);
        const float vb = b[i] + t * (b[i + 1] - b[i]);
        return va + ft * (vb - va);
    }

private:
    std::vector<float> data;

    static double bump (double h, double centre, double width)
    {
        const double d = (h - centre) / width;
        return std::exp (-d * d);
    }

    static double amplitude (int wave, int h, double m)
    {
        const double n = h;
        const bool odd = (h & 1) != 0;
        switch (wave)
        {
            // All follow what makes Organ Mist work: a few consonant harmonics, a smooth top
            // with no buzz, and a clear change of colour across the morph.

            // Velvet Saw: a rounded sawtooth that opens up
            case 0: return std::exp (-n / (3.0 + 18.0 * m)) / n;
            // Hollow: odd harmonics only, soft and woody
            case 1: return odd ? std::exp (-n * (0.12 - 0.09 * m)) / std::pow (n, 0.7) : 0.0;
            // Organ Mist
            case 2: { const bool drawbar = h==1||h==2||h==3||h==4||h==6||h==8||h==10||h==12||h==16;
                      return drawbar ? std::exp (-n * (0.55 - 0.48 * m)) : 0.0; }
            // Vowel: "oo" opening towards "ah"
            case 3: return (h == 1 ? 1.0 : 0.0) + 0.55 * bump (n, 2 + 3 * m, 0.9) + (0.15 + 0.2 * m) * bump (n, 7 + 5 * m, 1.3);
            // Glass: pure octaves and fifths that light up from the bottom
            case 4: { const bool partial = h==2||h==4||h==6||h==8||h==12||h==16||h==24||h==32;
                      return h == 1 ? 1.0 : partial ? std::exp (-n * (0.16 - 0.14 * m)) * 0.7 / std::pow (n, 0.4) : 0.0; }
            // Reed: a warm string-like body with a gentle moving peak
            case 5: return std::exp (-n / (8.0 + 10.0 * m)) / std::pow (n, 1.15) * (1.0 + 2.0 * bump (n, 3 + 6 * m, 1.3));
            // Chime: a few bell partials over a solid fundamental
            case 6: { const bool partial = h==3||h==5||h==8||h==12||h==19||h==27;
                      return h == 1 ? 1.0 : partial ? (0.55 + 0.5 * m) / std::pow (n, 0.55) : 0.0; }
            // Choir: two soft voices and some breath
            default: return bump (n, 1, 1.0) + 0.55 * bump (n, 3 + 2 * m, 0.9) + (0.08 + 0.2 * m) * bump (n, 10, 1.5)
                            + 0.1 * m * bump (n, 22, 3.0);
        }
    }

    Wavetables()
    {
        data.assign ((size_t) kWaves * kFrames * kMips * (kSize + 1), 0.0f);
        std::vector<float> sine (kSize), acc (kSize);
        for (int i = 0; i < kSize; ++i) sine[(size_t) i] = (float) std::sin (kTwoPi * i / kSize);

        for (int w = 0; w < kWaves; ++w)
            for (int f = 0; f < kFrames; ++f)
            {
                std::fill (acc.begin(), acc.end(), 0.0f);
                const double m = f / double (kFrames - 1);
                int h = 1;
                for (int mip = kMips - 1; mip >= 0; --mip)      // fewest harmonics first
                {
                    const int limit = std::min ((kSize / 2) >> mip, kSize / 2 - 1);
                    for (; h <= limit; ++h)
                    {
                        const float a = (float) amplitude (w, h, m);
                        if (a < 1.0e-5f) continue;
                        const int offset = (h * h * 37) % kSize;  // scatter phases, lowers peaks
                        for (int i = 0; i < kSize; ++i)
                            acc[(size_t) i] += a * sine[(size_t) ((h * i + offset) & (kSize - 1))];
                    }
                    float* out = const_cast<float*> (table (w, f, mip));
                    std::copy (acc.begin(), acc.end(), out);
                }
                // same gain for every mip of a frame, so level does not jump with pitch
                float peak = 1.0e-6f;
                for (float v : acc) peak = std::max (peak, std::abs (v));
                for (int mip = 0; mip < kMips; ++mip)
                {
                    float* out = const_cast<float*> (table (w, f, mip));
                    for (int i = 0; i < kSize; ++i) out[i] /= peak;
                    out[kSize] = out[0];
                }
            }
    }
};
}
