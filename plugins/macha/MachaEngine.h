// Macha: gate, overdrive, amp, speaker cabinet and a little reverb.
#pragma once

#include "AmpModels.h"
#include "Oversampling.h"
#include "dsp/Dsp.h"

namespace taqueria
{
struct MachaSettings
{
    float inputDb = 0.0f;
    float gateDb = -62.0f;    // opening threshold; -80 or less turns the gate off
    float overdrive = 0.0f;   // 0..1
    float tightHz = 80.0f;    // high-pass before all distortion
    int amp = 1;              // index in ampModels
    float gain = 0.5f;        // 0..1
    float bassDb = 0.0f, midDb = 0.0f, trebleDb = 0.0f, presenceDb = 0.0f;
    float power = 0.3f;       // 0..1, how hard the power amp works
    int cabinet = 3;          // 0 is off, then cabinetModels in order
    float mic = 0.3f;         // 0 at the centre of the cone, 1 at its edge
    float reverb = 0.1f;      // 0..1
    float outputDb = 0.0f;
};

namespace macha
{
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    static Biquad highpass (double hz, double q, double sr)
    {
        const Angle w (hz, q, sr);
        return make ((1 + w.cosine) / 2, -(1 + w.cosine), (1 + w.cosine) / 2, 1 + w.alpha, -2 * w.cosine, 1 - w.alpha);
    }
    static Biquad lowpass (double hz, double q, double sr)
    {
        const Angle w (hz, q, sr);
        return make ((1 - w.cosine) / 2, 1 - w.cosine, (1 - w.cosine) / 2, 1 + w.alpha, -2 * w.cosine, 1 - w.alpha);
    }
    static Biquad peak (double hz, double db, double q, double sr)
    {
        const Angle w (hz, q, sr);
        const double a = std::pow (10.0, db / 40.0);
        return make (1 + w.alpha * a, -2 * w.cosine, 1 - w.alpha * a, 1 + w.alpha / a, -2 * w.cosine, 1 - w.alpha / a);
    }
    static Biquad shelf (double hz, double db, bool high, double sr)
    {
        const Angle w (hz, 0.7071, sr);
        const double a = std::pow (10.0, db / 40.0), s = 2 * std::sqrt (a) * w.alpha, c = high ? -w.cosine : w.cosine;
        const double flip = high ? -1.0 : 1.0;
        return make (a * ((a + 1) - (a - 1) * c + s), flip * 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - s),
                     (a + 1) + (a - 1) * c + s, flip * -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - s);
    }

private:
    struct Angle
    {
        Angle (double hz, double q, double sr)
        {
            const double w = 2.0 * M_PI * std::min (hz, 0.45 * sr) / sr;
            cosine = std::cos (w);
            alpha = std::sin (w) / (2.0 * q);
        }
        double cosine, alpha;
    };
    static Biquad make (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        Biquad b;
        b.b0 = b0 / a0;
        b.b1 = b1 / a0;
        b.b2 = b2 / a0;
        b.a1 = a1 / a0;
        b.a2 = a2 / a0;
        return b;
    }
};

struct BiquadMemory
{
    double process (const Biquad& c, double x)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    double z1 = 0.0, z2 = 0.0;
};

// Soft clipper x / sqrt (1 + x^2) around a bias point. It outputs the exact
// average of the curve between consecutive samples (antiderivative
// anti-aliasing), which for this curve reduces to one cheap division.
struct Clipper
{
    float process (float x, float bias, float restingLevel)
    {
        const float u = x + bias, r = std::sqrt (1.0f + u * u);
        const float y = (u + u1) / (r + r1) - restingLevel;
        u1 = u;
        r1 = r;
        return y;
    }
    // Start at rest, so that the bias does not thump.
    void reset (float bias)
    {
        u1 = bias;
        r1 = std::sqrt (1.0f + bias * bias);
    }
    float u1 = 0.0f, r1 = 1.0f;
};
inline float restingLevel (float bias) { return bias / std::sqrt (1.0f + bias * bias); }

