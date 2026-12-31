// Cenote: early reflections and input diffusion feeding a 16-line feedback delay
// network, with an octave-up shimmer path, freeze and ducking.
//
// Everything that moves slowly is updated every `tickLength` samples, counted by
// the engine itself so that the result does not depend on the host's block size.
#pragma once

#include "CenoteParts.h"

namespace taqueria
{
struct CenoteSettings
{
    int space = 2;                  // Room, Plate, Hall, Cenote
    float size = 0.5f;              // 0..1
    float decaySeconds = 2.5f;      // time to fall 60 dB in the mids
    float preDelaySeconds = 0.02f;
    float lowDamp = 0.2f;           // 0..1, how much sooner the lows die
    float highDamp = 0.4f;          // 0..1, how much sooner the highs die
    float modulation = 0.3f;        // 0..1
    float shimmer = 0.0f;           // 0..1
    float ducking = 0.0f;           // 0..1
    float width = 1.0f;             // 0 mono .. 1 full
    float lowCutHz = 80.0f;
    float highCutHz = 12000.0f;
    float mix = 0.3f;               // 0..1
    bool freeze = false;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-equal" // any change at all counts
    bool operator== (const CenoteSettings&) const = default;
#pragma GCC diagnostic pop
};

class CenoteEngine
{
public:
    static constexpr float maxPreDelaySeconds = 2.0f;

    void prepare (double newSampleRate)
    {
        using namespace cenote;
        sampleRate = (float) newSampleRate;
        spaces = makeSpaces();
        const auto samples = [this] (float seconds) { return (std::size_t) (seconds * sampleRate) + 8; };

        for (std::size_t i = 0; i < numLines; ++i)
        {
            lines[i].prepare (samples (maxLineSeconds));
            loopDiffusers[i].line.prepare (samples (0.06f));
        }
        for (auto& c : sides)
        {
            c.preDelay.prepare (samples (maxPreDelaySeconds));
            c.early.prepare (samples (maxTapSeconds));
            for (auto& d : c.diffusers)
                d.line.prepare (samples (0.08f));
            for (auto& d : c.earlyDiffusers)
                d.line.prepare (samples (0.04f));
            c.octave.prepare (sampleRate);
            c.blocker.set (18.0f, sampleRate);
            c.shimmerLow.set (140.0f, sampleRate);
            for (auto& f : c.shimmerHigh)
                f.set (5000.0f, sampleRate);
        }
        lowSplit = 1.0f - std::exp (-twoPi * 200.0f / sampleRate);
        highSplit = 1.0f - std::exp (-twoPi * 5000.0f / sampleRate);
        const float lag = 4.0f * sampleRate / 48000.0f; // of each dispersive stage at low frequencies
        dispersion = (1.0f - lag) / (1.0f + lag);
        envelopeRise = 1.0f - std::exp (-1.0f / (0.004f * sampleRate));
        envelopeFall = 1.0f - std::exp (-1.0f / (0.22f * sampleRate));
        meterCoeff = 1.0f - std::exp (-1.0f / (0.05f * sampleRate));
        structureStep = 1.0f / (0.02f * sampleRate);
        preDelayStep = 1.0f / (0.03f * sampleRate);
        const auto perTick = [this] (float seconds) { return 1.0f - std::exp (-(float) tickLength / (seconds * sampleRate)); };
        fast = perTick (0.02f);
        slow = perTick (0.2f);
        reset();
    }

    void reset()
    {
        clearTail();
        for (auto& c : sides)
        {
            c.preDelay.clear();
            c.lowCut.reset();
            c.highCut.reset();
        }
        envelope = meter = 0.0f;
        tick = 0;
        for (std::size_t i = 0; i < numLines; ++i)
            phases[i] = wrapPhase (0.618034f * (float) i);
        needsSnap = true;
    }

