// The notes Barbacoa plays on its own: bass lines, chords and fills. A line is a
// pure function of the settings and the song position, so the same seed always
// plays the same music, wherever playback starts.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>

namespace taqueria
{
struct BassScale
{
    std::array<int, 7> chords; // the seven-note scale that chords are built on
    unsigned members;          // one bit per semitone above the root
    bool contains (int semitone) const { return (members >> (((semitone % 12) + 12) % 12)) & 1u; }
};

constexpr unsigned semitoneBits (std::initializer_list<int> list)
{
    unsigned bits = 0;
    for (int s : list)
        bits |= 1u << s;
    return bits;
}

// The first seven match Milpa's scales. New ones go at the end.
inline constexpr std::array<BassScale, 10> bassScales { {
    { { 0, 2, 4, 5, 7, 9, 11 }, semitoneBits ({ 0, 2, 4, 5, 7, 9, 11 }) }, // Major
    { { 0, 2, 3, 5, 7, 8, 10 }, semitoneBits ({ 0, 2, 3, 5, 7, 8, 10 }) }, // Minor
    { { 0, 2, 3, 5, 7, 9, 10 }, semitoneBits ({ 0, 2, 3, 5, 7, 9, 10 }) }, // Dorian
    { { 0, 1, 3, 5, 7, 8, 10 }, semitoneBits ({ 0, 1, 3, 5, 7, 8, 10 }) }, // Phrygian
    { { 0, 2, 3, 5, 7, 8, 11 }, semitoneBits ({ 0, 2, 3, 5, 7, 8, 11 }) }, // Harmonic Minor
    { { 0, 2, 3, 5, 7, 8, 10 }, semitoneBits ({ 0, 3, 5, 7, 10 }) },       // Minor Pentatonic
    { { 0, 2, 4, 5, 7, 9, 11 }, semitoneBits ({ 0, 2, 4, 7, 9 }) },        // Major Pentatonic
    { { 0, 2, 4, 5, 7, 9, 10 }, semitoneBits ({ 0, 2, 4, 5, 7, 9, 10 }) }, // Mixolydian
    { { 0, 2, 3, 5, 7, 8, 10 }, semitoneBits ({ 0, 3, 5, 6, 7, 10 }) },    // Blues
    { { 0, 1, 4, 5, 7, 8, 10 }, semitoneBits ({ 0, 1, 4, 5, 7, 8, 10 }) }, // Phrygian Dominant
} };

// Chords as scale degrees, so the scale decides whether each is major or minor.
struct BassProgression { const char* name; std::string_view degrees; };
inline constexpr std::array<BassProgression, 11> bassProgressions { {
    { "Static Root", "1" },
    { "1-6-3-7", "1637" },
    { "1-5-6-4", "1564" },
    { "6-4-1-5", "6415" },
    { "1-4-5-4", "1454" },
    { "1-7-6-7", "1767" },
    { "1-1-6-7", "1167" },
    { "1-3-7-4", "1374" },
    { "1-1-1-2", "1112" },
    { "1-4 Vamp", "14" },
    { "12-Bar Blues", "111144115415" },
} };

// One character per sixteenth note, for one or two 4/4 bars.
//   notes: 1-7 steps of the scale from the chord's root, 8 its octave, n the note
//          below the next chord's root, - keep ringing, . rest
//   feel:  . plain, > accent, m palm mute, x ghost note, s slide from the last note
//   level: complexity (0-9) needed for the note to be played
struct BassLinePattern { const char* name; std::string_view notes, feel, level; };

struct BassGenre
{
    const char* name;
    double bpm; // used when there is no host to follow
    std::array<BassLinePattern, 5> lines;
    std::array<std::string_view, 3> fills; // half a bar each
};

// Tones, lines and presets share these names and this order.
inline constexpr std::array<BassGenre, 7> bassGenres { {
    { "Metalcore", 140.0, { {
        { "Palm Chugs",      "1111111111111111", ">mmmmmmm>mmmmmmm", "0628062806280648" },
        { "Gallop",          "1-111-111-111-53", ">.mm>.mm>.mm>...", "0033003300330066" },
        { "Breakdown",       "1--1--1-..1-1...1--1--1-..112-1-",
                             ">..>..m...m.>...>..>..m...mm>.>.",
                             "00000000005000000000000000760000" },
        { "Off-Grid Chugs",  "1.11.11.11.1.118", ">.mm.>m.mm.>.mm>", "0003000050000370" },
        { "Soaring Chorus",  "1-----5-8---5---1-----5-3---2-1-",
                             ">.....s.>...s...>.....s.>...s.s.",
                             "00000040000060000000004000000060" } } },
      { "1.1.1.12", "11118.5.", "5-3-2-1-" } },
    { "Punk Rock", 180.0, { {
        { "Driving Eighths", "1-1-1-1-1-1-1-5-", ">...>...>...>...", "0000000000000060" },
        { "Root Fifth Octave", "1-1-5-5-8-8-5-5-", ">...>...>...>...", "0000000000000000" },
        { "Skate Run",       "1-1-1-1-3-3-4-4-5-5-5-5-4-4-3-2-",
                             ">...>...>...>...>...>...>...>...",
                             "00000000002000200000000000200040" },
        { "Stop and Go",     "1-1-1-..1-1-1-5-", ">...>...>...>...", "0000000000000040" },
        { "Octave Pogo",     "1-8-1-8-1-8-1-8-", ">...>...>...>...", "0020002000200020" } } },
      { "5-5-4-3-", "8-7-5-3-", "1-3-4-n-" } },
    { "Alternative Rock", 120.0, { {
        { "Verse Pulse",     "1---1-1---1-5-4-", ">.........>.....", "0000003000000050" },
        { "Octave Jumps",    "1--8--1-1--8-.5-", ">..>....>..>....", "0000003000000040" },
        { "Melodic Climb",   "1---3-4-5---4-3-1---3-4-7---5-4-",
                             ">.....s.>.....s.>.....s.>.....s.",
                             "00003000000000500000300000000050" },
        { "Loud and Quiet",  "1-1-1-1-3-3-4-4-1-1-1-1-7-7-5-5-",
                             ">...>...>...>...>...>...>...>...",
                             "00200020002000200020002000200020" },
        { "Ghost Groove",    "1..1.11.5.11.3-4", ">....x..>.x.....", "0000040000600307" } } },
      { "5-4-3-n-", "8--75-4-", "1-3-4-5-" } },
    { "Classic Rock", 112.0, { {
        { "Boogie",          "1-1-3-3-5-5-6-5-", ">...>...>...>...", "0020002000200020" },
        { "Highway Eighths", "1-1-1-1-1-1-5-6-", ">...>...>...>...", "0000000000000040" },
        { "Walking",         "1---3---5---6---8---7---5---3-n-",
                             ">.......>.......>.......>.......",
                             "00000000000000000000000000000050" },
        { "Arena Pocket",    "1--11-..1--15-6-", ">...>...>...>...", "0004000000050030" },
        { "Tumbling Riff",   "1-.15-7-8-.75-3-", ">...>.s.>...>.s.", "0004000000050030" } } },
      { "8-7-5-4-", "3-4-5-n-", "5-553-1-" } },
    { "Hardcore", 170.0, { {
        { "Two-Step",        "1-1-11..1-1-11..", ">...>m..>...>m..", "0000050000000500" },
        { "Beatdown",        "1---1-..1.1.2---", ">...>...m.m.>...", "0000000030500000" },
        { "D-Beat Drive",    "1-111-111-111-11", ">...>...>...>...", "0005000500050005" },
        { "Circle Pit",      "1111111133332222", ">...>...>...>...", "0707070707070707" },
        { "Gang Vocals",     "1-1-1-1-4-4-5-5-", ">...>...>...>...", "0020002000200020" } } },
      { "1.1.1.2.", "5-5-3-2-", "11..11.2" } },
    { "Post-Rock", 92.0, { {
        { "Long Tide",       "1---------------1-------5-------",
                             "................................",
                             "00000000000000000000000050000000" },
        { "Slow Eighths",    "1-1-1-1-1-1-1-1-", ">.......>.......", "0020002000200020" },
        { "Heartbeat",       "1--1----1--1--5-", ">...............", "0000000000000060" },
        { "Rising Dawn",     "1-------3-------4-------5---7---",
                             "........s.......s.......s...s...",
                             "00000000300000000000000000006000" },
        { "Distant Octaves", "1-----8-------5-", "......>.......s.", "0000000000000050" } } },
      { "5---4-3-", "8---7---", "1-3-5-7-" } },
    { "Synth Bass", 116.0, { {
        { "Rolling Sixteenths", "1111111111111111", ">...>...>...>...", "0606060606060606" },
        { "Offbeat Pump",    "..1-..1-..1-..1-", "..>...>...>...>.", "0000000000000000" },
        { "Octave Bounce",   "1.8.1.8.1.8.1.8.", ">...>...>...>...", "0000000000000000" },
        { "Dark Arp",        "1.3.5.8.5.3.1.7.", ">.......>.......", "0030003000300050" },
        { "Slow Glide",      "1-----------8---1-------5---3---",
                             ">...........s...>.......s...s...",
                             "00000000000030000000000000006000" } } },
      { "1.8.1.5.", "8.7.5.3.", "11118.8." } },
} };

constexpr bool bassLinesAreWellFormed()
{
    for (const auto& genre : bassGenres)
    {
        for (const auto& line : genre.lines)
            if ((line.notes.size() != 16 && line.notes.size() != 32)
                || line.feel.size() != line.notes.size() || line.level.size() != line.notes.size())
                return false;
        for (const auto& fill : genre.fills)
            if (fill.size() != 8)
                return false;
    }
    return true;
}
static_assert (bassLinesAreWellFormed());

struct LineSettings
{
    int genre = 0, line = 0;
    float complexity = 0.5f;
    float variation = 0.2f; // chance that notes differ from bar to bar
    int fillBars = 4;       // the last of every N bars ends in a fill; 0 = never
    int seed = 1;
    float swing = 0.0f;     // 1 = triplet feel
    float humanize = 0.2f;
    int root = 0;           // 0 = C
    int scale = 1;
    int progression = 0;
    int barsPerChord = 1;
    int lowestNote = 24;    // the open low string
};

struct SongPosition
{
    bool playing = false;
    double beat = 0.0, bpm = 120.0;
    double barBeats = 4.0;  // quarter notes per bar
    double barOrigin = 0.0; // where some bar starts
};

struct BassNote
{
    int note = -1; // -1 = nothing starts on this step
    float velocity = 0.0f;
    bool muted = false, ghost = false, slide = false;
    int steps = 0; // length in sixteenths
};

class BassLinePlayer
{
public:
    static constexpr double stepBeats = 0.25;

