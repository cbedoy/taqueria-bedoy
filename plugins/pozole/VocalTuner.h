// Pitch detection and correction for one voice.
//
// The output is always a blend of two taps on the delayed input. While the voice
// has a clear pitch, the taps jump by whole periods at a rate that raises or
// lowers the pitch without moving the formants (PSOLA). At any other time both taps
// sit at the same place, and the output is exactly the input, delayed.
#pragma once

#include "dsp/Dsp.h"

#include <array>
#include <cstdint>

namespace taqueria
{
struct PitchReading
{
    double time = 0.0;        // sample index it describes
    float period = 0.0f;      // samples
    float correction = 0.0f;  // semitones to add
    bool voiced = false;
};

// Normalised autocorrelation on a low-passed, decimated copy of the signal, refined
// at the full sample rate. A reading every 2 ms.
class PitchDetector
{
public:
    static constexpr float minHz = 65.0f, maxHz = 1000.0f;

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        decimation = std::max (1, (int) std::lround (sampleRate / 12000.0f));
        const float rate = sampleRate / (float) decimation;
        window = (int) (0.015f * rate);
        hop = std::max (1, (int) (0.002f * rate)) * decimation;
        minLag = (int) (rate / maxHz) - 1;
        maxLag = (int) (rate / minHz) + 2;
        std::size_t size = 64;
        while (size < (std::size_t) ((window + maxLag + 8) * decimation))
            size *= 2;
        ring.assign (size, 0.0f);
        frame.assign ((std::size_t) (window + maxLag + 2), 0.0f);
        nsdf.assign ((std::size_t) maxLag + 2, 0.0f);
        for (auto& f : lowpass)
            f.set (1500.0f, 0.4f, sampleRate);
        for (auto& f : hiss)
        {
            f.prepare (sampleRate);
            f.setCutoff (4000.0f);
        }
        energyCoeff = 1.0f - std::exp (-1.0f / (0.004f * sampleRate));
        reset();
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        for (auto& f : lowpass)
            f.reset();
        for (auto& f : hiss)
            f.reset();
        write = 0;
        untilNext = hop;
        lowEnergy = highEnergy = 0.0f;
        lastPeriod = 0.0f;
        agreeing = disputed = 0;
        voiced = false;
    }

    // Returns true when `period()` and `isVoiced()` have been refreshed.
    bool push (float x)
    {
        const float low = lowpass[1].process (lowpass[0].process (x));
        const float high = hiss[1].highpass (hiss[0].highpass (x));
        lowEnergy += energyCoeff * (low * low - lowEnergy);
        highEnergy += energyCoeff * (high * high - highEnergy);
        ring[write] = low;
        write = (write + 1) & (ring.size() - 1);
        if (--untilNext > 0)
            return false;
        untilNext = hop;
        analyse();
        return true;
    }

