#include "barbacoa/BarbacoaEngine.h"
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

// ---- Barbacoa ----

struct BassTake { std::vector<float> left, right; };

static BarbacoaSettings bassByHand (int tone)
{
    BarbacoaSettings s;
    s.tone = tone;
    s.playLine = false;
    return s;
}

static BassTake renderBass (BarbacoaEngine& e, double seconds, double sr, int blockSize = 512)
{
    BassTake take;
    take.left.resize ((std::size_t) (seconds * sr));
    take.right.resize (take.left.size());
    for (std::size_t pos = 0; pos < take.left.size(); pos += (std::size_t) blockSize)
        e.render (&take.left[pos], &take.right[pos], (int) std::min ((std::size_t) blockSize, take.left.size() - pos));
    return take;
}

// How far the fundamental is from `hz`, from the phase it gains over two seconds.
// Distortion makes the partials beat, so a short measurement would wobble.
static double centsOff (const std::vector<float>& x, double hz, double sr)
{
    constexpr int hops = 20;
    const auto start = (std::size_t) (0.5 * sr), length = (std::size_t) (0.3 * sr), hop = (std::size_t) (0.1 * sr);
    double previous = 0, drift = 0;
    for (std::size_t k = 0; k <= hops; ++k)
    {
        double re = 0, im = 0;
        for (std::size_t i = 0; i < length; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * M_PI * (double) i / (double) length);
            const double t = 2.0 * M_PI * hz * (double) (i + k * hop) / sr;
            re += w * x[start + k * hop + i] * std::cos (t);
            im -= w * x[start + k * hop + i] * std::sin (t);
        }
        const double phase = std::atan2 (im, re);
        if (k > 0)
            drift += std::remainder (phase - previous, 2.0 * M_PI);
        previous = phase;
    }
    return 1200.0 * std::log2 (1.0 + drift * sr / (2.0 * M_PI * (double) (hops * hop) * hz));
}

static double noteHz (double note) { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }

static void barbacoaIsInTune()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int tone : { 0, 5, 6 })
            for (int note : { 21, 23, 28, 35, 43, 55, 67, 79, 91 })
            {
                BarbacoaEngine e;
                e.prepare (sr);
                e.set (bassByHand (tone));
                e.noteOn (note, 0.8f);
                CHECK (std::abs (centsOff (renderBass (e, 3.0, sr).left, noteHz (note), sr)) < 3.0);
            }

    // Also after a slide, and with the pitch wheel up a tone.
    BarbacoaEngine e;
    e.prepare (48000);
    e.set (bassByHand (5));
    e.noteOn (33, 0.8f);
    renderBass (e, 0.2, 48000);
    e.noteOn (40, 0.8f);
    e.setBend (2.0f);
    CHECK (std::abs (centsOff (renderBass (e, 3.0, 48000).left, noteHz (42), 48000)) < 3.0);
}

static void barbacoaSurvivesExtremes()
{
    for (double sr : { 22050.0, 44100.0, 192000.0 })
        for (int tone = 0; tone < 7; ++tone)
            for (float knob : { 0.0f, 1.0f })
            {
                BarbacoaEngine e;
                auto s = bassByHand (tone);
                s.attack = BassAttack::slap;
                s.sustain = 1.0f;
                s.glideSeconds = 0.001f + 0.5f * knob;
                s.amp = { knob, knob, 1.0f, knob, knob, 0.0f };
                e.prepare (sr);
                e.set (s);
                float worst = 0.0f;
                int i = 0;
                for (int note : { 0, 127, 21, 100, 12, 91, 28 })
                {
                    e.setBend (i % 2 ? 2.0f : -2.0f);
                    e.setWheel (i % 3 == 0 ? 1.0f : 0.0f);
                    e.noteOn (note, 1.0f);
                    const auto take = renderBass (e, 0.05, sr, 37);
                    worst = std::max ({ worst, peak (take.left), peak (take.right) });
                    if (++i % 2)
                        e.noteOff (note);
                }
                CHECK (worst > 0.05f && worst <= 1.0f);
            }
}

