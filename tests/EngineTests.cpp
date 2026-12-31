#include "comal/ComalEngine.h"
#include "macha/MachaEngine.h"
#include "milpa/MilpaEngine.h"
#include "pozole/PozoleEngine.h"
#include "trompo/TrompoEngine.h"

#include <cstdio>
#include <map>
#include <tuple>

using namespace taqueria;

static int failures = 0;
#define CHECK(condition) \
    do { if (! (condition)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __func__, __LINE__, #condition); } } while (false)

static float peak (const std::vector<float>& x, std::size_t from = 0)
{
    float p = 0.0f;
    for (std::size_t i = from; i < x.size(); ++i)
        p = std::max (p, std::isfinite (x[i]) ? std::abs (x[i]) : 1.0e9f);
    return p;
}

// Amplitude of one frequency, with a Hann window.
static double amplitudeAt (const std::vector<float>& x, double hz, double sr)
{
    double re = 0, im = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * M_PI * (double) i / (double) x.size());
        re += w * x[i] * std::cos (2.0 * M_PI * hz * (double) i / sr);
        im += w * x[i] * std::sin (2.0 * M_PI * hz * (double) i / sr);
    }
    return 4.0 * std::sqrt (re * re + im * im) / (double) x.size();
}

static void comalCleanAtZeroHeat()
{
    ComalEngine e;
    e.prepare (48000);
    e.set ({ .heat = 0, .mix = 0 });
    std::vector<float> x (4800);
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = 0.5f * std::sin (0.05f * (float) i);
    auto y = x;
    e.process (y.data(), nullptr, (int) y.size());
    float worst = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
        worst = std::max (worst, std::abs (x[i] - y[i]));
    CHECK (worst < 1.0e-5f);
}

static void comalEchoArrivesOnTime()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        ComalEngine e;
        e.prepare (sr);
        e.set ({ .heat = 0, .delaySeconds = 0.25f, .feedback = 0.5f, .wobble = 0, .mix = 1 });
        std::vector<float> x ((std::size_t) sr, 0.0f);
        x[0] = 1.0f;
        e.process (x.data(), nullptr, (int) x.size());
        const auto at = std::max_element (x.begin(), x.end()) - x.begin();
        CHECK (std::abs ((double) at / sr - 0.25) < 0.0001);
    }
}

static void comalStaysBoundedAndDecays()
{
    ComalEngine e;
    e.prepare (48000);
    e.set ({ .heat = 1, .toneHz = 16000, .delaySeconds = 0.02f, .feedback = 5.0f, .wobble = 1, .mix = 1 });
    std::vector<float> l (48000), r (48000);
    for (std::size_t i = 0; i < l.size(); ++i)
        l[i] = r[i] = (i / 100) % 2 ? 1.0f : -1.0f;
    l[100] = NAN;
    r[200] = INFINITY;
    e.process (l.data(), r.data(), 48000);
    CHECK (peak (l) < 4.0f && peak (r) < 4.0f);
    for (int second = 0; second < 20; ++second)
    {
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        e.process (l.data(), r.data(), 48000);
    }
    CHECK (peak (l) < 1.0e-3f && peak (r) < 1.0e-3f);
}

static void saturatorReducesAliasing()
{
    // 9 kHz driven hard at 48 kHz: the 5th harmonic (45 kHz) folds back to
    // 3 kHz, where it is most audible. (Folds near Nyquist are only mildly reduced.)
    TanhSaturator s;
    std::vector<float> smooth (48000), naive (48000);
    for (std::size_t i = 0; i < smooth.size(); ++i)
    {
        const auto x = (float) (8.0 * std::sin (2.0 * M_PI * 9000.0 * (double) i / 48000.0));
        smooth[i] = s.process (x);
        naive[i] = std::tanh (x);
    }
    std::printf("dbg %f %f\n",amplitudeAt (smooth, 21000, 48000),amplitudeAt (naive, 21000, 48000));for(double f:{3000.,15000.,21000.})std::printf("dbg %g %f %f\n",f,amplitudeAt (smooth, f, 48000),amplitudeAt (naive, f, 48000));
    CHECK (amplitudeAt (smooth, 3000, 48000) < 0.05 * amplitudeAt (naive, 3000, 48000));
}

