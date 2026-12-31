// Milpa: three Euclidean lanes growing together, like corn, beans and squash.
// The pattern is a pure function of the settings and the song position, so the
// same seed always plays the same music, wherever playback starts.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace taqueria
{
inline bool euclidHit (int pulses, int steps, int index)
{
    return (index * std::min (pulses, steps)) % steps < std::min (pulses, steps);
}

struct MilpaSettings
{
    struct Lane { int pulses = 4, steps = 16, octave = 0; };
    // Corn (low), beans (melody), squash (long notes).
    std::array<Lane, 3> lanes { Lane { 5, 16, -1 }, Lane { 7, 12, 1 }, Lane { 2, 16, 0 } };
    int root = 0;   // 0 = C
    int scale = 0;
    double stepBeats = 0.25;
    float gate = 0.6f;
    int seed = 1;
    float mutation = 0.1f; // chance that a step differs on each pass
};

class MilpaEngine
{
public:
    static const std::vector<std::vector<int>>& scales()
    {
        static const std::vector<std::vector<int>> all {
            { 0, 2, 4, 5, 7, 9, 11 }, // Major
            { 0, 2, 3, 5, 7, 8, 10 }, // Minor
            { 0, 2, 3, 5, 7, 9, 10 }, // Dorian
            { 0, 1, 3, 5, 7, 8, 10 }, // Phrygian
            { 0, 2, 3, 5, 7, 8, 11 }, // Harmonic Minor
            { 0, 3, 5, 7, 10 },       // Minor Pentatonic
            { 0, 2, 4, 7, 9 },        // Major Pentatonic
        };
        return all;
    }

    // emit (int sampleOffset, bool isNoteOn, int note, float velocity)
    template <typename Emit>
    void process (const MilpaSettings& s, bool playing, double startBeat, double bpm,
                  double sampleRate, int numSamples, Emit&& emit)
    {
        if (! playing)
        {
            releaseAll (0, emit);
            running = false;
            return;
        }

        const double beatsPerSample = std::max (1.0, bpm) / (60.0 * sampleRate);
        const double endBeat = startBeat + numSamples * beatsPerSample;
        const bool jumped = ! running || std::abs (startBeat - expectedBeat) > 0.01;
        if (jumped)
            releaseAll (0, emit);
        // Continuing from a step counter means rounding can never skip or repeat a step.
        if (jumped || std::abs (s.stepBeats - lastStepBeats) > 1.0e-9)
            nextStep = (std::int64_t) std::ceil (startBeat / s.stepBeats - 1.0e-6);

        const auto offsetOf = [&] (double beat)
        {
            return std::clamp ((int) ((beat - startBeat) / beatsPerSample), 0, std::max (0, numSamples - 1));
        };

        for (; (double) nextStep * s.stepBeats < endBeat; ++nextStep)
        {
            const double beat = (double) nextStep * s.stepBeats;
            releaseDue (beat, offsetOf, emit);
            for (int lane = 0; lane < 3; ++lane)
                playStep (s, lane, nextStep, beat, offsetOf (beat), emit);
        }
        releaseDue (endBeat, offsetOf, emit);

        running = true;
        expectedBeat = endBeat;
        lastStepBeats = s.stepBeats;
    }

    void reset()
    {
        for (auto& a : active)
            a.note = -1;
        running = false;
    }

private:
    struct Active { int note = -1; double endBeat = 0.0; };

    static std::uint64_t mix (std::uint64_t x)
    {
        x += 0x9e3779b97f4a7c15ull;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
        return x ^ (x >> 31);
    }

    static int nearestInScale (int semitone, const std::vector<int>& scale)
    {
        int best = scale.front();
        for (int note : scale)
            if (std::abs (note - semitone) < std::abs (best - semitone))
                best = note;
        return best;
    }

    static int pitchFor (const MilpaSettings& s, int lane, std::uint64_t random)
    {
        const auto& scale = scales()[(std::size_t) std::clamp (s.scale, 0, (int) scales().size() - 1)];
        int semitone = 0;
        if (lane == 0) // corn: mostly the root, some fifths and octaves
        {
            constexpr int choices[] { 0, 0, 0, 7, 12, 0, 7, 0 };
            const int c = choices[random % 8];
            semitone = c >= 12 ? c : nearestInScale (c, scale);
        }
        else if (lane == 1) // beans: climb anywhere in the scale
        {
            const auto degree = (int) (random % (scale.size() + 3));
            const auto size = (int) scale.size();
            semitone = scale[(std::size_t) (degree % size)] + 12 * (degree / size);
        }
        else // squash: thirds, fifths and sevenths
        {
            constexpr int choices[] { 3, 7, 10, 7 };
            semitone = nearestInScale (choices[random % 4], scale);
        }
        return std::clamp (48 + s.root + 12 * s.lanes[(std::size_t) lane].octave + semitone, 0, 127);
    }

    template <typename Emit>
    void playStep (const MilpaSettings& s, int lane, std::int64_t step, double beat, int offset, Emit& emit)
    {
        const auto& l = s.lanes[(std::size_t) lane];
        const std::int64_t steps = std::max (1, l.steps);
        const std::int64_t index = ((step % steps) + steps) % steps;
        if (! euclidHit (l.pulses, (int) steps, (int) index))
            return;

        const std::int64_t pass = (step - index) / steps;
        const auto base = mix (mix ((std::uint64_t) s.seed * 8u + (std::uint64_t) lane) + (std::uint64_t) index);
        const auto varied = mix (base + (std::uint64_t) pass);
        const bool mutate = (float) (varied % 1000) < 1000.0f * s.mutation;
        const auto random = mutate ? mix (varied) : base;

        const int note = pitchFor (s, lane, random >> 8);
        constexpr float loudness[] { 0.85f, 0.6f, 0.5f };
        const float velocity = loudness[lane] + (index == 0 ? 0.1f : 0.0f) + 0.001f * (float) ((random >> 40) % 100) * 0.5f;

        auto& mine = active[(std::size_t) lane];
        if (mine.note >= 0)
            release (mine, offset, emit);
        for (const auto& other : active) // another lane already holds this note
            if (other.note == note)
                return;

        const double length = s.stepBeats * std::clamp (s.gate, 0.05f, 1.0f) * (lane == 2 ? 4.0 : 1.0);
        mine = { note, beat + length };
        emit (offset, true, note, std::min (velocity, 1.0f));
    }

    template <typename Emit>
    static void release (Active& a, int offset, Emit& emit)
    {
        emit (offset, false, a.note, 0.0f);
        a.note = -1;
    }

    template <typename Emit>
    void releaseAll (int offset, Emit& emit)
    {
        for (auto& a : active)
            if (a.note >= 0)
                release (a, offset, emit);
    }

    template <typename Offset, typename Emit>
    void releaseDue (double beat, const Offset& offsetOf, Emit& emit)
    {
        for (auto& a : active)
            if (a.note >= 0 && a.endBeat <= beat)
                release (a, offsetOf (a.endBeat), emit);
    }

    std::array<Active, 3> active;
    bool running = false;
    double expectedBeat = 0.0, lastStepBeats = 0.0;
    std::int64_t nextStep = 0;
};
} // namespace taqueria