    static const BassGenre& genreOf (const LineSettings& s) { return bassGenres[clampIndex (s.genre, bassGenres.size())]; }
    static const BassLinePattern& patternOf (const LineSettings& s) { return genreOf (s).lines[clampIndex (s.line, 5)]; }

    // Scale degree (0-6) of the chord that sounds in a bar.
    static int chordDegree (const LineSettings& s, std::int64_t bar)
    {
        const auto degrees = bassProgressions[clampIndex (s.progression, bassProgressions.size())].degrees;
        return degrees[(std::size_t) modulo (floorDivide (bar, std::max (1, s.barsPerChord)), (std::int64_t) degrees.size())] - '1';
    }

    // The chord's root in the lowest octave the tuning reaches.
    static int chordRoot (const LineSettings& s, std::int64_t bar)
    {
        const int pitchClass = s.root + scaleOf (s).chords[(std::size_t) chordDegree (s, bar)];
        return s.lowestNote + (int) modulo (pitchClass - s.lowestNote, 12);
    }

    static BassNote noteAt (const LineSettings& s, std::int64_t step, int perBar)
    {
        const Step here = stepAt (s, step, perBar);
        if (! isNote (here.symbol))
            return {};

        const auto random = mix (mix ((std::uint64_t) s.seed) + (std::uint64_t) step);
        BassNote result;
        result.note = pitchOf (s, here.symbol, floorDivide (step, perBar));
        result.muted = here.feel == 'm';
        result.ghost = here.feel == 'x';
        result.slide = here.feel == 's';
        const float loudness = here.feel == '>' ? 0.95f : (result.ghost ? 0.4f : (result.slide ? 0.7f : 0.78f));
        result.velocity = std::clamp (loudness + 0.3f * s.humanize * (unit (random >> 20) - 0.5f), 0.05f, 1.0f);

        // Rings until the next note or rest. A skipped note leaves room for an open
        // note to ring, but not for a muted one.
        for (result.steps = 1; result.steps < 2 * perBar; ++result.steps)
        {
            const Step next = stepAt (s, step + result.steps, perBar);
            if (next.symbol != '-' || (next.skipped && (result.muted || result.ghost)))
                break;
        }
        return result;
    }

