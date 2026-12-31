// Pozole: a whole vocal chain in one pot.
//
// low cut -> tuning -> gate -> de-esser -> compressor -> grit -> tone
//         -> doubler + echo + reverb -> output with a soft ceiling
#pragma once

#include "VocalSpace.h"
#include "VocalTuner.h"

namespace taqueria
{
struct PozoleSettings
{
    float lowCutHz = 90.0f;
    float gateDb = -80.0f;    // -80 = off
    TunerSettings tuner;
    float deEss = 0.35f;      // 0..1
    float compress = 0.4f;    // 0..1
    float grit = 0.1f;        // 0..1
    float bodyDb = 0.0f, presenceDb = 0.0f, airDb = 0.0f;
    float width = 0.0f;       // 0..1
    float echo = 0.0f;        // 0..1
    float echoSeconds = 0.375f;
    float reverb = 0.1f;      // 0..1
    float outputDb = 0.0f;
};

inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-6f)); }

// Trapezoidal state-variable filter whose three outputs mix into any second-order shape.
class ShapeFilter
{
public:
    // A frequency as the filters use it. Kept apart so that a gain can move every sample.
    static float warp (float hz, float sr) { return std::tan (pi * std::clamp (hz, 10.0f, 0.45f * sr) / sr); }

    void reset() { ic1 = ic2 = 0.0f; }
    void highpass (float warped, float q)
    {
        set (warped, 1.0f / q);
        m0 = 1.0f;
        m1 = -k;
        m2 = -1.0f;
    }
    void bell (float warped, float q, float db)
    {
        const float a = std::pow (10.0f, db / 40.0f);
        set (warped, 1.0f / (q * a));
        m0 = 1.0f;
        m1 = k * (a * a - 1.0f);
        m2 = 0.0f;
    }
    void highShelf (float warped, float db)
    {
        const float a = std::pow (10.0f, db / 40.0f);
        set (warped * std::sqrt (a), 1.4142f);
        m0 = a * a;
        m1 = k * (1.0f - a) * a;
        m2 = 1.0f - a * a;
    }
    float process (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return m0 * x + m1 * v1 + m2 * v2;
    }

private:
    void set (float g, float damping)
    {
        k = damping;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    float k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
};

// Follows a level with separate rise and fall times.
class Follower
{
public:
    void prepare (float sampleRate, float riseSeconds, float fallSeconds)
    {
        rise = 1.0f - std::exp (-1.0f / (riseSeconds * sampleRate));
        fall = 1.0f - std::exp (-1.0f / (fallSeconds * sampleRate));
    }
    void reset (float v = 0.0f) { value = v; }
    float next (float x) { return value += (x > value ? rise : fall) * (x - value); }
    float current() const { return value; }

private:
    float rise = 1.0f, fall = 1.0f, value = 0.0f;
};

class PozoleEngine
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        tuner.prepare (newSampleRate);
        doubler.prepare (sampleRate);
        echoes.prepare (sampleRate);
        room.prepare (sampleRate);
        for (auto* s : { &lowCut, &body, &presence, &air, &gritMakeUp })
            s->prepare (sampleRate / (float) controlInterval, 0.02f);
        for (auto* s : { &deEss, &compress, &grit, &width, &echo, &reverb, &output })
            s->prepare (sampleRate, 0.02f);
        voiceBand.set (3000.0f, 0.3f, sampleRate);
        essDetect1.highpass (ShapeFilter::warp (5000.0f, sampleRate), 0.541f);
        essDetect2.highpass (ShapeFilter::warp (5000.0f, sampleRate), 1.307f);
        essCorner = ShapeFilter::warp (4000.0f, sampleRate);
        bodyCorner = ShapeFilter::warp (220.0f, sampleRate);
        presenceCorner = ShapeFilter::warp (3200.0f, sampleRate);
        airCorner = ShapeFilter::warp (9000.0f, sampleRate);
        gateLevel.prepare (sampleRate, 0.0005f, 0.03f);
        gateGain.prepare (sampleRate, 0.002f, 0.06f);
        hissLevel.prepare (sampleRate, 0.001f, 0.012f);
        voiceLevel.prepare (sampleRate, 0.001f, 0.012f);
        usualLevel.prepare (sampleRate, 0.05f, 3.0f);
        essReduction.prepare (sampleRate, 0.001f, 0.03f);
        peakHold.prepare (sampleRate, 0.00005f, 0.11f);
        reductionDb.prepare (sampleRate, 0.004f, 0.02f);
        reset();
    }

    void reset()
    {
        tuner.reset();
        doubler.reset();
        echoes.reset();
        room.reset();
        for (auto& c : channels)
        {
            for (auto* f : { &c.cut1, &c.cut2, &c.body, &c.presence, &c.air, &c.ess })
                f->reset();
            c.saturator.reset();
        }
        essDetect1.reset();
        essDetect2.reset();
        voiceBand.reset();
        for (auto* f : { &gateLevel, &hissLevel, &voiceLevel, &usualLevel, &essReduction, &peakHold, &reductionDb })
            f->reset();
        gateGain.reset (1.0f);
        gateOpenFor = 0;
        untilControl = 0;
        needsSnap = true;
    }

    // Constant, whether or not the tuning is on.
    int latencySamples() const { return tuner.latencySamples(); }

    float detectedHz() const { return tuner.detectedHz(); }
    float correctionSemitones() const { return tuner.correctionSemitones(); }
    float deEssDb() const { return essReduction.current(); }
    float compressionDb() const { return reductionDb.current(); }

    void set (const PozoleSettings& s)
    {
        target = s;
        tuner.set (s.tuner);
        outputGain = dbToGain (s.outputDb);
        // Keep a typical voice about as loud whatever the drive.
        constexpr float usualPeak = 0.13f;
        wantedMakeUp = usualPeak / std::tanh (usualPeak * dbToGain (maxDriveDb * s.grit));
        if (needsSnap)
        {
            lowCut.snap (s.lowCutHz);
            body.snap (s.bodyDb);
            presence.snap (s.presenceDb);
            air.snap (s.airDb);
            deEss.snap (s.deEss);
            compress.snap (s.compress);
            grit.snap (s.grit);
            gritMakeUp.snap (wantedMakeUp);
            width.snap (s.width);
            echo.snap (s.echo);
            reverb.snap (s.reverb);
            output.snap (outputGain);
            needsSnap = false;
        }
    }

    // Pass nullptr as `right` for mono. Width is only audible in stereo.
    void process (float* left, float* right, int numSamples)
    {
        const bool stereo = right != nullptr;
        const std::size_t count = stereo ? 2 : 1;
        for (int n = 0; n < numSamples; ++n)
        {
            if (--untilControl <= 0)
                updateFilters();

            std::array<float, 2> x {};
            for (std::size_t i = 0; i < count; ++i)
            {
                x[i] = std::clamp (finiteOrZero ((i == 0 ? left : right)[n]), -8.0f, 8.0f);
                x[i] = channels[i].cut2.process (channels[i].cut1.process (x[i]));
            }

            // The gate listens ahead of the tuner's delay, so it opens before the word.
            const float gate = nextGate (std::max (std::abs (x[0]), std::abs (x[1])));
            tuner.process (x[0], stereo ? &x[1] : nullptr);
            for (auto& v : x)
                v *= gate;

            const float ess = nextDeEss (stereo ? 0.5f * (x[0] + x[1]) : x[0]);
            for (std::size_t i = 0; i < count; ++i)
            {
                channels[i].ess.highShelf (essCorner, -ess);
                x[i] = channels[i].ess.process (x[i]);
            }

            const float squeeze = nextCompressor (std::max (std::abs (x[0]), std::abs (x[1])));
            const float g = grit.next (target.grit);
            const float drive = dbToGain (maxDriveDb * g);
            const float hot = std::min (1.0f, 5.0f * g); // fully clean at zero
            for (std::size_t i = 0; i < count; ++i)
            {
                auto& c = channels[i];
                const float clean = x[i] * squeeze;
                const float dirty = c.saturator.process (clean * drive) * makeUp;
                x[i] = c.air.process (c.presence.process (c.body.process (clean + hot * (dirty - clean))));
            }

            const float middle = stereo ? 0.5f * (x[0] + x[1]) : x[0];
            const float w = 0.6f * width.next (target.width), e = 0.8f * echo.next (target.echo), r = 0.8f * reverb.next (target.reverb);
            const auto doubled = doubler.process (middle);
            const auto echoed = echoes.process (middle, target.echoSeconds);
            const auto wet = room.process (middle + 0.3f * e * (echoed.left + echoed.right));
            const float gain = output.next (outputGain);
            if (stereo)
            {
                left[n] = ceiling (gain * (x[0] + w * doubled.left + e * echoed.left + r * wet.left));
                right[n] = ceiling (gain * (x[1] + w * doubled.right + e * echoed.right + r * wet.right));
            }
            else
                left[n] = ceiling (gain * (x[0] + 0.7f * (e * (echoed.left + echoed.right) + r * (wet.left + wet.right))));
        }
    }