    bool isVoiced() const { return voiced; }
    float period() const { return lastPeriod; } // in samples
    // How far behind the newest sample the middle of the analysed stretch lies.
    float age() const { return 0.5f * ((float) (window * decimation) + lastPeriod); }
    // The low-passed signal, `ago` samples back.
    float recent (std::size_t ago) const { return ring[(write - 1 - ago) & (ring.size() - 1)]; }

private:
    void analyse()
    {
        // Too quiet, or mostly hiss (s, z, f, breath): no usable pitch.
        if (lowEnergy < 1.0e-6f || highEnergy > lowEnergy)
            return lose();

        for (std::size_t i = 0; i < frame.size(); ++i)
            frame[i] = recent (i * (std::size_t) decimation);

        float still = 0.0f;
        for (int i = 0; i < window; ++i)
            still += frame[(std::size_t) i] * frame[(std::size_t) i];
        float moving = still;
        for (int lag = 1; lag <= maxLag + 1; ++lag)
        {
            const float in = frame[(std::size_t) (window + lag - 1)], out = frame[(std::size_t) (lag - 1)];
            moving += in * in - out * out;
            nsdf[(std::size_t) lag] = 2.0f * dot (frame.data(), frame.data() + lag) / (still + std::max (moving, 0.0f) + 1.0e-9f);
        }

        // Peaks count only after the first dip below zero. The shortest lag that is
        // nearly as good as the best one is the period, not a multiple of it.
        int from = 1;
        while (from <= maxLag && nsdf[(std::size_t) from] > 0.0f)
            ++from;
        from = std::max (from, minLag);
        float best = 0.0f;
        for (int lag = from; lag <= maxLag; ++lag)
            if (isPeak (lag))
                best = std::max (best, nsdf[(std::size_t) lag]);
        if (best < 0.5f)
            return lose();
        int chosen = 0;
        for (int lag = from; lag <= maxLag && chosen == 0; ++lag)
            if (isPeak (lag) && nsdf[(std::size_t) lag] >= 0.9f * best)
                chosen = lag;

        // A sudden jump to another multiple of the pitch is more often a mistake than
        // a note: stay while the old period still fits, unless the jump persists.
        if (voiced)
        {
            const float ratio = (float) (chosen * decimation) / lastPeriod;
            const int old = peakNear (lastPeriod / (float) decimation);
            const float oldFit = old > 0 ? nsdf[(std::size_t) old] : 0.0f;
            const bool shorter = ratio < 0.7f && nsdf[(std::size_t) chosen] < 0.98f * oldFit;
            const bool longer = ratio > 1.4f && oldFit > 0.75f * best;
            if ((shorter || longer) && ++disputed < 30)
                chosen = old;
            else
                disputed = 0;
        }

        float clarity = 0.0f;
        const float period = refine (chosen, clarity);
        const bool similar = lastPeriod > 0.0f && std::abs (period / lastPeriod - 1.0f) < 0.06f;
        agreeing = similar ? agreeing + 1 : 0;
        lastPeriod = period;
        const bool inRange = period * minHz < sampleRate && period * maxHz > sampleRate;
        voiced = inRange && clarity > (voiced ? 0.82f : 0.9f) && agreeing >= 2;
    }

    void lose()
    {
        voiced = false;
        agreeing = disputed = 0;
    }

    bool isPeak (int lag) const
    {
        const auto i = (std::size_t) lag;
        return nsdf[i] > 0.0f && nsdf[i] >= nsdf[i - 1] && nsdf[i] > nsdf[i + 1];
    }

    int peakNear (float lag) const
    {
        const int reach = std::max (1, (int) (0.08f * lag));
        int found = 0;
        for (int i = std::max (minLag, (int) lag - reach); i <= std::min (maxLag, (int) lag + reach + 1); ++i)
            if (isPeak (i) && (found == 0 || nsdf[(std::size_t) i] > nsdf[(std::size_t) found]))
                found = i;
        return found;
    }

    float dot (const float* a, const float* b) const
    {
        std::array<float, 8> sum {};
        int i = 0;
        for (; i + 8 <= window; i += 8)
            for (int k = 0; k < 8; ++k)
                sum[(std::size_t) k] += a[i + k] * b[i + k];
        float total = 0.0f;
        for (; i < window; ++i)
            total += a[i] * b[i];
        for (float s : sum)
            total += s;
        return total;
    }

    // Compare at single-sample lags around the decimated answer, then interpolate.
    float refine (int lag, float& clarity) const
    {
        const auto fit = [this] (int samples)
        {
            float cross = 0.0f, energy = 1.0e-9f;
            for (int i = 0; i < window; ++i)
            {
                const auto at = (std::size_t) (i * decimation);
                const float a = recent (at), b = recent (at + (std::size_t) samples);
                cross += a * b;
                energy += a * a + b * b;
            }
            return 2.0f * cross / energy;
        };
        int centre = lag * decimation;
        float middle = fit (centre), before = fit (centre - 1), after = fit (centre + 1);
        for (int i = 0; i <= decimation && (before > middle || after > middle); ++i)
        {
            if (before > middle)
            {
                --centre;
                after = middle;
                middle = before;
                before = fit (centre - 1);
            }
            else
            {
                ++centre;
                before = middle;
                middle = after;
                after = fit (centre + 1);
            }
        }
        clarity = middle;
        const float bend = before - 2.0f * middle + after;
        const float shift = bend < -1.0e-9f ? 0.5f * (before - after) / bend : 0.0f;
        return (float) centre + std::clamp (shift, -0.5f, 0.5f);
    }

