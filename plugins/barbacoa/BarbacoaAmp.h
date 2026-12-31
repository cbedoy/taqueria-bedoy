// The bass amplifier: compressor, clean low band, driven high band, cabinet, chorus.
#pragma once

#include "dsp/Dsp.h"

namespace taqueria
{
struct AmpSound
{
    float driveDb = 12.0f;    // gain into the distortion with Drive at half
    float splitHz = 150.0f;   // below this the signal stays clean
    float low = 1.0f, high = 1.0f;
    float midHz = 600.0f, midDb = 0.0f;
    float presenceHz = 2500.0f, presenceDb = 0.0f;
    float cabinetHz = 5000.0f;
    float level = 1.0f;       // evens out loudness between tones
};

struct AmpControls { float drive = 0.5f, bright = 0.5f, low = 0.5f, compression = 0.5f, chorus = 0.0f, outputDb = -6.0f; };

class BassAmp
{
public:
    static constexpr int tickSamples = 16;

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        for (auto* s : { &driveGain, &lowGain, &highGain, &chorusMix, &outputGain })
            s->prepare (sampleRate, 0.02f);
        squeeze.prepare (sampleRate, 0.003f);
        rumble.prepare (sampleRate);
        rumble.setCutoff (70.0f);
        chorusLine.prepare ((std::size_t) (0.02f * sampleRate) + 8);
        attack = 1.0f - std::exp (-1.0f / (0.001f * sampleRate));
        release = 1.0f - std::exp (-1.0f / (0.14f * sampleRate));
        reset();
    }

    void reset()
    {
        for (auto* f : { &lowSplit, &highSplit, &cabinet1, &cabinet2 })
            f->reset();
        mid.reset();
        presence.reset();
        rumble.reset();
        saturator.reset();
        for (int i = 0; i < 2; ++i) // settle on the bias, so that silence in is silence out
            idle = saturator.process (bias);
        chorusLine.reset();
        detector = chorusPhase = 0.0f;
        squeezeTarget = 1.0f;
        fresh = true;
    }

    void set (const AmpSound& s, const AmpControls& c)
    {
        controls = c;
        const float tilt = 2.0f * c.bright - 1.0f;
        lowSplit.set (s.splitHz, 0.0f, sampleRate);
        highSplit.set (s.splitHz, 0.0f, sampleRate);
        mid.set (s.midHz, s.midDb, 0.8f, sampleRate);
        presence.set (s.presenceHz, s.presenceDb + 6.0f * tilt, 0.7f, sampleRate);
        cabinet1.set (s.cabinetHz * std::exp2 (1.3f * tilt), 0.25f, sampleRate);
        cabinet2.set (s.cabinetHz * 1.3f * std::exp2 (1.3f * tilt), 0.25f, sampleRate);
        driveTarget = dbToGain (s.driveDb + 18.0f * (2.0f * c.drive - 1.0f));
        lowTarget = s.low * dbToGain (12.0f * (2.0f * c.low - 1.0f));
        // Undo the loudness that the distortion adds to a typical note.
        highTarget = s.high * 0.35f / std::tanh (0.35f * driveTarget);
        outputTarget = dbToGain (c.outputDb);
        makeup = s.level * dbToGain (slope() * (typicalDb - thresholdDb));
        if (fresh)
        {
            driveGain.snap (driveTarget);
            lowGain.snap (lowTarget);
            highGain.snap (highTarget);
            chorusMix.snap (c.chorus);
            outputGain.snap (outputTarget);
            squeeze.snap (1.0f);
            fresh = false;
        }
    }

    // Once every tickSamples.
    void tick()
    {
        const float over = 20.0f * std::log10 (std::max (detector, 1.0e-6f)) - thresholdDb;
        squeezeTarget = dbToGain (-slope() * std::max (0.0f, over));
    }

    void process (float x, float neck, float& left, float& right)
    {
        const float loud = std::max (std::abs (x), std::abs (neck));
        detector += (loud > detector ? attack : release) * (loud - detector);
        const float squeezed = squeeze.next (squeezeTarget);
        x *= squeezed;

        const float low = lowSplit.process (squeezed * neck);
        float high = saturator.process (driveGain.next (driveTarget) * (x - highSplit.process (x)) + bias) - idle;
        high = presence.process (mid.process (rumble.highpass (high)));
        high = highGain.next (highTarget) * cabinet2.process (cabinet1.process (high));

        // The chorus only spreads the high band, so the lows stay solid and mono.
        chorusPhase = wrapPhase (chorusPhase + 0.6f / sampleRate);
        const float swing = 0.0018f * std::sin (twoPi * chorusPhase), wet = 0.7f * chorusMix.next (controls.chorus);
        const float a = chorusLine.read ((0.008f + swing) * sampleRate), b = chorusLine.read ((0.008f - swing) * sampleRate);
        chorusLine.push (high);
        const float dry = lowGain.next (lowTarget) * low + high;

        const float g = outputGain.next (outputTarget);
        left = g * limit (makeup * (dry + wet * a));
        right = g * limit (makeup * (dry + wet * b));
    }

private:
    static constexpr float thresholdDb = -18.0f, typicalDb = -5.0f;
    static constexpr float bias = 0.12f; // slight asymmetry adds even harmonics
    float slope() const { return 1.0f - 1.0f / (1.0f + 8.0f * controls.compression); }

    // Transparent below 0.7, never beyond 1.
    static float limit (float x)
    {
        const float a = std::abs (x);
        return a <= 0.7f ? x : std::copysign (0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f), x);
    }

    class Peak // peaking equalizer
    {
    public:
        void reset() { s1 = s2 = 0.0f; }
        void set (float hz, float db, float q, float sr)
        {
            const float w = twoPi * std::min (hz, 0.45f * sr) / sr, amp = std::pow (10.0f, db / 40.0f);
            const float alpha = std::sin (w) / (2.0f * q), scale = 1.0f / (1.0f + alpha / amp);
            b0 = (1.0f + alpha * amp) * scale;
            b1 = -2.0f * std::cos (w) * scale;
            b2 = (1.0f - alpha * amp) * scale;
            a2 = (1.0f - alpha / amp) * scale;
        }
        float process (float x)
        {
            const float y = b0 * x + s1;
            s1 = b1 * (x - y) + s2;
            s2 = b2 * x - a2 * y;
            return y;
        }

    private:
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a2 = 0.0f, s1 = 0.0f, s2 = 0.0f;
    };

    AmpControls controls;
    SvfLowpass lowSplit, highSplit, cabinet1, cabinet2;
    Peak mid, presence;
    OnePole rumble;
    TanhSaturator saturator;
    DelayLine chorusLine;
    Smoothed driveGain, lowGain, highGain, chorusMix, outputGain, squeeze;
    float sampleRate = 44100.0f, attack = 1.0f, release = 1.0f, detector = 0.0f, idle = 0.0f, squeezeTarget = 1.0f, chorusPhase = 0.0f;
    float driveTarget = 1.0f, lowTarget = 1.0f, highTarget = 1.0f, outputTarget = 1.0f, makeup = 1.0f;
    bool fresh = true;
};
} // namespace taqueria