// Opens within a millisecond. It closes in decibels per second: slowly while a
// note is only just below the threshold, quickly when the strings are muted.
class Gate
{
public:
    void prepare (float sr)
    {
        sampleRate = sr;
        for (auto& f : hum)
        {
            f.prepare (sr);
            f.setCutoff (80.0f);
        }
        attack = 1.0f - std::exp (-1.0f / (0.0003f * sr));
        fall = std::exp (-1.0f / (0.008f * sr));
        reset();
    }
    void reset()
    {
        for (auto& f : hum)
            f.reset();
        envelope = gain = 0.0f;
        peakHold = openHold = 0;
        open = false;
    }
    void setThreshold (float db)
    {
        enabled = db > -79.9f;
        threshold = dbToGain (db);
    }
    // Called every few samples.
    void updateRelease()
    {
        const float below = std::clamp (20.0f * std::log10 (0.5f * threshold / std::max (envelope, 1.0e-7f)), 0.0f, 40.0f);
        release = dbToGain (-(60.0f + 40.0f * below) / sampleRate);
    }
    float next (float left, float right)
    {
        const float level = std::max (std::abs (hum[0].highpass (left)), std::abs (hum[1].highpass (right)));
        if (level >= envelope)
        {
            envelope = level;
            peakHold = (int) (0.015f * sampleRate); // longer than half a cycle of a low string
        }
        else if (peakHold > 0)
            --peakHold;
        else
            envelope *= fall;

        // Between half the threshold and the threshold it stays as it was.
        if (! enabled || envelope > threshold)
        {
            open = true;
            openHold = (int) (0.015f * sampleRate);
        }
        else if (envelope < 0.5f * threshold)
        {
            if (openHold > 0)
                --openHold;
            else
                open = false;
        }

        if (open)
            gain += attack * (1.0f - gain);
        else
            gain = gain > 1.0e-5f ? gain * release : 0.0f;
        return gain;
    }
    float currentGain() const { return gain; }

private:
    std::array<OnePole, 2> hum;
    float sampleRate = 44100.0f, attack = 1.0f, fall = 0.0f, release = 1.0f, threshold = 0.0f, envelope = 0.0f, gain = 0.0f;
    int peakHold = 0, openHold = 0;
    bool enabled = true, open = false;
};

// Small room: four delay lines that feed each other.
class Room
{
public:
    void prepare (float sr)
    {
        sampleRate = sr;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            lines[i].prepare ((std::size_t) (0.08f * sr));
            damping[i].prepare (sr);
            damping[i].setCutoff (3800.0f);
            decay[i] = std::pow (10.0f, -3.0f * times[i] / 1.3f); // 1.3 s to fall 60 dB
        }
        rumble.prepare (sr);
        rumble.setCutoff (180.0f);
        reset();
    }
    void reset()
    {
        for (auto& l : lines)
            l.reset();
        for (auto& d : damping)
            d.reset();
        rumble.reset();
    }
    void process (float x, float& left, float& right)
    {
        const float in = 0.35f * rumble.highpass (x);
        std::array<float, 4> y;
        float sum = 0.0f;
        for (std::size_t i = 0; i < 4; ++i)
        {
            y[i] = decay[i] * damping[i].lowpass (lines[i].read (times[i] * sampleRate));
            sum += y[i];
        }
        for (std::size_t i = 0; i < 4; ++i)
            lines[i].push (in + y[i] - 0.5f * sum);
        left = y[0] + 0.7f * y[1] - y[2] - 0.3f * y[3];
        right = 0.7f * y[0] + y[1] - 0.3f * y[2] - y[3];
    }

private:
    static constexpr std::array<float, 4> times { 0.0297f, 0.0371f, 0.0411f, 0.0537f };
    std::array<DelayLine, 4> lines;
    std::array<OnePole, 4> damping;
    std::array<float, 4> decay {};
    OnePole rumble;
    float sampleRate = 44100.0f;
};
} // namespace macha

