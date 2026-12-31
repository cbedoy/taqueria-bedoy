// Molcajete: a synthesized rock drum kit with built-in grooves. Drums are decaying
// modes with a pitch sweep plus shaped noise; cymbals are clusters of inharmonic
// partials plus noise. No samples.
#pragma once

#include "MolcajeteGrooves.h"
#include "dsp/Dsp.h"

namespace taqueria
{
namespace molcajete
{
enum Group : int { kickGroup, snareGroup, hatGroup, tomGroup, cymbalGroup, numGroups };

// The General MIDI drum notes from 35 to 59, except the vibraslap (58). -1 for any other.
constexpr int groupOf (int note)
{
    switch (note)
    {
        case 35: case 36: return kickGroup;
        case 37: case 38: case 39: case 40: return snareGroup;
        case 42: case 44: case 46: return hatGroup;
        case 41: case 43: case 45: case 47: case 48: case 50: return tomGroup;
        case 49: case 51: case 52: case 53: case 54: case 55: case 56: case 57: case 59: return cymbalGroup;
        default: return -1;
    }
}

// What makes one kit sound different from another. Times are seconds to -60 dB.
struct Kit
{
    const char* name;
    struct { float hz, sweep, sweepSeconds, decay, click, clickHz, drive; } kick;
    struct { float hz, body, decay, wires, wireDecay, wireHz, crack, crackHz, drive; } snare;
    struct { float hz, decay, attack; } toms; // hz of the floor tom
    struct { float tone, decay, level; } hats;
    struct { float tone, decay, level; } cymbals;
    struct { float level, decay, dampHz; } room;
    float drive, glue;
};

// Saved projects refer to these by position: add new ones only at the end.
inline constexpr Kit kits[] {
    { "Metalcore",        { 51, 3.2f, 0.020f, 0.30f, 1.00f, 4600, 1.8f }, { 196, 0.95f, 0.17f, 0.85f, 0.24f, 4200, 1.25f, 3400, 1.9f },
                          { 74, 0.55f, 1.0f },  { 1.10f, 0.80f, 0.85f }, { 1.08f, 0.85f, 0.90f }, { 0.22f, 0.45f, 6500 }, 0.35f, 0.55f },
    { "Punk Rock",        { 63, 2.2f, 0.022f, 0.26f, 0.55f, 3000, 1.2f }, { 215, 0.80f, 0.14f, 0.80f, 0.17f, 3600, 0.85f, 2600, 1.4f },
                          { 86, 0.42f, 0.6f },  { 1.00f, 1.05f, 1.00f }, { 1.02f, 0.80f, 0.95f }, { 0.10f, 0.25f, 6000 }, 0.40f, 0.40f },
    { "Alternative Rock", { 56, 2.0f, 0.030f, 0.48f, 0.35f, 2500, 1.0f }, { 178, 0.80f, 0.26f, 0.95f, 0.28f, 3000, 0.60f, 2200, 1.1f },
                          { 72, 0.80f, 0.5f },  { 0.92f, 1.00f, 0.85f }, { 0.95f, 1.10f, 0.90f }, { 0.42f, 0.85f, 5000 }, 0.25f, 0.45f },
    { "Classic Rock",     { 60, 1.7f, 0.034f, 0.42f, 0.24f, 2100, 0.8f }, { 168, 0.80f, 0.28f, 0.95f, 0.24f, 2700, 0.45f, 1900, 0.9f },
                          { 78, 0.95f, 0.4f },  { 0.86f, 1.00f, 0.85f }, { 0.88f, 1.15f, 0.85f }, { 0.28f, 0.60f, 4200 }, 0.18f, 0.35f },
    { "Hardcore",         { 57, 2.8f, 0.022f, 0.30f, 0.80f, 3700, 2.4f }, { 232, 0.95f, 0.22f, 0.75f, 0.19f, 3900, 1.05f, 3000, 2.4f },
                          { 80, 0.48f, 0.8f },  { 1.02f, 0.90f, 0.95f }, { 1.00f, 0.80f, 0.95f }, { 0.18f, 0.35f, 5500 }, 0.60f, 0.65f },
    { "Post-Rock",        { 49, 1.8f, 0.036f, 0.62f, 0.20f, 2000, 0.8f }, { 160, 0.75f, 0.32f, 0.95f, 0.40f, 2600, 0.40f, 1900, 0.9f },
                          { 64, 1.15f, 0.35f }, { 0.88f, 1.10f, 0.75f }, { 0.90f, 1.45f, 0.95f }, { 0.75f, 1.80f, 4200 }, 0.15f, 0.40f },
    { "Garage Rock",      { 69, 1.6f, 0.026f, 0.22f, 0.40f, 1700, 2.0f }, { 205, 0.95f, 0.24f, 0.85f, 0.20f, 2400, 0.50f, 1600, 2.6f },
                          { 92, 0.55f, 0.5f },  { 0.80f, 1.10f, 1.00f }, { 0.82f, 0.90f, 0.95f }, { 0.35f, 0.40f, 3200 }, 0.95f, 0.70f },
    { "Electronic",       { 45, 5.0f, 0.034f, 0.75f, 0.20f, 2600, 1.4f }, { 188, 0.70f, 0.15f, 0.90f, 0.22f, 5200, 0.70f, 4000, 1.2f },
                          { 82, 0.70f, 0.1f },  { 1.25f, 0.65f, 0.80f }, { 1.15f, 0.75f, 0.80f }, { 0.12f, 0.50f, 8000 }, 0.25f, 0.50f },
};
inline constexpr int numKits = (int) std::size (kits);

// Small, repeatable noise source. Every hit owns one, so the order in which
// voices are rendered never changes the sound.
class Random
{
public:
    void seed (std::uint64_t s) { state = (std::uint32_t) scramble (s + 0x9e3779b97f4a7c15ull) | 1u; }
    float bipolar() // -1..1
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float) (std::int32_t) state * (1.0f / 2147483648.0f);
    }
    float unit() { return 0.5f + 0.5f * bipolar(); }

private:
    std::uint32_t state = 1;
};