    // Calls play (sampleOffset, BassNote) and stop (sampleOffset), in order.
    template <typename Play, typename Stop>
    void process (const LineSettings& s, const SongPosition& song, double sampleRate, int numSamples, Play&& play, Stop&& stop)
    {
        if (! song.playing)
        {
            if (current.note >= 0)
                stop (0);
            reset();
            return;
        }

        const double beatsPerSample = std::max (1.0, song.bpm) / (60.0 * sampleRate);
        const int perBar = stepsPerBar (song);
        const bool jumped = ! running || std::abs (song.beat - expectedBeat) > 0.01;
        if (jumped && current.note >= 0)
        {
            stop (0);
            current.note = -1;
        }
        // Continuing from a step counter means rounding can never skip or repeat a step.
        if (jumped || std::abs (song.barOrigin - lastOrigin) > 1.0e-6)
            nextStep = (std::int64_t) std::ceil ((song.beat - song.barOrigin) / stepBeats - 1.0e-6);

        for (;; ++nextStep)
        {
            // The margin absorbs rounding that differs between block sizes.
            const double position = (timeOf (s, nextStep, song.bpm) + song.barOrigin - song.beat) / beatsPerSample + 1.0e-3;
            if (position >= numSamples)
                break;
            const int offset = std::max (0, (int) std::floor (position));
            if (const auto note = noteAt (s, nextStep, perBar); note.note >= 0)
            {
                current = note;
                currentStep = nextStep;
                play (offset, note);
            }
            else if (current.note >= 0 && nextStep >= currentStep + current.steps)
            {
                current.note = -1;
                stop (offset);
            }
        }
        running = true;
        expectedBeat = song.beat + numSamples * beatsPerSample;
        lastOrigin = song.barOrigin;
    }