    std::vector<float> ring = std::vector<float> (64, 0.0f), frame, nsdf;
    std::array<SvfLowpass, 2> lowpass;
    std::array<OnePole, 2> hiss;
    std::size_t write = 0;
    float sampleRate = 44100.0f, energyCoeff = 1.0f, lowEnergy = 0.0f, highEnergy = 0.0f, lastPeriod = 0.0f;
    int decimation = 4, window = 165, hop = 88, minLag = 10, maxLag = 170, untilNext = 1, agreeing = 0, disputed = 0;
    bool voiced = false;
};

struct TunerSettings
{
    int key = 0;          // 0 = C
    int scale = 0;        // index into VocalTuner::scales()
    float amount = 0.0f;  // 0 = off, 1 = all the way to the note
    float speed = 0.3f;   // 0 = natural, 1 = robotic
};

class VocalTuner
{
public:
    // Close to the age of the detector's readings, so that a correction lands on
    // the sound it was measured from.
    static constexpr float latencySeconds = 0.011f;

    // Bit n is set when the note n semitones above the key belongs to the scale.
    static const std::array<int, 7>& scales()
    {
        static constexpr auto notes = [] (auto... n) { return ((1 << n) | ...); };
        static const std::array<int, 7> all { 0xfff,                          // chromatic
                                              notes (0, 2, 4, 5, 7, 9, 11),   // major
                                              notes (0, 2, 3, 5, 7, 8, 10),   // minor
                                              notes (0, 2, 3, 5, 7, 8, 11),   // harmonic minor
                                              notes (0, 1, 3, 5, 7, 8, 10),   // phrygian
                                              notes (0, 2, 4, 7, 9),          // major pentatonic
                                              notes (0, 3, 5, 7, 10) };       // minor pentatonic
        return all;
    }

    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        latency = (int) std::lround (latencySeconds * sampleRate);
        std::size_t size = 64;
        while (size < (std::size_t) (0.05f * sampleRate))
            size *= 2;
        for (auto& r : rings)
            r.assign (size, 0.0f);
        detector.prepare (newSampleRate);
        reset();
    }

    void reset()
    {
        for (auto& r : rings)
            std::fill (r.begin(), r.end(), 0.0f);
        detector.reset();
        readings.fill ({});
        now = -1;
        start = -latency - 1.0;
        end = start;
        tapA = {};
        tapB = {};
        correction = slowPitch = 0.0f;
        note = -1;
        voicedFor = 0;
        shifting = moving = false;
    }

    void set (const TunerSettings& s) { settings = s; }
    int latencySamples() const { return latency; }

    bool isVoiced() const { return latestReading().voiced; }
    float detectedHz() const { return isVoiced() ? sampleRate / latestReading().period : 0.0f; }
    float correctionSemitones() const { return latestReading().correction; }

    // `right` may be null.
    void process (float& left, float* right)
    {
        ++now;
        const std::size_t mask = rings[0].size() - 1;
        rings[0][(std::size_t) now & mask] = left;
        if (right != nullptr)
            rings[1][(std::size_t) now & mask] = *right;
        if (detector.push (right != nullptr ? 0.5f * (left + *right) : left))
            takeReading();

        const std::int64_t at = now - latency;
        while ((double) at >= end)
            planNext();

        if (! moving)
        {
            left = tapB.read (rings[0], at);
            if (right != nullptr)
                *right = tapB.read (rings[1], at);
            return;
        }
        const auto position = (float) (((double) at - start) / (end - start));
        const float w = 0.5f - 0.5f * std::cos (pi * std::clamp (position, 0.0f, 1.0f));
        left = blend (tapA.read (rings[0], at), tapB.read (rings[0], at), w);
        if (right != nullptr)
            *right = blend (tapA.read (rings[1], at), tapB.read (rings[1], at), w);
    }