static void trompoIsInTune()
{
    TrompoEngine e;
    e.prepare (48000);
    e.set ({ .spread = 0, .sub = 0, .cutoffHz = 18000, .filterEnv = 0 });
    e.noteOn (69, 1.0f);
    std::vector<float> l (48000), r (48000);
    e.render (l.data(), r.data(), 48000);
    const double a = amplitudeAt (l, 440, 48000);
    CHECK (a > 0.05);
    CHECK (a > 20 * amplitudeAt (l, 430, 48000) && a > 20 * amplitudeAt (l, 450, 48000));
}

static void trompoReleasesToSilence()
{
    TrompoEngine e;
    e.prepare (44100);
    e.set ({ .env = { 0.001f, 0.1f, 0.8f, 0.1f } });
    std::vector<float> l (44100), r (44100);
    for (int note = 40; note < 60; ++note) // more notes than voices
        e.noteOn (note, 1.0f);
    e.render (l.data(), r.data(), 44100);
    CHECK (e.activeVoices() == TrompoEngine::numVoices);
    CHECK (peak (l) > 0.05f && peak (l) <= 1.0f);
    for (int note = 40; note < 60; ++note)
        e.noteOff (note);
    e.render (l.data(), r.data(), 44100);
    CHECK (e.activeVoices() == 0);
    CHECK (peak (l, 44000) == 0.0f);
}

static void trompoPedalHoldsNotes()
{
    TrompoEngine e;
    e.prepare (44100);
    e.set ({ .env = { 0.001f, 0.1f, 0.8f, 0.05f } });
    std::vector<float> l (44100), r (44100);
    e.setPedal (true);
    e.noteOn (60, 1.0f);
    e.noteOff (60);
    e.render (l.data(), r.data(), 44100);
    CHECK (e.activeVoices() == 1);
    e.setPedal (false);
    e.render (l.data(), r.data(), 44100);
    CHECK (e.activeVoices() == 0);
}

static void trompoSurvivesExtremes()
{
    TrompoEngine e;
    e.prepare (44100);
    e.set ({ .shape = 1, .spread = 1, .spinHz = 4, .sub = 1, .cutoffHz = 18000, .resonance = 1, .filterEnv = 1, .outputDb = 0 });
    for (int note : { 0, 12, 64, 100, 127 })
        e.noteOn (note, 1.0f);
    e.setBend (2.0f);
    std::vector<float> l (44100), r (44100);
    e.render (l.data(), r.data(), 44100);
    CHECK (peak (l) <= 1.0f && peak (r) <= 1.0f);
}

using Event = std::tuple<long, bool, int>;

static std::vector<Event> playMilpa (const MilpaSettings& s, int blockSize, long total)
{
    MilpaEngine e;
    std::vector<Event> events;
    const double beatsPerSample = 123.0 / (60.0 * 48000.0);
    for (long pos = 0; pos < total; pos += blockSize)
        e.process (s, true, (double) pos * beatsPerSample, 123.0, 48000.0, blockSize,
                   [&] (int offset, bool on, int note, float) { events.emplace_back (pos + offset, on, note); });
    e.process (s, false, 0, 123.0, 48000.0, blockSize,
               [&] (int, bool on, int note, float) { events.emplace_back (total, on, note); });
    return events;
}

static void euclidSpreadsPulses()
{
    for (int steps = 1; steps <= 16; ++steps)
        for (int pulses = 0; pulses <= 16; ++pulses)
        {
            int hits = 0;
            for (int i = 0; i < steps; ++i)
                hits += euclidHit (pulses, steps, i);
            CHECK (hits == std::min (pulses, steps));
        }
    // The tresillo: x..x..x.
    CHECK (euclidHit (3, 8, 0) && euclidHit (3, 8, 3) && euclidHit (3, 8, 6));
}

static void milpaIgnoresBlockSize()
{
    const long total = 48000L * 64;
    // Compared note by note: hosts sort events by time, so the order in which
    // different notes are emitted within a block does not matter.
    const auto byNote = [] (const std::vector<Event>& events)
    {
        std::map<int, std::vector<std::pair<long, bool>>> result;
        for (const auto& [time, on, note] : events)
            result[note].emplace_back (time, on);
        return result;
    };
    const auto a = byNote (playMilpa ({}, 64, total));
    auto b = byNote (playMilpa ({}, 2048, total));
    CHECK (a.size() > 5 && a.size() == b.size());
    for (const auto& [note, events] : a)
    {
        const auto& other = b[note];
        CHECK (events.size() == other.size());
        for (std::size_t i = 0; i < std::min (events.size(), other.size()); ++i)
            CHECK (std::abs (events[i].first - other[i].first) <= 1 && events[i].second == other[i].second);
    }
}