    // The sounding note again, after a change of root. -1 if nothing sounds.
    int retuned (const LineSettings& s, const SongPosition& song) const
    {
        return current.note < 0 ? -1 : noteAt (s, currentStep, stepsPerBar (song)).note;
    }

    void reset() { current = {}; running = false; }

    static int stepsPerBar (const SongPosition& song) { return std::clamp ((int) std::lround (song.barBeats / stepBeats), 1, 128); }
    static std::int64_t floorDivide (std::int64_t a, std::int64_t b) { return a / b - (a % b < 0 ? 1 : 0); }

private:
    struct Step { char symbol = '.', feel = '.'; bool skipped = false; };

    static std::int64_t modulo (std::int64_t a, std::int64_t b) { return ((a % b) + b) % b; }
    static std::size_t clampIndex (int i, std::size_t size) { return (std::size_t) std::clamp (i, 0, (int) size - 1); }
    static const BassScale& scaleOf (const LineSettings& s) { return bassScales[clampIndex (s.scale, bassScales.size())]; }
    static bool isNote (char c) { return c != '.' && c != '-'; }
    static float unit (std::uint64_t random) { return (float) (random % 1024) / 1024.0f; }

    static std::uint64_t mix (std::uint64_t x)
    {
        x += 0x9e3779b97f4a7c15ull;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
        return x ^ (x >> 31);
    }