    void set (const CenoteSettings& s)
    {
        if (! needsSnap && s == requested)
            return;
        const auto limit = [] (float x, float low, float high) { return std::isfinite (x) ? std::clamp (x, low, high) : low; };
        requested = target = s;
        target.size = limit (s.size, 0.0f, 1.0f);
        target.decaySeconds = limit (s.decaySeconds, 0.05f, 60.0f);
        target.preDelaySeconds = limit (s.preDelaySeconds, 0.0f, maxPreDelaySeconds);
        for (auto* x : { &target.lowDamp, &target.highDamp, &target.modulation, &target.shimmer, &target.ducking, &target.width, &target.mix })
            *x = limit (*x, 0.0f, 1.0f);
        target.lowCutHz = limit (s.lowCutHz, 10.0f, 2000.0f);
        target.highCutHz = limit (s.highCutHz, 500.0f, 24000.0f);

        // Freezing holds the shape of the space along with its sound.
        if (needsSnap || ! target.freeze)
        {
            heldSize = target.size;
            wantedSpace = std::clamp (s.space, 0, 3);
        }
        if (needsSnap)
            space = wantedSpace;
        updateTargets();
        if (needsSnap)
            snap();
        needsSnap = false;
    }

    // Level of the reverb alone, for drawing.
    float tailLevel() const { return std::sqrt (meter); }

    // Pass nullptr as `right` for mono.
    void process (float* left, float* right, int numSamples)
    {
        using namespace cenote;
        for (int n = 0; n < numSamples; ++n)
        {
            if (tick == 0)
                updateTick();
            tick = (tick + 1) % tickLength;

            const float dry[2] { finiteOrZero (left[n]), finiteOrZero (right != nullptr ? right[n] : left[n]) };
            const float loudest = std::min (16.0f, std::max (std::abs (dry[0]), std::abs (dry[1])));
            envelope += (loudest > envelope ? envelopeRise : envelopeFall) * (loudest - envelope);

            // Changing the space: fade the wet sound out, swap, fade back in.
            if (wantedSpace != space)
            {
                structureFade = std::max (0.0f, structureFade - structureStep);
                if (structureFade <= 0.0f)
                {
                    space = wantedSpace;
                    clearTail();
                    updateTargets();
                    snapStructure();
                }
            }
            else
                structureFade = std::min (1.0f, structureFade + structureStep);

            for (auto& r : ramps)
                r.value += r.step;
            const auto& shape = spaces[(std::size_t) space];
            const float inputGain = structureFade * ramps[inputRamp].value;

            float fed[2], early[2] { 0.0f, 0.0f };
            preDelayFade = std::min (1.0f, preDelayFade + preDelayStep);
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                auto& c = sides[ch];
                const float older = c.preDelay.at (preDelayFrom), newer = c.preDelay.at (preDelayTo);
                fed[ch] = inputGain * c.blocker.highpass (older + preDelayFade * (newer - older));
                c.preDelay.push (std::clamp (dry[ch], -16.0f, 16.0f));
            }

            if (shape.earlyLevel > 0.0f)
            {
                tapScale += tapScaleStep;
                for (std::size_t ch = 0; ch < 2; ++ch)
                {
                    float sum = 0.0f;
                    for (std::size_t t = 0; t < numTaps; ++t)
                        sum += tapGain[0][t] * sides[ch].early.read (tapTime[0][t] * tapScale)
                             + tapGain[1][t] * sides[1 - ch].early.read (tapTime[1][t] * tapScale);
                    early[ch] = sides[ch].earlyTone += earlyCoeff * (sum - sides[ch].earlyTone);
                }
                for (std::size_t ch = 0; ch < 2; ++ch)
                {
                    float x = fed[ch];
                    for (auto& d : sides[ch].earlyDiffusers)
                        if (d.delay > 1)
                            x = d.process (x, 0.6f);
                    sides[ch].early.push (x);
                }
            }

            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                auto& c = sides[ch];
                float x = fed[ch] * ramps[loudnessRamp].value + c.shimmer;
                for (std::size_t d = 0; d < numDiffusers; ++d)
                    if (c.diffusers[d].delay > 1)
                        x = c.diffusers[d].process (x, diffuserGain[d]);
                if (shape.dispersion)
                    for (auto& z : c.dispersive)
                    {
                        const float y = dispersion * x + z;
                        z = x - dispersion * y;
                        x = y;
                    }
                fed[ch] = x;
            }

