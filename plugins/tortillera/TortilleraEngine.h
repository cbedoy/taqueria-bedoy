// Tortillera: a feed-forward, stereo-linked compressor that works in decibels.
//
//   input -> low cut -> level -> peak hold -> gain curve -> ballistics -> gain
//
// The peak hold keeps the level flat between the peaks of a low note, so fast
// settings do not turn bass into distortion. There is no lookahead or latency.
#pragma once

#include "dsp/Dsp.h"

#include <array>
#include <cstdint>

namespace taqueria
{
struct TortilleraSettings
{
    enum Character { clean, punchy, smooth, smashed };

    int character = clean;
    float thresholdDb = -18.0f;
    float ratio = 3.0f;           // 1..20
    float kneeDb = 6.0f;          // total width, centred on the threshold
    float attack = 0.01f;         // seconds to cover 63% of the way, in dB
    float release = 0.15f;
    bool autoRelease = false;     // ignores `release`
    float lowCutHz = 20.0f;       // only for the detector
    bool autoGain = true;
    float makeupDb = 0.0f;
    float mix = 1.0f;
};

// Decibels of gain reduction for a steady level. `slope` is 1 - 1/ratio.
inline float gainReductionDb (float levelDb, float thresholdDb, float slope, float kneeDb)
{
    const float over = levelDb - thresholdDb;
    if (over <= -0.5f * kneeDb)
        return 0.0f;
    if (over >= 0.5f * kneeDb)
        return slope * over;
    const float x = over + 0.5f * kneeDb;
    return slope * x * x / (2.0f * kneeDb);
}

// Largest of the last `window` values. Constant cost on average.
class SlidingMax
{
public:
    void prepare (std::size_t maxWindow)
    {
        std::size_t size = 8;
        while (size < maxWindow + 2)
            size *= 2;
        entries.assign (size, {});
        mask = size - 1;
        reset();
    }
    void reset() { head = tail = now = 0; }
    float next (float x, std::size_t window)
    {
        window = std::clamp<std::size_t> (window, 1, mask);
        while (tail != head && entries[(tail - 1) & mask].value <= x)
            --tail;
        entries[tail++ & mask] = { x, now };
        while (now - entries[head & mask].time >= window)
            ++head;
        ++now;
        return entries[head & mask].value;
    }

private:
    struct Entry { float value = 0.0f; std::uint64_t time = 0; };
    std::vector<Entry> entries = std::vector<Entry> (8);
    std::uint64_t head = 0, tail = 0, now = 0;
    std::size_t mask = 7;
};

// Second-order Butterworth high-pass (trapezoidal state-variable form).
class SvfHighpass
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
    float process (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return x - k * v1 - v2;
    }

private:
    static constexpr float k = 1.41421356f;
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
};