class MachaEngine
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        gate.prepare (sampleRate);
        room.prepare (sampleRate);
        for (auto& c : channels)
        {
            c.oversampler.prepare (newSampleRate);
            c.reflection.prepare ((std::size_t) (0.002f * sampleRate) + 8);
        }
        innerRate = sampleRate * (float) channels[0].oversampler.getFactor();
        for (auto* s : { &input, &output, &reverb })
            s->prepare (sampleRate, 0.02f);
        for (auto& k : knobs)
            k.smooth.prepare (sampleRate / (float) controlInterval, 0.03f);
        fadeStep = 1.0f / (0.006f * sampleRate);
        supplyAttack = 1.0f - std::exp (-1.0f / (0.012f * innerRate));
        supplyRelease = 1.0f - std::exp (-1.0f / (0.11f * innerRate));
        reset();
    }

    void reset()
    {
        gate.reset();
        room.reset();
        for (auto& c : channels)
            c.reset();
        countdown = 0;
        needsSnap = true;
    }

    // Delay of the oversampling and the clippers, for the host to compensate.
    int latencySamples() const
    {
        const auto& o = channels[0].oversampler;
        return (int) std::lround (o.delay() + 0.5 * 4.0 / o.getFactor());
    }

    float gateGain() const { return gate.currentGain(); }

    void set (const MachaSettings& s)
    {
        target = s;
        target.amp = std::clamp (s.amp, 0, (int) macha::ampModels.size() - 1);
        target.cabinet = std::clamp (s.cabinet, 0, (int) macha::cabinetModels.size());
        target.reverb = std::clamp (s.reverb, 0.0f, 1.0f);
        inputGain = dbToGain (s.inputDb);
        outputGain = dbToGain (s.outputDb);
        gate.setThreshold (s.gateDb);

        const auto limit = [] (float v) { return std::clamp (v, -12.0f, 12.0f); };
        const auto unit = [] (float v) { return std::clamp (v, 0.0f, 1.0f); };
        knobs[overdrive].goal = unit (s.overdrive);
        knobs[tight].goal = std::clamp (s.tightHz, 20.0f, 1000.0f);
        knobs[gain].goal = unit (s.gain);
        knobs[bass].goal = limit (s.bassDb);
        knobs[mid].goal = limit (s.midDb);
        knobs[treble].goal = limit (s.trebleDb);
        knobs[presence].goal = limit (s.presenceDb);
        knobs[power].goal = unit (s.power);
        knobs[mic].goal = unit (s.mic);

        if (needsSnap)
        {
            input.snap (inputGain);
            output.snap (outputGain);
            reverb.snap (target.reverb);
            for (auto& k : knobs)
                k.smooth.snap (k.now = k.goal);
            swapModels();
            fade = 1.0f;
            needsSnap = false;
        }
    }

    // Pass nullptr as `right` for mono. With `monoInput` only `left` is read,
    // the amp runs once and the reverb fills both sides.
    void process (float* left, float* right, int numSamples, bool monoInput = false)
    {
        const std::size_t amps = right != nullptr && ! monoInput ? 2 : 1;
        for (int n = 0; n < numSamples; ++n)
        {
            if (--countdown < 0)
            {
                countdown = controlInterval - 1;
                updateControls();
            }
            updateFade();

            const float in = input.next (inputGain);
            std::array<float, 2> x { in * clean (left[n]), amps == 2 ? in * clean (right[n]) : 0.0f };
            const float g = gate.next (x[0], x[1]);
            for (std::size_t c = 0; c < amps; ++c)
                x[c] = fade * runChannel (channels[c], g * x[c]);
            if (amps == 1)
                x[1] = x[0];

            float roomLeft, roomRight;
            room.process (0.5f * (x[0] + x[1]), roomLeft, roomRight);
            const float wet = reverb.next (target.reverb), out = output.next (outputGain);
            if (right != nullptr)
            {
                left[n] = out * (x[0] + wet * roomLeft);
                right[n] = out * (x[1] + wet * roomRight);
            }
            else
                left[n] = out * (x[0] + wet * 0.7f * (roomLeft + roomRight));
        }
    }