            float tail[2] { 0.0f, 0.0f };
            runNetwork (fed, tail);

            if (shimmerOn)
                for (std::size_t ch = 0; ch < 2; ++ch)
                {
                    auto& c = sides[ch];
                    float x = c.shimmerLow.highpass (tail[ch]);
                    for (auto& f : c.shimmerHigh)
                        x = f.lowpass (x);
                    c.shimmer = ramps[shimmerRamp].value * c.octave.process (x);
                }

            float wet[2];
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                auto& c = sides[ch];
                wet[ch] = structureFade * (early[ch] + shape.tailLevel * tail[ch]);
                wet[ch] = c.highCut.lowpass (c.lowCut.highpass (wet[ch]));
            }
            const float mid = 0.5f * (wet[0] + wet[1]), side = 0.5f * ramps[widthRamp].value * (wet[0] - wet[1]);
            meter += meterCoeff * (0.5f * (wet[0] * wet[0] + wet[1] * wet[1]) - meter);

            const float dryGain = ramps[dryRamp].value, wetGain = ramps[wetRamp].value;
            left[n] = dryGain * dry[0] + wetGain * (right != nullptr ? mid + side : wet[0]);
            if (right != nullptr)
                right[n] = dryGain * dry[1] + wetGain * (mid - side);
        }
    }

