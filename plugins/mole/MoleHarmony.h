// Mole's recipe book: scales, chords, progressions by style and their voicings.
// Everything here is a pure function of the settings and uses fixed-size storage.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace taqueria::mole
{
enum Scale { major, minor, dorian, phrygian, lydian, mixolydian, harmonicMinor, numScales };
constexpr int scaleNotes[numScales][7] {
    { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 },
    { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 3, 5, 7, 8, 11 },
};

enum ChordType { power, triad, sus2, sus4, add9, seventh, ninth, numChordTypes };
enum Voicing { smooth, smoothBass, open, rootPosition, numVoicings };
enum Rhythm { sustained, quarters, eighths, campfire, stabs, offbeats, syncopated, gallop, breakdown, clave,
              arpUp, arpUpDown, arpFast, broken, numRhythms };

constexpr int wrap (int x, int n) { return ((x % n) + n) % n; }

// Intervals are in semitones above the chord's root; zero means "not in the chord".
// Eight bytes, so the editor can read the playing chord from one atomic value.
struct Chord
{
    std::int8_t pitch = 0;                  // root, 0 = C
    std::int8_t degree = 0;                 // 0 to 6
    std::int8_t letter = 0, accidental = 0; // spelling of the root, 0 = C natural
    std::int8_t third = 0;                  // 2 and 5 are suspensions
    std::int8_t fifth = 0, seventh = 0, ninth = 0;
    bool operator== (const Chord&) const = default;
};

// --- Spelling -------------------------------------------------------------

constexpr int naturalPitch[7] { 0, 2, 4, 5, 7, 9, 11 };
constexpr int accidentalOf (int letter, int pitch) { return wrap (pitch - naturalPitch[letter] + 6, 12) - 6; }

// The letter that names the tonic with the fewest accidentals: E flat major, but G sharp minor.
inline int tonicLetter (int tonic, int scale)
{
    int best = 0, fewest = 1000;
    for (int letter = 0; letter < 7; ++letter)
    {
        if (std::abs (accidentalOf (letter, tonic)) > 1)
            continue;
        int count = 0;
        for (int d = 0; d < 7; ++d)
            count += std::abs (accidentalOf ((letter + d) % 7, tonic + scaleNotes[scale][d]));
        if (count < fewest)
        {
            fewest = count;
            best = letter;
        }
    }
    return best;
}

inline std::string noteName (int letter, int accidental)
{
    std::string name (1, "CDEFGAB"[letter]);
    if (accidental != 0)
        name += accidental > 0 ? "#" : "b";
    return name;
}

inline std::string chordName (const Chord& c)
{
    const auto root = noteName (c.letter, c.accidental);
    const std::string altered = c.fifth == 6 ? "b5" : (c.fifth == 8 ? "#5" : "");
    if (c.third == 0) return root + (altered.empty() ? "5" : "(" + altered + ")");
    if (c.third == 2) return root + "sus2";
    if (c.third == 5) return root + "sus4";

    const bool isMinor = c.third == 3;
    if (c.seventh != 0)
    {
        const std::string number = c.ninth != 0 ? "9" : "7";
        if (isMinor && c.fifth == 6 && c.seventh == 9) return root + "dim7";
        if (c.seventh == 11) return root + (isMinor ? "m(maj" + number + ")" : "maj" + number) + altered;
        return root + (isMinor ? "m" : "") + number + altered;
    }
    std::string quality = isMinor ? "m" : "";
    if (isMinor && c.fifth == 6) quality = "dim";
    if (! isMinor && c.fifth == 8) quality = "aug";
    return root + quality + (c.ninth != 0 ? "add9" : "");
}

// Degree relative to the major scale, as rock musicians write it: i bVI bIII bVII.
// A power chord has no third, so it is always upper case.
inline std::string romanNumeral (const Chord& c, int tonic)
{
    static constexpr const char* upper[7] { "I", "II", "III", "IV", "V", "VI", "VII" };
    static constexpr const char* lower[7] { "i", "ii", "iii", "iv", "v", "vi", "vii" };
    const int accidental = wrap (c.pitch - tonic - scaleNotes[major][c.degree] + 6, 12) - 6;
    return std::string (accidental < 0 ? "b" : (accidental > 0 ? "#" : "")) + (c.third == 3 ? lower : upper)[c.degree];
}

// --- Chords ---------------------------------------------------------------

// The chord on one degree of a scale. If the scale has no clean version of the
// requested type there (a minor ninth, a sharp fourth), the plain chord plays.
inline Chord makeChord (int tonic, int homeScale, int scale, int degree, int type)
{
    const auto above = [&] (int steps)
    {
        const int d = degree + steps;
        return scaleNotes[scale][d % 7] + 12 * (d / 7) - scaleNotes[scale][degree];
    };
    Chord c;
    c.pitch = (std::int8_t) wrap (tonic + scaleNotes[scale][degree], 12);
    c.degree = (std::int8_t) degree;
    c.fifth = (std::int8_t) above (4);
    c.third = (std::int8_t) (type == power ? 0 : above (2));

    const bool clean = c.fifth == 7;
    if (type == sus2 && clean && above (1) == 2) c.third = 2;
    if (type == sus4 && clean && above (3) == 5) c.third = 5;
    if (type == add9 && clean && above (1) == 2) c.ninth = 2;
    if (type == seventh || type == ninth) c.seventh = (std::int8_t) above (6);
    if (type == ninth && clean && above (1) == 2) c.ninth = 2;

    int letter = (tonicLetter (tonic, homeScale) + degree) % 7;
    int accidental = accidentalOf (letter, c.pitch);
    if (std::abs (accidental) > 1) // read A rather than B double flat
    {
        for (letter = 0; std::abs (accidentalOf (letter, c.pitch)) > 1; ++letter) {}
        accidental = accidentalOf (letter, c.pitch);
    }
    c.letter = (std::int8_t) letter;
    c.accidental = (std::int8_t) accidental;
    return c;
}

// --- Styles ---------------------------------------------------------------

constexpr int maxChords = 12, numProgressions = 6;

struct Step
{
    int degree = 0;    // 1 to 7; 0 ends the progression
    int borrowed = -1; // take the chord from this scale on the same tonic
    constexpr bool operator== (const Step&) const = default;
};
struct Progression
{
    int scale = major;
    std::array<Step, maxChords> steps {};
    constexpr int size() const
    {
        int n = 0;
        while (n < maxChords && steps[(std::size_t) n].degree > 0)
            ++n;
        return n;
    }
};
struct Style
{
    const char* name;
    int chords, rhythm;
    std::array<Progression, numProgressions> progressions;
};

constexpr Step V { 5, harmonicMinor }; // the major dominant of a minor key

inline constexpr std::array<Style, 8> styles { {
    { "Metalcore", power, syncopated, { {
        { minor, { { { 1 }, { 6 }, { 3 }, { 7 } } } },
        { minor, { { { 1 }, { 6 }, { 4 }, { 7 } } } },
        { minor, { { { 1 }, { 3 }, { 7 }, { 6 } } } },
        { minor, { { { 6 }, { 7 }, { 1 }, { 1 } } } },
        { phrygian, { { { 1 }, { 2 }, { 3 }, { 2 } } } },
        { minor, { { { 1 }, { 6 }, { 3 }, V } } } } } },
    { "Punk Rock", power, eighths, { {
        { major, { { { 1 }, { 5 }, { 6 }, { 4 } } } },
        { major, { { { 1 }, { 4 }, { 5 }, { 4 } } } },
        { major, { { { 1 }, { 6 }, { 4 }, { 5 } } } },
        { major, { { { 1 }, { 4 }, { 1 }, { 5 } } } },
        { major, { { { 6 }, { 4 }, { 1 }, { 5 } } } },
        { major, { { { 1 }, { 3 }, { 4 }, { 5 } } } } } } },
    { "Alternative Rock", triad, campfire, { {
        { minor, { { { 1 }, { 3 }, { 7 }, { 4, dorian } } } },
        { major, { { { 1 }, { 3 }, { 4 }, { 4, minor } } } },
        { major, { { { 1 }, { 3, minor }, { 4 }, { 6, minor } } } },
        { minor, { { { 1 }, { 6 }, { 3 }, { 7 } } } },
        { major, { { { 1 }, { 5 }, { 2 }, { 4 } } } },
        { minor, { { { 1 }, { 7 }, { 6 }, { 7 } } } } } } },
    { "Classic Rock", triad, stabs, { {
        { mixolydian, { { { 1 }, { 7 }, { 4 }, { 1 } } } },
        // Twelve-bar blues. In sevenths, every chord is a dominant.
        { mixolydian, { { { 1 }, { 1 }, { 1 }, { 1 }, { 4, dorian }, { 4, dorian }, { 1 }, { 1 },
                          { 5, major }, { 4, dorian }, { 1 }, { 5, major } } } },
        { major, { { { 1 }, { 4 }, { 5 }, { 5 } } } },
        { minor, { { { 1 }, { 7 }, { 6 }, { 7 } } } },
        { major, { { { 1 }, { 5 }, { 7, minor }, { 4 } } } },
        { minor, { { { 1 }, { 7 }, { 6 }, V } } } } } },
    { "Hardcore", power, breakdown, { {
        { phrygian, { { { 1 }, { 2 }, { 1 }, { 7 } } } },
        { minor, { { { 1 }, { 3 }, { 4 }, { 3 } } } },
        { minor, { { { 1 }, { 1 }, { 6 }, { 7 } } } },
        { minor, { { { 1 }, { 7 }, { 1 }, { 3 } } } },
        { phrygian, { { { 1 }, { 3 }, { 2 }, { 1 } } } },
        { minor, { { { 1 }, { 4 }, { 6 }, { 5 } } } } } } },
    { "Post-Rock", add9, arpUpDown, { {
        { major, { { { 4 }, { 1 }, { 5 }, { 6 } } } },
        { major, { { { 1 }, { 3 }, { 6 }, { 4 } } } },
        { minor, { { { 1 }, { 3 }, { 6 }, { 4 } } } },
        { lydian, { { { 1 }, { 1 }, { 2 }, { 2 } } } },
        { major, { { { 1 }, { 5 }, { 6 }, { 3 }, { 4 }, { 1 }, { 4 }, { 5 } } } },
        { major, { { { 1 }, { 4 }, { 6 }, { 4 } } } } } } },
    { "Latin", seventh, clave, { {
        { minor, { { { 1 }, { 7 }, { 6 }, V } } },
        { minor, { { { 1 }, { 4 }, V, { 1 } } } },
        { major, { { { 1 }, { 4 }, { 5 }, { 4 } } } },
        { major, { { { 2 }, { 5 }, { 1 }, { 6 } } } },
        { minor, { { { 1 }, { 4 }, V, { 4 } } } },
        { minor, { { { 1 }, { 6 }, { 3 }, { 7 } } } } } } },
    { "Ballad", triad, quarters, { {
        { major, { { { 1 }, { 5 }, { 6 }, { 4 } } } },
        { major, { { { 1 }, { 6 }, { 2 }, { 5 } } } },
        { major, { { { 1 }, { 3 }, { 4 }, { 4, minor } } } },
        { major, { { { 1 }, { 5 }, { 6 }, { 3 }, { 4 }, { 1 }, { 2 }, { 5 } } } },
        { minor, { { { 1 }, { 6 }, { 3 }, { 7 } } } },
        { major, { { { 4 }, { 5 }, { 3 }, { 6 } } } } } } },
} };

inline std::uint64_t mix (std::uint64_t x)
{
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

// A new four-chord progression that only uses chord changes found in the style.
inline Progression inventProgression (const Style& style, int seed)
{
    auto random = mix ((std::uint64_t) seed);
    const auto pick = [&random] (int n) { random = mix (random); return (int) (random % (std::uint64_t) n); };
    const auto& model = style.progressions[(std::size_t) pick (numProgressions)];

    // Chords that follow `from` in the style's progressions of the same scale.
    std::array<Step, maxChords * numProgressions> options;
    const auto findFollowers = [&] (const Step& from)
    {
        int count = 0;
        for (const auto& p : style.progressions)
            if (p.scale == model.scale)
                for (int i = 0, n = p.size(); i < n; ++i)
                {
                    const auto& next = p.steps[(std::size_t) ((i + 1) % n)];
                    if (p.steps[(std::size_t) i] == from && ! (next == from))
                        options[(std::size_t) count++] = next;
                }
        return count;
    };

    for (int attempt = 0; attempt < 24; ++attempt)
    {
        Progression result { model.scale, {} };
        result.steps[0] = model.steps[0];
        for (std::size_t i = 1; i < 4; ++i)
        {
            const int count = findFollowers (result.steps[i - 1]);
            result.steps[i] = options[(std::size_t) pick (count)];
        }
        if (result.steps[0] == result.steps[2]) // too plain: often just two chords
            continue;
        const int count = findFollowers (result.steps[3]);
        if (std::find (options.begin(), options.begin() + count, result.steps[0]) != options.begin() + count)
            return result; // it loops back with a change the style knows
    }
    return model;
}

// --- Voicings -------------------------------------------------------------

constexpr int lowestNote = 24, highestNote = 103;

struct Notes
{
    std::array<int, 6> note {};
    int count = 0;
    void add (int n) { note[(std::size_t) count++] = n; }
    int operator[] (int i) const { return note[(std::size_t) i]; }
    void sort() { std::sort (note.begin(), note.begin() + count); }
    float mean() const
    {
        float sum = 0.0f;
        for (int i = 0; i < count; ++i)
            sum += (float) note[(std::size_t) i];
        return sum / (float) std::max (1, count);
    }
};

// Semitones the voices travel between two chords.
inline float movement (const Notes& a, const Notes& b)
{
    float sum = 0.0f;
    if (a.count == b.count)
    {
        for (int i = 0; i < a.count; ++i)
            sum += (float) std::abs (a[i] - b[i]);
        return sum;
    }
    const auto& more = a.count > b.count ? a : b;
    const auto& less = a.count > b.count ? b : a;
    for (int i = 0; i < more.count; ++i)
    {
        int nearest = 127;
        for (int j = 0; j < less.count; ++j)
            nearest = std::min (nearest, std::abs (more[i] - less[j]));
        sum += (float) nearest;
    }
    return sum;
}

struct Candidates { std::array<Notes, 12> notes; int count = 0; };

inline float registerCentre (int type, int octave)
{
    // Power chords sit where a guitar plays them.
    return std::max (37.0f, (type == power ? 48.0f : 60.0f) + 12.0f * (float) octave);
}

inline Candidates candidatesFor (const Chord& c, int voicing, float centre)
{
    Notes tones; // within one octave, except the power chord's doubled root
    tones.add (0);
    if (c.ninth != 0) tones.add (c.ninth);
    if (c.third != 0) tones.add (c.third);
    if (c.ninth == 0 || c.seventh == 0) tones.add (c.fifth); // ninth chords omit the fifth
    if (c.seventh != 0) tones.add (c.seventh);
    if (c.third == 0) tones.add (12);

    Candidates result;
    const bool fixed = c.third == 0 || voicing == rootPosition;
    for (int inversion = 0; inversion < (fixed ? 1 : tones.count); ++inversion)
    {
        Notes shape;
        for (int i = 0; i < tones.count; ++i)
            shape.add (tones[(i + inversion) % tones.count] + (i + inversion >= tones.count ? 12 : 0));
        if (voicing == open && c.third != 0) // drop the second voice from the top
        {
            shape.note[(std::size_t) (shape.count - 2)] -= 12;
            shape.sort();
        }
        for (int octave = 0; octave < 10; ++octave)
        {
            Notes n = shape;
            for (int i = 0; i < n.count; ++i)
                n.note[(std::size_t) i] += c.pitch + 12 * octave;
            if (std::abs (n.mean() - centre) <= 7.0f && n[0] >= lowestNote && n[n.count - 1] <= highestNote
                && result.count < (int) result.notes.size())
                result.notes[(std::size_t) result.count++] = n;
        }
    }
    return result;
}

inline float pull (const Notes& n, float centre) { return 0.3f * std::abs (n.mean() - centre); }

inline Notes nearestVoicing (const Chord& c, int voicing, float centre, const Notes* from)
{
    const auto options = candidatesFor (c, voicing, centre);
    int best = 0;
    float lowest = 1.0e9f;
    for (int i = 0; i < options.count; ++i)
    {
        const auto& n = options.notes[(std::size_t) i];
        const float cost = pull (n, centre) + (from != nullptr ? movement (*from, n) : 0.0f);
        if (cost < lowest)
        {
            lowest = cost;
            best = i;
        }
    }
    return options.notes[(std::size_t) best];
}

// Adds the root well below the other voices.
inline Notes withBass (Notes n, const Chord& c, int voicing)
{
    if (voicing != smoothBass)
        return n;
    const int bass = n[0] - 7 - wrap (n[0] - 7 - c.pitch, 12);
    if (bass >= lowestNote)
    {
        n.add (bass);
        n.sort();
    }
    return n;
}

// --- The whole progression ------------------------------------------------

struct Recipe // everything that decides the harmony
{
    int root = 0;        // 0 = C
    int scale = -1;      // -1: the progression's own, with its borrowed chords
    int style = 0;
    int progression = 0; // numProgressions: invented from the seed
    int chords = -1;     // -1: the style's
    int voicing = smooth;
    int octave = 0;
    int seed = 1;
    bool operator== (const Recipe&) const = default;
};

struct Plan
{
    int tonic = 0, scale = major, type = triad, count = 0;
    std::array<Chord, maxChords> chords {};
    std::array<bool, maxChords> borrowed {};
    std::array<Notes, maxChords> voicings {}; // without the added bass
};

// The voicings are chosen together, so that the loop as a whole, including the
// way back to its first chord, moves as little as possible.
inline void voicePlan (Plan& plan, int voicing, float centre)
{
    const auto n = (std::size_t) plan.count;
    std::array<Candidates, maxChords> options;
    for (std::size_t i = 0; i < n; ++i)
        options[i] = candidatesFor (plan.chords[i], voicing, centre);

    constexpr float impossible = 1.0e9f;
    float lowest = impossible;
    for (int first = 0; first < options[0].count; ++first)
    {
        const auto& home = options[0].notes[(std::size_t) first];
        std::array<std::array<float, 12>, maxChords> cost;
        std::array<std::array<int, 12>, maxChords> from {};
        cost[0].fill (impossible);
        const bool rootLowest = wrap (home[0] - plan.chords[0].pitch, 12) == 0;
        cost[0][(std::size_t) first] = pull (home, centre) + (rootLowest ? 0.0f : 1.5f);
        for (std::size_t i = 1; i < n; ++i)
            for (int to = 0; to < options[i].count; ++to)
            {
                const auto& here = options[i].notes[(std::size_t) to];
                float best = 2.0f * impossible;
                for (int k = 0; k < options[i - 1].count; ++k)
                {
                    const float total = cost[i - 1][(std::size_t) k] + movement (options[i - 1].notes[(std::size_t) k], here);
                    if (total < best)
                    {
                        best = total;
                        from[i][(std::size_t) to] = k;
                    }
                }
                cost[i][(std::size_t) to] = best + pull (here, centre);
            }
        for (int last = 0; last < options[n - 1].count; ++last)
        {
            const float total = cost[n - 1][(std::size_t) last] + movement (options[n - 1].notes[(std::size_t) last], home);
            if (total >= lowest)
                continue;
            lowest = total;
            for (int i = (int) n - 1, k = last; i >= 0; --i)
            {
                plan.voicings[(std::size_t) i] = options[(std::size_t) i].notes[(std::size_t) k];
                k = from[(std::size_t) i][(std::size_t) k];
            }
        }
    }
}

inline const Style& styleAt (int index) { return styles[(std::size_t) std::clamp (index, 0, (int) styles.size() - 1)]; }

inline Plan makePlan (const Recipe& r)
{
    const auto& style = styleAt (r.style);
    const auto progression = r.progression >= numProgressions
        ? inventProgression (style, r.seed) : style.progressions[(std::size_t) std::max (0, r.progression)];
    Plan plan;
    plan.tonic = wrap (r.root, 12);
    plan.scale = r.scale < 0 ? progression.scale : std::min (r.scale, numScales - 1);
    plan.type = r.chords < 0 ? style.chords : std::min (r.chords, numChordTypes - 1);
    plan.count = progression.size();
    for (std::size_t i = 0; i < (std::size_t) plan.count; ++i)
    {
        const auto& step = progression.steps[i];
        plan.borrowed[i] = r.scale < 0 && step.borrowed >= 0;
        plan.chords[i] = makeChord (plan.tonic, plan.scale, plan.borrowed[i] ? step.borrowed : plan.scale, step.degree - 1, plan.type);
    }
    voicePlan (plan, r.voicing, registerCentre (plan.type, r.octave));
    return plan;
}
} // namespace taqueria::mole
