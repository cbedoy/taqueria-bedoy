// Comal: input saturation feeding a tape-style delay.
#pragma once

#include "dsp/Dsp.h"

#include <array>

namespace taqueria
{
struct ComalSettings
{
    float heat = 0.35f;       // 0..1
    float toneHz = 5000.0f;   // low-pass inside the feedback loop
    float delaySeconds = 0.35f;
    float feedback = 0.4f;    // 0..0.95
    float wobble = 0.2f;      // 0..1
    float mix = 0.3f;         // 0..1
    float outputDb = 0.0f;
};

class ComalEngine
{
public:
    static constexpr float maxDelaySeconds = 4.0f;

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        for (auto& c : channels)
        {
            c.line.prepare ((std::size_t) ((maxDelaySeconds + 0.05f) * sampleRate));
            c.tone.prepare (sampleRate);
            c.rumble.prepare (sampleRate);
            c.rumble.setCutoff (70.0f);
        }
        delay.prepare (sampleRate, 0.08f); // slow enough to bend the pitch like a tape motor
        for (auto* s : { &heat, &feedback, &wobble, &mix, &output })
            s->prepare (sampleRate, 0.02f);
        reset();
    }

    void reset()
    {
        for (auto& c : channels)
        {
            c.line.reset();
            c.tone.reset();
            c.rumble.reset();
            c.saturator.reset();
        }
        wow = flutter = 0.0f;
        needsSnap = true;
    }

    void set (const ComalSettings& s)
    {
        target = s;
        target.delaySeconds = std::clamp (s.delaySeconds, 0.001f, maxDelaySeconds);
        target.feedback = std::clamp (s.feedback, 0.0f, 0.95f);
        outputGain = dbToGain (s.outputDb);
        for (auto& c : channels)
            c.tone.setCutoff (s.toneHz);
        if (needsSnap)
        {
            heat.snap (target.heat);
            delay.snap (target.delaySeconds);
            feedback.snap (target.feedback);
            wobble.snap (target.wobble);
            mix.snap (target.mix);
            output.snap (outputGain);
            needsSnap = false;
        }
    }

    // Pass nullptr as `right` for mono.
    void process (float* left, float* right, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const float h = heat.next (target.heat);
            const float drive = dbToGain (30.0f * h);
            const float makeUp = 1.0f / std::sqrt (drive);
            const float hot = std::min (1.0f, 4.0f * h); // fully clean at zero heat
            const float d = delay.next (target.delaySeconds);
            const float fb = feedback.next (target.feedback);
            const float wob = wobble.next (target.wobble);
            const float wet = mix.next (target.mix);
            const float gain = output.next (outputGain);

            wow = wrapPhase (wow + 0.55f / sampleRate);
            flutter = wrapPhase (flutter + 6.3f / sampleRate);

            for (int ch = 0; ch < (right != nullptr ? 2 : 1); ++ch)
            {
                auto& c = channels[(std::size_t) ch];
                float& io = (ch == 0 ? left : right)[n];
                const float x = finiteOrZero (io);

                const float saturated = c.saturator.process (x * drive) * makeUp;
                const float dry = x + hot * (saturated - x);

                const float offset = 0.23f * (float) ch; // slightly different motors per side
                const float drift = 0.0025f * (1.0f + std::sin (twoPi * (wow + offset)))
                                  + 0.00012f * (1.0f + std::sin (twoPi * (flutter + offset)));
                const float echo = c.line.read ((d + wob * drift) * sampleRate);
                const float shaped = c.rumble.highpass (c.tone.lowpass (echo));
                c.line.push (dry + std::tanh (fb * shaped));

                io = gain * (dry + wet * (echo - dry));
            }
        }
    }

private:
    struct Channel
    {
        DelayLine line;
        OnePole tone, rumble;
        TanhSaturator saturator;
    };

    std::array<Channel, 2> channels;
    ComalSettings target;
    Smoothed heat, delay, feedback, wobble, mix, output;
    float sampleRate = 44100.0f, outputGain = 1.0f, wow = 0.0f, flutter = 0.0f;
    bool needsSnap = true;
};
} // namespace taqueria
