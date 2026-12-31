#include "comal/ComalEngine.h"
#include "macha/MachaEngine.h"
#include "milpa/MilpaEngine.h"
#include "molcajete/MolcajeteEngine.h"
#include "tortillera/TortilleraEngine.h"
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

// ---- Tortillera ----

static std::vector<float> tone (double hz, double level, std::size_t length, double sr)
{
    std::vector<float> x (length);
    for (std::size_t i = 0; i < length; ++i)
        x[i] = (float) (level * std::sin (2.0 * M_PI * hz * (double) i / sr));
    return x;
}

// Decaying hits every 0.2 s, loud and soft in turn.
static std::vector<float> hits (double level, std::size_t length)
{
    std::vector<float> x (length);
    for (std::size_t i = 0; i < length; ++i)
    {
        const double t = (double) (i % 9600) / 48000.0, accent = (i / 9600) % 2 == 0 ? 1.0 : 0.4;
        x[i] = (float) (level * accent * std::exp (-t / 0.05) * std::sin (2.0 * M_PI * 180.0 * t));
    }
    return x;
}

static double power (const std::vector<float>& x, std::size_t from)
{
    double sum = 0;
    for (std::size_t i = from; i < x.size(); ++i)
        sum += (double) x[i] * x[i];
    return sum / (double) (x.size() - from);
}

static double decibels (double gain) { return 20.0 * std::log10 (gain); }

static void tortilleraFollowsTheCurve()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (float ratio : { 1.0f, 2.0f, 4.0f, 20.0f })
            for (float knee : { 0.0f, 12.0f })
                for (double in = -36.0; in <= 0.0; in += 4.0)
                {
                    TortilleraEngine e;
                    e.prepare (sr);
                    e.set ({ .thresholdDb = -20, .ratio = ratio, .kneeDb = knee, .attack = 0.002f, .release = 0.05f, .autoGain = false });
                    auto x = tone (1000, std::pow (10.0, in / 20.0), (std::size_t) sr / 2, sr);
                    e.process (x.data(), nullptr, (int) x.size());
                    const std::vector<float> settled (x.end() - (long) sr / 10, x.end());
                    // The textbook soft knee, written separately from the engine's.
                    const double over = in + 20.0, slope = 1.0 / ratio - 1.0;
                    double expected = in;
                    if (2.0 * over > knee)
                        expected = -20.0 + over / ratio;
                    else if (2.0 * std::abs (over) <= knee && knee > 0)
                        expected = in + slope * std::pow (over + knee / 2.0, 2.0) / (2.0 * knee);
                    CHECK (std::abs (decibels (amplitudeAt (settled, 1000, sr)) - expected) < 0.05);
                }
}

// Milliseconds until the gain reduction covers 63% of the way, in and out.
static std::pair<double, double> tortilleraTimes (TortilleraSettings s, double burst, double sr)
{
    TortilleraEngine e;
    e.prepare (sr);
    e.set (s);
    const auto length = (int) (burst * sr);
    double attack = -1, release = -1;
    std::vector<double> gr;
    for (int i = 0; i < length + (int) (4 * sr); ++i)
    {
        float x = (i < length ? 1.0f : 0.0f) * ((i / 4) % 2 ? 1.0f : -1.0f);
        e.process (&x, nullptr, 1);
        gr.push_back (e.gainReduction());
    }
    const double top = gr[(std::size_t) length - 1];
    for (int i = 0; i < (int) gr.size(); ++i)
    {
        if (i < length && attack < 0 && gr[(std::size_t) i] >= 0.632 * top)
            attack = 1000.0 * i / sr;
        if (i >= length && release < 0 && gr[(std::size_t) i] <= 0.368 * top)
            release = 1000.0 * (i - length) / sr;
    }
    return { attack, release };
}

