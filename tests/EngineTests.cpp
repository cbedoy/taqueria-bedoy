#include "comal/ComalEngine.h"
#include "milpa/MilpaEngine.h"
#include "mole/MoleEngine.h"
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

// --- Mole ---

static std::string moleNames (const mole::Recipe& recipe)
{
    const auto plan = mole::makePlan (recipe);
    std::string names;
    for (int i = 0; i < plan.count; ++i)
        names += (i > 0 ? " " : "") + mole::chordName (plan.chords[(std::size_t) i]);
    return names;
}

// What reaches the instrument: each note may only be started once before it ends.
struct MoleListener
{
    std::vector<Event> events;
    std::map<int, int> held;
    long blockStart = 0;
    int blockSize = 1;
    void operator() (int offset, bool on, int note, float velocity)
    {
        CHECK (offset >= 0 && offset < blockSize);
        CHECK (! on || (velocity > 0.0f && velocity <= 1.0f));
        CHECK (note >= mole::lowestNote && note <= mole::highestNote);
        held[note] += on ? 1 : -1;
        CHECK (held[note] == 0 || held[note] == 1);
        events.emplace_back (blockStart + offset, on, note);
    }
    int sounding() const
    {
        int n = 0;
        for (const auto& [note, count] : held)
            n += count;
        return n;
    }
    std::vector<int> notes() const
    {
        std::vector<int> result;
        for (const auto& [note, count] : held)
            if (count > 0)
                result.push_back (note);
        return result;
    }
};

static std::vector<Event> playMole (const MoleSettings& s, int blockSize, long total, double firstBeat = 0.0, double bpm = 123.0)
{
    MoleEngine e;
    MoleListener out;
    out.blockSize = blockSize;
    const double beatsPerSample = bpm / (60.0 * 48000.0);
    for (long pos = 0; pos < total; pos += blockSize)
    {
        out.blockStart = pos;
        e.process (s, true, firstBeat + (double) pos * beatsPerSample, bpm, 48000.0, blockSize, out);
    }
    out.blockStart = total;
    e.process (s, false, 0, bpm, 48000.0, blockSize, out);
    CHECK (out.sounding() == 0);
    return out.events;
}

static void moleSpellsKnownProgressions()
{
    using namespace mole;
    const auto named = [] (int root, int style, int number, int chords, int scale = -1)
    {
        return moleNames ({ .root = root, .scale = scale, .style = style, .progression = number - 1, .chords = chords });
    };
    CHECK (named (0, 1, 1, triad) == "C G Am F");
    CHECK (named (7, 1, 1, power) == "G5 D5 E5 C5");
    CHECK (named (3, 1, 3, triad) == "Eb Cm Ab Bb");
    CHECK (named (8, 0, 1, triad) == "G#m E B F#");
    CHECK (named (2, 0, 1, power) == "D5 Bb5 F5 C5");
    CHECK (named (4, 0, 5, power) == "E5 F5 G5 F5");
    CHECK (named (0, 2, 2, triad) == "C Em F Fm");
    CHECK (named (0, 2, 3, triad) == "C Eb F Ab");
    CHECK (named (9, 6, 1, triad) == "Am G F E");
    CHECK (named (9, 6, 1, seventh) == "Am7 G7 Fmaj7 E7");
    CHECK (named (9, 6, 1, triad, mole::minor) == "Am G F Em"); // a chosen scale borrows nothing
    CHECK (named (5, 6, 4, ninth) == "Gm9 C9 Fmaj9 Dm9");
    CHECK (named (4, 3, 2, seventh) == "E7 E7 E7 E7 A7 A7 E7 E7 B7 A7 E7 B7");
    CHECK (named (0, 5, 2, add9) == "Cadd9 Em Amadd9 Fadd9"); // no F sharp over E minor
    CHECK (named (0, 1, 2, sus4) == "Csus4 F Gsus4 F");       // no B over F
    CHECK (named (0, 1, 2, sus2) == "Csus2 Fsus2 Gsus2 Fsus2");

    std::string triads, sevenths;
    for (int degree = 0; degree < 7; ++degree)
    {
        triads += chordName (makeChord (9, harmonicMinor, harmonicMinor, degree, triad)) + " ";
        sevenths += chordName (makeChord (9, harmonicMinor, harmonicMinor, degree, seventh)) + " ";
    }
    CHECK (triads == "Am Bdim Caug Dm E F G#dim ");
    CHECK (sevenths == "Am(maj7) Bm7b5 Cmaj7#5 Dm7 E7 Fmaj7 G#dim7 ");

    const auto andalusian = makePlan ({ .root = 9, .style = 6 });
    CHECK (romanNumeral (andalusian.chords[1], 9) == "bVII" && romanNumeral (andalusian.chords[3], 9) == "V");
}