static void barbacoaKeysBehave()
{
    for (int tone = 0; tone < 7; ++tone)
    {
        BarbacoaEngine e;
        e.prepare (44100);
        e.set (bassByHand (tone));
        CHECK (peak (renderBass (e, 0.5, 44100).left) < 1.0e-6f); // silent until played

        e.noteOn (40, 1.0f);
        CHECK (peak (renderBass (e, 0.5, 44100).left) > 0.05f);
        e.noteOff (40);
        CHECK (peak (renderBass (e, 2.0, 44100).left, 66150) < 1.0e-5f);
        CHECK (! e.isSounding());

        // The pedal holds a lifted key.
        e.setPedal (true);
        e.noteOn (40, 1.0f);
        e.noteOff (40);
        CHECK (peak (renderBass (e, 1.0, 44100).left, 22050) > 0.01f);
        e.setPedal (false);
        renderBass (e, 2.0, 44100);
        CHECK (! e.isSounding());

        // One string: lifting the second key goes back to the first.
        e.noteOn (40, 1.0f);
        e.noteOn (45, 1.0f);
        renderBass (e, 0.3, 44100);
        CHECK (e.currentPitch() == 45.0f);
        e.noteOff (45);
        renderBass (e, 0.3, 44100);
        CHECK (e.currentPitch() == 40.0f && e.isSounding());
        e.releaseAll();
        renderBass (e, 2.0, 44100);
        CHECK (! e.isSounding());
    }
}

static BarbacoaSettings bassLine (int genre, int lineIndex)
{
    BarbacoaSettings s;
    s.tone = s.line.genre = genre;
    s.line.line = lineIndex;
    return s;
}

static void barbacoaIgnoresBlockSize()
{
    const auto play = [] (int genre, int blockSize)
    {
        auto s = bassLine (genre, genre % 5);
        s.line.swing = 0.4f;
        s.line.progression = 1;
        s.line.variation = 0.6f;
        s.amp.chorus = 0.5f;
        BarbacoaEngine e;
        e.prepare (48000);
        e.set (s);
        BassTake take;
        // The position comes from the host at every block, as it does in Logic.
        for (long pos = 0; pos < 48000L * 12; pos += blockSize)
        {
            e.setTransport ({ .playing = true, .beat = (double) pos * 133.0 / (60.0 * 48000.0), .bpm = 133.0 });
            const auto block = renderBass (e, blockSize / 48000.0 + 1.0e-9, 48000, blockSize);
            take.left.insert (take.left.end(), block.left.begin(), block.left.end());
        }
        take.left.resize (48000 * 12);
        return take.left;
    };
    for (int genre = 0; genre < 7; ++genre)
    {
        const auto reference = play (genre, 64);
        CHECK (peak (reference) > 0.1f);
        CHECK (play (genre, 1024) == reference);
        CHECK (play (genre, 37) == reference);
    }
}

struct BassEvent { double beat; BassNote note; };

static std::vector<BassEvent> bassEvents (const LineSettings& s, int bars, double barBeats = 4.0)
{
    BassLinePlayer p;
    std::vector<BassEvent> events;
    SongPosition song { .playing = true, .beat = 0.0, .bpm = 120.0, .barBeats = barBeats };
    const double beatsPerBlock = 512 * 120.0 / (60.0 * 48000.0);
    for (; song.beat < bars * barBeats; song.beat += beatsPerBlock)
        p.process (s, song, 48000, 512,
                   [&] (int offset, const BassNote& n) { events.push_back ({ song.beat + offset * 120.0 / (60.0 * 48000.0), n }); },
                   [&] (int offset) { events.push_back ({ song.beat + offset * 120.0 / (60.0 * 48000.0), {} }); });
    return events;
}

static void barbacoaLinesStayInKey()
{
    for (int genre = 0; genre < 7; ++genre)
        for (int lineIndex = 0; lineIndex < 5; ++lineIndex)
            for (int scale = 0; scale < (int) bassScales.size(); ++scale)
                for (int progression = 0; progression < (int) bassProgressions.size(); ++progression)
                {
                    LineSettings s;
                    s.genre = genre;
                    s.line = lineIndex;
                    s.scale = scale;
                    s.progression = progression;
                    s.root = (genre + 2 * lineIndex + scale) % 12;
                    s.lowestNote = 21 + (scale % 8);
                    s.complexity = 1.0f;
                    s.variation = 1.0f;
                    s.humanize = 0.0f;
                    s.fillBars = 2;
                    const auto& notes = bassScales[(std::size_t) scale];
                    int played = 0;
                    for (std::int64_t step = 0; step < 16 * 24; ++step)
                    {
                        const auto n = BassLinePlayer::noteAt (s, step, 16);
                        if (n.note < 0)
                            continue;
                        ++played;
                        const auto degree = (std::size_t) BassLinePlayer::chordDegree (s, step / 16);
                        bool inChord = false;
                        for (std::size_t third : { 0u, 2u, 4u })
                            inChord = inChord || (n.note - s.root - notes.chords[(degree + third) % 7] + 240) % 12 == 0;
                        CHECK (inChord || notes.contains (n.note - s.root + 240));
                        CHECK (n.note >= s.lowestNote && n.note <= s.lowestNote + 24);
                        CHECK (n.velocity > 0.0f && n.velocity <= 1.0f && n.steps >= 1);
                    }
                    CHECK (played >= 24);
                }
}