class TortilleraEngine
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        hold.prepare ((std::size_t) (0.02f * sampleRate) + 1);
        for (auto* s : { &threshold, &slope, &knee, &makeup, &mix, &autoAmount, &drive, &bias, &colour, &rms })
            s->prepare (sampleRate, 0.02f);
        lowCut.prepare (sampleRate / (float) tick, 0.02f);
        baseGain.prepare (sampleRate, 0.03f);
        learnedGain.prepare (sampleRate, 0.1f);
        averaging = coefficient (0.01);
        for (auto& channel : channels)
        {
            channel.dryWeight.prepare (sampleRate);
            channel.wetWeight.prepare (sampleRate);
            channel.dc.prepare (sampleRate);
            channel.dc.setCutoff (8.0f);
        }
        reset();
    }

    void reset()
    {
        for (auto& channel : channels)
        {
            channel.filter.reset();
            channel.dryWeight.reset();
            channel.wetWeight.reset();
            channel.dc.reset();
            channel.saturator.reset();
            channel.lastDriven = 0.0f;
            channel.meanSquare = 0.0;
        }
        hold.reset();
        reduction = onset = memory = 0.0;
        meter = 0.0f;
        learned = {};
        dryPower = wetPower = levelSum = 0.0;
        counter = 0;
        needsSnap = true;
    }

    void set (const TortilleraSettings& s)
    {
        type = characters()[(std::size_t) std::clamp (s.character, 0, 3)];
        thresholdTarget = std::clamp (s.thresholdDb, -80.0f, 0.0f);
        slopeTarget = type.slope * (1.0f - 1.0f / std::clamp (s.ratio, 1.0f, 100.0f));
        kneeTarget = std::clamp (s.kneeDb, 0.0f, 40.0f) + type.extraKnee;
        makeupTarget = std::clamp (s.makeupDb, -60.0f, 40.0f);
        mixTarget = std::clamp (s.mix, 0.0f, 1.0f);
        autoTarget = s.autoGain ? 1.0f : 0.0f;
        lowCutTarget = std::clamp (s.lowCutHz, 5.0f, 2000.0f);
        window = (std::size_t) (type.holdSeconds * sampleRate);

        // Two equal poles in a row take 2.146 time constants to reach 63%.
        const double attack = std::clamp (s.attack, 0.00002f, 1.0f);
        attackCoeff = coefficient (type.twoStageAttack ? attack / 2.146 : attack);

        double release = std::clamp (s.release, 0.005f, 5.0f), slowRelease = 5.0 * release;
        memoryDepth = type.memoryDepth;
        if (s.autoRelease)
        {
            // Short peaks recover quickly; long compression recovers slowly.
            release = type.autoRelease;
            slowRelease = 16.0 * release;
            memoryDepth = 0.75;
        }
        releaseCoeff = coefficient (release);
        memoryCharge = coefficient (0.5);
        memoryRelease = coefficient (slowRelease);

        if (needsSnap)
        {
            threshold.snap (thresholdTarget);
            slope.snap (slopeTarget);
            knee.snap (kneeTarget);
            makeup.snap (makeupTarget);
            mix.snap (mixTarget);
            autoAmount.snap (autoTarget);
            drive.snap (type.drive);
            bias.snap (type.bias);
            colour.snap (type.colour);
            rms.snap (type.rms);
            lowCut.snap (lowCutTarget);
            for (auto& channel : channels)
            {
                channel.filter.set (lowCutTarget, sampleRate);
                channel.saturator.process (type.bias); // start at rest
            }
            updateGain (thresholdTarget, slopeTarget, kneeTarget);
            baseGain.snap (baseTarget);
            learnedGain.snap (learnedTarget);
            needsSnap = false;
        }
    }

    // Pass nullptr as `right` for mono.
    void process (float* left, float* right, int numSamples)
    {
        const std::size_t numChannels = right != nullptr ? 2 : 1;
        const std::array<float*, 2> io { left, right };
        const float meterDecay = std::exp (-1.0f / (0.12f * sampleRate));

        for (int n = 0; n < numSamples; ++n)
        {
            const float t = threshold.next (thresholdTarget), s = slope.next (slopeTarget), w = knee.next (kneeTarget);
            const float averaged = rms.next (type.rms);

            // The loudest channel drives both, so the stereo image does not move.
            std::array<float, 2> x {};
            float level = 0.0f;
            for (std::size_t ch = 0; ch < numChannels; ++ch)
            {
                auto& channel = channels[ch];
                x[ch] = std::clamp (finiteOrZero (io[ch][n]), -64.0f, 64.0f);
                const float side = channel.filter.process (x[ch]);
                channel.meanSquare += averaging * (square (side) - channel.meanSquare);
                const float peak = std::abs (side);
                const auto mean = (float) std::sqrt (2.0 * channel.meanSquare); // equals the peak on a sine
                level = std::max (level, peak + averaged * (mean - peak));
            }
            const float levelDb = toDb (hold.next (level, window));
            const float gr = follow (gainReductionDb (levelDb, t, s, w));
            meter = std::max (gr, meter * meterDecay);

            // Bring the pressed signal back to its usual level, colour it, then
            // correct what the estimate missed.
            const float base = baseDb = baseGain.next (baseTarget), extra = learnedGain.next (learnedTarget);
            const float inner = dbToGain (base - gr);
            const float outer = dbToGain (autoAmount.next (autoTarget) * (base + extra) - base + makeup.next (makeupTarget));
            const float d = drive.next (type.drive), b = bias.next (type.bias), amount = colour.next (type.colour);
            const float wetMix = mix.next (mixTarget);

            for (std::size_t ch = 0; ch < numChannels; ++ch)
            {
                auto& channel = channels[ch];
                const float pressed = channel.addColour (x[ch] * inner, d, b, amount);
                dryPower += square (channel.dryWeight.process (x[ch]));
                wetPower += square (channel.wetWeight.process (pressed));
                io[ch][n] = x[ch] + wetMix * (pressed * outer - x[ch]);
            }
            levelSum += levelDb;

            if (++counter == tick)
            {
                learn();
                updateGain (t, s, w);
                const float hz = lowCut.next (lowCutTarget);
                for (auto& channel : channels)
                    channel.filter.set (hz, sampleRate);
            }
        }
    }

    // Both in dB. The meter falls back slowly enough to be seen.
    float gainReduction() const { return (float) reduction; }
    float meterReading() const { return meter; }