static void moleChordsBelongToTheScale()
{
    for (int scale = 0; scale < mole::numScales; ++scale)
        for (int root = 0; root < 12; ++root)
            for (int style = 0; style < (int) mole::styles.size(); ++style)
                for (int number = 0; number <= mole::numProgressions; ++number)
                    for (int chords = 0; chords < mole::numChordTypes; ++chords)
                    {
                        const auto plan = mole::makePlan ({ .root = root, .scale = scale, .style = style, .progression = number, .chords = chords, .voicing = root % 4 });
                        const auto& steps = mole::scaleNotes[scale];
                        for (std::size_t i = 0; i < (std::size_t) plan.count; ++i)
                        {
                            const auto& chord = plan.chords[i];
                            const auto notes = mole::withBass (plan.voicings[i], chord, root % 4);
                            CHECK (chord.pitch == (root + steps[chord.degree]) % 12);
                            CHECK (mole::accidentalOf (chord.letter, chord.pitch) == chord.accidental);
                            CHECK (notes.count >= 3);
                            for (int n = 0; n < notes.count; ++n)
                                CHECK (std::count (std::begin (steps), std::end (steps), (notes[n] - root + 120) % 12) == 1);
                        }
                    }
}

static void moleInventsWithinTheStyle()
{
    int different = 0;
    std::string last;
    for (const auto& style : mole::styles)
        for (int seed = 1; seed < 200; ++seed)
        {
            const auto invented = mole::inventProgression (style, seed);
            CHECK (invented.size() >= 4);
            for (int i = 0; i < invented.size(); ++i)
            {
                const auto from = invented.steps[(std::size_t) i], to = invented.steps[(std::size_t) ((i + 1) % invented.size())];
                bool known = false;
                for (const auto& p : style.progressions)
                    for (int k = 0; k < p.size(); ++k)
                        known = known || (p.scale == invented.scale && p.steps[(std::size_t) k] == from && p.steps[(std::size_t) ((k + 1) % p.size())] == to);
                CHECK (known);
            }
            const auto names = moleNames ({ .style = 2, .progression = mole::numProgressions, .seed = seed });
            different += names != last;
            last = names;
        }
    CHECK (different > 1000);
}

static void moleLeadsVoicesSmoothly()
{
    float smoothTotal = 0, parallelTotal = 0, worst = 0;
    int changes = 0;
    for (int style = 0; style < (int) mole::styles.size(); ++style)
        for (int number = 0; number < mole::numProgressions; ++number)
            for (int root = 0; root < 12; ++root)
                for (int chords : { (int) mole::triad, (int) mole::seventh })
                    for (int octave = -1; octave <= 2; ++octave)
                    {
                        mole::Recipe r { .root = root, .style = style, .progression = number, .chords = chords, .octave = octave };
                        const auto plan = mole::makePlan (r);
                        r.voicing = mole::rootPosition;
                        const auto parallel = mole::makePlan (r);
                        for (int i = 0; i < plan.count; ++i)
                        {
                            const auto a = (std::size_t) i, b = (std::size_t) ((i + 1) % plan.count);
                            CHECK (std::abs (plan.voicings[a].mean() - mole::registerCentre (chords, octave)) <= 7.0f);
                            for (int v = 1; v < plan.voicings[a].count; ++v)
                                CHECK (plan.voicings[a][v] > plan.voicings[a][v - 1]);
                            if (plan.chords[a] == plan.chords[b])
                            {
                                CHECK (mole::movement (plan.voicings[a], plan.voicings[b]) == 0.0f);
                                continue;
                            }
                            const float perVoice = mole::movement (plan.voicings[a], plan.voicings[b]) / (float) plan.voicings[a].count;
                            smoothTotal += perVoice;
                            worst = std::max (worst, perVoice);
                            parallelTotal += mole::movement (parallel.voicings[a], parallel.voicings[b]) / (float) plan.voicings[a].count;
                            ++changes;
                        }
                    }
    // Measured: 1.10 semitones per voice and change, against 4.06 in root position.
    CHECK (smoothTotal < 1.5f * (float) changes);
    CHECK (worst <= 3.0f);
    CHECK (smoothTotal < 0.5f * parallelTotal);
}

