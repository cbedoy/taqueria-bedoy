// One bass string: a waveguide loop with a plucked excitation, a pickup and losses.
// It can also run as a synthesizer oscillator with the same pitch handling.
#pragma once

#include "dsp/Dsp.h"

#include <array>
#include <cstdint>

namespace taqueria
{
struct StringSound
{
    float pickPosition = 0.1f;   // where the string is struck, as a fraction of its length
    float pickupPosition = 0.15f;
    float attackHz = 5000.0f;    // sharpness of the attack at full velocity
    float noise = 0.2f;          // scrape of the pick or finger
    float snapCents = 6.0f;      // a hard pluck starts slightly sharp
    float level = 1.0f;          // evens out positions that pick up less of the string
    float sustain = 9.0f;        // seconds to fall 60 dB, for an open low string
    float brightDecay = 0.7f;    // the same around 2 kHz
    bool synth = false;
};

class BassString
{
public:
    static constexpr int tickSamples = 16;
    static constexpr int lowest = 21, highest = 91; // A0 to G6

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        loop.prepare ((std::size_t) (sampleRate / 17.0f) + 8);
        reset();
    }

    void reset()
    {
        loop.reset();
        filter.reset();
        stiffness.fill (0.0f);
        z = exc1 = exc2 = lastNoise = noiseLevel = 0.0f;
        phase = env = follower = 0.0f;
        active = held = choking = false;
    }

    bool isActive() const { return active; }
    float currentPitch() const { return pitch; }

    // Notes beyond the instrument move by octaves into its range.
    static int fold (int note)
    {
        while (note < lowest) note += 12;
        while (note > highest) note -= 12;
        return note;
    }

    void pluck (int note, float newVelocity, float newMute, const StringSound& newSound, float bend, std::uint32_t seed)
    {
        reset();
        sound = newSound;
        velocity = newVelocity;
        mute = newMute;
        pitch = target = (float) fold (note);
        glideStep = 0.0f;
        snap = 1.0f;
        random = seed * 2654435761u + 1u;
        strength = sound.level * velocity * (0.3f + 0.7f * velocity);
        noiseLevel = sound.noise * strength;
        active = held = true;
        fade = 1.0f;
        follower = 1.0f;
        update (bend);
        delay = delayTarget;
        delayStep = 0.0f;
        // The burst that turns silence into a plucked string lasts one period.
        excitationLength = period;
        excitationPosition = 0.0f;
    }

    // Moves the ringing string to another note, with a light tap to keep it alive.
    void slideTo (int note, float seconds, float newVelocity, float newMute)
    {
        target = (float) fold (note);
        glideStep = (target - pitch) / std::max (1.0f, seconds * sampleRate / (float) tickSamples);
        mute = newMute;
        held = true;
        strength = 0.3f * sound.level * newVelocity;
        excitationLength = period;
        excitationPosition = 0.0f;
    }

    void release() { held = false; }
    void choke() { choking = true; }

    // Once every tickSamples: pitch, losses and envelopes.
    void tick (float bend)
    {
        if (! active)
            return;
        if (glideStep != 0.0f)
        {
            pitch += glideStep;
            if ((glideStep > 0.0f) == (pitch >= target))
            {
                pitch = target;
                glideStep = 0.0f;
            }
        }
        snap *= std::exp (-(float) tickSamples / (0.045f * sampleRate));
        update (bend);
        delayStep = (delayTarget - delay) / (float) tickSamples;
        if (follower < 1.0e-6f && (sound.synth || excitationPosition >= excitationLength))
            active = false;
    }

    // Two pickups: the tone's own, and one near the neck that is rich in lows.
    struct Output { float bridge = 0.0f, neck = 0.0f; };

    Output next()
    {
        if (! active)
            return {};
        Output out = sound.synth ? nextOscillator() : nextString();
        if (choking)
        {
            fade -= 1.0f / (0.004f * sampleRate);
            if (fade <= 0.0f)
            {
                active = false;
                return {};
            }
            out.bridge *= fade;
            out.neck *= fade;
        }
        follower = std::max (std::abs (out.neck), follower * followerDecay);
        return out;
    }

private:
    static float lerpLog (float a, float b, float t) { return a * std::pow (b / a, t); }

    void update (float bend)
    {
        const float hz = 440.0f * std::exp2 ((pitch + bend + 0.01f * sound.snapCents * velocity * snap - 69.0f) / 12.0f);
        followerDecay = std::exp (-1.0f / (0.05f * sampleRate));
        period = sampleRate / hz;
        if (sound.synth)
            updateOscillator (hz);
        else
            updateLosses (hz);
    }