static void milpaClosesNotesAndStaysInScale()
{
    for (int scale = 0; scale < (int) MilpaEngine::scales().size(); ++scale)
        for (float gate : { 0.05f, 0.6f, 1.0f })
        {
            MilpaSettings s;
            s.scale = scale;
            s.root = 2;
            s.gate = gate;
            s.mutation = 1.0f;
            std::map<int, int> held;
            const auto& notes = MilpaEngine::scales()[(std::size_t) scale];
            for (const auto& [time, on, note] : playMilpa (s, 512, 480000))
            {
                held[note] += on ? 1 : -1;
                CHECK (held[note] == 0 || held[note] == 1);
                CHECK (std::count (notes.begin(), notes.end(), (note - s.root + 120) % 12) == 1);
            }
            for (const auto& [note, count] : held)
                CHECK (count == 0);
        }
}

static void milpaFollowsJumps()
{
    MilpaEngine e;
    std::map<int, int> held;
    const auto emit = [&] (int offset, bool on, int note, float)
    {
        held[note] += on ? 1 : -1;
        CHECK (offset >= 0 && offset < 512);
    };
    for (double beat : { 0.0, 100.0, -3.0, 0.0, 0.0, 7.3 })
        e.process ({}, true, beat, 120, 48000, 512, emit);
    e.process ({}, false, 0, 120, 48000, 512, emit);
    for (const auto& [note, count] : held)
        CHECK (count == 0);
}

// --- Macha ---

// Synthetic plucked guitar (Karplus-Strong): power chords, then a ringing one. Peaks at -12 dBFS.
static std::vector<float> machaGuitar (double sr, double seconds)
{
    std::vector<float> out ((std::size_t) (sr * seconds), 0.0f);
    const auto pluck = [&] (double at, double hz, double length)
    {
        std::vector<float> string ((std::size_t) (sr / hz));
        OnePole body, pickup;
        body.prepare (sr);
        body.setCutoff (300.0f);
        pickup.prepare (sr);
        pickup.setCutoff (4500.0f);
        unsigned seed = 7;
        float mean = 0.0f;
        for (int pass = 0; pass < 2; ++pass)
            for (auto& x : string)
            {
                seed = seed * 1664525u + 1013904223u;
                x = pickup.lowpass (body.lowpass ((float) (seed >> 8) / 8388608.0f - 1.0f));
            }
        for (float x : string)
            mean += x / (float) string.size();
        const float decay = std::pow (10.0f, -1.0f / (float) hz);
        float previous = 0.0f;
        const auto start = (std::size_t) (at * sr), count = (std::size_t) (length * sr);
        for (std::size_t i = 0; i < count && start + i < out.size(); ++i)
        {
            float& x = string[i % string.size()];
            if (i < string.size())
                x -= mean;
            const float now = x;
            x = decay * (0.75f * now + 0.25f * previous);
            previous = now;
            out[start + i] += now * std::min (1.0f, (float) (count - i) / (0.01f * (float) sr));
        }
    };
    for (double t = 0.0; t < seconds; t += 0.5)
    {
        const bool last = t + 1.0 >= seconds;
        for (double ratio : { 1.0, 1.5, 2.0 })
            pluck (t, (std::fmod (t, 2.0) < 1.0 ? 82.41 : 110.0) * ratio, last ? 1.0 : 0.48);
        if (last)
            break;
    }
    const float scale = 0.25f / peak (out);
    for (auto& x : out)
        x *= scale;
    return out;
}

static double machaLoudness (const std::vector<float>& x, double sr) // LUFS, ungated
{
    const auto shelf = macha::Biquad::shelf (1682.0, 4.0, true, sr), cut = macha::Biquad::highpass (38.0, 0.5, sr);
    macha::BiquadMemory a, b;
    double sum = 0.0;
    for (float v : x)
        sum += std::pow (b.process (cut, a.process (shelf, v)), 2.0);
    return -0.691 + 10.0 * std::log10 (sum / (double) x.size() + 1.0e-15);
}