static void tortilleraKeepsTime()
{
    for (double sr : { 44100.0, 96000.0 })
        for (float ms : { 1.0f, 10.0f, 50.0f })
            for (int character : { 0, 1 })
            {
                const auto [attack, release] = tortilleraTimes ({ .character = character, .thresholdDb = -30, .attack = ms / 1000, .release = ms / 100 }, 1.0, sr);
                CHECK (std::abs (attack - ms) < 0.05 * ms + 0.05);
                CHECK (std::abs (release - 16.0 - 10.0 * ms) < 0.02 * 10.0 * ms + 0.5); // plus the peak hold
            }
    // Automatic release: quick after a short peak, slow after a long one.
    const TortilleraSettings automatic { .thresholdDb = -30, .autoRelease = true };
    CHECK (tortilleraTimes (automatic, 0.02, 48000).second * 4 < tortilleraTimes (automatic, 3.0, 48000).second);
}

static void tortilleraLeavesBassClean()
{
    for (float attack : { 0.0001f, 0.01f })
        for (double hz : { 41.0, 50.0 })
        {
            TortilleraEngine e;
            e.prepare (48000);
            e.set ({ .thresholdDb = -24, .ratio = 4, .attack = attack, .release = 0.05f });
            auto x = tone (hz, 0.5, 240000, 48000);
            e.process (x.data(), nullptr, 240000);
            const std::vector<float> settled (x.end() - 48000, x.end());
            for (int harmonic : { 2, 3, 5 })
                CHECK (amplitudeAt (settled, hz * harmonic, 48000) < 0.001 * amplitudeAt (settled, hz, 48000));
        }
}

static void tortilleraLinksTheChannels()
{
    for (int character = 0; character < 4; ++character)
    {
        TortilleraEngine e;
        e.prepare (48000);
        e.set ({ .character = character, .thresholdDb = -30, .ratio = 8, .autoGain = false });
        auto l = hits (0.8, 96000), r = tone (3000, 0.001, 96000, 48000);
        const auto quiet = r;
        std::vector<float> gain;
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            e.process (&l[i], &r[i], 1);
            gain.push_back (dbToGain (-e.gainReduction()));
        }
        // The quiet side gets exactly the gain that the loud side asks for.
        float worst = 0, lowest = 1;
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            worst = std::max (worst, std::abs (r[i] - quiet[i] * gain[i]));
            lowest = std::min (lowest, gain[i]);
        }
        CHECK (lowest < 0.3f && worst < 5.0e-5f);
    }
}

static void tortilleraKeepsLoudness()
{
    for (int character = 0; character < 4; ++character)
        for (double level : { 0.1, 0.7 })
            for (float threshold : { 0.0f, -12.0f, -24.0f, -36.0f })
            {
                TortilleraEngine e;
                e.prepare (48000);
                e.set ({ .character = character, .thresholdDb = threshold, .ratio = 4 });
                const auto x = hits (level, 480000);
                auto y = x;
                e.process (y.data(), nullptr, (int) y.size());
                CHECK (std::abs (10.0 * std::log10 (power (y, 192000) / power (x, 192000))) < 1.0);
            }
}

static void tortilleraDetectorIgnoresTheKick()
{
    const auto reductionAt = [] (double hz)
    {
        TortilleraEngine e;
        e.prepare (48000);
        e.set ({ .thresholdDb = -18, .ratio = 4, .kneeDb = 0, .lowCutHz = 150 });
        auto x = tone (hz, 0.5, 48000, 48000);
        e.process (x.data(), nullptr, 48000);
        return e.gainReduction();
    };
    CHECK (reductionAt (50) < 0.1f && reductionAt (1000) > 8.5f);
}

