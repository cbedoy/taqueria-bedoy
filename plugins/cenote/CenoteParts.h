// Building blocks of the Cenote reverb, and the four spaces it can take.
#pragma once

#include "dsp/Dsp.h"

#include <array>

namespace taqueria::cenote
{
constexpr std::size_t numLines = 16, numTaps = 7, numDiffusers = 4;
constexpr int tickLength = 16;
constexpr float sizeOctaves = 1.3f; // the size control goes this far each way
constexpr float maxLineSeconds = 0.45f, maxTapSeconds = 0.6f;

// A delay line that empties in constant time: samples older than the last
// clear() read as zero. read() before push().
class Line
{
public:
    void prepare (std::size_t maxSamples)
    {
        std::size_t size = 8;
        while (size < maxSamples + 4)
            size *= 2;
        data.assign (size, 0.0f);
        mask = size - 1;
        write = filled = 0;
    }
    void clear() { filled = 0; }
    void push (float x)
    {
        data[write] = x;
        write = (write + 1) & mask;
        filled += filled < mask ? 1 : 0;
    }
    float at (std::size_t age) const { return age <= filled ? data[(write - age) & mask] : 0.0f; }
    // Cubic interpolation, exact when `delay` (at least 2) is a whole number.
    float read (float delay) const
    {
        const auto i = (std::size_t) delay;
        if (i + 2 > filled)
            return 0.0f;
        const float t = delay - (float) i;
        const float y0 = data[(write - i + 1) & mask], y1 = data[(write - i) & mask],
                    y2 = data[(write - i - 1) & mask], y3 = data[(write - i - 2) & mask];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

private:
    std::vector<float> data = std::vector<float> (8, 0.0f);
    std::size_t mask = 7, write = 0, filled = 0;
};

// Schroeder all-pass: spreads a click in time without colouring steady sound.
struct Allpass
{
    Line line;
    std::size_t delay = 1;

