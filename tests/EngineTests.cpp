#include "comal/ComalEngine.h"
#include "milpa/MilpaEngine.h"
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
    std::printf (failures == 0 ? "All engine tests passed\n" : "%d checks failed\n", failures);
    return failures == 0 ? 0 : 1;
}