// State-variable filter whose band-pass has unity gain at its centre.
class BandPass
{
public:
    void set (float hz, float q, float sampleRate)
    {
        const float g = std::tan (pi * std::clamp (hz, 20.0f, 0.45f * sampleRate) / sampleRate);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        ic1 = ic2 = 0.0f;
    }
    float process (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return k * v1;
    }

private:
    float k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, ic1 = 0.0f, ic2 = 0.0f;
};

// What every voice shares: its place in the kit and how it fades when choked.
struct Voice
{
    bool active = false;
    int note = -1, group = 0;
    float left = 0.0f, right = 0.0f, send = 0.0f;
    float fade = 1.0f, fadeStep = 1.0f;
    float level = 0.0f, levelStep = 1.0f; // slowest envelope, to know when the hit is over
    float gain = 1.0f, noiseGain = 1.0f;
    Random random;

    static float decayStep (float seconds, float sampleRate) { return std::exp (-6.9078f / std::max (1.0f, seconds * sampleRate)); }

    void choke (float seconds, float sampleRate) { fadeStep = std::min (fadeStep, decayStep (seconds, sampleRate)); }
    float advanceFade()
    {
        fade *= fadeStep;
        level *= levelStep;
        if (level * fade < 1.0e-5f)
            active = false;
        return fade;
    }
};

// Kick, snare, toms, side stick, clap and cowbell.
struct DrumVoice : Voice
{
    struct Mode { float phase = 0.0f, step = 0.0f, amp = 0.0f, decay = 1.0f; };
    std::array<Mode, 5> modes;
    std::array<Mode, 2> clicks;
    float sweep = 0.0f, sweepDecay = 1.0f, thump = 0.0f, thumpDecay = 1.0f;
    BandPass wires, crack;
    OnePole wireTop;
    float wireAmp = 0.0f, wireDecay = 1.0f, wireRise = 1.0f, wireLevel = 0.0f;
    float crackAmp = 0.0f, crackDecay = 1.0f;
    float drive = 1.0f, driveGain = 1.0f;
    int bursts = 0, burstLength = 1, burstCount = 0;
    float burstAmp = 0.0f;

    static float ring (Mode& m, float bend)
    {
        if (m.amp < 1.0e-6f)
            return 0.0f;
        const float x = m.amp * std::sin (twoPi * m.phase);
        m.phase = wrapPhase (m.phase + std::min (0.45f, m.step * bend));
        m.amp *= m.decay;
        return x;
    }

    float next()
    {
        const float bend = 1.0f + sweep + thump;
        sweep *= sweepDecay;
        thump *= thumpDecay;
        float x = 0.0f;
        for (auto& m : modes)
            x += ring (m, bend);
        for (auto& m : clicks)
            x += ring (m, 1.0f);

        const float noise = noiseGain * random.bipolar();
        if (crackAmp > 1.0e-6f)
        {
            x += crackAmp * crack.process (noise);
            crackAmp *= crackDecay;
            if (bursts > 0 && ++burstCount >= burstLength) // a clap is several hands
            {
                burstCount = 0;
                --bursts;
                crackAmp = burstAmp;
            }
        }
        if (wireAmp > 1.0e-6f)
        {
            wireLevel += wireRise * (wireAmp - wireLevel);
            x += wireLevel * wireTop.lowpass (wires.process (noise));
            wireAmp *= wireDecay;
        }
        return gain * driveGain * std::tanh (drive * x) * advanceFade();
    }
};