static void tortilleraMovesWithoutClicks()
{
    // Every control jumps in the middle of a low note. A click would show as a
    // sudden bend; here the output must stay about as smooth as the note itself.
    for (int from = 0; from < 4; ++from)
        for (int to = 0; to < 4; ++to)
        {
            TortilleraEngine e;
            e.prepare (48000);
            auto x = tone (60, 0.5, 96000, 48000);
            e.set ({ .character = from, .thresholdDb = -10, .ratio = 2 });
            e.process (x.data(), nullptr, 48000);
            e.set ({ .character = to, .thresholdDb = -30, .ratio = 10, .kneeDb = 20, .attack = 0.0001f, .release = 0.02f,
                     .lowCutHz = 200, .autoGain = false, .makeupDb = 6, .mix = 0.5f });
            e.process (x.data() + 48000, nullptr, 48000);
            float bend = 0;
            for (std::size_t i = 47000; i < 60000; ++i)
                bend = std::max (bend, std::abs (x[i + 1] - 2.0f * x[i] + x[i - 1]));
            CHECK (bend < 0.003f);
        }
}

static void tortilleraIgnoresBlockSize()
{
    for (int character = 0; character < 4; ++character)
    {
        const auto play = [character] (int blockSize)
        {
            TortilleraEngine e;
            e.prepare (44100);
            auto l = hits (0.8, 44100), r = tone (300, 0.3, 44100, 44100);
            for (int i = 0; i < 44100; i += blockSize)
            {
                e.set ({ .character = character, .thresholdDb = -30, .autoRelease = true, .lowCutHz = 80, .mix = 0.7f });
                e.process (&l[(std::size_t) i], &r[(std::size_t) i], std::min (blockSize, 44100 - i));
            }
            l.insert (l.end(), r.begin(), r.end());
            return l;
        };
        CHECK (play (1) == play (512) && play (1) == play (333));
    }
}

static void tortilleraSurvivesExtremes()
{
    for (double sr : { 22050.0, 44100.0, 192000.0 })
        for (int character = -1; character < 5; ++character)
        {
            TortilleraEngine e;
            e.prepare (sr);
            const auto total = (std::size_t) sr / 2;
            std::vector<float> l (total), r (total);
            // Silence stays silent, also with a lot of gain waiting.
            e.set ({ .character = character, .thresholdDb = -60, .ratio = 20, .makeupDb = 24 });
            e.process (l.data(), r.data(), (int) total);
            CHECK (peak (l) == 0.0f && peak (r) == 0.0f);

            for (std::size_t i = 0; i < total; ++i)
                l[i] = r[i] = (i / 50) % 2 ? 1.0f : -1.0f;
            l[100] = NAN;
            r[200] = INFINITY;
            l[300] = -INFINITY;
            l[400] = 1.0e30f;
            e.set ({ .character = character, .thresholdDb = -60, .ratio = 20, .kneeDb = 0, .attack = 0, .release = 0, .makeupDb = 0 });
            e.process (l.data(), r.data(), (int) total);
            CHECK (peak (l, total / 2) < 3.0f && peak (r, total / 2) < 3.0f && peak (l) < 1.0e5f && peak (r) < 1.0e5f);

            for (int i = 0; i < 4; ++i)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                e.process (l.data(), r.data(), (int) total);
            }
            CHECK (peak (l) < 1.0e-6f && peak (r) < 1.0e-6f && e.gainReduction() < 0.1f);
        }
}

static void tortilleraDryIsUntouched()
{
    TortilleraEngine e;
    e.prepare (48000);
    e.set ({ .character = 3, .thresholdDb = -40, .mix = 0 });
    const auto x = hits (0.8, 48000);
    auto y = x;
    e.process (y.data(), nullptr, 48000);
    CHECK (x == y);
}

static void tortilleraTests()
{
    tortilleraFollowsTheCurve();
    tortilleraKeepsTime();
    tortilleraLeavesBassClean();
    tortilleraLinksTheChannels();
    tortilleraKeepsLoudness();
    tortilleraDetectorIgnoresTheKick();
    tortilleraMovesWithoutClicks();
    tortilleraIgnoresBlockSize();
    tortilleraSurvivesExtremes();
    tortilleraDryIsUntouched();
}