private:
    static constexpr int controlInterval = 16;
    static constexpr float maxDriveDb = 26.0f;

    struct Channel
    {
        ShapeFilter cut1, cut2, ess, body, presence, air;
        TanhSaturator saturator;
    };

    void updateFilters()
    {
        untilControl = controlInterval;
        const float cut = ShapeFilter::warp (lowCut.next (target.lowCutHz), sampleRate), b = body.next (target.bodyDb), p = presence.next (target.presenceDb),
                    a = air.next (target.airDb);
        makeUp = gritMakeUp.next (wantedMakeUp);
        for (auto& c : channels)
        {
            c.cut1.highpass (cut, 0.541f); // together a fourth-order Butterworth
            c.cut2.highpass (cut, 1.307f);
            c.body.bell (bodyCorner, 0.7f, b);
            c.presence.bell (presenceCorner, 0.8f, p);
            c.air.highShelf (airCorner, a);
        }
    }

    float nextGate (float magnitude)
    {
        const float level = gainToDb (gateLevel.next (magnitude));
        if (target.gateDb <= -79.5f || level > target.gateDb)
            gateOpenFor = (int) (0.12f * sampleRate);
        else if (level < target.gateDb - 6.0f) // between the two levels it stays as it was
            gateOpenFor = std::max (0, gateOpenFor - 1);
        return gateGain.next (gateOpenFor > 0 ? 1.0f : 0.0f);
    }

    // Returns how many dB of highs to remove. Looks at the balance between
    // hiss and voice rather than at loudness, so bright vowels and screams pass.
    float nextDeEss (float x)
    {
        const float high = essDetect2.process (essDetect1.process (x));
        const float low = voiceBand.process (x);
        const float hiss = gainToDb (std::sqrt (hissLevel.next (high * high)));
        const float voice = std::sqrt (voiceLevel.next (low * low));
        const float usual = gainToDb (usualLevel.next (voice));
        const float balance = std::clamp ((hiss - gainToDb (voice) + 2.0f) / 5.0f, 0.0f, 1.0f);
        const float loudness = std::clamp ((hiss - std::max (usual, -50.0f) + 26.0f) / 8.0f, 0.0f, 1.0f);
        return essReduction.next (16.0f * deEss.next (target.deEss) * balance * loudness);
    }

    static float gainReduction (float levelDb, float amount)
    {
        constexpr float knee = 8.0f;
        const float over = levelDb + 14.0f + 16.0f * amount; // dB above the threshold
        const float slope = 1.0f - 1.0f / (1.0f + 5.0f * amount);
        if (over <= -0.5f * knee)
            return 0.0f;
        if (over >= 0.5f * knee)
            return slope * over;
        return slope * (over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee);
    }

    float nextCompressor (float magnitude)
    {
        const float amount = compress.next (target.compress);
        const float reduction = reductionDb.next (gainReduction (gainToDb (peakHold.next (magnitude)), amount));
        return dbToGain (gainReduction (-12.0f, amount) - reduction); // steady for peaks near -12 dB
    }

    // Untouched up to -3 dB, then bends so that nothing exceeds full scale.
    static float ceiling (float x)
    {
        constexpr float knee = 0.7f;
        const float a = std::abs (x);
        return a <= knee ? x : std::copysign (knee + (1.0f - knee) * std::tanh ((a - knee) / (1.0f - knee)), x);
    }

    std::array<Channel, 2> channels;
    VocalTuner tuner;
    Doubler doubler;
    PingPong echoes;
    SmallRoom room;
    PozoleSettings target;
    ShapeFilter essDetect1, essDetect2;
    SvfLowpass voiceBand;
    Smoothed lowCut, body, presence, air, deEss, compress, grit, gritMakeUp, width, echo, reverb, output;
    Follower gateLevel, gateGain, hissLevel, voiceLevel, usualLevel, essReduction, peakHold, reductionDb;
    float sampleRate = 44100.0f, outputGain = 1.0f, wantedMakeUp = 1.0f, makeUp = 1.0f;
    float essCorner = 0.0f, bodyCorner = 0.0f, presenceCorner = 0.0f, airCorner = 0.0f;
    int gateOpenFor = 0, untilControl = 0;
    bool needsSnap = true;
};
} // namespace taqueria