    static Step stepAt (const LineSettings& s, std::int64_t step, int perBar)
    {
        const std::int64_t bar = floorDivide (step, perBar);
        const int inBar = (int) (step - bar * perBar);

        const int fillStart = perBar - 8;
        if (s.fillBars > 0 && fillStart >= 0 && inBar >= fillStart && modulo (bar, s.fillBars) == s.fillBars - 1)
        {
            const auto pick = mix (mix ((std::uint64_t) s.seed * 31u) + (std::uint64_t) bar) % 3;
            const char symbol = genreOf (s).fills[(std::size_t) pick][(std::size_t) (inBar - fillStart)];
            return { symbol, (inBar - fillStart) % 4 == 0 ? '>' : '.', false };
        }

        const auto& pattern = patternOf (s);
        const auto bars = (std::int64_t) pattern.notes.size() / 16;
        const auto index = (std::size_t) (16 * modulo (bar, bars) + inBar % 16);
        Step result { pattern.notes[index], pattern.feel[index], false };
        if (! isNote (result.symbol))
            return result;

        const auto random = mix (mix ((std::uint64_t) s.seed * 17u + 5u) + (std::uint64_t) step);
        const float needed = 0.1f * (float) (pattern.level[index] - '0');
        if (needed > 0.0f && needed > s.complexity + 0.5f * s.variation * (unit (random) - 0.5f))
            return { '-', '.', true };

        // Sometimes the root moves. The first beat never does.
        if (result.symbol == '1' && inBar >= 4 && result.feel != 'x' && unit (random >> 12) < 0.4f * s.variation)
        {
            constexpr char choices[] { '8', '5', '8', '5', '3', '7' };
            result.symbol = inBar >= perBar - 2 ? 'n' : choices[(random >> 24) % 6];
            if (result.feel == 'm')
                result.feel = '.';
        }
        return result;
    }

    static int pitchOf (const LineSettings& s, char symbol, std::int64_t bar)
    {
        const auto& scale = scaleOf (s);
        const int chord = chordDegree (s, bar), root = chordRoot (s, bar);
        if (symbol == '8')
            return root + 12;
        if (symbol == 'n')
        {
            int note = chordRoot (s, bar + 1) - 1;
            while (! scale.contains (note - s.root))
                --note;
            return note < s.lowestNote ? note + 12 : note;
        }
        const int above = symbol - '1', degree = chord + above;
        int interval = scale.chords[(std::size_t) (degree % 7)] + 12 * (degree / 7) - scale.chords[(std::size_t) chord];
        // Root, third and fifth belong to the chord. The rest must be in the scale.
        if (above != 0 && above != 2 && above != 4)
            while (interval > 0 && ! scale.contains (root + interval - s.root))
                --interval;
        return root + interval;
    }

    // Swing bends time inside each beat. Swing and humanize only ever delay, so a
    // step cannot sound both before and after the point where the host loops.
    static double timeOf (const LineSettings& s, std::int64_t step, double bpm)
    {
        const double part = 0.25 * (double) modulo (step, 4);
        const double middle = 0.5 + s.swing / 6.0;
        const double swung = part < 0.5 ? part * 2.0 * middle : middle + (part - 0.5) * 2.0 * (1.0 - middle);
        const double late = 0.012 * s.humanize * unit (mix (mix ((std::uint64_t) s.seed * 7u + 3u) + (std::uint64_t) step));
        return (double) floorDivide (step, 4) + swung + std::min (0.05, late * bpm / 60.0);
    }

    BassNote current;
    std::int64_t currentStep = 0, nextStep = 0;
    bool running = false;
    double expectedBeat = 0.0, lastOrigin = 0.0;
};
} // namespace taqueria