    // Finds the loop filter that gives the wanted decay at the fundamental and at a
    // high reference, then shortens the delay by the filter's own to stay in tune.
    void updateLosses (float hz)
    {
        float low = sound.sustain * std::pow (55.0f / hz, 0.4f), high = std::min (low, sound.brightDecay);
        const float m = std::clamp (mute, 0.0f, 1.0f);
        low = lerpLog (low, 0.16f, m);
        high = lerpLog (high, 0.03f, m);
        if (! held)
        {
            low = std::min (low, 0.12f);
            high = std::min (high, 0.05f);
        }

        const double w = twoPi * hz / sampleRate;
        const double reference = std::min (0.4 * sampleRate, std::max (2000.0, 4.0 * hz));
        const double c = std::cos (twoPi * reference / sampleRate);
        const double r = std::pow (10.0, -3.0 / hz * (1.0 / high - 1.0 / (low * 1.0001)));
        const double b = (1.0 - r * r * c) / std::max (1.0e-9, 1.0 - r * r);
        double a = std::min (0.97, b - std::sqrt (std::max (0.0, b * b - 1.0)));

        // Stiffness: high partials travel faster, which gives thick strings their growl.
        const double stretch = std::max (1.0, 0.0125 * period); // inharmonicity of about 0.0001
        const double k = (1.0 - stretch) / (1.0 + stretch);
        stiffnessCoeff = (float) k;
        const double stiffnessDelay = sections * (1.0 - 2.0 * std::atan2 (k * std::sin (w), 1.0 + k * std::cos (w)) / w);

        double filterDelay = 0.0;
        for (;; a *= 0.7) // very high notes leave little room for the filter
        {
            filterDelay = std::atan2 (a * std::sin (w), 1.0 - a * std::cos (w)) / w + stiffnessDelay;
            if (period - filterDelay >= 3.0 || a < 0.01)
                break;
        }
        const double magnitude = (1.0 - a) / std::sqrt (1.0 + a * a - 2.0 * a * std::cos (w));
        gain = (float) std::min (0.99995, std::pow (10.0, -3.0 / (hz * low)) / magnitude);
        openness = (float) (1.0 - a);
        delayTarget = (float) (period - filterDelay);
        attackCoeff = 1.0f - std::exp (-twoPi * std::min (0.4f, sound.attackHz * std::exp2 (3.0f * (velocity - 1.0f)) * (1.0f - 0.5f * m) / sampleRate));
        noiseDecay = std::exp (-1.0f / (0.003f * sampleRate));
    }

    Output nextString()
    {
        float x = 0.0f;
        if (excitationPosition < excitationLength)
        {
            // An ideal pluck is a triangle, so its velocity is this two-level pulse.
            x = strength * (excitationPosition < sound.pickPosition * excitationLength ? 1.0f - sound.pickPosition : -sound.pickPosition);
            excitationPosition += 1.0f;
        }
        random = random * 1664525u + 1013904223u;
        const float white = (float) (std::int32_t) random * (1.0f / 2147483648.0f);
        x += noiseLevel * (white - lastNoise);
        lastNoise = white;
        noiseLevel *= noiseDecay;
        exc1 += attackCoeff * (x - exc1);
        exc2 += attackCoeff * (exc1 - exc2);

        delay += delayStep;
        z += openness * (loop.read (delay) - z);
        float y = gain * z;
        for (auto& state : stiffness)
        {
            const float v = y - stiffnessCoeff * state;
            y = stiffnessCoeff * v + state;
            state = v;
        }
        const float s = y + exc2;
        const Output out { s - loop.read (sound.pickupPosition * delay), 0.7f * (s - loop.read (0.35f * delay)) };
        loop.push (s);
        return out;
    }

    void updateOscillator (float hz)
    {
        step = std::min (0.45f, hz / sampleRate);
        const float decay = lerpLog (0.5f, 0.08f, mute), seconds = held ? decay : 0.03f;
        const float floorLevel = held ? 0.45f * (1.0f - mute) : 0.0f;
        env = snap > 0.999f ? 1.0f : env + (1.0f - std::exp (-(float) tickSamples / (seconds * sampleRate))) * (floorLevel - env);
        const float octaves = env * (1.5f + 3.0f * velocity) * (1.0f - 0.4f * mute);
        filter.set (110.0f * std::sqrt (hz / 55.0f) * std::exp2 (octaves), 0.35f, sampleRate);
        const float loud = held ? 0.45f + 0.55f * env : env;
        levelTarget = (0.3f + 0.7f * velocity) * loud;
        smoothing = 1.0f - std::exp (-1.0f / (0.0015f * sampleRate));
        delayTarget = delay = 0.0f;
        if (glideStep == 0.0f && snap > 0.999f)
            level = 0.0f;
    }

    static float blep (float p, float dt)
    {
        if (p < dt) { p /= dt; return p + p - p * p - 1.0f; }
        if (p > 1.0f - dt) { p = (p - 1.0f) / dt; return p * p + p + p + 1.0f; }
        return 0.0f;
    }

    Output nextOscillator()
    {
        phase = wrapPhase (phase + step);
        const float saw = 2.0f * phase - 1.0f - blep (phase, step);
        const float square = (phase < 0.5f ? 1.0f : -1.0f) + blep (phase, step) - blep (wrapPhase (phase + 0.5f), step);
        level += smoothing * (levelTarget - level);
        const float out = level * filter.process (0.7f * saw + 0.4f * square + 0.5f * std::sin (twoPi * phase));
        return { out, out };
    }

    static constexpr int sections = 8;
    StringSound sound;
    std::array<float, sections> stiffness {}; // all-pass states
    float stiffnessCoeff = 0.0f;
    DelayLine loop;
    SvfLowpass filter;
    float sampleRate = 44100.0f;
    bool active = false, held = false, choking = false;
    float pitch = 40.0f, target = 40.0f, glideStep = 0.0f, velocity = 0.0f, strength = 0.0f, mute = 0.0f, snap = 0.0f;
    float period = 100.0f, delay = 100.0f, delayTarget = 100.0f, delayStep = 0.0f, gain = 0.0f, openness = 1.0f, z = 0.0f;
    float excitationLength = 0.0f, excitationPosition = 0.0f, attackCoeff = 1.0f, exc1 = 0.0f, exc2 = 0.0f;
    float noiseLevel = 0.0f, noiseDecay = 0.0f, lastNoise = 0.0f, fade = 1.0f, follower = 0.0f, followerDecay = 0.0f;
    float phase = 0.0f, step = 0.0f, env = 0.0f, level = 0.0f, levelTarget = 0.0f, smoothing = 1.0f;
    std::uint32_t random = 1;
};
} // namespace taqueria