static std::vector<float> machaPlay (const MachaSettings& s, std::vector<float> x, double sr = 48000)
{
    MachaEngine e;
    e.prepare (sr);
    e.set (s);
    e.process (x.data(), nullptr, (int) x.size());
    return x;
}

static std::vector<float> machaSine (double hz, float level, double sr, double seconds = 1.0)
{
    std::vector<float> x ((std::size_t) (sr * seconds));
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = level * (float) std::sin (2.0 * M_PI * hz * (double) i / sr);
    return x;
}

// Amplitude of one frequency once the start has settled.
static double machaSettled (const std::vector<float>& x, double hz, double sr)
{
    return amplitudeAt ({ x.begin() + (long) x.size() / 2, x.end() }, hz, sr);
}

static void machaSurvivesExtremesAndDecays()
{
    for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int amp = -1; amp <= 6; ++amp) // out of range on purpose
        {
            MachaEngine e;
            e.prepare (sr);
            e.set ({ .inputDb = 24, .gateDb = -80, .overdrive = 1, .tightHz = 20, .amp = amp, .gain = 1, .bassDb = 12, .midDb = 12,
                     .trebleDb = 12, .presenceDb = 12, .power = 1, .cabinet = amp, .mic = 0, .reverb = 1 });
            std::vector<float> l ((std::size_t) (0.3 * sr)), r (l.size());
            for (std::size_t i = 0; i < l.size(); ++i)
                l[i] = r[i] = (i / 100) % 2 ? 1.0f : -1.0f;
            l[100] = NAN;
            r[200] = INFINITY;
            r[300] = -1.0e30f;
            e.process (l.data(), r.data(), (int) l.size());
            CHECK (peak (l) < 8.0f && peak (r) < 8.0f);
            std::vector<float> silence ((std::size_t) (3.0 * sr), 0.0f), other = silence;
            e.process (silence.data(), other.data(), (int) silence.size());
            CHECK (peak (silence, silence.size() - 1000) < 1.0e-3f && peak (other, other.size() - 1000) < 1.0e-3f);
        }
}

static void machaKeepsSilence()
{
    for (int amp = 0; amp < 6; ++amp)
        CHECK (peak (machaPlay ({ .gateDb = -80, .amp = amp, .gain = 1 }, std::vector<float> (48000, 0.0f))) < 1.0e-6f);
}

static void machaIgnoresBlockSize()
{
    const auto input = machaGuitar (48000, 2);
    const MachaSettings s { .overdrive = 0.3f, .amp = 5, .reverb = 0.5f };
    std::vector<std::vector<float>> results;
    for (int block : { 1, 37, 4096 })
    {
        MachaEngine e;
        e.prepare (48000);
        auto l = input, r = input;
        for (int at = 0; at < (int) l.size(); at += block)
        {
            e.set (s);
            e.process (l.data() + at, r.data() + at, std::min (block, (int) l.size() - at));
        }
        results.push_back (l);
    }
    CHECK (results[0] == results[1] && results[0] == results[2]);
}

static void machaMonoMatchesStereo()
{
    MachaEngine a, b;
    a.prepare (48000);
    b.prepare (48000);
    a.set ({ .amp = 2 });
    b.set ({ .amp = 2 });
    auto l1 = machaGuitar (48000, 1), r1 = l1, l2 = l1, r2 = std::vector<float> (l1.size(), 9.0f);
    a.process (l1.data(), r1.data(), (int) l1.size());
    b.process (l2.data(), r2.data(), (int) l2.size(), true); // must not read the right side
    CHECK (l1 == l2 && r1 == r2);
}

static void machaReportsItsLatency()
{
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        macha::Oversampler o;
        o.prepare (sr);
        const double hz = 200.0, step = 2.0 * M_PI * hz / sr;
        double re = 0.0, im = 0.0;
        for (int i = 0; i < (int) sr; ++i)
        {
            const double y = o.process ((float) std::sin (step * i), [] (float x) { return x; });
            if (i >= (int) sr / 2)
            {
                re += y * std::sin (step * i);
                im += y * std::cos (step * i);
            }
        }
        CHECK (std::abs (-std::atan2 (im, re) / step - o.delay()) < 0.05);
        MachaEngine e;
        e.prepare (sr);
        CHECK (e.latencySamples() >= 1 && e.latencySamples() <= 6);
    }
}

