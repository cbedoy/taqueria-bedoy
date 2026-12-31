// Trompo: a polyphonic synth whose oscillators orbit the played note, moving in
// both pitch and stereo position, like meat turning on the spit.
#pragma once

#include "dsp/Dsp.h"

#include <array>
#include <cstdint>

namespace taqueria
{
struct TrompoSettings
{
    float shape = 0.0f;    // 0 saw .. 1 square
    float spread = 0.35f;  // orbit size: detune and stereo width
    float spinHz = 0.25f;  // orbit speed
    float sub = 0.3f;
    float cutoffHz = 2500.0f;
    float resonance = 0.2f;
    float filterEnv = 0.3f; // 0..1 = 0..5 octaves
    Envelope::Settings env;
    float outputDb = -6.0f;
};

class TrompoEngine
{
public:
    static constexpr int numVoices = 8, numOscs = 5;

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        gain.prepare (sampleRate, 0.02f);
        gain.snap (dbToGain (settings.outputDb));
        reset();
    }

    void reset()
    {
        for (auto& v : voices)
        {
            v.env.reset();
            v.note = -1;
            v.held = v.sustained = false;
        }
        pedal = false;
        bend = 0.0f;
    }

    void set (const TrompoSettings& s)
    {
        settings = s;
        for (auto& v : voices)
            v.env.configure (s.env, sampleRate);
    }

    void noteOn (int note, float velocity)
    {
        auto& v = findVoice (note);
        if (! v.env.isActive())
        {
            v.left.reset();
            v.right.reset();
            // Scatter the phases only as far as the orbit is wide: scattered oscillators
            // at the same pitch would cancel each other out.
            for (int i = 0; i < numOscs; ++i)
                v.phase[(std::size_t) i] = wrapPhase (0.618034f * settings.spread * (float) i);
            v.subPhase = 0.0f;
            v.orbit = 0.0f;
        }
        v.note = note;
        v.velocity = velocity;
        v.held = true;
        v.sustained = false;
        v.age = ++clock;
        v.env.noteOn();
    }

    void noteOff (int note)
    {
        for (auto& v : voices)
            if (v.held && v.note == note)
            {
                v.held = false;
                if (pedal) v.sustained = true;
                else v.env.noteOff();
            }
    }

    void setPedal (bool down)
    {
        pedal = down;
        if (! down)
            for (auto& v : voices)
                if (v.sustained)
                {
                    v.sustained = false;
                    v.env.noteOff();
                }
    }

    void setBend (float semitones) { bend = semitones; }

    void releaseAll()
    {
        pedal = false;
        for (auto& v : voices)
        {
            v.held = v.sustained = false;
            v.env.noteOff();
        }
    }

    int activeVoices() const
    {
        return (int) std::count_if (voices.begin(), voices.end(), [] (const Voice& v) { return v.env.isActive(); });
    }

    // Overwrites both buffers.
    void render (float* left, float* right, int numSamples)
    {
        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);

        for (auto& v : voices)
            if (v.env.isActive())
                renderVoice (v, left, right, numSamples);

        const float targetGain = dbToGain (settings.outputDb);
        for (int n = 0; n < numSamples; ++n)
        {
            const float g = gain.next (targetGain);
            left[n] = g * std::tanh (left[n]);
            right[n] = g * std::tanh (right[n]);
        }
    }

private:
    struct Voice
    {
        Envelope env;
        SvfLowpass left, right;
        std::array<float, numOscs> phase {}, step {}, panL {}, panR {};
        float subPhase = 0.0f, subStep = 0.0f, orbit = 0.0f, velocity = 0.0f;
        int note = -1;
        bool held = false, sustained = false;
        std::uint64_t age = 0;
    };

    Voice& findVoice (int note)
    {
        // Same note again, then a free voice, then the oldest released one, then the oldest.
        for (auto& v : voices)
            if (v.env.isActive() && v.note == note)
                return v;
        for (auto& v : voices)
            if (! v.env.isActive())
                return v;
        Voice* oldest = nullptr;
        for (auto& v : voices)
            if (v.env.isReleasing() && (oldest == nullptr || v.age < oldest->age))
                oldest = &v;
        if (oldest == nullptr)
            oldest = &*std::min_element (voices.begin(), voices.end(),
                                         [] (const Voice& a, const Voice& b) { return a.age < b.age; });
        return *oldest;
    }

    static float blep (float p, float dt)
    {
        if (p < dt) { p /= dt; return p + p - p * p - 1.0f; }
        if (p > 1.0f - dt) { p = (p - 1.0f) / dt; return p * p + p + p + 1.0f; }
        return 0.0f;
    }

    void updateControls (Voice& v)
    {
        const float semitones = (float) v.note - 69.0f + bend;
        const float hz = 440.0f * std::exp2 (semitones / 12.0f);
        v.orbit = wrapPhase (v.orbit + settings.spinHz * (float) controlInterval / sampleRate);

        for (int i = 0; i < numOscs; ++i)
        {
            const auto o = (std::size_t) i;
            const float angle = twoPi * (v.orbit + (float) i / (float) numOscs);
            const float cents = 35.0f * settings.spread * std::sin (angle);
            v.step[o] = std::min (0.45f, hz * std::exp2 (cents / 1200.0f) / sampleRate);
            const float pan = 0.25f * pi * (1.0f + settings.spread * std::cos (angle));
            v.panL[o] = std::cos (pan);
            v.panR[o] = std::sin (pan);
        }
        v.subStep = std::min (0.45f, 0.5f * hz / sampleRate);

        const float octaves = 5.0f * settings.filterEnv * v.env.current() + 0.3f * ((float) v.note - 60.0f) / 12.0f;
        const float cutoff = settings.cutoffHz * std::exp2 (octaves);
        v.left.set (cutoff, settings.resonance, sampleRate);
        v.right.set (cutoff, settings.resonance, sampleRate);
    }

    void renderVoice (Voice& v, float* left, float* right, int numSamples)
    {
        for (int n = 0; n < numSamples && v.env.isActive(); ++n)
        {
            if (n % controlInterval == 0)
                updateControls (v);

            float l = 0.0f, r = 0.0f;
            for (std::size_t o = 0; o < numOscs; ++o)
            {
                const float dt = v.step[o];
                const float p = v.phase[o] = wrapPhase (v.phase[o] + dt);
                const float edge = blep (p, dt);
                const float saw = 2.0f * p - 1.0f - edge;
                const float square = (p < 0.5f ? 1.0f : -1.0f) + edge - blep (wrapPhase (p + 0.5f), dt);
                const float x = saw + settings.shape * (0.7f * square - saw);
                l += x * v.panL[o];
                r += x * v.panR[o];
            }
            v.subPhase = wrapPhase (v.subPhase + v.subStep);
            const float sub = 1.4f * settings.sub * std::sin (twoPi * v.subPhase);
            const float amp = 0.22f * v.env.next() * (0.25f + 0.75f * v.velocity);
            left[n] += amp * v.left.process (0.6f * l + sub);
            right[n] += amp * v.right.process (0.6f * r + sub);
        }
    }

    static constexpr int controlInterval = 8;
    std::array<Voice, numVoices> voices;
    TrompoSettings settings;
    Smoothed gain;
    float sampleRate = 44100.0f, bend = 0.0f;
    bool pedal = false;
    std::uint64_t clock = 0;
};
} // namespace taqueria