static void moleClosesNotesEverywhere()
{
    for (int style = 0; style < (int) mole::styles.size(); ++style)
        for (int rhythm = 0; rhythm < mole::numRhythms; ++rhythm)
            for (int extreme = 0; extreme < 4; ++extreme)
            {
                MoleSettings s;
                s.recipe = { .root = 5 * style % 12, .style = style, .progression = extreme * 2, .chords = extreme == 3 ? (int) mole::ninth : -1, .voicing = extreme, .octave = extreme - 1 };
                s.rhythm = rhythm;
                s.barsPerChord = extreme == 0 ? 0.5 : 1.0;
                s.beatsPerBar = extreme == 1 ? 3.5 : 4.0;
                s.strumMs = extreme % 2 == 0 ? 120.0f : 0.0f;
                s.gate = extreme < 2 ? 1.0f : 0.0f;
                s.humanize = s.variation = 1.0f;
                const auto events = playMole (s, 512, 48000L * 20, -8.0, extreme == 2 ? 300.0 : 90.0);
                CHECK (events.size() > 16);
            }
}

static void moleIgnoresBlockSize()
{
    const auto byNote = [] (const std::vector<Event>& events)
    {
        std::map<int, std::vector<std::pair<long, bool>>> result;
        for (const auto& [time, on, note] : events)
            result[note].emplace_back (time, on);
        return result;
    };
    for (int rhythm = 0; rhythm < mole::numRhythms; ++rhythm)
    {
        MoleSettings s;
        s.rhythm = rhythm;
        s.recipe.style = rhythm % (int) mole::styles.size();
        s.recipe.voicing = mole::smoothBass;
        s.strumMs = 40.0f;
        s.humanize = s.variation = 0.5f;
        const long total = 2048L * 700;
        const auto a = byNote (playMole (s, 2048, total, 1.7));
        for (int blockSize : { 1, 64 })
        {
            auto b = byNote (playMole (s, blockSize, total, 1.7));
            CHECK (a.size() >= 5 && a.size() == b.size());
            for (const auto& [note, events] : a)
            {
                const auto& other = b[note];
                CHECK (events.size() == other.size());
                for (std::size_t i = 0; i < std::min (events.size(), other.size()); ++i)
                    CHECK (std::abs (events[i].first - other[i].first) <= 1 && events[i].second == other[i].second);
            }
        }
    }
}

static void moleRepeatsWithoutVariation()
{
    MoleSettings s;
    s.humanize = s.variation = 0.0f;
    const long loop = 48000L * 8; // four bars at 120 BPM
    const auto events = playMole (s, 480, 2 * loop, 0.0, 120.0);
    std::vector<Event> first, second;
    for (const auto& [time, on, note] : events)
        if (on)
            (time < loop ? first : second).emplace_back (time % loop, on, note);
    CHECK (! first.empty() && first == second);
    CHECK (std::get<0> (first.front()) == 0);

    s.variation = 0.5f;
    const auto varied = playMole (s, 480, 2 * loop, 0.0, 120.0);
    CHECK (varied != events && varied == playMole (s, 480, 2 * loop, 0.0, 120.0));
    s.recipe.seed = 2;
    CHECK (varied != playMole (s, 480, 2 * loop, 0.0, 120.0));
}