// --- Molcajete

struct DrumHit { long time; int note; float velocity; };
struct DrumTake { std::vector<float> left, right; std::vector<DrumHit> hits; };

// Plays a groove for some bars of 4/4 from a given beat, in blocks of the given size.
static DrumTake playMolcajete (const MolcajeteSettings& s, int blockSize, double sampleRate, double bpm, int bars, double startBeat = 0.0)
{
    MolcajeteEngine e;
    e.set (s);
    e.prepare (sampleRate);
    DrumTake take;
    const long total = std::lround (bars * 240.0 / bpm * sampleRate);
    take.left.resize ((std::size_t) total);
    take.right.resize ((std::size_t) total);
    for (long pos = 0; pos < total; pos += blockSize)
    {
        e.setTransport ({ .playing = true, .beat = startBeat + (double) pos * bpm / (60.0 * sampleRate), .bpm = bpm });
        const int n = (int) std::min<long> (blockSize, total - pos);
        e.render (take.left.data() + pos, take.right.data() + pos, n,
                  [&] (int, int note, float velocity) { take.hits.push_back ({ pos, note, velocity }); });
    }
    return take;
}

static double energyOf (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (std::size_t i = from; i < std::min (to, x.size()); ++i)
        sum += (double) x[i] * x[i];
    return sum;
}

// One hit, dry and without the drum bus.
static std::vector<float> hitMolcajete (int kit, int note, float velocity, double sampleRate = 48000.0)
{
    MolcajeteSettings s;
    s.kit = kit;
    s.drive = s.glue = s.room = 0.0f;
    MolcajeteEngine e;
    e.set (s);
    e.prepare (sampleRate);
    e.noteOn (note, velocity);
    std::vector<float> l ((std::size_t) sampleRate), r (l.size());
    e.render (l.data(), r.data(), (int) l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        l[i] = 0.5f * (l[i] + r[i]);
    return l;
}

// Share of the energy that is above a frequency, as a cheap measure of brightness.
static double brightness (const std::vector<float>& x, float hz, double sampleRate = 48000.0)
{
    OnePole a, b;
    a.prepare (sampleRate);
    b.prepare (sampleRate);
    a.setCutoff (hz);
    b.setCutoff (hz);
    double high = 0.0;
    for (float v : x)
    {
        const float h = b.highpass (a.highpass (v));
        high += (double) h * h;
    }
    return high / energyOf (x, 0, x.size());
}

static void molcajeteEveryNoteSoundsAndDecays()
{
    for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int kit = 0; kit < molcajete::numKits; kit += (sr == 48000.0 ? 1 : 3))
        {
            MolcajeteSettings s;
            s.kit = kit;
            MolcajeteEngine e;
            e.set (s);
            e.prepare (sr);
            std::vector<float> l ((std::size_t) (0.25 * sr)), r (l.size());
            for (int note = 0; note < 128; ++note)
            {
                e.reset();
                const bool known = note >= 35 && note <= 59 && note != 58;
                CHECK ((e.noteOn (note, 0.9f) >= 0) == known);
                e.render (l.data(), r.data(), (int) l.size());
                CHECK (known ? peak (l) > 0.05f && peak (l) < 1.0f : peak (l) == 0.0f);
            }
            for (int note = 35; note < 60; ++note)
                e.noteOn (note, 1.0f);
            for (int i = 0; i < 40; ++i)
                e.render (l.data(), r.data(), (int) l.size());
            CHECK (e.activeVoices() == 0);
            CHECK (peak (l) < 1.0e-4f && peak (r) < 1.0e-4f);
        }
}