static void machaAmpsAreEquallyLoud()
{
    const auto guitar = machaGuitar (48000, 4);
    for (int amp = 0; amp < 6; ++amp)
        for (float gain : { 0.0f, 0.3f, 0.5f, 1.0f })
            for (int cabinet = 0; cabinet < 6; ++cabinet)
            {
                if (cabinet != 3 && gain != 0.5f)
                    continue;
                const auto y = machaPlay ({ .amp = amp, .gain = gain, .cabinet = cabinet, .reverb = 0 }, guitar);
                CHECK (std::abs (machaLoudness (y, 48000) + 18.0) < 2.0);
                CHECK (peak (y) < 0.95f);
            }
}

static void machaAmpsGetHeavier()
{
    // How much a 12 dB louder input raises the output: less for heavier amps.
    const auto guitar = machaGuitar (48000, 2);
    double previous = 12.0;
    for (int amp = 0; amp < 6; ++amp)
    {
        const double range = machaLoudness (machaPlay ({ .inputDb = 6, .amp = amp, .reverb = 0 }, guitar), 48000)
                           - machaLoudness (machaPlay ({ .inputDb = -6, .amp = amp, .reverb = 0 }, guitar), 48000);
        CHECK (range < previous);
        previous = range;
    }
    CHECK (previous < 1.5);
}

static void machaAddsHarmonicsButNoOffset()
{
    for (int amp = 0; amp < 6; ++amp)
    {
        const auto y = machaPlay ({ .amp = amp, .gain = 0.7f, .cabinet = 0, .reverb = 0 }, machaSine (220, 0.25f, 48000));
        const double first = machaSettled (y, 220, 48000);
        CHECK (machaSettled (y, 440, 48000) > 0.002 * first); // even, from the asymmetric stages
        CHECK (machaSettled (y, 660, 48000) > 0.03 * first);
        double offset = 0.0;
        for (std::size_t i = 24000; i < y.size(); ++i)
            offset += y[i] / 24000.0;
        CHECK (std::abs (offset) < 1.0e-4);
    }
}

static void machaAliasesLittle()
{
    // 5012 Hz at full gain without a cabinet. Frequencies where harmonics up to the 60th fold back:
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int amp = 0; amp < 6; ++amp)
        {
            const auto y = machaPlay ({ .gateDb = -80, .overdrive = 1, .amp = amp, .gain = 1, .cabinet = 0, .reverb = 0 }, machaSine (5012, 0.25f, sr));
            const double first = machaSettled (y, 5012, sr);
            for (int harmonic = 5; harmonic <= 60; ++harmonic)
            {
                const double folded = std::abs (std::remainder (5012.0 * harmonic, sr));
                if (folded > 40.0 && folded < 16000.0 && std::abs (std::remainder (folded, 5012.0)) > 40.0)
                    CHECK (machaSettled (y, folded, sr) < 0.002 * first); // -54 dB
            }
        }
}

static void machaCabinetsRollOff()
{
    const auto response = [] (int cabinet, float mic, double hz, double sr)
    {
        const MachaSettings s { .gateDb = -80, .tightHz = 20, .amp = 0, .gain = 0, .cabinet = cabinet, .mic = mic, .reverb = 0 };
        return 20.0 * std::log10 (machaSettled (machaPlay (s, machaSine (hz, 0.001f, sr), sr), hz, sr));
    };
    for (int cabinet = 1; cabinet <= 5; ++cabinet)
    {
        CHECK (response (cabinet, 0.3f, 10000, 48000) < response (cabinet, 0.3f, 1000, 48000) - 15.0);
        CHECK (response (cabinet, 0.3f, 10000, 48000) < response (0, 0.3f, 10000, 48000) - 18.0);
        CHECK (response (cabinet, 1.0f, 4000, 48000) < response (cabinet, 0.0f, 4000, 48000) - 3.0); // darker at the edge
        for (double hz : { 100.0, 1000.0, 3000.0, 5000.0 }) // same tone at any sample rate
            CHECK (std::abs (response (cabinet, 0.3f, hz, 44100) - response (cabinet, 0.3f, hz, 96000)) < 1.0);
    }
}