private:
    // A fixed offset from the delayed input, with a windowed-sinc fractional part.
    struct Tap
    {
        static constexpr int taps = 16;
        double offset = 0.0;
        std::int64_t whole = 0;
        bool exact = true;
        std::array<float, taps> kernel {};

        void moveTo (double newOffset)
        {
            offset = newOffset;
            whole = (std::int64_t) std::floor (offset);
            const auto fraction = (float) (offset - (double) whole);
            exact = fraction < 1.0e-4f;
            if (exact)
                return;
            float sum = 0.0f;
            for (int i = 0; i < taps; ++i)
            {
                const float x = (float) (i - taps / 2 + 1) - fraction;
                const float c = std::cos (pi * x / (float) taps);
                kernel[(std::size_t) i] = c * c * (std::abs (x) < 1.0e-5f ? 1.0f : std::sin (pi * x) / (pi * x));
                sum += kernel[(std::size_t) i];
            }
            for (auto& k : kernel)
                k /= sum;
        }
        float read (const std::vector<float>& ring, std::int64_t at) const
        {
            const std::size_t mask = ring.size() - 1;
            const std::int64_t i = at + whole;
            if (exact)
                return ring[(std::size_t) i & mask];
            float y = 0.0f;
            for (int k = 0; k < taps; ++k)
                y += kernel[(std::size_t) k] * ring[(std::size_t) (i + k - taps / 2 + 1) & mask];
            return y;
        }
    };

    static float blend (float a, float b, float w) { return a + w * (b - a); }
    const PitchReading& latestReading() const { return readings[(readingCount - 1) & (readings.size() - 1)]; }

    void takeReading()
    {
        PitchReading r;
        r.voiced = detector.isVoiced();
        r.time = (double) now - detector.age();
        r.period = detector.period();
        constexpr float step = 0.002f;
        if (r.voiced)
        {
            const float pitch = 69.0f + 12.0f * std::log2 (sampleRate / (r.period * 440.0f));
            // Zero for a robot, a quarter of a second for a natural voice. Vibrato is
            // faster than that, so it survives while the average moves to the note.
            const float slowest = 0.25f * (1.0f - settings.speed) * (1.0f - settings.speed);
            const float glide = std::min (slowest, 0.02f + step * (float) voicedFor); // settle quickly on a new syllable
            if (voicedFor == 0)
            {
                correction = 0.0f;
                slowPitch = pitch;
                note = -1;
            }
            slowPitch += ease (step, std::min (0.8f * glide, 0.1f)) * (pitch - slowPitch);
            chooseNote (slowPitch, voicedFor < 20 ? 0.0f : 0.12f);
            correction += ease (step, glide) * (settings.amount * ((float) note - pitch) - correction);
            correction = std::clamp (correction, -4.0f, 4.0f);
            r.correction = correction;
            ++voicedFor;
        }
        else
            voicedFor = 0;
        readings[readingCount & (readings.size() - 1)] = r;
        ++readingCount;
    }

    static float ease (float step, float seconds) { return seconds < 0.001f ? 1.0f : 1.0f - std::exp (-step / seconds); }

    // The nearest note of the scale, with some reluctance (in semitones) to leave the current one.
    void chooseNote (float pitch, float reluctance)
    {
        const int mask = scales()[(std::size_t) std::clamp (settings.scale, 0, (int) scales().size() - 1)];
        const auto allowed = [&] (int n) { return ((mask >> (((n - settings.key) % 12 + 12) % 12)) & 1) != 0; };
        int nearest = note;
        float distance = note >= 0 && allowed (note) ? std::abs (pitch - (float) note) - reluctance : 1000.0f;
        const int around = (int) std::lround (pitch);
        for (int n = around - 3; n <= around + 3; ++n)
            if (allowed (n) && std::abs (pitch - (float) n) < distance)
            {
                nearest = n;
                distance = std::abs (pitch - (float) n);
            }
        note = nearest;
    }

    // The reading that describes a moment of the input, interpolated between neighbours.
    PitchReading readingAt (double time) const
    {
        PitchReading later = latestReading();
        for (std::size_t back = 2; back <= readings.size() && later.time > time; ++back)
        {
            const auto& earlier = readings[(readingCount - back) & (readings.size() - 1)];
            if (earlier.time <= time)
            {
                if (! later.voiced || ! earlier.voiced)
                    return time - earlier.time < later.time - time ? earlier : later;
                const auto w = (float) ((time - earlier.time) / std::max (1.0, later.time - earlier.time));
                later.period = blend (earlier.period, later.period, w);
                later.correction = blend (earlier.correction, later.correction, w);
                return later;
            }
            later = earlier;
        }
        return later;
    }

    // Decide where the output should be one period from now.
    void planNext()
    {
        start = end;
        tapA = tapB;
        const auto r = readingAt (start);
        if (! r.voiced || settings.amount <= 0.0f)
        {
            // Return to the untouched signal and stay there.
            moving = ! (tapA.exact && tapA.whole == 0);
            end = start + (moving ? 0.006 : 0.001) * sampleRate;
            if (moving)
                tapB.moveTo (0.0);
            shifting = false;
            return;
        }

        const double period = r.period;
        const double wanted = period / std::exp2 ((double) r.correction / 12.0);
        double offset = tapA.offset + period - wanted;
        if (offset > 0.52 * period)
            offset -= period; // repeat a period
        else if (offset < -0.52 * period)
            offset += period; // skip one
        offset = std::clamp (offset, -0.6 * period, (double) (latency - Tap::taps));

        // Centre each blend on the loud part of the period, where the vocal folds close.
        const double search = (shifting ? 0.2 : 0.45) * period;
        const double nudge = loudest (start + wanted + offset, search, period);
        end = start + std::max (0.4 * wanted, wanted + (shifting ? 0.5 : 1.0) * nudge);
        tapB.moveTo (offset);
        shifting = moving = true;
    }

    double loudest (double centre, double reach, double period) const
    {
        const int half = std::max (1, (int) (0.1 * period)), stride = std::max (1, half / 8);
        double bestShift = 0.0;
        float best = 0.0f;
        for (int i = -8; i <= 8; ++i)
        {
            const double shift = reach * i / 8.0;
            const auto ago = now - (std::int64_t) std::lround (centre + shift);
            if (ago < half)
                break;
            float energy = 0.0f;
            for (int k = -half; k <= half; k += stride)
            {
                const float x = detector.recent ((std::size_t) (ago + k));
                energy += x * x;
            }
            if (energy > best)
            {
                best = energy;
                bestShift = shift;
            }
        }
        return bestShift;
    }

    PitchDetector detector;
    TunerSettings settings;
    std::array<std::vector<float>, 2> rings { std::vector<float> (64, 0.0f), std::vector<float> (64, 0.0f) };
    std::array<PitchReading, 16> readings {};
    std::size_t readingCount = 16;
    std::int64_t now = -1;
    double start = 0.0, end = 0.0;
    Tap tapA, tapB;
    float sampleRate = 44100.0f, correction = 0.0f, slowPitch = 0.0f;
    int latency = 0, note = -1, voicedFor = 0;
    bool shifting = false; // following the voice's periods
    bool moving = false;   // blending from tap A to tap B
};
} // namespace taqueria