static void molcajeteSurvivesExtremes()
{
    for (double sr : { 44100.0, 96000.0 })
        for (int kit = 0; kit < molcajete::numKits; ++kit)
        {
            MolcajeteSettings s { .kit = kit, .tune = 12, .snap = 1, .decay = 1, .drive = 1, .glue = 1, .room = 1,
                                  .levelsDb = { 6, 6, 6, 6, 6 }, .outputDb = 0,
                                  .groove = { 4, 2, 1, 1, 1, 1 } };
            MolcajeteEngine e;
            e.set (s);
            e.prepare (sr);
            std::vector<float> l ((std::size_t) sr / 4), r (l.size());
            for (int i = 0; i < 8; ++i)
            {
                e.setTransport ({ .playing = true, .beat = 4.0 * i, .bpm = 999.0 });
                for (int note = 0; note < 128; ++note)
                    e.noteOn (note, note % 7 == 0 ? NAN : 1.0f);
                e.render (l.data(), r.data(), (int) l.size());
                CHECK (peak (l) <= 1.0f && peak (r) <= 1.0f);
            }
        }
}

static void molcajeteChokesHats()
{
    const auto tail = [] (int choker)
    {
        MolcajeteSettings s;
        s.room = 0.0f;
        MolcajeteEngine e;
        e.set (s);
        e.prepare (48000);
        std::vector<float> l (4800), r (4800);
        e.noteOn (46, 1.0f);
        e.render (l.data(), r.data(), 4800);
        if (choker > 0)
            e.noteOn (choker, 0.05f);
        for (int i = 0; i < 2; ++i)
            e.render (l.data(), r.data(), 4800);
        return energyOf (l, 0, l.size());
    };
    CHECK (tail (0) > 1.0e-3);
    CHECK (tail (42) < 0.01 * tail (0));
    CHECK (tail (44) < 0.01 * tail (0));
    CHECK (tail (36) > 0.5 * tail (0)); // the kick leaves them ringing
}

static void molcajeteVelocityAndRepetition()
{
    for (int note : { 36, 38, 41, 42, 49, 51 })
    {
        const auto soft = hitMolcajete (0, note, 0.3f), hard = hitMolcajete (0, note, 1.0f);
        CHECK (peak (hard) > 2.0f * peak (soft));
        CHECK (brightness (hard, 2000) > 1.1 * brightness (soft, 2000));
    }
    // Two equal hits in a row are close in level but not the same sound.
    MolcajeteEngine e;
    e.prepare (48000);
    std::vector<float> a (12000), b (12000), r (12000);
    e.noteOn (36, 0.9f);
    e.render (a.data(), r.data(), 12000);
    e.noteOn (36, 0.9f);
    e.render (b.data(), r.data(), 12000);
    float difference = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i)
        difference = std::max (difference, std::abs (a[i] - b[i]));
    CHECK (difference > 0.01f);
    CHECK (std::abs (peak (a) / peak (b) - 1.0f) < 0.15f);
}

static void molcajeteKitsHaveCharacter()
{
    enum { metalcore, punk, alternative, classic, hardcore, postRock };
    // Metalcore: the clickiest kick and the brightest snare of the rock kits.
    for (int other : { punk, alternative, classic, postRock })
    {
        CHECK (brightness (hitMolcajete (metalcore, 36, 0.95f), 2500) > 1.5 * brightness (hitMolcajete (other, 36, 0.95f), 2500));
        CHECK (brightness (hitMolcajete (metalcore, 38, 0.95f), 2500) > brightness (hitMolcajete (other, 38, 0.95f), 2500));
    }
    // Room and length: punk is dry and short, alternative longer, post-rock the longest.
    const auto tail = [] (int kit)
    {
        MolcajeteEngine e;
        e.set ({ .kit = kit });
        e.prepare (48000);
        e.noteOn (38, 0.95f);
        std::vector<float> l (48000), r (48000);
        e.render (l.data(), r.data(), 48000);
        return energyOf (l, 12000, 48000) / energyOf (l, 0, 48000);
    };
    CHECK (tail (alternative) > 3.0 * tail (punk));
    CHECK (tail (postRock) > 2.0 * tail (alternative));
}