static void machaGateOpensFastAndFadesOnce()
{
    MachaEngine e;
    e.prepare (48000);
    e.set ({ .gateDb = -55, .amp = 5, .reverb = 0 });
    unsigned seed = 1;
    int changes = 0;
    double openedAt = -1.0, closedAt = -1.0;
    float loudestBefore = 0.0f;
    bool wasOpen = false;
    for (int i = 0; i < 48000 * 6; ++i)
    {
        // Hiss at -66 dBFS peak, then a note that takes four seconds to disappear into it.
        seed = seed * 1664525u + 1013904223u;
        float x = 0.0005f * ((float) (seed >> 8) / 8388608.0f - 1.0f);
        const double t = i / 48000.0 - 1.0;
        if (t >= 0.0)
            x += (float) (0.25 * std::exp (-1.9 * t) * (std::sin (2 * M_PI * 82.4 * t) + 0.5 * std::sin (2 * M_PI * 165.5 * t)));
        e.process (&x, nullptr, 1);
        if (t < 0.0)
            loudestBefore = std::max (loudestBefore, std::abs (x));
        const bool open = e.gateGain() > 0.5f;
        changes += open != wasOpen;
        if (open && openedAt < 0.0)
            openedAt = t;
        if (! open && wasOpen)
            closedAt = t;
        wasOpen = open;
    }
    CHECK (loudestBefore < 1.0e-4f);
    CHECK (openedAt >= 0.0 && openedAt < 0.002);
    CHECK (closedAt > 2.5 && changes == 2);

    // Muted strings: closed soon after, for tight stops.
    auto chug = machaSine (82.4, 0.25f, 48000, 0.5);
    e.reset();
    e.set ({ .gateDb = -50, .amp = 5, .reverb = 0 });
    e.process (chug.data(), nullptr, (int) chug.size());
    std::vector<float> silence ((std::size_t) (0.12 * 48000), 0.0f);
    e.process (silence.data(), nullptr, (int) silence.size());
    CHECK (e.gateGain() < 0.01f);
}

static void machaSwitchesWithoutClicks()
{
    // A clean, quiet note: any jump much larger than the note's own slope is a click.
    MachaEngine e;
    e.prepare (48000);
    MachaSettings s { .gateDb = -80, .amp = 0, .gain = 0.2f, .reverb = 0 };
    e.set (s);
    auto x = machaSine (110, 0.1f, 48000, 2.0);
    const auto jump = [&x] (int from, int to)
    {
        float worst = 0.0f;
        for (int i = from + 1; i < to; ++i)
            worst = std::max (worst, std::abs (x[(std::size_t) i] - x[(std::size_t) i - 1]));
        return worst;
    };
    e.process (x.data(), nullptr, 24000);
    s.cabinet = 5;
    e.set (s);
    e.process (x.data() + 24000, nullptr, 24000);
    s.cabinet = 0;
    s.gain = 0.6f;
    s.bassDb = 6.0f;
    e.set (s);
    e.process (x.data() + 48000, nullptr, 48000);
    CHECK (jump (24000, 40000) < 1.5f * jump (12000, 24000));
    CHECK (jump (48000, 60000) < 1.5f * std::max (jump (40000, 48000), jump (84000, 96000)));
}

// Pozole: a test voice made of glottal pulses through the resonances of an open "a".
static std::vector<float> sing (double hz, double seconds, double sr, float level = 0.3f, double vibratoSemitones = 0.0)
{
    std::vector<float> x ((std::size_t) (seconds * sr));
    double phase = 0, slope = 0, before = 0;
    std::array<std::array<double, 2>, 3> memory {};
    constexpr double formants[] { 800, 1150, 2900 };
    double loudest = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double step = hz * std::exp2 (vibratoSemitones * std::sin (2.0 * M_PI * 5.5 * (double) i / sr) / 12.0) / sr;
        phase += step;
        double pulse = 0;
        if (phase >= 1.0)
        {
            phase -= 1.0;
            const double late = phase / step; // the closure fell between two samples
            pulse = 1.0 - late;
            before = late;
        }
        else
        {
            pulse = before;
            before = 0;
        }
        slope += pulse - 2.0 * M_PI * 150.0 / sr * slope;
        double y = slope;
        for (std::size_t k = 0; k < 3; ++k)
        {
            const double r = std::exp (-M_PI * 100.0 / sr), a = 2.0 * r * std::cos (2.0 * M_PI * formants[k] / sr);
            y = (1.0 - a + r * r) * y + a * memory[k][0] - r * r * memory[k][1];
            memory[k] = { y, memory[k][0] };
        }
        x[i] = (float) y;
        loudest = std::max (loudest, std::abs (y));
    }
    for (auto& v : x)
        v *= level / (float) loudest;
    return x;
}

