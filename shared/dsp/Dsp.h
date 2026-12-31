// Small DSP building blocks shared by every plugin. No JUCE here, so the engines
// can be tested as plain C++. Nothing in this file allocates after prepare().
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace taqueria
{
constexpr float pi = 3.14159265358979f;
constexpr float twoPi = 2.0f * pi;

inline float finiteOrZero (float x) { return std::isfinite (x) ? x : 0.0f; }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float wrapPhase (float p) { return p - std::floor (p); }

// One-pole glide towards a target value.
class Smoothed
{
public:
    void prepare (double sampleRate, float seconds)
    {
        coeff = 1.0f - std::exp (-1.0f / (seconds * (float) sampleRate));
    }
    void snap (float v) { value = v; }
    float next (float target) { return value += coeff * (target - value); }

private:
    float coeff = 1.0f, value = 0.0f;
};

// First-order low-pass; high-pass is the input minus this.
class OnePole
{
public:
    void prepare (double sr) { sampleRate = (float) sr; reset(); }
    void reset() { z = 0.0f; }
    void setCutoff (float hz) { a = 1.0f - std::exp (-twoPi * std::min (hz, 0.45f * sampleRate) / sampleRate); }
    float lowpass (float x) { return z += a * (x - z); }
    float highpass (float x) { return x - lowpass (x); }

private:
    float sampleRate = 44100.0f, a = 1.0f, z = 0.0f;
};

// tanh with first-order antiderivative anti-aliasing. Adds half a sample of delay.
class TanhSaturator
{
public:
    void reset() { x1 = 0.0; f1 = 0.0; }
    float process (float in)
    {
        const double x = in;
        const double f = logCosh (x);
        const double dx = x - x1;
        const double y = std::abs (dx) < 1.0e-5 ? std::tanh (0.5 * (x + x1)) : (f - f1) / dx;
        x1 = x;
        f1 = f;
        return (float) y;
    }

private:
    static double logCosh (double x)
    {
        const double a = std::abs (x);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453;
    }
    double x1 = 0.0, f1 = 0.0;
};

// Delay line with cubic (Hermite) interpolation. read() before push().
class DelayLine
{
public:
    void prepare (std::size_t maxSamples)
    {
        std::size_t size = 8;
        while (size < maxSamples + 4)
            size *= 2;
        data.assign (size, 0.0f);
        mask = size - 1;
        write = 0;
    }
    void reset() { std::fill (data.begin(), data.end(), 0.0f); }
    void push (float x) { data[write] = x; write = (write + 1) & mask; }
    float read (float delaySamples) const
    {
        const float d = std::clamp (delaySamples, 2.0f, (float) (mask - 3));
        const auto i = (std::size_t) d;
        const float t = d - (float) i;
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

private:
    float at (std::size_t age) const { return data[(write - age) & mask]; }
    std::vector<float> data = std::vector<float> (8, 0.0f);
    std::size_t mask = 7, write = 0;
};

// Trapezoidal state-variable low-pass (Zavalishin / Simper form), 12 dB per octave.
class SvfLowpass
{
public:
    void reset() { ic1 = ic2 = 0.0f; }
    void set (float hz, float resonance, float sampleRate)
    {
        const float g = std::tan (pi * std::clamp (hz, 20.0f, 0.45f * sampleRate) / sampleRate);
        const float k = 2.0f - 1.9f * std::clamp (resonance, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    float process (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return v2;
    }

private:
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
};

// Linear attack, exponential decay and release. Retriggers from its current level.
class Envelope
{
public:
    struct Settings { float attack = 0.01f, decay = 0.3f, sustain = 0.7f, release = 0.3f; };

    void reset() { stage = Stage::idle; level = 0.0f; }
    void configure (const Settings& s, float sampleRate)
    {
        attackStep = 1.0f / std::max (1.0f, s.attack * sampleRate);
        decayCoeff = coefficient (s.decay, sampleRate);
        releaseCoeff = coefficient (s.release, sampleRate);
        sustain = s.sustain;
    }
    void noteOn() { stage = Stage::attack; }
    void noteOff() { if (stage != Stage::idle) stage = Stage::release; }
    bool isActive() const { return stage != Stage::idle; }
    bool isReleasing() const { return stage == Stage::release; }
    float current() const { return level; }
    float next()
    {
        switch (stage)
        {
            case Stage::idle: break;
            case Stage::attack:
                level += attackStep;
                if (level >= 1.0f) { level = 1.0f; stage = Stage::decay; }
                break;
            case Stage::decay: level += decayCoeff * (sustain - level); break;
            case Stage::release:
                level -= releaseCoeff * level;
                if (level < 1.0e-4f) reset();
                break;
        }
        return level;
    }

private:
    enum class Stage { idle, attack, decay, release };
    // Reaches about 1% of the remaining distance after `seconds`.
    static float coefficient (float seconds, float sr) { return 1.0f - std::exp (-4.6f / std::max (1.0f, seconds * sr)); }

    Stage stage = Stage::idle;
    float level = 0.0f, attackStep = 1.0f, decayCoeff = 1.0f, releaseCoeff = 1.0f, sustain = 1.0f;
};
} // namespace taqueria