private:
    static constexpr int controlInterval = 16; // samples between coefficient updates
    static constexpr std::size_t maxStages = 4, numPost = 11;
    enum KnobIndex { overdrive, tight, gain, bass, mid, treble, presence, power, mic, numKnobs };
    struct Knob { Smoothed smooth; float goal = 0.0f, now = 0.0f; };
    struct Stage { OnePole coupling, smoothing; macha::Clipper clipper; };

    struct Channel
    {
        void reset()
        {
            oversampler.reset();
            reflection.reset();
            tightMemory = pushMemory = {};
            toneMemory = {};
            postMemory = {};
            overdriveClipper = powerClipper = {};
            for (auto* f : { &inputCut, &overdriveCut, &overdriveTone, &powerSmoothing })
                f->reset();
            for (auto& s : stages)
            {
                s.coupling.reset();
                s.smoothing.reset();
                s.clipper = {};
            }
            supply = 0.0f;
        }

        macha::Oversampler oversampler;
        macha::BiquadMemory tightMemory, pushMemory;
        std::array<macha::BiquadMemory, 5> toneMemory;
        std::array<macha::BiquadMemory, numPost> postMemory;
        OnePole inputCut, overdriveCut, overdriveTone, powerSmoothing;
        macha::Clipper overdriveClipper, powerClipper;
        std::array<Stage, maxStages> stages;
        DelayLine reflection;
        float supply = 0.0f; // how far the power supply has dropped
    };

    // Tube stages invert, so their asymmetry alternates.
    static float stageSign (int stage) { return stage % 2 == 0 ? 1.0f : -1.0f; }
    static float clean (float x) { return std::clamp (finiteOrZero (x), -8.0f, 8.0f); }

    // Runs at the oversampled rate.
    float runAmp (Channel& c, float x)
    {
        if (overdriveBlend > 0.0f)
        {
            const float lows = c.overdriveCut.lowpass (x);
            const float hot = 0.22f * c.overdriveClipper.process (overdriveGain * (x - lows), 0.0f, 0.0f) + 0.55f * lows;
            x += overdriveBlend * (overdriveLevel * c.overdriveTone.lowpass (hot) - x);
        }

        for (int i = 0; i < amp->stages; ++i)
        {
            auto& s = c.stages[(std::size_t) i];
            const float sign = stageSign (i);
            const float y = s.clipper.process (stageGain * x, sign * amp->bias, sign * resting);
            x = s.smoothing.lowpass (s.coupling.highpass (y));
        }

        double toned = x;
        for (std::size_t i = 0; i < tone.size(); ++i)
            toned = c.toneMemory[i].process (tone[i], toned);

        // The supply drops when the power amp works hard: notes bloom back as they decay.
        x = powerGain * (float) toned;
        const float load = std::min (std::abs (x), 2.0f);
        c.supply += (load > c.supply ? supplyAttack : supplyRelease) * (load - c.supply);
        const float headroom = 1.0f / (1.0f + sag * c.supply);
        return c.powerSmoothing.lowpass (headroom * powerMakeUp * c.powerClipper.process (x, powerBias, powerResting));
    }

    float runChannel (Channel& c, float x)
    {
        double y = c.tightMemory.process (tightFilter, x);
        y = c.pushMemory.process (pushFilter, c.inputCut.highpass ((float) y));
        y = levelGain * c.oversampler.process ((float) y, [this, &c] (float v) { return runAmp (c, v); });
        if (cabinet != nullptr)
        {
            const float direct = (float) y;
            y += cabinet->reflectionGain * c.reflection.read (cabinet->reflectionMs * 0.001f * sampleRate);
            c.reflection.push (direct);
        }
        for (std::size_t i = 0; i < postCount; ++i)
            y = c.postMemory[i].process (post[i], y);
        return (float) y;
    }

    // Changing amp or cabinet fades out, swaps and fades back in.
    void updateFade()
    {
        if (ampIndex == target.amp && cabinetIndex == target.cabinet)
            fade = std::min (1.0f, fade + fadeStep);
        else if ((fade -= fadeStep) <= 0.0f)
        {
            fade = 0.0f;
            swapModels();
        }
    }

    void swapModels()
    {
        ampIndex = target.amp;
        cabinetIndex = target.cabinet;
        amp = &macha::ampModels[(std::size_t) ampIndex];
        cabinet = cabinetIndex > 0 ? &macha::cabinetModels[(std::size_t) cabinetIndex - 1] : nullptr;
        resting = macha::restingLevel (amp->bias);
        for (auto& c : channels)
        {
            const auto set = [] (OnePole& f, float rate, float hz) { f.prepare (rate); f.setCutoff (hz); };
            c.reset();
            set (c.inputCut, sampleRate, amp->inputCutHz);
            set (c.overdriveCut, innerRate, 600.0f);
            set (c.overdriveTone, innerRate, 4500.0f);
            set (c.powerSmoothing, innerRate, 12000.0f);
            c.powerClipper.reset (powerBias);
            for (std::size_t i = 0; i < maxStages; ++i)
            {
                auto& s = c.stages[i];
                s.clipper.reset (stageSign ((int) i) * amp->bias);
                set (s.coupling, innerRate, amp->couplingHz);
                set (s.smoothing, innerRate, amp->smoothHz);
            }
        }
        updateCoefficients();
    }

    void updateControls()
    {
        gate.updateRelease();
        bool moving = false;
        for (auto& k : knobs)
        {
            if (std::abs (k.now - k.goal) <= 0.0f)
                continue;
            k.now = k.smooth.next (k.goal);
            if (std::abs (k.now - k.goal) < 1.0e-4f * (1.0f + std::abs (k.goal)))
                k.smooth.snap (k.now = k.goal);
            moving = true;
        }
        if (moving)
            updateCoefficients();
    }

    void updateCoefficients()
    {
        using macha::Biquad;
        const auto& a = *amp;

        tightFilter = Biquad::highpass (knobs[tight].now, 0.7071, sampleRate);
        pushFilter = Biquad::peak (a.pushHz, a.pushDb, 0.6, sampleRate);

        const float od = knobs[overdrive].now;
        overdriveBlend = std::min (1.0f, 5.0f * od);
        overdriveGain = dbToGain (10.0f + 26.0f * od);
        overdriveLevel = dbToGain (1.0f - 7.0f * od); // more drive without a jump in volume

        const float g = knobs[gain].now;
        const float driveDb = a.minDriveDb + g * (a.maxDriveDb - a.minDriveDb);
        stageGain = dbToGain (driveDb / (float) a.stages);

        tone = { Biquad::shelf (a.bassHz, knobs[bass].now, false, innerRate),
                 Biquad::peak (a.midHz, knobs[mid].now, 0.7, innerRate),
                 Biquad::shelf (a.trebleHz, knobs[treble].now, true, innerRate),
                 Biquad::peak (a.voiceHz, a.voiceDb, a.voiceQ, innerRate),
                 Biquad::shelf (260.0, a.warmthDb, false, innerRate) };

        const float p = knobs[power].now;
        powerGain = dbToGain (-8.0f + 20.0f * p);
        sag = 0.6f * p;
        // Undo the level change of a typical signal, so the knob alters feel rather than volume.
        const float driven = dbToGain (driveDb - 14.0f);
        const float typical = 0.7f * powerGain * driven / std::sqrt (1.0f + driven * driven);
        powerMakeUp = std::sqrt (1.0f + typical * typical) / powerGain * (1.0f + 0.8f * sag * std::min (typical, 2.0f));

        const float position = std::clamp (4.0f * g, 0.0f, 3.9999f);
        const auto i = (std::size_t) position;
        float levelDb = a.levelDb[i] + (position - (float) i) * (a.levelDb[i + 1] - a.levelDb[i]);

        postCount = 0;
        const auto add = [this] (const Biquad& b) { post[postCount++] = b; };
        add (Biquad::highpass (18.0, 0.7071, sampleRate)); // removes any offset
        add (Biquad::peak (3600.0, knobs[presence].now, 0.7, sampleRate));
        add (Biquad::peak (100.0, 4.0 * p, 1.0, sampleRate)); // a hard-working power amp loosens the lows
        if (cabinet != nullptr)
        {
            const auto& s = *cabinet;
            const float edge = knobs[mic].now;
            const double top = s.topHz * (1.1 - 0.35 * edge);
            add (Biquad::highpass (s.resonanceHz, s.resonanceQ, sampleRate));
            add (Biquad::peak (s.bodyHz, s.bodyDb + 2.5 * edge, 0.8, sampleRate));
            add (Biquad::peak (s.presenceHz, s.presenceDb + 1.5 - 5.0 * edge, s.presenceQ, sampleRate));
            add (Biquad::peak (s.notchHz, s.notchDb, 3.0, sampleRate));
            // Butterworth low-pass of 4th or 6th order.
            if (s.topSections == 2)
            {
                add (Biquad::lowpass (top, 0.5412, sampleRate));
                add (Biquad::lowpass (top, 1.3066, sampleRate));
            }
            else
            {
                add (Biquad::lowpass (top, 0.5176, sampleRate));
                add (Biquad::lowpass (top, 0.7071, sampleRate));
                add (Biquad::lowpass (top, 1.9319, sampleRate));
            }
            levelDb += s.levelDb;
        }
        else
            levelDb += 0.4f;
        levelGain = dbToGain (levelDb);
    }

    static constexpr float powerBias = 0.05f;
    const float powerResting = macha::restingLevel (powerBias);

    std::array<Channel, 2> channels;
    macha::Gate gate;
    macha::Room room;
    MachaSettings target;
    std::array<Knob, numKnobs> knobs;
    Smoothed input, output, reverb;

    const macha::AmpModel* amp = &macha::ampModels[0];
    const macha::CabinetModel* cabinet = nullptr;
    int ampIndex = 0, cabinetIndex = 0;

    macha::Biquad tightFilter, pushFilter;
    std::array<macha::Biquad, 5> tone;
    std::array<macha::Biquad, numPost> post;
    std::size_t postCount = 0;

    float sampleRate = 44100.0f, innerRate = 176400.0f, inputGain = 1.0f, outputGain = 1.0f, levelGain = 1.0f;
    float overdriveBlend = 0.0f, overdriveGain = 1.0f, overdriveLevel = 1.0f, stageGain = 1.0f, resting = 0.0f;
    float powerGain = 1.0f, powerMakeUp = 1.0f, sag = 0.0f, supplyAttack = 1.0f, supplyRelease = 1.0f;
    float fade = 1.0f, fadeStep = 1.0f;
    int countdown = 0;
    bool needsSnap = true;
};
} // namespace taqueria