static std::vector<float> hiss (double seconds, double sr, float level, bool onlyHighs)
{
    std::vector<float> x ((std::size_t) (seconds * sr));
    unsigned seed = 1;
    ShapeFilter a, b;
    a.highpass (ShapeFilter::warp (5500.0f, (float) sr), 0.541f);
    b.highpass (ShapeFilter::warp (5500.0f, (float) sr), 1.307f);
    for (auto& v : x)
    {
        seed = seed * 1664525u + 1013904223u;
        v = level * ((float) (seed >> 8) / 8388608.0f - 1.0f);
        if (onlyHighs)
            v = b.process (a.process (v));
    }
    return x;
}

static double loudness (const std::vector<float>& x, std::size_t from)
{
    double sum = 0;
    for (std::size_t i = from; i < x.size(); ++i)
        sum += (double) x[i] * x[i];
    return std::sqrt (sum / (double) (x.size() - from));
}

static PozoleSettings plainPozole()
{
    return { .lowCutHz = 20, .deEss = 0, .compress = 0, .grit = 0, .reverb = 0 };
}

static std::vector<float> cookPozole (const std::vector<float>& x, const PozoleSettings& s, double sr = 48000, int blockSize = 512)
{
    PozoleEngine e;
    e.prepare (sr);
    auto l = x, r = x;
    for (std::size_t i = 0; i < x.size(); i += (std::size_t) blockSize)
    {
        e.set (s);
        e.process (l.data() + i, r.data() + i, (int) std::min ((std::size_t) blockSize, x.size() - i));
    }
    l.insert (l.end(), r.begin(), r.end());
    return l; // left, then right
}

static PozoleSettings fullPozole()
{
    return { .lowCutHz = 300, .gateDb = -60, .tuner = { 3, 6, 1.0f, 1.0f }, .deEss = 1, .compress = 1, .grit = 1,
             .bodyDb = 9, .presenceDb = 9, .airDb = 9, .width = 1, .echo = 1, .echoSeconds = 0.1f, .reverb = 1, .outputDb = 12 };
}

static void pozoleStaysBoundedAndDecays()
{
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto x = sing (150, 0.5, sr, 1.0f);
        const auto loud = hiss (0.25, sr, 1.0f, false);
        x.insert (x.end(), loud.begin(), loud.end());
        x[1000] = NAN;
        x[2000] = INFINITY;
        x[3000] = -1.0e30f;
        x.resize (x.size() + (std::size_t) (6.0 * sr), 0.0f);
        const auto y = cookPozole (x, fullPozole(), sr);
        CHECK (peak (y) <= 1.0f && peak (y) > 0.1f);
        CHECK (peak (y, y.size() - 1000) < 1.0e-3f);
    }
    CHECK (peak (cookPozole (std::vector<float> (48000), fullPozole())) == 0.0f);
}

static void pozoleIgnoresBlockSize()
{
    const auto x = sing (207, 0.6, 48000, 0.3f, 0.4);
    CHECK (cookPozole (x, fullPozole(), 48000, 1) == cookPozole (x, fullPozole(), 48000, 1024));
}

// With everything at zero, and for anything without a pitch, the tuner is only a delay.
static void pozoleTunerLeavesNoiseAlone()
{
    for (double sr : { 44100.0, 96000.0 })
    {
        VocalTuner tuner;
        tuner.prepare (sr);
        tuner.set ({ 0, 0, 1.0f, 1.0f });
        const auto x = hiss (1.0, sr, 0.3f, false);
        const auto delay = (std::size_t) tuner.latencySamples();
        CHECK (std::abs ((double) delay / sr - 0.011) < 0.0001);
        bool same = true;
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            float y = x[i];
            tuner.process (y, nullptr);
            same = same && (i < delay ? y == 0.0f : y == x[i - delay]);
        }
        CHECK (same);
    }
}

