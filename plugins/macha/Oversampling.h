// Low-latency oversampling for the amp's distortion stages.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace taqueria::macha
{
// Halfband filter made of two parallel all-pass chains (an elliptic polyphase
// design). It has no pre-ringing and only a few samples of delay.
template <int numCoefficients>
class Halfband
{
public:
    // `transition` is the width of the transition band relative to the higher sample rate.
    explicit Halfband (double transition)
    {
        const double k = std::pow (std::tan ((1.0 - 2.0 * transition) * M_PI / 4.0), 2.0);
        const double root = std::pow (1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - root) / (1.0 + root);
        const double q = e + 2.0 * std::pow (e, 5.0) + 15.0 * std::pow (e, 9.0) + 150.0 * std::pow (e, 13.0);
        const double order = 2.0 * numCoefficients + 1.0;
        for (int n = 0; n < numCoefficients; ++n)
        {
            const double angle = M_PI * (n + 1) / order;
            double top = 0.0, bottom = 0.5;
            for (int i = 0; i < 6; ++i)
            {
                const double sign = i % 2 == 0 ? 1.0 : -1.0;
                top += sign * std::pow (q, i * (i + 1)) * std::sin ((2 * i + 1) * angle);
                if (i > 0)
                    bottom += sign * std::pow (q, i * i) * std::cos (2 * i * angle);
            }
            const double w = std::pow (std::pow (q, 0.25) * top / bottom, 2.0);
            const double x = std::sqrt ((1.0 - w * k) * (1.0 - w / k)) / (1.0 + w);
            a[(std::size_t) n] = (float) ((1.0 - x) / (1.0 + x));
        }
    }

    void reset() { up = down = {}; }

    // Low-frequency delay of one pass, in samples at the higher rate.
    double delay() const
    {
        double sum = 1.0;
        for (const float c : a)
            sum += 2.0 * (1.0 - c) / (1.0 + c);
        return 0.5 * sum;
    }

    void upsample (float x, float* out)
    {
        out[0] = run (up, 0, x);
        out[1] = run (up, 1, x);
    }
    float downsample (const float* in) { return 0.5f * (run (down, 0, in[1]) + run (down, 1, in[0])); }

private:
    struct Memory { std::array<float, numCoefficients> x {}, y {}; };

    float run (Memory& m, std::size_t branch, float x) const
    {
        for (std::size_t i = branch; i < (std::size_t) numCoefficients; i += 2)
        {
            const float y = m.x[i] + a[i] * (x - m.y[i]);
            m.x[i] = x;
            m.y[i] = y;
            x = y;
        }
        return x;
    }

    std::array<float, numCoefficients> a {};
    Memory up, down;
};

// Runs a function at 4, 2 or 1 times the sample rate, so that it always works
// at about 176 kHz or more (lower only below 44.1 kHz).
class Oversampler
{
public:
    void prepare (double sampleRate)
    {
        factor = sampleRate < 80000.0 ? 4 : (sampleRate < 160000.0 ? 2 : 1);
        reset();
    }
    void reset()
    {
        outer.reset();
        inner.reset();
    }
    int getFactor() const { return factor; }

    // Up and down together, in samples at the host's rate.
    double delay() const
    {
        // The two outputs of an upsampler are ready at once, which saves one inner sample per level.
        return factor == 1 ? 0.0 : outer.delay() - 0.5 + (factor == 4 ? 0.5 * (inner.delay() - 0.5) : 0.0);
    }

    template <typename Function>
    float process (float x, Function&& function)
    {
        if (factor == 1)
            return function (x);

        float half[2];
        outer.upsample (x, half);
        for (float& h : half)
        {
            if (factor == 2)
            {
                h = function (h);
                continue;
            }
            float quarter[2];
            inner.upsample (h, quarter);
            quarter[0] = function (quarter[0]);
            quarter[1] = function (quarter[1]);
            h = inner.downsample (quarter);
        }
        return outer.downsample (half);
    }

private:
    Halfband<8> outer { 0.04 };
    Halfband<4> inner { 0.14 };
    int factor = 4;
};
} // namespace taqueria::macha