// Hats, crashes, rides, china, splash and tambourine.
struct CymbalVoice : Voice
{
    static constexpr std::size_t maxPartials = 48; // processed in groups of eight
    std::array<float, maxPartials> y1 {}, y2 {}, c1 {}, c2 {};
    std::size_t partials = maxPartials;
    BandPass wash, hiss;
    float washAmp = 0.0f, washDecay = 1.0f, hissAmp = 0.0f, hissDecay = 1.0f;
    float bloom = 0.0f, bloomStep = 1.0f, tones = 0.0f, trash = 0.0f;

    float next()
    {
        std::array<float, 8> sums {};
        for (std::size_t i = 0; i < partials; i += 8)
            for (std::size_t j = 0; j < 8; ++j)
            {
                const float y = c1[i + j] * y1[i + j] - c2[i + j] * y2[i + j];
                y2[i + j] = y1[i + j];
                y1[i + j] = y;
                sums[j] += y;
            }
        float x = 0.0f;
        for (float s : sums)
            x += s;
        x *= tones;

        const float noise = noiseGain * random.bipolar();
        x += washAmp * wash.process (noise) + hissAmp * hiss.process (noise);
        washAmp *= washDecay;
        hissAmp *= hissDecay;
        if (trash > 0.0f)
            x = std::tanh (trash * x) / trash;
        bloom += bloomStep * (1.0f - bloom);
        return gain * bloom * x * advanceFade();
    }
};

// A short synthesized room: eight delays feeding each other.
class Room
{
public:
    void prepare (float newSampleRate)
    {
        sampleRate = newSampleRate;
        constexpr float milliseconds[size] { 7.3f, 11.9f, 16.7f, 19.3f, 23.9f, 28.1f, 33.7f, 39.1f };
        for (std::size_t i = 0; i < size; ++i)
        {
            length[i] = std::round (0.001f * milliseconds[i] * sampleRate);
            lines[i].prepare ((std::size_t) length[i] + 8);
            damping[i].prepare (sampleRate);
        }
        rumble.prepare (sampleRate);
        rumble.setCutoff (120.0f);
    }
    void reset()
    {
        for (auto& l : lines) l.reset();
        for (auto& d : damping) d.reset();
        rumble.reset();
    }
    void set (float seconds, float dampHz)
    {
        for (std::size_t i = 0; i < size; ++i)
        {
            feedback[i] = std::exp (-6.9078f * length[i] / (seconds * sampleRate));
            damping[i].setCutoff (dampHz);
        }
    }
    void process (float inL, float inR, float& outL, float& outR)
    {
        const float low = rumble.lowpass (0.5f * (inL + inR));
        inL -= low;
        inR -= low;
        std::array<float, size> out;
        float sum = 0.0f;
        for (std::size_t i = 0; i < size; ++i)
        {
            out[i] = lines[i].read (length[i]);
            sum += out[i];
        }
        outL = outR = 0.0f;
        for (std::size_t i = 0; i < size; ++i)
        {
            const bool isLeft = i % 2 == 0;
            const float mixed = out[i] - sum * (2.0f / size); // Householder: keeps the energy
            lines[i].push ((isLeft ? inL : inR) + damping[i].lowpass (feedback[i] * mixed));
            (isLeft ? outL : outR) += (i % 4 < 2 ? 0.5f : -0.5f) * out[i];
        }
    }

private:
    static constexpr std::size_t size = 8;
    std::array<DelayLine, size> lines;
    std::array<OnePole, size> damping;
    std::array<float, size> length {}, feedback {};
    OnePole rumble;
    float sampleRate = 44100.0f;
};

// Leaves peaks below 0.75 alone and never goes past 1.
inline float softClip (float x)
{
    constexpr float knee = 0.75f;
    const float a = std::abs (x);
    return a <= knee ? x : std::copysign (knee + (1.0f - knee) * std::tanh ((a - knee) / (1.0f - knee)), x);
}
} // namespace molcajete

// For the 0..1 tone controls, 0.5 is the kit as designed.
struct MolcajeteSettings
{
    int kit = 0;
    float tune = 0.0f; // semitones, drums only
    float snap = 0.5f, decay = 0.5f, drive = 0.5f, glue = 0.5f, room = 0.5f;
    std::array<float, molcajete::numGroups> levelsDb {};
    float outputDb = -3.0f;
    molcajete::GrooveSettings groove;
};