// A chord that lasts for bars must sound even if playback starts inside it,
// and follow a change of key without waiting for the next one.
static void moleSustainsFromAnywhere()
{
    MoleSettings s;
    s.recipe = { .style = 2, .chords = mole::triad }; // C minor, E flat, B flat, F
    s.rhythm = mole::sustained;
    s.barsPerChord = 4;
    s.strumMs = s.humanize = 0;
    s.variation = 0;
    s.gate = 1;
    MoleEngine e;
    MoleListener out;
    out.blockSize = 480; // 0.02 beats
    e.process (s, true, 17.1, 120, 48000, 480, out);
    CHECK (out.sounding() == 3 && mole::chordName (e.currentChord()) == "Eb");
    for (int i = 1; i < 20; ++i)
        e.process (s, true, 17.1 + 0.02 * i, 120, 48000, 480, out);
    CHECK (out.events.size() == 3);
    s.recipe.root = 2;
    for (int i = 20; i < 40; ++i)
        e.process (s, true, 17.1 + 0.02 * i, 120, 48000, 480, out);
    CHECK (out.sounding() == 3 && mole::chordName (e.currentChord()) == "F");
    e.process (s, false, 0, 120, 48000, 480, out);
    CHECK (out.sounding() == 0 && e.currentPosition() == -1);
}

static void moleFollowsPlayedKeys()
{
    MoleSettings s;
    s.recipe = { .root = 0, .style = 6, .progression = 0, .chords = mole::triad }; // C minor: Cm Bb Ab G
    s.rhythm = mole::quarters;
    s.keys = MoleKeys::transpose;
    MoleEngine e;
    MoleListener out;
    out.blockSize = 4800; // 0.2 beats
    double beat = 0;
    const auto run = [&] (int blocks)
    {
        for (int i = 0; i < blocks; ++i, beat += 0.2)
            e.process (s, true, beat, 120, 48000, 4800, out);
    };
    // A key one sample after the bar line still decides that bar's chord.
    e.begin (s, true, beat, 120, 48000, 4800, out);
    CHECK (! e.key (1, true, 0, 45, 0.8f, out)); // A
    e.end (out);
    beat += 0.2;
    CHECK (mole::chordName (e.currentChord()) == "Am" && out.notes().size() == 3);
    CHECK (std::get<0> (out.events.front()) >= 90); // nothing struck in C first
    e.begin (s, true, beat, 120, 48000, 4800, out);
    CHECK (! e.key (0, false, 0, 45, 0.0f, out));
    e.end (out);
    beat += 0.2;
    run (18);
    run (1);
    CHECK (mole::chordName (e.currentChord()) == "G"); // stays in A after letting go
    e.process (s, false, 0, 120, 48000, 4800, out);
    beat = 0;
    run (1);
    CHECK (mole::chordName (e.currentChord()) == "Cm");

    // Triggered chords answer on the same sample and stop with the key.
    s.keys = MoleKeys::trigger;
    s.strumMs = s.humanize = 0;
    run (3);
    CHECK (out.sounding() == 0);
    out.events.clear();
    e.begin (s, true, beat, 120, 48000, 4800, out);
    CHECK (! e.key (777, true, 0, 67, 1.0f, out));
    e.end (out);
    beat += 0.2;
    CHECK (out.events.size() == 3 && std::get<0> (out.events.front()) == 777);
    CHECK (mole::chordName (e.currentChord()) == "G"); // the borrowed dominant, not G minor
    e.begin (s, true, beat, 120, 48000, 4800, out);
    CHECK (! e.key (10, true, 0, 63, 1.0f, out));
    CHECK (mole::chordName (e.currentChord()) == "Eb");
    CHECK (! e.key (20, false, 0, 63, 0.0f, out));
    CHECK (mole::chordName (e.currentChord()) == "G"); // back to the key still held
    CHECK (out.events.size() == 3 + 3 + 3 + 3); // each key ended the chord before it
    CHECK (! e.key (30, false, 0, 67, 0.0f, out));
    CHECK (out.sounding() == 0);
    CHECK (! e.key (40, true, 0, 66, 1.0f, out)); // F sharp is outside: plays F minor
    CHECK (mole::chordName (e.currentChord()) == "Fm");
    e.end (out);
    beat += 0.2;
    const auto before = out.events.size();
    run (20); // the quarters go on while the key is held
    CHECK (out.events.size() > before + 15);
    e.begin (s, true, beat, 120, 48000, 4800, out);
    e.key (0, false, 0, 66, 0.0f, out);
    e.end (out);
    CHECK (out.sounding() == 0);
}