private:
    static constexpr int tick = 32; // samples between slow updates

    struct Character
    {
        float slope;         // multiplies 1 - 1/ratio; above 1, louder input can come out quieter
        float extraKnee;     // dB
        float holdSeconds;   // half a cycle of the lowest note that stays clean
        float rms;           // 0: peak detector, 1: average level
        bool twoStageAttack; // starts gently, so the hit gets through before the press closes
        double memoryDepth;  // share of long compression that is released slowly
        double hurry;        // the release speeds up by this much per dB of reduction
        double autoRelease;  // fast part of the automatic release, seconds
        float drive, bias, colour;
    };
    static const std::array<Character, 4>& characters()
    {
        static constexpr std::array<Character, 4> all { {
            { 1.0f, 0.0f, 0.016f, 0.0f, false, 0.0, 0.0, 0.08, 0.5f, 0.0f, 0.0f },    // clean
            { 1.0f, 0.0f, 0.016f, 0.0f, true, 0.0, 0.0, 0.06, 0.7f, 0.0f, 1.0f },     // punchy
            { 1.0f, 10.0f, 0.016f, 1.0f, false, 0.5, 0.0, 0.12, 0.35f, 0.18f, 1.0f }, // smooth
            { 1.2f, 0.0f, 0.005f, 0.0f, false, 0.0, 0.15, 0.05, 2.0f, 0.1f, 1.0f },   // smashed
        } };
        return all;
    }

    // Roughly how loud a sound seems: less bass, more presence.
    struct Weight
    {
        void prepare (double sr)
        {
            low.prepare (sr);
            low.setCutoff (60.0f);
            high.prepare (sr);
            high.setCutoff (1500.0f);
        }
        void reset() { low.reset(); high.reset(); }
        float process (float x)
        {
            const float y = low.highpass (x);
            return y + 0.58f * high.highpass (y);
        }
        OnePole low, high;
    };

    struct Channel
    {
        // tanh whose anti-aliasing would dull the treble, because it averages two
        // samples. Put back the difference, except where the curve is flat.
        float addColour (float x, float driveGain, float offset, float amount)
        {
            const float driven = x * driveGain;
            const float centre = std::tanh (offset);
            const float bent = (saturator.process (driven + offset) - centre) / (1.0f - centre * centre);
            const float flat = std::tanh (std::max (std::abs (driven), std::abs (lastDriven)));
            const float treble = 0.5f * (driven - lastDriven) * (1.0f - flat * flat);
            lastDriven = driven;
            return x + amount * (dc.highpass (bent + treble - driven) / driveGain);
        }

        SvfHighpass filter;
        Weight dryWeight, wetWeight;
        OnePole dc;
        TanhSaturator saturator;
        float lastDriven = 0.0f;
        double meanSquare = 0.0;
    };

    static double square (float x) { return (double) x * x; }
    static float toDb (float gain) { return 8.68588964f * std::log (std::max (gain, 1.0e-6f)); }
    double coefficient (double seconds) const { return 1.0 - std::exp (-1.0 / (seconds * sampleRate)); }

    // Attack and release, in dB of gain reduction. It glides towards a target on
    // every path, so it never jumps, not even when the character changes.
    float follow (double target)
    {
        if (target > reduction)
        {
            onset = type.twoStageAttack ? std::max (onset, reduction) + attackCoeff * (target - std::max (onset, reduction)) : target;
            reduction += attackCoeff * (onset - reduction);
        }
        else
        {
            onset = target;
            const double floor = std::max (target, memoryDepth * memory);
            if (floor < reduction)
                reduction += std::min (1.0, releaseCoeff * (1.0 + type.hurry * reduction)) * (floor - reduction);
        }
        if (reduction > memory)
            memory += memoryCharge * (reduction - memory);
        else if (target < memory)
            memory += memoryRelease * (target - memory);
        return (float) reduction;
    }

    // Automatic gain, part one: average the loudness before and after, and the
    // level the detector sees, over the last few seconds that were not silent.
    void learn()
    {
        const double dry = dryPower / tick, level = levelSum / tick;
        const double wet = wetPower / tick * std::pow (10.0, -0.1 * baseDb); // before the estimated gain
        dryPower = wetPower = levelSum = 0.0;
        counter = 0;
        if (dry < 1.0e-6)
            return;
        const double step = tick / (double) sampleRate;
        learned.seconds = std::min (4.0, learned.seconds + step);
        const double weight = step / learned.seconds;
        learned.dry += weight * (dry - learned.dry);
        learned.wet += weight * (wet - learned.wet);
        learned.level += weight * (dry * level - learned.level);
    }

    // Part two: the curve at that level gives the gain at once when a control
    // moves; the measured loudness then corrects the rest.
    void updateGain (float t, float s, float w)
    {
        float correction = 0.0f;
        if (learned.seconds > 0.0)
        {
            const auto trust = (float) std::min (1.0, learned.seconds / 0.4);
            // When a control moves, assume that the estimate moved by the right amount.
            learned.wet *= std::pow (10.0, 0.1 * (learned.baseDb - gainReductionDb (learned.usualDb, t, s, w)));
            learned.usualDb = typicalDb + trust * ((float) (learned.level / learned.dry) - typicalDb);
            learned.baseDb = gainReductionDb (learned.usualDb, t, s, w);
            const double missed = 10.0 * std::log10 ((learned.dry + 1.0e-12) / (learned.wet + 1.0e-12)) - learned.baseDb;
            correction = trust * (float) std::clamp (missed, -12.0, 12.0);
        }
        else
            learned.baseDb = gainReductionDb (typicalDb, t, s, w);
        baseTarget = learned.baseDb;
        learnedTarget = correction;
    }

    static constexpr float typicalDb = -12.0f; // a usual track, until there is something to measure
    struct Learned { double seconds = 0.0, dry = 0.0, wet = 0.0, level = 0.0; float usualDb = typicalDb, baseDb = 0.0f; };

    std::array<Channel, 2> channels;
    SlidingMax hold;
    Character type = characters()[0];
    Learned learned;
    Smoothed threshold, slope, knee, makeup, mix, autoAmount, drive, bias, colour, rms, lowCut, baseGain, learnedGain;
    float thresholdTarget = 0.0f, slopeTarget = 0.0f, kneeTarget = 0.0f, makeupTarget = 0.0f, mixTarget = 1.0f,
          autoTarget = 1.0f, lowCutTarget = 20.0f, baseTarget = 0.0f, baseDb = 0.0f, learnedTarget = 0.0f;
    double attackCoeff = 1.0, releaseCoeff = 1.0, memoryDepth = 0.0, memoryCharge = 0.0, memoryRelease = 0.0, averaging = 1.0;
    double reduction = 0.0, onset = 0.0, memory = 0.0; // dB
    double dryPower = 0.0, wetPower = 0.0, levelSum = 0.0;
    float sampleRate = 44100.0f, meter = 0.0f;
    std::size_t window = 1;
    int counter = 0;
    bool needsSnap = true;
};
} // namespace taqueria