class MolcajeteEngine
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = (float) newSampleRate;
        noiseGain = std::sqrt (sampleRate / 48000.0f); // same loudness in the audible band at any rate
        room.prepare (sampleRate);
        for (auto& g : groupGains)
            g.prepare (sampleRate, 0.02f);
        for (auto* s : { &output, &roomLevel, &drive, &glue })
            s->prepare (sampleRate, 0.02f);
        for (auto& f : rumbleFilter)
        {
            f.prepare (sampleRate);
            f.setCutoff (22.0f);
        }
        attack = 1.0f - std::exp (-1.0f / (0.006f * sampleRate));
        release = 1.0f - std::exp (-1.0f / (0.090f * sampleRate));
        roomKit = -1;
        set (settings);
        for (std::size_t i = 0; i < groupGains.size(); ++i)
            groupGains[i].snap (groupTargets[i]);
        output.snap (outputTarget);
        roomLevel.snap (roomTarget);
        drive.snap (driveTarget);
        glue.snap (glueTarget);
        reset();
    }

    void reset()
    {
        for (auto& v : drums) v.active = false;
        for (auto& v : cymbals) v.active = false;
        for (auto& f : rumbleFilter) f.reset();
        room.reset();
        sequencer.reset();
        reduction = 0.0f;
        hits = 0;
    }

    void set (const MolcajeteSettings& s)
    {
        settings = s;
        settings.kit = std::clamp (s.kit, 0, molcajete::numKits - 1);
        const auto& kit = currentKit();
        if (settings.kit != roomKit)
        {
            roomKit = settings.kit;
            room.set (kit.room.decay, kit.room.dampHz);
        }
        for (std::size_t i = 0; i < groupTargets.size(); ++i)
            groupTargets[i] = dbToGain (s.levelsDb[i]);
        outputTarget = dbToGain (s.outputDb);
        roomTarget = 2.0f * s.room * kit.room.level;
        driveTarget = 1.0f + 2.5f * std::min (1.6f, 2.0f * s.drive * kit.drive);
        glueTarget = std::min (1.0f, 2.0f * s.glue * kit.glue);
    }

    void setTransport (const molcajete::Transport& t) { sequencer.setTransport (t); }

    // Returns the part of the kit that was hit, or -1 if the note is not a drum.
    int noteOn (int note, float velocity)
    {
        const float v = std::clamp (finiteOrZero (velocity), 0.0f, 1.0f);
        const int group = molcajete::groupOf (note);
        if (note == molcajete::rim || note == molcajete::clap || note == molcajete::cowbell) hitPercussion (note, v);
        else if (group == molcajete::kickGroup) hitKick (note, v);
        else if (group == molcajete::snareGroup) hitSnare (note, v);
        else if (group == molcajete::tomGroup) hitTom (note, v);
        else if (group >= 0) hitCymbal (note, v);
        return group;
    }

    // Fades everything out quickly, without a click.
    void choke()
    {
        for (auto& v : drums) v.choke (0.03f, sampleRate);
        for (auto& v : cymbals) v.choke (0.03f, sampleRate);
    }

    int activeVoices() const
    {
        const auto on = [] (const molcajete::Voice& v) { return v.active; };
        return (int) (std::count_if (drums.begin(), drums.end(), on) + std::count_if (cymbals.begin(), cymbals.end(), on));
    }

    // Overwrites both buffers and moves the groove forward.
    // onHit (int group, int note, float velocity) reports what the groove plays.
    template <typename OnHit>
    void render (float* left, float* right, int numSamples, OnHit&& onHit)
    {
        // Short chunks bound the number of hits the sequencer finds at a time.
        for (int done = 0; done < numSamples;)
        {
            const int chunk = std::min (maxChunk, numSamples - done);
            int position = 0;
            const auto renderUntil = [&] (int end)
            {
                renderVoices (left + done + position, right + done + position, end - position);
                position = end;
            };
            sequencer.advance (settings.groove, sampleRate, chunk, [&] (int offset, int note, float velocity)
            {
                renderUntil (offset);
                onHit (noteOn (note, velocity), note, velocity);
            });
            renderUntil (chunk);
            done += chunk;
        }
    }
    void render (float* left, float* right, int numSamples) { render (left, right, numSamples, [] (int, int, float) {}); }