static void barbacoaLinesFollowTheHost()
{
    // Punk eighths on the grid, exactly.
    LineSettings s;
    s.genre = 1;
    s.complexity = 1.0f;
    s.humanize = 0.0f;
    s.variation = 0.0f;
    s.fillBars = 0;
    auto events = bassEvents (s, 2);
    CHECK (events.size() == 16);
    for (std::size_t i = 0; i < events.size(); ++i)
        CHECK (std::abs (events[i].beat - 0.5 * (double) i) < 1.0e-4);

    // Full swing moves the off-beats to the last triplet. Bars of 7/8 restart the line.
    s.swing = 1.0f;
    events = bassEvents (s, 1);
    CHECK (events.size() > 1 && std::abs (events[1].beat - 2.0 / 3.0) < 1.0e-3);
    s.swing = 0.0f;
    s.progression = 9;
    events = bassEvents (s, 2, 3.5);
    CHECK (events.size() >= 14 && std::abs (events[7].beat - 3.5) < 1.0e-4);
    CHECK (events[7].note.note == BassLinePlayer::chordRoot (s, 1) && events[0].note.note == BassLinePlayer::chordRoot (s, 0));

    // More complexity never means fewer notes, and the seed changes the music.
    for (int genre = 0; genre < 7; ++genre)
        for (int lineIndex = 0; lineIndex < 5; ++lineIndex)
        {
            LineSettings a;
            a.genre = genre;
            a.line = lineIndex;
            a.variation = 0.0f;
            auto b = a;
            a.complexity = 0.0f;
            b.complexity = 1.0f;
            int sparse = 0, dense = 0;
            for (std::int64_t step = 0; step < 128; ++step)
            {
                sparse += BassLinePlayer::noteAt (a, step, 16).note >= 0;
                dense += BassLinePlayer::noteAt (b, step, 16).note >= 0;
            }
            CHECK (sparse > 0 && dense >= sparse);
        }
    LineSettings one, two;
    one.variation = two.variation = 0.5f;
    two.seed = 2;
    int different = 0;
    for (std::int64_t step = 0; step < 256; ++step)
        different += BassLinePlayer::noteAt (one, step, 16).note != BassLinePlayer::noteAt (two, step, 16).note;
    CHECK (different > 5);
}

static void barbacoaLeavesNoStuckNotes()
{
    for (int genre = 0; genre < 7; ++genre)
    {
        BarbacoaEngine e;
        e.prepare (48000);
        e.set (bassLine (genre, 0));
        for (double beat : { 0.0, 100.3, -3.0, 0.0, 0.0, 7.4 })
        {
            e.setTransport ({ .playing = true, .beat = beat });
            renderBass (e, 0.7, 48000);
        }
        e.setTransport ({});
        renderBass (e, 2.0, 48000);
        CHECK (! e.isSounding());

        // Switching the line off while the host keeps playing.
        auto s = bassLine (genre, 0);
        e.setTransport ({ .playing = true, .beat = 0.0 });
        CHECK (peak (renderBass (e, 1.0, 48000).left) > 0.05f);
        s.playLine = false;
        e.set (s);
        renderBass (e, 2.0, 48000);
        CHECK (! e.isSounding());
        CHECK (peak (renderBass (e, 1.0, 48000).left) < 1.0e-5f);
    }
}