    float process (float x, float gain)
    {
        const float old = line.at (delay);
        const float v = x + gain * old;
        line.push (v);
        return old - gain * v;
    }
};

// 12 dB per octave low-pass or high-pass (trapezoidal state-variable filter).
class Filter
{
public:
    void reset() { ic1 = ic2 = 0.0f; }
    void set (float hz, float sampleRate)
    {
        const float g = std::tan (pi * std::clamp (hz, 5.0f, 0.45f * sampleRate) / sampleRate);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    float lowpass (float x) { run (x); return low; }
    float highpass (float x) { run (x); return x - k * band - low; }

private:
    void run (float x)
    {
        const float v3 = x - ic2;
        band = a1 * ic1 + a2 * v3;
        low = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * band - ic1;
        ic2 = 2.0f * low - ic2;
    }
    static constexpr float k = 1.41421356f;
    float a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0, band = 0, low = 0;
};

// Octave up: four overlapping read heads at double speed. With Hann windows a
// quarter apart, both their sum and the sum of their squares are constant, so
// neither tones nor dense tails pulse at the grain rate.
class OctaveUp
{
public:
    void prepare (float sampleRate)
    {
        quarter = std::max (8, (int) (0.034f * sampleRate));
        line.prepare ((std::size_t) (4 * quarter + 8));
        clear();
    }
    void clear() { line.clear(); position = 0; }
    float process (float x)
    {
        const int length = 4 * quarter;
        const float angle = twoPi * (float) position / (float) length;
        const float c = std::cos (angle), s = std::sin (angle);
        const float window[4] { 0.5f - 0.5f * c, 0.5f + 0.5f * s, 0.5f + 0.5f * c, 0.5f - 0.5f * s };
        float sum = 0.0f;
        for (int head = 0; head < 4; ++head)
        {
            const int phase = (position + head * quarter) % length;
            sum += window[head] * line.at ((std::size_t) (length - phase + 1));
        }
        line.push (x);
        position = (position + 1) % length;
        return 0.81649658f * sum; // unity power for a dense tail
    }

private:
    Line line;
    int quarter = 8, position = 0;
};

struct Tap { float ms = 0, gain = 0; };
using Taps = std::array<Tap, numTaps>;

// What makes each space different besides its decay.
struct Space
{
    float shortestMs, longestMs;                 // range of the network's delays
    float loopDiffuserMs, loopDiffuserGain;      // all-passes inside the loop; 0 for none
    std::array<float, numDiffusers> diffuserMs;  // all-passes before the network; 0 for none
    float diffuserGain;
    bool dispersion;                             // lows lag behind highs, as in a metal plate
    std::array<float, 2> earlyDiffuserMs;        // softens the reflections; 0 for none
    float earlyLevel, earlyCutHz, tailLevel;
    float modulationHz;
    Taps same, cross;                            // reflections to the same and the opposite side
};

// The first reflections in a box, found by mirroring the source in its walls.
// Lengths in metres. Sources and ears sit left and right of the middle.
inline Taps reflections (float width, float depth, float height, bool crossed)
{
    struct Image { float distance, gain; };
    std::vector<Image> images;
    const float room[3] { width, depth, height };
    const float source[3] { 0.36f * width, 0.23f * depth, 0.47f * height };
    const float ear[3] { (crossed ? 0.61f : 0.41f) * width, 0.71f * depth, 0.41f * height };
    float direct = 0.0f;
    for (int i = 0; i < 125; ++i)
    {
        const int order[3] { i % 5 - 2, i / 5 % 5 - 2, i / 25 - 2 };
        float squared = 0.0f;
        int bounces = 0;
        for (int axis = 0; axis < 3; ++axis)
        {
            const int n = order[axis];
            const float image = (float) n * room[axis] + (n % 2 == 0 ? source[axis] : room[axis] - source[axis]);
            squared += (image - ear[axis]) * (image - ear[axis]);
            bounces += std::abs (n);
        }
        const float distance = std::sqrt (squared);
        if (bounces == 0)
            direct = distance;
        else
            images.push_back ({ distance, std::pow (0.8f, (float) bounces) / distance });
    }
    std::sort (images.begin(), images.end(), [] (const Image& a, const Image& b) { return a.distance < b.distance; });
    Taps taps;
    for (std::size_t i = 0; i < taps.size(); ++i)
        taps[i] = { (images[i].distance - direct) / 0.343f, images[i].gain };
    return taps;
}

inline std::array<Space, 4> makeSpaces()
{
    std::array<Space, 4> spaces {{
        // Room: strong reflections from nearby walls and a compact network.
        { 17.0f, 49.0f, 0.0f, 0.0f, { 1.7f, 2.9f, 4.3f, 0.0f }, 0.6f, false, { 1.1f, 0.0f }, 0.6f, 9000.0f, 0.75f, 0.7f,
          reflections (6.1f, 7.9f, 2.9f, false), reflections (6.1f, 7.9f, 2.9f, true) },
        // Plate: no reflections; dense from the first moment and dispersive.
        { 21.0f, 59.0f, 6.0f, 0.6f, { 1.3f, 2.3f, 3.7f, 5.9f }, 0.7f, true, {}, 0.0f, 16000.0f, 0.88f, 0.9f, {}, {} },
        // Hall: sparse, distant reflections and long lines.
        { 43.0f, 107.0f, 11.0f, 0.55f, { 4.7f, 7.3f, 11.9f, 17.1f }, 0.65f, false, { 3.1f, 7.9f }, 0.5f, 6500.0f, 1.0f, 0.5f,
          reflections (19.0f, 31.0f, 11.0f, false), reflections (19.0f, 31.0f, 11.0f, true) },
        // Cenote: echoes circling a deep shaft, then a slow bloom.
        { 67.0f, 163.0f, 23.0f, 0.6f, { 13.7f, 23.3f, 36.1f, 52.9f }, 0.7f, false, { 11.3f, 27.1f }, 0.5f, 3500.0f, 1.25f, 0.23f,
          {{ { 13, 1.0f }, { 43, 0.86f }, { 73, 0.74f }, { 103, 0.63f }, { 137, 0.54f }, { 173, 0.46f }, { 211, 0.4f } }},
          {{ { 27, 0.93f }, { 59, 0.8f }, { 88, 0.68f }, { 119, 0.58f }, { 154, 0.5f }, { 191, 0.43f }, { 229, 0.37f } }} },
    }};
    for (auto& space : spaces) // give the reflections unit energy, then the space's level
    {
        float energy = 1.0e-9f;
        for (const auto* taps : { &space.same, &space.cross })
            for (const auto& t : *taps)
                energy += t.gain * t.gain;
        for (auto* taps : { &space.same, &space.cross })
            for (auto& t : *taps)
                t.gain *= space.earlyLevel / std::sqrt (energy);
    }
    return spaces;
}

inline int nextPrime (int n)
{
    for (n = std::max (n, 3) | 1;; n += 2)
    {
        bool prime = true;
        for (int d = 3; d * d <= n && prime; d += 2)
            prime = n % d != 0;
        if (prime)
            return n;
    }
}
} // namespace taqueria::cenote
