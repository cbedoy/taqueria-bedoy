// The effects that place a voice in a space: doubler, echo and a small room.
// Each takes a mono signal and returns only what it adds.
#pragma once

#include "dsp/Dsp.h"

#include <array>

namespace taqueria
{
struct StereoSample { float left = 0.0f, right = 0.0f; };

// Two slightly detuned copies, one per side.
class Doubler
{
public:
    void prepare (float sr)
    {
        sampleRate = sr;
        line.prepare ((std::size_t) (0.08f * sr));
        low.prepare (sr);
        low.setCutoff (180.0f);
        reset();
    }
    void reset()
    {
        line.reset();
        low.reset();
        phase = 0.0f;
    }
    StereoSample process (float x)
    {
        phase = wrapPhase (phase + 0.0052f / (sweep * sampleRate)); // 9 cents up and down
        const StereoSample out { voice (0.012f, 1.0f - phase), voice (0.019f, phase) };
        line.push (low.highpass (x));
        return out;
    }

private:
    static constexpr float sweep = 0.03f;
    // Two heads slide along the delay; each fades out while it jumps back.
    float voice (float base, float p) const
    {
        const float s = std::sin (pi * p), fade = s * s, q = wrapPhase (p + 0.5f);
        return fade * line.read ((base + sweep * p) * sampleRate) + (1.0f - fade) * line.read ((base + sweep * q) * sampleRate);
    }
    DelayLine line;
    OnePole low;
    float sampleRate = 44100.0f, phase = 0.0f;
};

// Repeats that alternate between the sides and get darker.
class PingPong
{
public:
    static constexpr float maxSeconds = 4.0f;

    void prepare (float sr)
    {
        sampleRate = sr;
        for (auto& l : lines)
            l.prepare ((std::size_t) ((maxSeconds + 0.01f) * sr));
        for (std::size_t i = 0; i < 2; ++i)
        {
            tone[i].prepare (sr);
            tone[i].setCutoff (4200.0f);
            rumble[i].prepare (sr);
            rumble[i].setCutoff (220.0f);
        }
        reset();
    }
    void reset()
    {
        for (std::size_t i = 0; i < 2; ++i)
        {
            lines[i].reset();
            tone[i].reset();
            rumble[i].reset();
        }
        fade = 1.0f;
        from = to = 0.0f;
    }
    // Changing the time crossfades to the new position instead of bending the pitch.
    StereoSample process (float x, float seconds)
    {
        const float wanted = std::round (std::clamp (seconds, 0.02f, maxSeconds) * sampleRate);
        if (to < 1.0f) // first sample after a reset
            from = to = wanted;
        if (fade >= 1.0f && std::abs (wanted - to) > 0.5f)
        {
            from = to;
            to = wanted;
            fade = 0.0f;
        }
        fade = std::min (1.0f, fade + 1.0f / (0.05f * sampleRate));
        std::array<float, 2> echo;
        for (std::size_t i = 0; i < 2; ++i)
        {
            const float target = lines[i].read (to);
            const float heard = fade < 1.0f ? lines[i].read (from) * (1.0f - fade) + target * fade : target;
            echo[i] = rumble[i].highpass (tone[i].lowpass (heard));
        }
        lines[0].push (x + 0.55f * echo[1]);
        lines[1].push (0.55f * echo[0]);
        return { echo[0] + 0.25f * echo[1], echo[1] + 0.25f * echo[0] };
    }

private:
    std::array<DelayLine, 2> lines;
    std::array<OnePole, 2> tone, rumble;
    float sampleRate = 44100.0f, fade = 1.0f, from = 0.0f, to = 0.0f;
};

// Eight-line feedback network: a small, fairly dark room.
class SmallRoom
{
public:
    void prepare (float sr)
    {
        sampleRate = sr;
        predelay.prepare ((std::size_t) (0.02f * sr));
        low.prepare (sr);
        low.setCutoff (250.0f);
        for (auto& d : diffusers)
            d.prepare ((std::size_t) (0.01f * sr));
        for (std::size_t i = 0; i < size; ++i)
        {
            length[i] = std::round (milliseconds[i] * 0.001f * sr);
            lines[i].prepare ((std::size_t) length[i]);
            decay[i] = std::pow (10.0f, -3.0f * milliseconds[i] * 0.001f / 1.2f); // 1.2 s
            damping[i].prepare (sr);
            damping[i].setCutoff (5500.0f);
        }
        reset();
    }
    void reset()
    {
        predelay.reset();
        low.reset();
        for (auto& d : diffusers)
            d.reset();
        for (auto& l : lines)
            l.reset();
        for (auto& f : damping)
            f.reset();
    }
    StereoSample process (float x)
    {
        float in = predelay.read (0.015f * sampleRate);
        predelay.push (low.highpass (x));
        for (std::size_t i = 0; i < diffusers.size(); ++i)
        {
            const float delayed = diffusers[i].read (std::round ((i == 0 ? 0.0047f : 0.0031f) * sampleRate));
            const float y = delayed - 0.6f * in;
            diffusers[i].push (in + 0.6f * y);
            in = y;
        }
        std::array<float, size> out;
        float sum = 0.0f;
        for (std::size_t i = 0; i < size; ++i)
        {
            out[i] = decay[i] * damping[i].lowpass (lines[i].read (length[i]));
            sum += out[i];
        }
        StereoSample wet;
        for (std::size_t i = 0; i < size; ++i)
        {
            lines[i].push (in + out[i] - 0.25f * sum);
            wet.left += (i & 1) != 0 ? -out[i] : out[i];
            wet.right += (i & 2) != 0 ? -out[i] : out[i];
        }
        return { 0.35f * wet.left, 0.35f * wet.right };
    }

private:
    static constexpr std::size_t size = 8;
    static constexpr std::array<float, size> milliseconds { 17.3f, 20.9f, 24.7f, 28.1f, 31.9f, 35.3f, 38.9f, 42.7f };
    DelayLine predelay;
    OnePole low;
    std::array<DelayLine, 2> diffusers;
    std::array<DelayLine, size> lines;
    std::array<OnePole, size> damping;
    std::array<float, size> length {}, decay {};
    float sampleRate = 44100.0f;
};
} // namespace taqueria