static void barbacoaKeysSteerTheLine()
{
    auto s = bassLine (1, 0);
    s.line.variation = 0.0f;
    s.line.fillBars = 0;
    s.keys = BassKeys::setRoot;
    BarbacoaEngine e;
    e.prepare (48000);
    e.set (s);
    e.setTransport ({ .playing = true, .beat = 0.0 });
    renderBass (e, 0.1, 48000);
    CHECK (e.currentPitch() == 24.0f);
    e.noteOn (57, 0.8f); // an A, a little late: the sounding note moves there
    renderBass (e, 0.05, 48000);
    CHECK (e.currentPitch() == 33.0f);
    e.noteOff (57);
    renderBass (e, 1.0, 48000);
    CHECK (e.currentPitch() == 33.0f && e.isSounding()); // and it stays

    s.keys = BassKeys::holdRoot;
    e.reset();
    e.set (s);
    e.setTransport ({ .playing = true, .beat = 0.0 });
    CHECK (peak (renderBass (e, 1.0, 48000).left) < 1.0e-5f); // waits for a key
    e.noteOn (52, 0.8f);
    CHECK (peak (renderBass (e, 1.0, 48000).left) > 0.05f);
    CHECK (e.currentPitch() == 28.0f);
    e.noteOff (52);
    renderBass (e, 1.0, 48000);
    CHECK (! e.isSounding());

    // Playing along takes over the string, then gives it back.
    s.keys = BassKeys::playAlong;
    e.reset();
    e.set (s);
    e.setTransport ({ .playing = true, .beat = 0.0 });
    e.noteOn (43, 0.8f);
    renderBass (e, 1.0, 48000);
    CHECK (e.currentPitch() == 43.0f);
    e.noteOff (43);
    renderBass (e, 1.0, 48000);
    CHECK (e.currentPitch() == 24.0f);
}

// Root mean square frequency of the first third of a second.
static double bassBrightness (const BarbacoaSettings& s, float velocity)
{
    BarbacoaEngine e;
    e.prepare (48000);
    e.set (s);
    e.noteOn (28, velocity);
    const auto x = renderBass (e, 0.34, 48000).left;
    double slope = 0, total = 0;
    for (std::size_t i = 1; i < x.size(); ++i)
    {
        slope += (x[i] - x[i - 1]) * (x[i] - x[i - 1]);
        total += x[i] * x[i];
    }
    return std::sqrt (slope / total) * 48000 / (2.0 * M_PI);
}

static void barbacoaTonesDiffer()
{
    double bright[7] {};
    for (int tone = 0; tone < 7; ++tone)
    {
        bright[tone] = bassBrightness (bassByHand (tone), 0.9f);
        CHECK (bassBrightness (bassByHand (tone), 0.3f) < 0.97 * bright[tone]); // softer is darker
        auto muted = bassByHand (tone);
        muted.mute = 0.75f;
        CHECK (bassBrightness (muted, 0.9f) < 0.9 * bright[tone]);
    }
    // Metalcore is the brightest, Classic Rock the warmest, Alternative in between.
    CHECK (bright[0] > 1.2 * bright[1] && bright[1] > 1.5 * bright[2] && bright[2] > 1.2 * bright[3]);
    CHECK (bright[4] > 1.5 * bright[2] && bright[4] < bright[0] && bright[5] > 1.5 * bright[3]);

    double last = 0;
    for (auto attack : { BassAttack::finger, BassAttack::pick, BassAttack::slap })
    {
        auto s = bassByHand (5);
        s.attack = attack;
        const double b = bassBrightness (s, 0.9f);
        CHECK (b > 1.1 * last);
        last = b;
    }

    // Drop C chugs keep their fundamental region under heavy distortion.
    BarbacoaEngine e;
    e.prepare (48000);
    auto s = bassByHand (0);
    s.amp.drive = 1.0f;
    e.set (s);
    e.noteOn (24, 0.9f);
    const auto x = renderBass (e, 1.0, 48000).left;
    double lows = 0, rest = 0;
    for (int harmonic = 1; harmonic < 150; ++harmonic)
    {
        const double a = amplitudeAt (x, harmonic * noteHz (24), 48000);
        (harmonic <= 4 ? lows : rest) += a * a;
    }
    CHECK (lows > 0.25 * (lows + rest));
}
// ---- end of Barbacoa ----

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
    barbacoaIsInTune();
    barbacoaSurvivesExtremes();
    barbacoaKeysBehave();
    barbacoaIgnoresBlockSize();
    barbacoaLinesStayInKey();
    barbacoaLinesFollowTheHost();
    barbacoaLeavesNoStuckNotes();
    barbacoaKeysSteerTheLine();
    barbacoaTonesDiffer();
    std::printf (failures == 0 ? "All engine tests passed\n" : "%d checks failed\n", failures);
    return failures == 0 ? 0 : 1;
}