static void molcajeteGroovesAreValid()
{
    const auto isHand = [] (int note) { return note != 36 && note != 44; };
    const auto check = [&] (const molcajete::Lanes& lanes, int stepsPerBeat, bool wholeBars)
    {
        std::size_t length = 0, hits = 0;
        for (const auto& lane : lanes)
            length = std::max (length, lane.steps.size());
        CHECK (length > 0 && length % (std::size_t) (wholeBars ? 4 * stepsPerBeat : stepsPerBeat) == 0);
        for (std::size_t step = 0; step < length; ++step)
        {
            int hands = 0;
            for (const auto& lane : lanes)
            {
                if (lane.steps.empty())
                    continue;
                CHECK (molcajete::groupOf (lane.note) >= 0);
                CHECK (length % lane.steps.size() == 0);
                CHECK (wholeBars || lane.steps.size() == length);
                const char c = lane.steps[step % lane.steps.size()];
                CHECK (std::string_view (".xXgo").find (c) != std::string_view::npos);
                hits += c != '.';
                hands += c != '.' && isHand (lane.note);
            }
            CHECK (hands <= 2); // a drummer could play it
        }
        CHECK (hits > 0);
    };
    for (const auto& groove : molcajete::grooves)
    {
        const int before = failures;
        check (groove.lanes, groove.stepsPerBeat, true);
        CHECK (std::any_of (std::begin (molcajete::fills), std::end (molcajete::fills), [&] (const auto& f) { return f.style == groove.fills; }));
        if (failures != before)
            std::printf ("     in groove %s\n", groove.name);
    }
    for (const auto& fill : molcajete::fills)
        check (fill.lanes, fill.stepsPerBeat, false);
}

static void molcajeteIgnoresBlockSize()
{
    for (int groove = 1; groove <= molcajete::numGrooves; groove += 3)
    {
        MolcajeteSettings s;
        s.groove = { groove, 2, 0.8f, 1.0f, 0.4f, 1.0f };
        const auto a = playMolcajete (s, 64, 48000, 163.7, 4);
        for (int blockSize : { 1, 441, 4096 })
        {
            const auto b = playMolcajete (s, blockSize, 48000, 163.7, 4);
            CHECK (a.hits.size() == b.hits.size() && a.hits.size() > 16);
            float difference = 0.0f;
            for (std::size_t i = 0; i < a.left.size(); ++i)
                difference = std::max (difference, std::abs (a.left[i] - b.left[i]));
            CHECK (difference < 1.0e-6f);
        }
    }
}

static void molcajeteKeepsTime()
{
    // Without swing or humanize, every hit of a D-beat falls on its step.
    MolcajeteSettings s;
    int dBeat = 0;
    for (int i = 0; i < molcajete::numGrooves; ++i)
        if (std::string_view (molcajete::grooves[i].name) == "Punk: D-Beat")
            dBeat = i + 1;
    s.groove = { dBeat, 0, 0.7f, 0.0f, 0.0f, 0.0f };
    std::vector<long> kicks;
    for (const auto& hit : playMolcajete (s, 1, 48000, 120, 2).hits)
        if (hit.note == 36)
            kicks.push_back (hit.time);
    CHECK ((kicks == std::vector<long> { 0, 36000, 60000, 96000, 132000, 156000 }));

    // Fills end the phrase and a crash follows. Starting later plays the same thing.
    s.groove.fillEvery = 2;
    const auto whole = playMolcajete (s, 480, 48000, 120, 4);
    const auto late = playMolcajete (s, 480, 48000, 120, 2, 8.0);
    std::vector<DrumHit> second;
    int crashes = 0;
    for (const auto& hit : whole.hits)
    {
        crashes += hit.note == 49;
        if (hit.time >= 2 * 96000)
            second.push_back (hit);
    }
    CHECK (crashes == 2);
    CHECK (second.size() == late.hits.size());
    for (std::size_t i = 0; i < std::min (second.size(), late.hits.size()); ++i)
        CHECK (second[i].note == late.hits[i].note && second[i].time - 2 * 96000 == late.hits[i].time && second[i].velocity == late.hits[i].velocity);

    // Bars of 7/8 restart the pattern at each bar line: a kick at the start of all of them.
    s.groove.fillEvery = 0;
    MolcajeteEngine e;
    e.set (s);
    e.prepare (48000);
    std::vector<float> l (84000), r (84000);
    int first = 0;
    for (int bar = 0; bar < 4; ++bar)
    {
        e.setTransport ({ true, 3.5 * bar, 120.0, 3.5 * bar, 3.5 });
        bool started = false;
        e.render (l.data(), r.data(), 1, [&] (int, int note, float) { started = started || note == 36; });
        e.render (l.data(), r.data(), 83999);
        first += started;
    }
    CHECK (first == 4);
}