private:
    using DrumVoice = molcajete::DrumVoice;
    using CymbalVoice = molcajete::CymbalVoice;
    static constexpr int maxChunk = 128;

    const molcajete::Kit& currentKit() const { return molcajete::kits[settings.kit]; }
    float decayScale() const { return std::exp2 (2.0f * settings.decay - 1.0f); }
    float tuning() const { return std::exp2 (settings.tune / 12.0f); }
    float decayStep (float seconds) const { return molcajete::Voice::decayStep (seconds, sampleRate); }
    float timeStep (float seconds) const { return std::exp (-1.0f / (seconds * sampleRate)); }

    template <typename Pool>
    auto& startVoice (Pool& pool, int note, int group, float pan, float send, float seconds)
    {
        auto* chosen = &pool.front();
        for (auto& v : pool)
        {
            if (! v.active) { chosen = &v; break; }
            if (v.fade * v.level < chosen->fade * chosen->level)
                chosen = &v;
        }
        auto& v = *chosen;
        v = {};
        v.active = true;
        v.note = note;
        v.group = group;
        const float angle = 0.25f * pi * (1.0f + pan);
        v.left = std::cos (angle);
        v.right = std::sin (angle);
        v.send = send;
        v.level = 1.0f;
        v.levelStep = decayStep (seconds);
        v.noiseGain = noiseGain;
        v.random.seed (++hits);
        return v;
    }

    template <typename Pool>
    void fadeNotes (Pool& pool, std::initializer_list<int> notes, float seconds)
    {
        for (auto& v : pool)
            if (v.active && std::find (notes.begin(), notes.end(), v.note) != notes.end())
                v.choke (seconds, sampleRate);
    }

    // Small differences, so repeated hits never sound identical.
    static float vary (molcajete::Random& r, float amount) { return 1.0f + amount * r.bipolar(); }
    static float loudness (float velocity) { return 0.06f + 0.94f * std::pow (velocity, 1.5f); }

    void setMode (DrumVoice::Mode& m, float hz, float amp, float seconds)
    {
        m = { 0.0f, std::min (0.45f, hz / sampleRate), amp, decayStep (seconds) };
    }

    void setCrack (DrumVoice& v, float hz, float q, float amp, float seconds)
    {
        v.crack.set (hz, q, sampleRate);
        v.crackAmp = amp;
        v.crackDecay = decayStep (seconds);
    }

    void setWires (DrumVoice& v, float hz, float q, float topHz, float amp, float seconds, float rise)
    {
        v.wires.set (hz, q, sampleRate);
        v.wireTop.prepare (sampleRate);
        v.wireTop.setCutoff (topHz);
        v.wireAmp = amp;
        v.wireDecay = decayStep (seconds);
        v.wireRise = 1.0f - timeStep (rise);
    }

    static void setDrive (DrumVoice& v, float amount, float gain)
    {
        v.drive = amount;
        v.driveGain = 1.0f / std::tanh (std::max (0.3f, amount));
        v.gain = gain;
    }

    void hitKick (int note, float velocity)
    {
        const auto& k = currentKit().kick;
        fadeNotes (drums, { 35, 36 }, 0.03f);
        const float length = k.decay * decayScale();
        auto& v = startVoice (drums, note, molcajete::kickGroup, 0.0f, 0.35f, length * 1.2f);
        auto& r = v.random;
        const float hz = k.hz * tuning() * (note == 35 ? 0.92f : 1.0f) * vary (r, 0.006f);
        const float hard = 0.35f + 0.65f * velocity; // harder hits bend and click more
        const float snap = 2.0f * settings.snap;

        setMode (v.modes[0], hz, 1.0f, length);
        setMode (v.modes[1], hz * 1.72f, 0.24f * vary (r, 0.2f), length * 0.4f);
        setMode (v.modes[2], hz * 2.61f, 0.12f * vary (r, 0.2f), length * 0.25f);
        v.sweep = k.sweep * hard;
        v.sweepDecay = timeStep (k.sweepSeconds);
        v.thump = 9.0f * k.click * hard * snap;
        v.thumpDecay = timeStep (0.0022f);

        const float click = k.click * snap * velocity * velocity;
        setMode (v.clicks[0], k.clickHz * vary (r, 0.05f), 0.85f * click * vary (r, 0.15f), 0.022f);
        setMode (v.clicks[1], k.clickHz * 1.63f * vary (r, 0.05f), 0.55f * click * vary (r, 0.15f), 0.014f);
        setCrack (v, k.clickHz, 0.7f, 2.4f * click, 0.02f);
        setDrive (v, k.drive * (0.6f + 0.4f * velocity), 0.80f * loudness (velocity) * vary (r, 0.04f));
    }

    void hitSnare (int note, float velocity)
    {
        const auto& s = currentKit().snare;
        fadeNotes (drums, { 37, 38, 40 }, 0.06f);
        const float scale = decayScale();
        const float wireSeconds = s.wireDecay * scale * (0.65f + 0.35f * velocity);
        auto& v = startVoice (drums, note, molcajete::snareGroup, 0.04f, 1.0f, std::max (s.decay * scale, wireSeconds) * 1.3f);
        auto& r = v.random;
        const float hz = s.hz * tuning() * (note == 40 ? 1.12f : 1.0f) * vary (r, 0.008f);
        const float snap = 2.0f * settings.snap;

        constexpr float ratios[] { 1.0f, 1.59f, 2.14f, 2.65f, 3.60f }, amps[] { 0.75f, 0.42f, 0.24f, 0.16f, 0.12f },
                        lengths[] { 1.0f, 0.75f, 0.5f, 0.42f, 0.3f };
        for (std::size_t i = 0; i < v.modes.size(); ++i)
            setMode (v.modes[i], hz * ratios[i], s.body * amps[i] * vary (r, 0.18f) * (i == 0 ? 1.0f : 0.4f + 0.6f * velocity), s.decay * scale * lengths[i]);
        v.sweep = 0.35f * velocity;
        v.sweepDecay = timeStep (0.008f);
        v.thump = 0.8f * snap * velocity;
        v.thumpDecay = timeStep (0.0015f);

        // Soft hits barely excite the top of the wires.
        setWires (v, s.wireHz * (0.7f + 0.3f * velocity) * vary (r, 0.05f), 0.5f, 4000.0f + 2.2f * s.wireHz * velocity,
                  2.0f * s.wires * vary (r, 0.08f), wireSeconds, 0.0012f);
        setCrack (v, s.crackHz * vary (r, 0.06f), 1.1f, 2.6f * s.crack * snap * velocity, 0.035f);
        setDrive (v, s.drive * (0.5f + 0.5f * velocity), 0.74f * loudness (velocity) * vary (r, 0.05f));
    }

    void hitTom (int note, float velocity)
    {
        const auto& t = currentKit().toms;
        struct Drum { int note; float ratio, pan; };
        static constexpr Drum all[] { { 41, 1.0f, 0.5f }, { 43, 1.12f, 0.4f }, { 45, 1.36f, 0.1f }, { 47, 1.5f, 0.0f }, { 48, 1.78f, -0.25f }, { 50, 2.0f, -0.35f } };
        const auto& drum = *std::find_if (std::begin (all), std::end (all), [note] (const Drum& d) { return d.note == note; });
        fadeNotes (drums, { note }, 0.06f);
        const float length = t.decay * decayScale() * (1.15f - 0.2f * drum.ratio);
        auto& v = startVoice (drums, note, molcajete::tomGroup, drum.pan, 0.8f, length * 1.2f);
        auto& r = v.random;
        const float hz = t.hz * drum.ratio * tuning() * vary (r, 0.007f);
        const float snap = 2.0f * settings.snap;

        constexpr float ratios[] { 1.0f, 1.5f, 1.98f, 2.44f }, amps[] { 1.0f, 0.34f, 0.18f, 0.1f }, lengths[] { 1.0f, 0.55f, 0.4f, 0.28f };
        for (std::size_t i = 0; i < 4; ++i)
            setMode (v.modes[i], hz * ratios[i], amps[i] * vary (r, 0.12f) * (i == 0 ? 1.0f : 0.3f + 0.7f * velocity), length * lengths[i]);
        v.sweep = 0.45f * (0.3f + 0.7f * velocity);
        v.sweepDecay = timeStep (0.045f);
        v.thump = 2.5f * t.attack * snap * velocity;
        v.thumpDecay = timeStep (0.0025f);
        setCrack (v, 2600.0f * vary (r, 0.08f), 0.7f, 1.5f * t.attack * snap * velocity * velocity, 0.03f);
        setDrive (v, 1.1f, 0.56f * loudness (velocity) * vary (r, 0.04f));
    }

    // Side stick, clap and cowbell.
    void hitPercussion (int note, float velocity)
    {
        fadeNotes (drums, { note }, 0.03f);
        if (note == molcajete::clap)
        {
            const float length = 0.25f * decayScale();
            auto& v = startVoice (drums, note, molcajete::snareGroup, 0.04f, 0.8f, 1.3f * length);
            auto& r = v.random;
            setCrack (v, 1300.0f * vary (r, 0.05f), 1.4f, 3.2f, 0.05f);
            v.burstAmp = v.crackAmp;
            v.bursts = 3;
            v.burstLength = std::max (1, (int) (0.0095f * vary (r, 0.1f) * sampleRate));
            setWires (v, 1500.0f, 1.0f, 5000.0f + 4000.0f * velocity, 0.6f, length, 0.012f);
            setDrive (v, 1.0f, 0.55f * loudness (velocity));
        }
        else if (note == molcajete::rim)
        {
            auto& v = startVoice (drums, note, molcajete::snareGroup, 0.04f, 0.8f, 0.1f);
            auto& r = v.random;
            constexpr float hz[] { 480.0f, 1120.0f, 1710.0f, 2540.0f }, amps[] { 0.35f, 0.5f, 0.6f, 0.3f };
            for (std::size_t i = 0; i < 4; ++i)
                setMode (v.modes[i], hz[i] * tuning() * vary (r, 0.01f), amps[i] * vary (r, 0.15f), 0.06f);
            setCrack (v, 3500.0f, 0.8f, velocity, 0.01f);
            setDrive (v, 1.2f, 0.45f * loudness (velocity));
        }
        else
        {
            auto& v = startVoice (drums, note, molcajete::cymbalGroup, -0.2f, 0.8f, 0.35f);
            auto& r = v.random;
            constexpr float hz[] { 562.0f, 845.0f, 1690.0f, 2310.0f, 3420.0f }, amps[] { 0.6f, 0.7f, 0.25f, 0.2f, 0.12f };
            for (std::size_t i = 0; i < v.modes.size(); ++i)
                setMode (v.modes[i], hz[i] * vary (r, 0.003f), amps[i] * vary (r, 0.12f), i < 2 ? 0.28f : 0.12f);
            setDrive (v, 1.6f, 0.30f * loudness (velocity));
        }
    }

    struct Cymbal
    {
        int note;
        float lowHz, highHz; // range of the partials
        std::size_t partials;
        float tones, lowDecay, highDecay;
        float wash, washHz, washDecay, hiss, hissHz, hissDecay;
        float bloom, trash, gain, pan, send;
    };

    void hitCymbal (int note, float velocity)
    {
        static constexpr Cymbal all[] {
            //   low    high   n   tones  decays        wash         decay   hiss          decay   bloom    trash gain   pan     send
            { 42,  900, 13500, 40, 0.70f, 0.12f, 0.070f, 0.7f, 6500, 0.080f, 1.6f, 10500, 0.095f, 0.0003f, 0,    0.20f, -0.35f, 0.3f },
            { 44,  700, 11000, 40, 0.70f, 0.09f, 0.050f, 0.7f, 5200, 0.050f, 0.9f,  9000, 0.055f, 0.0015f, 0,    0.20f, -0.35f, 0.3f },
            { 46,  700, 13500, 48, 0.60f, 0.85f, 0.550f, 0.8f, 5800, 0.650f, 1.5f, 10000, 0.600f, 0.0008f, 0,    0.18f, -0.35f, 0.4f },
            { 49,  380, 13000, 48, 0.62f, 2.40f, 0.900f, 1.0f, 4300, 1.300f, 1.5f,  9000, 1.000f, 0.0030f, 0,    0.25f, -0.50f, 0.6f },
            { 57,  460, 14000, 48, 0.62f, 2.10f, 0.800f, 1.0f, 5000, 1.150f, 1.5f,  9800, 0.900f, 0.0025f, 0,    0.245f,  0.45f, 0.6f },
            { 55,  800, 14500, 48, 0.60f, 0.90f, 0.450f, 0.9f, 6200, 0.500f, 1.4f, 10500, 0.450f, 0.0015f, 0,    0.20f, -0.15f, 0.6f },
            { 51,  420,  9500, 40, 0.95f, 2.60f, 0.500f, 0.3f, 4200, 0.900f, 0.55f, 8500, 0.350f, 0.0002f, 0,    0.18f,  0.50f, 0.4f },
            { 59,  500, 10500, 40, 0.95f, 2.20f, 0.450f, 0.4f, 4800, 0.900f, 0.6f,  9000, 0.350f, 0.0002f, 0,    0.18f,  0.55f, 0.4f },
            { 53,  780,  6800, 16, 1.10f, 1.90f, 0.500f, 0.1f, 4200, 0.400f, 0.25f, 8500, 0.120f, 0.0002f, 0,    0.18f,  0.50f, 0.4f },
            { 52,  300, 10000, 48, 0.85f, 1.10f, 0.450f, 1.9f, 2700, 0.750f, 1.0f,  7000, 0.500f, 0.0010f, 2.2f, 0.80f,  0.60f, 0.6f },
            { 54, 4200, 14000, 24, 0.60f, 0.16f, 0.100f, 0.4f, 7000, 0.090f, 1.2f, 10500, 0.110f, 0.0015f, 0,    0.27f,  0.25f, 0.5f },
        };
        const auto& c = *std::find_if (std::begin (all), std::end (all), [note] (const Cymbal& x) { return x.note == note; });
        const bool isHat = note == 42 || note == 44 || note == 46;
        const auto& kit = currentKit();
        const float tone = isHat ? kit.hats.tone : kit.cymbals.tone;
        const float length = (isHat ? kit.hats.decay : kit.cymbals.decay) * decayScale();

        if (isHat) // one pair of hats: a new hit stops the last one
            fadeNotes (cymbals, { 42, 44, 46 }, note == 46 ? 0.08f : 0.045f);
        else
            fadeNotes (cymbals, { note }, note == 51 || note == 59 ? 1.2f : 0.5f);

        auto& v = startVoice (cymbals, note, isHat ? molcajete::hatGroup : molcajete::cymbalGroup, c.pan, c.send,
                              1.3f * length * std::max ({ c.lowDecay, c.washDecay, c.hissDecay }));
        auto& r = v.random;

        // The partials belong to the cymbal, so they stay put from hit to hit; how
        // strongly each one rings depends on where and how hard the stick lands.
        molcajete::Random metal;
        metal.seed ((std::uint64_t) (note * 977 + settings.kit));
        v.partials = c.partials;
        const float octaves = std::log2 (c.highHz / c.lowHz);
        const float dullness = 0.9f * (1.0f - velocity);
        for (std::size_t i = 0; i < c.partials; ++i)
        {
            const float place = ((float) i + metal.unit()) / (float) c.partials;
            const float hz = c.lowHz * tone * std::exp2 (octaves * std::pow (place, 0.75f));
            const float seconds = length * (c.lowDecay + (c.highDecay - c.lowDecay) * place) * (0.7f + 0.6f * metal.unit());
            const float amp = (0.55f + 0.9f * metal.unit()) * vary (r, 0.35f) * std::exp2 (-dullness * octaves * place) * (0.45f + 0.55f * std::min (1.0f, 4.0f * place));
            const float phase = twoPi * r.unit();
            if (hz > 18000.0f || hz > 0.45f * sampleRate)
                continue;
            const float w = twoPi * hz / sampleRate, step = decayStep (seconds);
            v.c1[i] = 2.0f * step * std::cos (w);
            v.c2[i] = step * step;
            v.y1[i] = amp * std::sin (phase - w) / step;
            v.y2[i] = amp * std::sin (phase - 2.0f * w) / (step * step);
        }
        v.tones = c.tones * 1.6f / std::sqrt ((float) c.partials);
        v.wash.set (c.washHz * tone * (0.75f + 0.25f * velocity), 0.7f, sampleRate);
        v.washAmp = 1.5f * c.wash * vary (r, 0.08f);
        v.washDecay = decayStep (c.washDecay * length);
        v.hiss.set (std::min (14500.0f, c.hissHz * tone), 0.9f, sampleRate);
        v.hissAmp = 1.2f * c.hiss * velocity * (0.7f + 0.6f * settings.snap) * vary (r, 0.08f);
        v.hissDecay = decayStep (c.hissDecay * length);
        v.bloomStep = 1.0f - timeStep (c.bloom);
        v.trash = c.trash;
        v.gain = c.gain * (isHat ? kit.hats.level : kit.cymbals.level) * loudness (velocity) * vary (r, 0.05f);
    }

    void renderVoices (float* left, float* right, int numSamples)
    {
        if (numSamples <= 0)
            return;
        using Chunk = std::array<float, (std::size_t) maxChunk>;
        std::array<Chunk, molcajete::numGroups> gains;
        Chunk sendL {}, sendR {};
        const auto n = (std::size_t) numSamples;
        for (std::size_t g = 0; g < gains.size(); ++g)
            for (std::size_t i = 0; i < n; ++i)
                gains[g][i] = groupGains[g].next (groupTargets[g]);
        std::fill (left, left + n, 0.0f);
        std::fill (right, right + n, 0.0f);

        const auto add = [&] (auto& pool)
        {
            for (auto& v : pool)
                for (std::size_t i = 0; i < n && v.active; ++i)
                {
                    const float x = v.next() * gains[(std::size_t) v.group][i];
                    left[i] += v.left * x;
                    right[i] += v.right * x;
                    sendL[i] += v.send * v.left * x;
                    sendR[i] += v.send * v.right * x;
                }
        };
        add (drums);
        add (cymbals);

        for (std::size_t i = 0; i < n; ++i)
        {
            float roomL = 0.0f, roomR = 0.0f;
            room.process (sendL[i], sendR[i], roomL, roomR);
            const float wet = roomLevel.next (roomTarget);
            finish (left[i] + wet * roomL, right[i] + wet * roomR, left[i], right[i]);
        }
    }

    // The drum bus: rumble filter, compressor, drive and a ceiling at 0 dB.
    void finish (float l, float r, float& outL, float& outR)
    {
        l = rumbleFilter[0].highpass (l);
        r = rumbleFilter[1].highpass (r);

        const float amount = glue.next (glueTarget);
        const float peak = std::max (std::abs (l), std::abs (r));
        constexpr float threshold = 0.126f; // -18 dB
        const float overDb = peak > threshold ? 20.0f * std::log10 (peak / threshold) : 0.0f;
        const float wanted = 0.75f * amount * overDb;
        reduction += (wanted > reduction ? attack : release) * (wanted - reduction);
        const float squeeze = dbToGain (5.0f * amount - reduction);

        const float push = drive.next (driveTarget);
        const float back = 1.0f / std::sqrt (push);
        const float g = output.next (outputTarget);
        outL = g * molcajete::softClip (back * std::tanh (push * squeeze * l));
        outR = g * molcajete::softClip (back * std::tanh (push * squeeze * r));
    }

    std::array<DrumVoice, 16> drums;
    std::array<CymbalVoice, 12> cymbals;
    molcajete::Sequencer sequencer;
    molcajete::Room room;
    MolcajeteSettings settings;
    std::array<Smoothed, molcajete::numGroups> groupGains;
    std::array<float, molcajete::numGroups> groupTargets {};
    Smoothed output, roomLevel, drive, glue;
    float outputTarget = 1.0f, roomTarget = 0.0f, driveTarget = 1.0f, glueTarget = 0.0f;
    std::array<OnePole, 2> rumbleFilter;
    float attack = 1.0f, release = 1.0f, reduction = 0.0f, noiseGain = 1.0f, sampleRate = 44100.0f;
    int roomKit = -1;
    std::uint64_t hits = 0;
};
} // namespace taqueria
