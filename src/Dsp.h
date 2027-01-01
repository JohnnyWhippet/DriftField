#pragma once
#include "Wavetables.h"
#include <cstdint>

namespace df
{
inline float clamp01 (float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Envelope
{
    enum Stage { idle, attack, decay, release };
    Stage stage = idle;
    float value = 0;
    static float coeff (float seconds, double sr) { return 1.0f - std::exp (-1.0f / (float) (std::max (0.001f, seconds) * sr)); }
    void on()  { stage = attack; }
    void off() { if (stage != idle) stage = release; }
    float tick (float a, float d, float s, float r)     // a: linear step, d/r: coefficients
    {
        switch (stage)
        {
            case attack:  value += a; if (value >= 1) { value = 1; stage = decay; } break;
            case decay:   value += (s - value) * d; break;
            case release: value -= value * r; if (value < 0.0001f) { value = 0; stage = idle; } break;
            case idle:    break;
        }
        return value;
    }
};

struct Lfo
{
    double phase = 0;
    float a = 0, b = 0;
    uint32_t seed = 1;
    float noise() { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 8388608.0f - 1.0f; }
    void reset (uint32_t s) { phase = 0; seed = s; a = noise(); b = noise(); }
    float tick (int shape, double hz, double dt)        // returns -1..1
    {
        phase += hz * dt;
        while (phase >= 1) { phase -= 1; a = b; b = noise(); }
        const float p = (float) phase;
        switch (shape)
        {
            case 0:  return std::sin ((float) kTwoPi * p);
            case 1:  return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4;
            case 2:  return 2 * p - 1;
            case 3:  return p < 0.5f ? 1.0f : -1.0f;
            default: return a + (b - a) * p * p * (3 - 2 * p);   // drifting random
        }
    }
};

// Multimode filter: a one-pole stage or a cascade of trapezoidal state-variable stages.
// Slopes are 6/12/24/48 dB per octave. Band-pass counts per side and stops at 24.
struct Filter
{
    enum Type { lowPass, highPass, bandPass };

    void reset() { for (auto& s : stage) s.ic1 = s.ic2 = 0; }

    // slope is an index: 0 = 6 dB, 1 = 12, 2 = 24, 3 = 48
    void set (int newType, int slope, float hz, float res, double sr)
    {
        if (newType == bandPass) slope = std::min (slope, 2);
        const bool single = newType != bandPass && slope == 0;
        const int count = single ? 1 : newType == bandPass ? 1 << slope : 1 << (slope - 1);
        if (newType != type || count != stages || single != onePole) reset();   // old state means nothing now
        type = newType; stages = count; onePole = single;

        const float g = std::tan (3.14159265f * std::min (hz, (float) (sr * 0.45)) / (float) sr);
        if (onePole) { stage[0].a1 = g / (1.0f + g); return; }   // no resonance at 6 dB

        // Butterworth damping per stage; resonance goes on the sharpest one only, scaled so that
        // full resonance peaks at about the same height (20 dB) at every slope
        static constexpr float four[] = { 1.8478f, 0.7654f }, eight[] = { 1.9616f, 1.6629f, 1.1111f, 0.3902f };
        float sharpest = 0.1f;
        for (int i = 0; i < stages; ++i)
        {
            float k = 2.0f - 1.9f * res;
            if (type != bandPass && stages > 1)
            {
                k = stages == 2 ? four[i] : eight[i];
                if (i == stages - 1) k += (sharpest - k) * res;
                else sharpest /= k;     // make up for what this stage takes off at the cutoff
            }
            auto& s = stage[i];
            s.k = k; s.a1 = 1.0f / (1.0f + g * (g + k)); s.a2 = g * s.a1; s.a3 = g * s.a2;
        }
    }

    float tick (float x)
    {
        if (onePole)
        {
            auto& s = stage[0];
            const float v = (x - s.ic1) * s.a1, low = v + s.ic1;
            s.ic1 = low + v;
            return type == highPass ? x - low : low;
        }
        for (int i = 0; i < stages; ++i)
        {
            auto& s = stage[i];
            const float v3 = x - s.ic2, v1 = s.a1 * s.ic1 + s.a2 * v3, v2 = s.ic2 + s.a2 * s.ic1 + s.a3 * v3;
            s.ic1 = 2 * v1 - s.ic1; s.ic2 = 2 * v2 - s.ic2;
            x = type == lowPass ? v2 : type == highPass ? x - s.k * v1 - v2 : s.k * v1;
        }
        return x;
    }

private:
    struct Stage { float ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 2; };
    Stage stage[4];
    int type = lowPass, stages = 1;
    bool onePole = false;
};
}