static void molcajeteComplexityAndOff()
{
    MolcajeteSettings s;
    std::size_t last = 0;
    for (float complexity : { 0.0f, 0.4f, 1.0f })
    {
        std::size_t hits = 0;
        for (int groove = 1; groove <= molcajete::numGrooves; ++groove)
        {
            s.groove = { groove, 0, 0.7f, complexity, 0.0f, 0.0f };
            hits += playMolcajete (s, 512, 22050, 200, 2).hits.size();
        }
        CHECK (hits > last);
        last = hits;
    }
    s.groove = {};
    const auto silent = playMolcajete (s, 512, 48000, 120, 4);
    CHECK (silent.hits.empty() && peak (silent.left) == 0.0f && peak (silent.right) == 0.0f);
}

static void molcajeteFollowsJumps()
{
    MolcajeteSettings s;
    s.groove = { 3, 4, 1.0f, 1.0f, 0.0f, 0.5f };
    MolcajeteEngine e;
    e.set (s);
    e.prepare (48000);
    std::vector<float> l (512), r (512);
    // A loop of one beat that wraps between blocks plays the same number of hits every time.
    std::size_t firstPass = 0;
    for (int pass = 0; pass < 6; ++pass)
    {
        std::size_t hits = 0;
        for (int block = 0; block < 47; ++block)
        {
            e.setTransport ({ .playing = true, .beat = 8.0 + block * 512 * 120.0 / (60.0 * 48000.0), .bpm = 120.0 });
            e.render (l.data(), r.data(), 512, [&] (int, int, float) { ++hits; });
        }
        if (pass == 0)
            firstPass = hits;
        CHECK (hits == firstPass && hits > 0);
    }
    for (double beat : { 100.0, -3.0, 0.0, 0.0, 7.3 })
    {
        e.setTransport ({ .playing = true, .beat = beat, .bpm = 120.0 });
        e.render (l.data(), r.data(), 512);
        CHECK (peak (l) <= 1.0f);
    }
    // Stopping plays nothing new, and what rings dies away.
    for (int i = 0; i < 48000 * 10 / 512; ++i)
    {
        e.setTransport ({ .playing = false, .beat = 7.3, .bpm = 120.0 });
        e.render (l.data(), r.data(), 512, [] (int, int, float) { CHECK (false); });
    }
    CHECK (e.activeVoices() == 0 && peak (l) < 1.0e-4f);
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
    tortilleraTests();
    molcajeteEveryNoteSoundsAndDecays();
    molcajeteSurvivesExtremes();
    molcajeteChokesHats();
    molcajeteVelocityAndRepetition();
    molcajeteKitsHaveCharacter();
    molcajeteGroovesAreValid();
    molcajeteIgnoresBlockSize();
    molcajeteKeepsTime();
    molcajeteComplexityAndOff();
    molcajeteFollowsJumps();
    std::printf (failures == 0 ? "All engine tests passed\n" : "%d checks failed\n", failures);
    return failures == 0 ? 0 : 1;
}