// Random jumps, loops, stops, settings and keys, including keys passed through
// to the same instrument.
static void moleSurvivesChaos()
{
    std::uint64_t state = 7;
    const auto pick = [&state] (int n) { state = mole::mix (state); return (int) (state % (std::uint64_t) n); };
    MoleEngine e;
    MoleListener out;
    MoleSettings s;
    std::vector<int> pressed;
    double beat = 0, bpm = 120;
    for (int block = 0; block < 60000; ++block)
    {
        if (pick (25) == 0)
        {
            s.recipe = { pick (12), pick (8) - 1, pick (8), pick (7), pick (8) - 1, pick (4), pick (4) - 1, 1 + pick (999) };
            s.rhythm = pick (15) - 1;
            s.barsPerChord = 0.5 * (1 << pick (4));
            s.beatsPerBar = pick (3) == 0 ? 3.0 : 4.0;
            s.strumMs = (float) pick (121);
            s.gate = 0.01f * (float) pick (101);
            s.humanize = 0.01f * (float) pick (101);
            s.variation = 0.01f * (float) pick (101);
        }
        if (pick (60) == 0) s.keys = (MoleKeys) pick (3);
        if (pick (20) == 0) beat = pick (3) == 0 ? -0.01 * pick (2000) : 0.25 * pick (400);
        if (pick (50) == 0) bpm = 40 + pick (260);
        const bool playing = pick (30) != 0;
        const int size = 1 + pick (2048);
        out.blockSize = size;
        e.begin (s, playing, beat, bpm, 48000, size, out);
        for (int offset = pick (400); offset < size; offset += 1 + pick (600))
        {
            if (pressed.empty() || (pressed.size() < 4 && pick (2) == 0))
            {
                const int note = 40 + pick (40);
                if (std::count (pressed.begin(), pressed.end(), note) > 0)
                    continue;
                pressed.push_back (note);
                if (e.key (offset, true, 0, note, 0.7f, out))
                    out (offset, true, note, 0.7f);
            }
            else
            {
                const auto which = pressed.begin() + pick ((int) pressed.size());
                const int note = *which;
                pressed.erase (which);
                if (e.key (offset, false, 0, note, 0.0f, out))
                    out (offset, false, note, 0.0f);
            }
        }
        e.end (out);
        beat += size * bpm / (60.0 * 48000.0);
    }
    e.begin (s, false, 0, bpm, 48000, 64, out);
    out.blockSize = 64;
    for (int note : pressed)
        if (e.key (0, false, 0, note, 0.0f, out))
            out (0, false, note, 0.0f);
    e.end (out);
    CHECK (out.events.size() > 10000);
    CHECK (out.sounding() == 0);

    for (double bad : { (double) NAN, (double) INFINITY, -(double) INFINITY, 1.0e300 })
    {
        out.blockSize = 512;
        e.process (s, true, bad, 120, 48000, 512, out);
        e.process (s, true, 0, bad, 48000, 512, out);
    }
    e.process (s, false, 0, 120, 48000, 512, out);
    CHECK (out.sounding() == 0);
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
    moleSpellsKnownProgressions();
    moleChordsBelongToTheScale();
    moleInventsWithinTheStyle();
    moleLeadsVoicesSmoothly();
    moleClosesNotesEverywhere();
    moleIgnoresBlockSize();
    moleRepeatsWithoutVariation();
    moleSustainsFromAnywhere();
    moleFollowsPlayedKeys();
    moleSurvivesChaos();
    std::printf (failures == 0 ? "All engine tests passed\n" : "%d checks failed\n", failures);
    return failures == 0 ? 0 : 1;
}