private:
    static constexpr int tickLength = cenote::tickLength;
    static constexpr std::size_t numLines = cenote::numLines;
    static constexpr float ceiling = 8.0f;

    // Values that move in a straight line between ticks.
    struct Ramp { float end = 0, value = 0, step = 0; };
    enum RampIndex : std::size_t { inputRamp, loudnessRamp, shimmerRamp, widthRamp, dryRamp, wetRamp, numRamps };

    struct Side
    {
        cenote::Line preDelay, early;
        std::array<cenote::Allpass, cenote::numDiffusers> diffusers;
        std::array<cenote::Allpass, 2> earlyDiffusers;
        std::array<float, 20> dispersive {};
        cenote::OctaveUp octave;
        cenote::Filter blocker, lowCut, highCut, shimmerLow;
        std::array<cenote::Filter, 2> shimmerHigh;
        float earlyTone = 0, shimmer = 0;
    };

    using LineValues = std::array<float, numLines>;

    void runNetwork (const float (&in)[2], float (&out)[2])
    {
        // Fixed signs that keep the two outputs independent of each other.
        static constexpr float leftSign[numLines]  { 1, 1, -1, 1, -1, -1, 1, 1, -1, 1, 1, -1, 1, -1, -1, -1 };
        static constexpr float rightSign[numLines] { 1, 1, -1, -1, 1, -1, 1, -1, -1, -1, 1, 1, -1, -1, 1, 1 };
        static constexpr float inputSign[numLines] { 1, -1, 1, 1, -1, 1, 1, -1, -1, -1, 1, 1, 1, -1, -1, 1 };

        LineValues x;
        for (std::size_t i = 0; i < numLines; ++i)
        {
            delay[i] += delayStep[i];
            x[i] = lines[i].read (delay[i]);
        }
        for (std::size_t i = 0; i < numLines; ++i)
        {
            midGain[i] += midStep[i];
            lowGain[i] += lowStep[i];
            highGain[i] += highStep[i];
            lowState[i] += lowSplit * (x[i] - lowState[i]);
            highState[i] += highSplit * (x[i] - highState[i]);
            x[i] = midGain[i] * (x[i] - lowGain[i] * lowState[i] - highGain[i] * (x[i] - highState[i]));
        }
        if (spaces[(std::size_t) space].loopDiffuserGain > 0.0f)
            for (std::size_t i = 0; i < numLines; ++i)
                x[i] = loopDiffusers[i].process (x[i], loopDiffuserGain);

        for (std::size_t i = 0; i < numLines; ++i)
        {
            out[0] += leftSign[i] * x[i];
            out[1] += rightSign[i] * x[i];
        }
        out[0] *= 0.70710678f;
        out[1] *= 0.70710678f;

        // Slowly turning pairs of lines into each other keeps the resonances
        // moving without losing any energy, so it also works while frozen.
        for (std::size_t i = 0; i < numLines / 2; ++i)
        {
            turnCos[i] += turnCosStep[i];
            turnSin[i] += turnSinStep[i];
            const float a = x[i], b = x[i + numLines / 2];
            x[i] = turnCos[i] * a - turnSin[i] * b;
            x[i + numLines / 2] = turnSin[i] * a + turnCos[i] * b;
        }
        for (std::size_t span = 1; span < numLines; span *= 2) // Hadamard matrix
            for (std::size_t block = 0; block < numLines; block += 2 * span)
                for (std::size_t i = block; i < block + span; ++i)
                {
                    const float a = x[i], b = x[i + span];
                    x[i] = a + b;
                    x[i + span] = a - b;
                }
        for (std::size_t i = 0; i < numLines; ++i)
        {
            const float v = 0.25f * x[i] + 0.35355339f * inputSign[i] * in[i & 1];
            lines[i].push (std::abs (v) < ceiling ? v : limited (v));
        }
    }

    // Only for absurd levels: transparent below the ceiling, never above twice it.
    static float limited (float v)
    {
        const float over = std::abs (v) - ceiling;
        return std::copysign (ceiling + ceiling * over / (ceiling + over), v);
    }

    float decayGain (float samples) const { return std::pow (10.0f, -3.0f * samples / (sampleRate * target.decaySeconds)); }

    // Works out where everything should end up. Called when a setting changes.
    void updateTargets()
    {
        using namespace cenote;
        const auto& s = spaces[(std::size_t) space];
        tapScaleTarget = std::exp2 (2.0f * sizeOctaves * (heldSize - 0.5f));

        float loss = 0.0f;
        for (std::size_t i = 0; i < numLines; ++i)
        {
            // Evenly spread in pitch, then shuffled so that neighbours differ.
            const float position = (float) ((i * 7 + 3) % numLines) / (float) (numLines - 1);
            const float ms = s.shortestMs * std::pow (s.longestMs / s.shortestMs, position);
            baseTarget[i] = (float) nextPrime ((int) (0.001f * ms * tapScaleTarget * sampleRate));
            const float diffuserMs = s.loopDiffuserMs * (0.7f + 0.6f * (float) ((i * 5 + 1) % numLines) / (float) (numLines - 1));
            loopDelays[i] = diffuserMs > 0.0f ? (std::size_t) nextPrime ((int) (0.001f * diffuserMs * sampleRate)) : 0;

            const float mid = decayGain (baseTarget[i] + (float) loopDelays[i]);
            loss += (1.0f - mid * mid) / (float) numLines;
            midTarget[i] = target.freeze ? 1.0f : mid;
            // A band that decays r times faster needs gain mid^r per pass.
            const auto extra = [&] (float damp) { return target.freeze ? 0.0f : 1.0f - std::pow (mid, 1.0f / (1.0f - 0.85f * damp) - 1.0f); };
            lowTarget[i] = extra (target.lowDamp);
            highTarget[i] = extra (target.highDamp);
        }
        // Partly even out the loudness of short and long decays.
        loudnessTarget = std::pow (loss, 0.3f);
        // Scaled by the loss, each trip through the octave path adds less power
        // than the last at any decay time, so shimmer cannot run away.
        shimmerTarget = target.freeze ? 0.0f : 0.85f * target.shimmer * std::sqrt (loss);

        for (std::size_t d = 0; d < numDiffusers; ++d) // must die well before the network
            diffuserTarget[d] = std::min (s.diffuserGain, decayGain (0.002f * s.diffuserMs[d] * sampleRate));
        loopDiffuserTarget = target.freeze ? s.loopDiffuserGain
                                           : std::min (s.loopDiffuserGain, decayGain (0.0026f * s.loopDiffuserMs * sampleRate));
        for (std::size_t set = 0; set < 2; ++set)
            for (std::size_t t = 0; t < numTaps; ++t)
            {
                const auto& tap = (set == 0 ? s.same : s.cross)[t];
                tapTime[set][t] = std::max (5.0f, 0.001f * tap.ms * sampleRate);
                tapGainTarget[set][t] = tap.gain * decayGain (tapTime[set][t] * tapScaleTarget);
            }
        earlyCoeff = 1.0f - std::exp (-twoPi * std::min (s.earlyCutHz, 0.45f * sampleRate) / sampleRate);
    }

    void snapStructure()
    {
        using namespace cenote;
        const auto& s = spaces[(std::size_t) space];
        base = delay = delayEnd = baseTarget;
        midGain = midEnd = midTarget;
        lowGain = lowEnd = lowTarget;
        highGain = highEnd = highTarget;
        delayStep.fill (0.0f);
        midStep = lowStep = highStep = delayStep;
        for (std::size_t i = 0; i < numLines; ++i)
            loopDiffusers[i].delay = std::max<std::size_t> (1, loopDelays[i]);
        const auto prime = [this] (float ms) { return ms > 0.0f ? (std::size_t) nextPrime ((int) (0.001f * ms * sampleRate)) : 1; };
        for (std::size_t ch = 0; ch < 2; ++ch) // slightly different on each side
        {
            const float stretch = ch == 0 ? 1.0f : 1.083f;
            for (std::size_t d = 0; d < numDiffusers; ++d)
                sides[ch].diffusers[d].delay = prime (stretch * s.diffuserMs[d]);
            for (std::size_t d = 0; d < 2; ++d)
                sides[ch].earlyDiffusers[d].delay = prime (stretch * s.earlyDiffuserMs[d]);
        }
        diffuserGain = diffuserTarget;
        loopDiffuserGain = loopDiffuserTarget;
        tapGain = tapGainTarget;
        tapScale = tapScaleEnd = tapScaleTarget;
        tapScaleStep = 0.0f;
    }

    void snap()
    {
        snapStructure();
        structureFade = preDelayFade = duck = 1.0f;
        depth = target.freeze ? 0.0f : target.modulation;
        turn = turnTarget();
        inputLevel = target.freeze ? 0.0f : 1.0f;
        preDelayFrom = preDelayTo = preDelaySamples();
        mix = target.mix;
        width = target.width;
        lowCutHz = target.lowCutHz;
        highCutHz = target.highCutHz;
        setCuts();
        loudness = loudnessTarget;
        shimmer = shimmerTarget;
        turnCosEnd.fill (1.0f);
        turnSinEnd.fill (0.0f);
        const auto ends = rampEnds();
        for (std::size_t i = 0; i < numRamps; ++i)
            ramps[i] = { ends[i], ends[i], 0.0f };
    }

    void clearTail()
    {
        for (std::size_t i = 0; i < numLines; ++i)
        {
            lines[i].clear();
            loopDiffusers[i].line.clear();
        }
        lowState.fill (0.0f);
        highState.fill (0.0f);
        for (auto& c : sides)
        {
            c.early.clear();
            c.octave.clear();
            for (auto& d : c.diffusers)
                d.line.clear();
            for (auto& d : c.earlyDiffusers)
                d.line.clear();
            c.dispersive.fill (0.0f);
            c.blocker.reset();
            c.shimmerLow.reset();
            for (auto& f : c.shimmerHigh)
                f.reset();
            c.earlyTone = c.shimmer = 0.0f;
        }
    }

    // Glides towards a goal and lands on it exactly.
    static float approach (float x, float goal, float coeff, float closeEnough = 1.0e-5f)
    {
        const float next = x + coeff * (goal - x);
        return std::abs (goal - next) < closeEnough ? goal : next;
    }

    void updateTick()
    {
        using namespace cenote;
        constexpr float perSample = 1.0f / (float) tickLength;
        // Resizing bends the pitch, like moving walls, by at most two semitones.
        // `unit` is what one sample of delay is worth in the value being moved.
        const auto glide = [&] (float x, float goal, float unit)
        {
            const float fastest = 0.12f * (float) tickLength * unit;
            return std::abs (goal - x) < 0.002f * unit ? goal : x + std::clamp (slow * (goal - x), -fastest, fastest);
        };

        // Frozen delays stop at whole samples, where reading them loses nothing.
        depth = approach (depth, target.freeze ? 0.0f : target.modulation, target.freeze ? fast : slow, 1.0e-4f);
        turn = approach (turn, turnTarget(), slow, 1.0e-4f);
        const float rate = spaces[(std::size_t) space].modulationHz;
        const auto move = [&] (float& value, float& end, float& step, float goal)
        {
            value = end;
            end = approach (end, goal, fast, 1.0e-6f);
            step = perSample * (end - value);
        };
        for (std::size_t i = 0; i < numLines; ++i)
        {
            const float hz = rate * (0.6f + 0.05f * (float) i);
            phases[i] = wrapPhase (phases[i] + hz * (float) tickLength / sampleRate);
            // Depth is set by the largest pitch bend: 0.25 %, about 4 cents.
            const float swing = depth * 0.0025f * sampleRate / (twoPi * hz);
            base[i] = glide (base[i], baseTarget[i], 1.0f);
            delay[i] = delayEnd[i];
            delayEnd[i] = std::clamp (base[i] + swing * std::sin (twoPi * phases[i]), 4.0f, maxLineSeconds * sampleRate);
            delayStep[i] = perSample * (delayEnd[i] - delay[i]);
            move (midGain[i], midEnd[i], midStep[i], midTarget[i]);
            move (lowGain[i], lowEnd[i], lowStep[i], lowTarget[i]);
            move (highGain[i], highEnd[i], highStep[i], highTarget[i]);
        }
        for (std::size_t i = 0; i < numLines / 2; ++i)
        {
            const float angle = 0.9f * turn * std::sin (twoPi * wrapPhase (phases[2 * i] + 0.31f));
            turnCos[i] = turnCosEnd[i];
            turnSin[i] = turnSinEnd[i];
            turnCosEnd[i] = std::cos (angle);
            turnSinEnd[i] = std::sin (angle);
            turnCosStep[i] = perSample * (turnCosEnd[i] - turnCos[i]);
            turnSinStep[i] = perSample * (turnSinEnd[i] - turnSin[i]);
        }

        tapScale = tapScaleEnd;
        tapScaleEnd = glide (tapScaleEnd, tapScaleTarget, 1.0f / (0.1f * sampleRate));
        tapScaleStep = perSample * (tapScaleEnd - tapScale);
        for (std::size_t set = 0; set < 2; ++set)
            for (std::size_t t = 0; t < numTaps; ++t)
                tapGain[set][t] = approach (tapGain[set][t], tapGainTarget[set][t], fast);
        for (std::size_t d = 0; d < numDiffusers; ++d)
            diffuserGain[d] = approach (diffuserGain[d], diffuserTarget[d], fast);
        loopDiffuserGain = approach (loopDiffuserGain, loopDiffuserTarget, fast);

        if (preDelayFade >= 1.0f)
        {
            preDelayFrom = preDelayTo;
            preDelayTo = preDelaySamples();
            if (preDelayTo != preDelayFrom)
                preDelayFade = 0.0f;
        }

        inputLevel = approach (inputLevel, target.freeze ? 0.0f : 1.0f, fast);
        loudness = approach (loudness, loudnessTarget, fast);
        shimmer = approach (shimmer, shimmerTarget, fast, 1.0e-6f);
        width = approach (width, target.width, fast);
        mix = approach (mix, target.mix, fast);

        // Up to 24 dB less reverb while the dry signal is loud.
        const float loud = std::clamp ((20.0f * std::log10 (envelope + 1.0e-6f) + 42.0f) / 30.0f, 0.0f, 1.0f);
        duck = approach (duck, dbToGain (-24.0f * target.ducking * loud), fast);

        if (shimmer > 0.0f)
            shimmerOn = true;
        else if (shimmerOn && ramps[shimmerRamp].end <= 0.0f)
        {
            shimmerOn = false;
            for (auto& c : sides)
            {
                c.octave.clear();
                c.shimmer = 0.0f;
            }
        }
        const auto ends = rampEnds();
        for (std::size_t i = 0; i < numRamps; ++i)
        {
            ramps[i].value = ramps[i].end;
            ramps[i].end = ends[i];
            ramps[i].step = perSample * (ends[i] - ramps[i].value);
        }

        if (std::abs (lowCutHz - target.lowCutHz) + std::abs (highCutHz - target.highCutHz) > 0.0f)
        {
            lowCutHz = approach (lowCutHz, target.lowCutHz, fast, 0.05f);
            highCutHz = approach (highCutHz, target.highCutHz, fast, 1.0f);
            setCuts();
        }
    }

    void setCuts()
    {
        for (auto& c : sides)
        {
            c.lowCut.set (lowCutHz, sampleRate);
            c.highCut.set (highCutHz, sampleRate);
        }
    }

    // Equal-power mix, since the reverb is unrelated in phase to the dry sound.
    std::array<float, numRamps> rampEnds() const
    {
        const float dry = mix >= 1.0f ? 0.0f : std::cos (0.5f * pi * mix);
        return { inputLevel, loudness, shimmer, width, dry, duck * std::sin (0.5f * pi * mix) };
    }

    // Never still: it is inaudible as movement but keeps long tails from ringing.
    float turnTarget() const { return 0.35f + 0.65f * target.modulation; }

    std::size_t preDelaySamples() const { return (std::size_t) std::max (1.0f, std::round (target.preDelaySeconds * sampleRate)); }

    std::array<cenote::Space, 4> spaces = cenote::makeSpaces();
    CenoteSettings target, requested; // requested is as given; target is made safe
    std::array<Side, 2> sides;
    std::array<cenote::Line, numLines> lines;
    std::array<cenote::Allpass, numLines> loopDiffusers;
    std::array<std::size_t, numLines> loopDelays {};

    // Per line: current value, value at the next tick, step between them, goal.
    LineValues phases {}, base {}, baseTarget {}, delay {}, delayEnd {}, delayStep {};
    LineValues midGain {}, midEnd {}, midStep {}, midTarget {};
    LineValues lowGain {}, lowEnd {}, lowStep {}, lowTarget {}, lowState {};
    LineValues highGain {}, highEnd {}, highStep {}, highTarget {}, highState {};
    std::array<float, numLines / 2> turnCos {}, turnCosEnd {}, turnCosStep {}, turnSin {}, turnSinEnd {}, turnSinStep {};

    std::array<std::array<float, cenote::numTaps>, 2> tapTime {}, tapGain {}, tapGainTarget {};
    std::array<float, cenote::numDiffusers> diffuserGain {}, diffuserTarget {};
    std::array<Ramp, numRamps> ramps;

    float sampleRate = 44100.0f;
    float lowSplit = 0, highSplit = 0, dispersion = 0, earlyCoeff = 1, fast = 1, slow = 1;
    float envelopeRise = 1, envelopeFall = 1, meterCoeff = 1, structureStep = 1, preDelayStep = 1;
    float envelope = 0, meter = 0, structureFade = 1, preDelayFade = 1, heldSize = 0.5f;
    float loopDiffuserGain = 0, loopDiffuserTarget = 0, tapScale = 1, tapScaleEnd = 1, tapScaleStep = 0, tapScaleTarget = 1;
    float depth = 0, turn = 0, inputLevel = 1, loudness = 1, loudnessTarget = 1, shimmer = 0, shimmerTarget = 0;
    float width = 1, mix = 0, duck = 1, lowCutHz = 0, highCutHz = 0;
    std::size_t preDelayFrom = 1, preDelayTo = 1;
    int tick = 0, space = 2, wantedSpace = 2;
    bool shimmerOn = false, needsSnap = true;
};
} // namespace taqueria