static void pozoleSingsInTune()
{
    // 35 cents sharp or flat of notes from E2 to E5: robotic tuning lands on the note.
    for (int note : { 40, 45, 52, 57, 64, 69, 76 })
        for (double error : { -0.35, 0.35 })
        {
            const double wanted = 440.0 * std::exp2 ((note - 69) / 12.0), sung = wanted * std::exp2 (error / 12.0);
            VocalTuner tuner;
            tuner.prepare (48000);
            tuner.set ({ 0, 0, 1.0f, 1.0f });
            auto x = sing (sung, 1.5, 48000);
            for (auto& v : x)
                tuner.process (v, nullptr);
            CHECK (std::abs (1200.0 * std::log2 (tuner.detectedHz() / sung)) < 5.0);
            x.erase (x.begin(), x.begin() + 24000); // one second, once settled
            // Compare a harmonic high enough to tell the two pitches apart.
            const int harmonic = std::max (1, (int) (800.0 / wanted));
            CHECK (amplitudeAt (x, harmonic * wanted, 48000) > 8 * amplitudeAt (x, harmonic * sung, 48000));
        }
}

static void pozoleKeepsVibratoUnlessRobotic()
{
    const auto wobble = [] (float speed)
    {
        VocalTuner tuner;
        tuner.prepare (48000);
        tuner.set ({ 0, 0, 1.0f, speed });
        PitchDetector listener;
        listener.prepare (48000);
        float low = 1.0e9f, high = 0.0f;
        const auto x = sing (220, 1.5, 48000, 0.3f, 0.3);
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            float y = x[i];
            tuner.process (y, nullptr);
            if (listener.push (y) && listener.isVoiced() && i > 24000)
            {
                low = std::min (low, listener.period());
                high = std::max (high, listener.period());
            }
        }
        return 1200.0f * std::log2 (high / low);
    };
    CHECK (wobble (0.0f) > 50.0f); // 60 cents from end to end
    CHECK (wobble (1.0f) < 15.0f);
}

static void pozoleDeEssesOnlySibilance()
{
    auto off = plainPozole(), on = off;
    on.deEss = 1.0f;
    const auto s = hiss (1.0, 48000, 0.3f, true), a = sing (220, 1.0, 48000);
    CHECK (loudness (cookPozole (s, on), 4800) < 0.4 * loudness (cookPozole (s, off), 4800));
    CHECK (loudness (cookPozole (a, on), 4800) > 0.99 * loudness (cookPozole (a, off), 4800));
}

static void pozoleGatesAndLevels()
{
    auto off = plainPozole(), on = off;
    on.gateDb = -40;
    const auto quiet = hiss (1.0, 48000, 0.001f, false);
    CHECK (loudness (cookPozole (quiet, on), 90000) < 0.02 * loudness (cookPozole (quiet, off), 90000));

    on = off;
    on.compress = 0.8f;
    const auto range = [] (const PozoleSettings& settings)
    {
        return loudness (cookPozole (sing (220, 1.0, 48000, 0.7f), settings), 24000)
             / loudness (cookPozole (sing (220, 1.0, 48000, 0.09f), settings), 24000);
    };
    CHECK (range (on) < 0.4 * range (off));
}

int main()
{
    comalCleanAtZeroHeat();
    comalEchoArrivesOnTime();
    comalStaysBoundedAndDecays();
    saturatorReducesAliasing();
    trompoIsInTune();
    trompoReleasesToSilence();
    trompoPedalHoldsNotes();
    trompoSurvivesExtremes();
    euclidSpreadsPulses();
    milpaIgnoresBlockSize();
    milpaClosesNotesAndStaysInScale();
    milpaFollowsJumps();
    machaSurvivesExtremesAndDecays();
    machaKeepsSilence();
    machaIgnoresBlockSize();
    machaMonoMatchesStereo();
    machaReportsItsLatency();
    machaAmpsAreEquallyLoud();
    machaAmpsGetHeavier();
    machaAddsHarmonicsButNoOffset();
    machaAliasesLittle();
    machaCabinetsRollOff();
    machaGateOpensFastAndFadesOnce();
    machaSwitchesWithoutClicks();
    pozoleStaysBoundedAndDecays();
    pozoleIgnoresBlockSize();
    pozoleTunerLeavesNoiseAlone();
    pozoleSingsInTune();
    pozoleKeepsVibratoUnlessRobotic();
    pozoleDeEssesOnlySibilance();
    pozoleGatesAndLevels();
    std::printf (failures == 0 ? "All engine tests passed\n" : "%d checks failed\n", failures);
    return failures == 0 ? 0 : 1;
}
