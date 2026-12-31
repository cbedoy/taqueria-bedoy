// The built-in grooves and the sequencer that plays them. Every hit is a pure
// function of the settings and the song position, so nothing depends on where
// playback starts or on the size of the audio blocks.
//
// One character per step:
//   X accent   x normal   . rest
//   g ghost note, appears at low to medium Complexity
//   o extra note, appears at medium to high Complexity
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>

namespace taqueria::molcajete
{
// General MIDI notes used by the grooves.
enum Note : int
{
    kick = 36, rim = 37, snare = 38, clap = 39, floorTom = 41, closedHat = 42, pedalHat = 44, midTom = 45,
    openHat = 46, highTom = 48, crash = 49, ride = 51, china = 52, bell = 53, tambourine = 54, cowbell = 56, crash2 = 57
};

struct Lane
{
    int note = 0;
    std::string_view steps; // whole bars of 4/4; shorter lanes repeat
};
using Lanes = std::array<Lane, 7>;

enum class FillStyle { metal, punk, rock, shuffle, slow, machine };

struct Groove
{
    const char* name;
    FillStyle fills;
    int stepsPerBeat;
    bool swingsEighths; // Swing moves the off-beat eighths; otherwise the off-beat sixteenths
    Lanes lanes;
};

// Length of a groove in bars of 4/4.
inline int barsOf (const Groove& g)
{
    std::size_t steps = 0;
    for (const auto& lane : g.lanes)
        steps = std::max (steps, lane.steps.size());
    return std::max (1, (int) steps / (4 * g.stepsPerBeat));
}

struct Fill
{
    FillStyle style;
    int stepsPerBeat;
    Lanes lanes; // all the same length; a fill ends with its bar
};

// Saved projects refer to these by position: add new ones only at the end.
inline constexpr Groove grooves[] {
    // --- Metalcore
    { "Metalcore: Breakdown", FillStyle::metal, 4, false, { {
        { china, "X...X...X...X..." },
        { snare, "........X......." },
        { kick,  "X..X..X....X..X." "X..X..X...XX.oXX" } } } },
    { "Metalcore: Syncopated Breakdown", FillStyle::metal, 4, false, { {
        { china, "X.....X.....X..." "X.....X.....X..." },
        { crash, "................" "..........x....." },
        { snare, "........X......." "........X.....oo" },
        { kick,  "XX.XX.X...XX.X.." "XX.XX.X...X.XXXX" } } } },
    { "Metalcore: Double Kick", FillStyle::metal, 4, false, { {
        { ride,  "X.x.X.x.X.x.X.x." },
        { snare, "....X.......X..." "....X.......X..o" },
        { kick,  "XxxxXxxxXxxxXxxx" } } } },
    { "Metalcore: Blast Beat", FillStyle::metal, 4, false, { {
        { crash, "X..............." "................" },
        { ride,  "..x.x.x.x.x.x.x." "x.x.x.x.x.x.x.x." },
        { snare, ".X.X.X.X.X.X.X.X" },
        { kick,  "XoxoxoxoXoxoxoxo" } } } },
    { "Metalcore: Half-Time", FillStyle::metal, 4, false, { {
        { openHat, "X...x...X...x..." },
        { snare, "......g.X..g...." "...g....X.....g." },
        { kick,  "X.x....x..x..x.." "X.x..xx...x.oxx." } } } },
    { "Metalcore: Gallop", FillStyle::metal, 4, false, { {
        { closedHat, "X.x.X.x.X.x.X.x." },
        { snare, "....X.......X..." },
        { kick,  "X.xxX.xxX.xxX.xx" "X.xxX.xxX.xxXxxx" } } } },
    // --- Punk
    { "Punk: Two and Four", FillStyle::punk, 4, true, { {
        { openHat, "X.x.X.x.X.x.X.x." },
        { snare, "....X.......X..." },
        { kick,  "X.....x.X.....o." "X.....x.X.x....." } } } },
    { "Punk: D-Beat", FillStyle::punk, 4, true, { {
        { openHat, "X...X...X...X..." },
        { snare, "....X.......X..." "....X.......X.o." },
        { kick,  "X.....X...X....." } } } },
    { "Punk: Skank Beat", FillStyle::punk, 4, true, { {
        { closedHat, "X...X...X...X..." },
        { snare, "..X...X...X...X." },
        { kick,  "X...X...X...X..." "X...X...X..oX..o" } } } },
    { "Punk: Downstrokes", FillStyle::punk, 4, true, { {
        { closedHat, "X.X.X.X.X.X.X.X." },
        { snare, "....X.......X..." },
        { kick,  "X.......X.x....." "X.o.....X.x...o." } } } },
    { "Punk: Floor Tom Charge", FillStyle::punk, 4, true, { {
        { floorTom, "X.x.x.x.X.x.x.x." },
        { snare, "....X.......X..." "....X.......X.x." },
        { kick,  "X...o...X...o..." } } } },
    { "Punk: Sing-Along", FillStyle::punk, 4, true, { {
        { crash, "X...x...X...x..." },
        { snare, "........X......." "........X.....o." },
        { kick,  "X.....x.....x..." "X.x...x.....x..." } } } },
    // --- Alternative
    { "Alternative: Driving Eighths", FillStyle::rock, 4, true, { {
        { closedHat, "X.x.X.x.X.x.X.x." "X.x.X.x.X.x.X..." },
        { openHat, "................" "..............x." },
        { snare, "....X..g.g..X..." },
        { kick,  "X.....x.X.x....." "X..o..x.X.x..o.." } } } },
    { "Alternative: Loud Chorus", FillStyle::rock, 4, true, { {
        { crash, "X...x...X...x..." },
        { snare, "....X.......X..." },
        { kick,  "X.x...x.X.x...o." "X.x...x...x..ox." } } } },
    { "Alternative: Tom Groove", FillStyle::rock, 4, false, { {
        { floorTom, "X..x..x.X..x..x." },
        { highTom,  "................" "..........o....." },
        { midTom,   "................" "..............x." },
        { snare, "....X.......X..." },
        { kick,  "X.......X......." "X..o....X.x....." } } } },
    { "Alternative: Quiet Verse", FillStyle::rock, 4, false, { {
        { closedHat, "x.g.x.g.x.g.x.g." },
        { rim,   "....x.......x..." "....x.......x..o" },
        { kick,  "x......x..x....." "x......x..x..o.." } } } },
    { "Alternative: Dance Rock", FillStyle::rock, 4, false, { {
        { closedHat, "x..gx..gx..gx..g" },
        { openHat, "..X...X...X...X." },
        { snare, "....X.......X..." "....X..g.g..X..g" },
        { kick,  "X...X...X...X..." "X...X...X..oX..." } } } },
    { "Alternative: Sixteenth Hats", FillStyle::rock, 4, false, { {
        { closedHat, "X.xxX.xxX.xxX.xx" },
        { snare, "....X..g.g..X..." },
        { kick,  "X..x...x..x....." "X..x...x..x..o.x" } } } },
    // --- Classic rock
    { "Classic Rock: Backbeat", FillStyle::rock, 4, true, { {
        { closedHat, "X.x.X.x.X.x.X.x." },
        { snare, "....X.......X..." "....X....g..X..g" },
        { kick,  "X.......X.x....." "X......oX.x....." } } } },
    { "Classic Rock: Shuffle", FillStyle::shuffle, 3, true, { {
        { ride,  "X.xX.xX.xX.x" },
        { snare, "...X.....X.." "..gX....gX.g" },
        { kick,  "X....xX....o" "X....xX.x..." } } } },
    { "Classic Rock: Half-Time Shuffle", FillStyle::shuffle, 3, true, { {
        { closedHat, "X.xX.xX.xX.x" },
        { snare, ".g..g.Xg..g." },
        { kick,  "X....x..x..." "X....x..xo.x" } } } },
    { "Classic Rock: Cowbell Stomp", FillStyle::rock, 4, true, { {
        { cowbell, "X...x...X...x..." },
        { snare, "....X.......X..." },
        { kick,  "X.x.....X.x....." "X.x...o.X.x..o.." } } } },
    // --- Hardcore
    { "Hardcore: Two-Step", FillStyle::punk, 4, false, { {
        { closedHat, "..X...X...X...X." },
        { snare, "....X.......X..." },
        { kick,  "X..x..x.X..x...." "X..x..x.X.x..ox." } } } },
    { "Hardcore: Mosh Part", FillStyle::metal, 4, false, { {
        { china, "X...X...X...X..." },
        { snare, "........X......." },
        { floorTom, "................" "............X.X." },
        { kick,  "X.....XX..X....." "X..X..X...X.X.X." } } } },
    { "Hardcore: Charge", FillStyle::punk, 4, false, { {
        { ride,  "X...X...X...X..." },
        { snare, "..X...X...X...X." },
        { kick,  "X..xX..xX..xX..x" "X..xX..xX.oxX.ox" } } } },
    // --- Post-rock
    { "Post-Rock: Slow Build", FillStyle::slow, 4, true, { {
        { floorTom, "x.g.x.g.x.g.x.g." },
        { ride,  "....x.......x..." },
        { snare, "................" "..............gx" },
        { kick,  "X.......x......." } } } },
    { "Post-Rock: Crescendo", FillStyle::slow, 4, false, { {
        { crash, "X...X...X...X..." },
        { snare, "x.xxx.xxx.xxx.xx" "x.xxx.xxx.xxxxxx" },
        { kick,  "X...x...X...x..." "X...x...X.o.x.o." } } } },
    { "Post-Rock: Glacier", FillStyle::slow, 4, true, { {
        { ride,  "X...x...x...x..." },
        { bell,  "................" "..........x....." },
        { snare, "........X......." "........X....g.g" },
        { kick,  "X.........x....." "X.....o...x....." } } } },
    // --- Garage rock
    { "Garage Rock: Stomp", FillStyle::rock, 4, true, { {
        { floorTom, "X...X...X...X..." },
        { snare, "....X.......X..." "....X.....o.X..." },
        { kick,  "X...X...X...X..." } } } },
    { "Garage Rock: Tambourine Shake", FillStyle::rock, 4, true, { {
        { tambourine, "x.x.X.x.x.x.X.x." },
        { snare, "....X.X.....X..." },
        { kick,  "X.......X.x....." "X.o.....X.x....." } } } },
    // --- Electronic
    { "Electronic: Four on the Floor", FillStyle::machine, 4, false, { {
        { closedHat, "x.ogx.ogx.ogx.og" },
        { openHat, "..X...X...X...X." },
        { clap,  "....X.......X..." },
        { kick,  "X...X...X...X..." } } } },
    { "Electronic: Broken Machine", FillStyle::machine, 4, false, { {
        { closedHat, "x.x.x.xxx.x.xxx." "x.xxx.x.x.x.xoxo" },
        { snare, "....X.......X..." "....X..o....X..." },
        { kick,  "X..x..x...x....." "X..x......x..x.." } } } },
};
inline constexpr int numGrooves = (int) std::size (grooves);

inline constexpr Fill fills[] {
    { FillStyle::metal, 4, { { { snare,    "XxxxXxxx........" },
                               { highTom,  "........Xxxx...." },
                               { floorTom, "............Xxxx" },
                               { kick,     "x.x.x.x.x.x.x.x." } } } },
    { FillStyle::metal, 4, { { { snare,    "X..X..X." }, { floorTom, ".xx.xx.x" }, { china, "X......." }, { kick, "X..X..XX" } } } },
    { FillStyle::metal, 8, { { { snare, "xxxxXxxx........" }, { midTom, "........xxxx...." }, { floorTom, "............xxxx" },
                               { kick,  "X.x.X.x.X.x.X.x." } } } },
    { FillStyle::punk, 4, { { { snare, "XxxxXxxx" }, { kick, "X...X..." } } } },
    { FillStyle::punk, 4, { { { snare, "X.x.X.x.X.x....." }, { highTom, "...........x...." }, { floorTom, "............XxXx" },
                              { kick,  "X...X...X...X..." } } } },
    { FillStyle::punk, 4, { { { snare, "Xx..x..." }, { highTom, "..Xx...." }, { floorTom, ".....xXx" }, { kick, "X...X..." } } } },
    { FillStyle::rock, 4, { { { snare, "X.xx...." }, { highTom, "....Xx.." }, { floorTom, "......Xx" }, { kick, "X...X..." } } } },
    { FillStyle::rock, 4, { { { snare, "X..x..X.xx......" }, { midTom, "..x..x......xx.." }, { floorTom, "..............Xx" },
                              { kick,  "X...X...X...X..." } } } },
    { FillStyle::rock, 4, { { { snare, "X.gxX.xX" }, { openHat, "..x..x.." }, { kick, "x.x..x.." } } } },
    { FillStyle::shuffle, 3, { { { snare, "Xxx..." }, { highTom, "...X.." }, { floorTom, "....xX" }, { kick, "X..X.." } } } },
    { FillStyle::shuffle, 3, { { { snare, "X.xX.x......" }, { midTom, "......Xxx..." }, { floorTom, ".........Xxx" }, { kick, "X..X..X..X.." } } } },
    { FillStyle::slow, 4, { { { floorTom, "x.x.x.x.x.x.xxxx" }, { snare, "g.g.g.x.x.x.xxXX" }, { kick, "x...x...x...x..." } } } },
    { FillStyle::slow, 4, { { { highTom, "X......." }, { midTom, "...x...." }, { floorTom, "......X." }, { kick, "x......." } } } },
    { FillStyle::machine, 4, { { { snare, "x.xxxxxX" }, { clap, "X...X..." }, { kick, "X......." } } } },
    { FillStyle::machine, 8, { { { snare, "x.x.x.x.xxxxxxXX" }, { kick, "X.......X......." } } } },
};

struct GrooveSettings
{
    int groove = 0;    // 0 is off, 1 is the first groove
    int fillEvery = 8; // bars; 0 is never
    float intensity = 0.7f, complexity = 0.5f, swing = 0.0f, humanize = 0.3f;
};

struct Transport
{
    bool playing = false;
    double beat = 0.0, bpm = 120.0;
    double barStart = 0.0, barBeats = 4.0; // any bar line, and the length of a bar
};

inline std::uint64_t scramble (std::uint64_t x)
{
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}
inline float unitRandom (std::uint64_t seed) { return (float) (scramble (seed + 0x9e3779b97f4a7c15ull) >> 40) / 16777216.0f; }

class Sequencer
{
public:
    void reset() { running = false; }

    // Call at the start of each block, then advance() through it.
    void setTransport (const Transport& t)
    {
        const bool jumped = ! running || std::abs (t.beat - position) > 0.01;
        transport = t;
        transport.bpm = std::clamp (t.bpm, 1.0, 999.0);
        if (! (transport.barBeats >= 0.25))
            transport.barBeats = 4.0;
        position = t.beat;
        if (jumped)
            cursor = t.beat - 1.0e-9;
        running = t.playing;
    }

    bool isRunning() const { return running; }

    // emit (int sampleOffset, int note, float velocity), in order of time.
    template <typename Emit>
    void advance (const GrooveSettings& s, double sampleRate, int numSamples, Emit&& emit)
    {
        if (! running)
            return;

        const double beatsPerSample = transport.bpm / (60.0 * sampleRate);
        const double start = position;
        const double end = start + numSamples * beatsPerSample;
        // A thousandth of a sample of slack, so rounding cannot move a hit to another sample.
        constexpr double slack = 1.0e-3;
        const double limit = end - slack * beatsPerSample;

        if (s.groove > 0 && s.groove <= numGrooves)
        {
            count = 0;
            collect (s, cursor, limit);
            for (int i = 0; i < count; ++i)
                events[(std::size_t) i].offset = std::clamp ((int) std::floor ((events[(std::size_t) i].beat - start) / beatsPerSample + slack),
                                                             0, std::max (0, numSamples - 1));
            std::sort (events.begin(), events.begin() + count,
                       [] (const Event& a, const Event& b) { return a.offset != b.offset ? a.offset < b.offset : a.note < b.note; });
            for (int i = 0; i < count; ++i)
                emit (events[(std::size_t) i].offset, events[(std::size_t) i].note, events[(std::size_t) i].velocity);
        }
        cursor = limit;
        position = end;
    }

private:
    struct Event { double beat = 0.0; int note = 0; float velocity = 0.0f; int offset = 0; };
    static constexpr double lookBehind = 0.3; // more than Swing and Humanize can delay a hit

    static const Fill* pickFill (FillStyle style, std::int64_t turn)
    {
        int available = 0;
        for (const auto& f : fills)
            available += f.style == style;
        if (available == 0)
            return nullptr;
        auto wanted = (int) (((turn % available) + available) % available);
        for (const auto& f : fills)
            if (f.style == style && wanted-- == 0)
                return &f;
        return nullptr;
    }

    static std::int64_t floorDiv (std::int64_t a, std::int64_t b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

    void collect (const GrooveSettings& s, double from, double to)
    {
        const auto& groove = grooves[s.groove - 1];
        const double length = transport.barBeats;
        const auto baseBar = (std::int64_t) std::llround (transport.barStart / length);
        const auto first = (std::int64_t) std::floor ((from - lookBehind - transport.barStart) / length);
        const auto last = (std::int64_t) std::floor ((to - transport.barStart) / length);
        const int bars = barsOf (groove);

        for (auto local = first; local <= last; ++local)
        {
            const auto bar = baseBar + local;
            const double barBeat = transport.barStart + (double) local * length;
            const Range range { barBeat, from, to };

            const Fill* fill = nullptr;
            double fillStart = length;
            bool startsPhrase = false;
            if (s.fillEvery > 0)
            {
                const auto phrase = floorDiv (bar, s.fillEvery);
                const auto barInPhrase = bar - phrase * s.fillEvery;
                startsPhrase = barInPhrase == 0;
                if (barInPhrase == s.fillEvery - 1)
                    fill = pickFill (groove.fills, phrase);
                if (fill != nullptr)
                    fillStart = length - (double) fill->lanes[0].steps.size() / fill->stepsPerBeat;
            }

            const auto patternBar = (std::size_t) (bar - floorDiv (bar, bars) * bars);
            const auto barSteps = (std::size_t) (4 * groove.stepsPerBeat);
            play (s, groove.lanes, groove.stepsPerBeat, groove.swingsEighths, range, 0.0, std::max (0.0, fillStart), bar, startsPhrase,
                  [&] (const Lane& lane, std::size_t step) { return lane.steps[(patternBar * barSteps + step % barSteps) % lane.steps.size()]; });
            if (fill != nullptr)
                play (s, fill->lanes, fill->stepsPerBeat, groove.swingsEighths, range, fillStart, length, bar, false,
                      [] (const Lane& lane, std::size_t step) { return step < lane.steps.size() ? lane.steps[step] : '.'; });
        }
    }

    struct Range { double barBeat, from, to; };

    static double swung (double beat, double amount, bool eighths)
    {
        const double cell = eighths ? 1.0 : 0.5;
        const double whole = std::floor (beat / cell + 1.0e-9);
        const double f = std::max (0.0, beat / cell - whole);
        const double middle = 0.5 + amount / 6.0; // up to triplet feel
        return cell * (whole + (f < 0.5 - 1.0e-9 ? f * middle / 0.5 : middle + (f - 0.5) * (1.0 - middle) / 0.5));
    }

    static bool isTimekeeper (int note)
    {
        return note == closedHat || note == openHat || note == ride || note == china || note == cowbell || note == tambourine;
    }

    // Collects the steps of one section of a bar, between two beats of that bar.
    template <typename StepAt>
    void play (const GrooveSettings& s, const Lanes& lanes, int stepsPerBeat, bool eighths, const Range& range,
               double sectionStart, double sectionEnd, std::int64_t bar, bool startsPhrase, const StepAt& stepAt)
    {
        const double origin = range.barBeat + sectionStart;
        const auto firstStep = std::max (0, (int) std::floor ((range.from - lookBehind - origin) * stepsPerBeat));
        for (int step = firstStep;; ++step)
        {
            const double inBar = sectionStart + (double) step / stepsPerBeat;
            if (inBar >= sectionEnd - 1.0e-9 || range.barBeat + inBar >= range.to)
                break;
            if (inBar < -1.0e-9) // a fill longer than this bar loses its beginning
                continue;

            const bool phraseHit = startsPhrase && step == 0;
            const double beat = range.barBeat + (stepsPerBeat % 3 == 0 ? inBar : swung (inBar, s.swing, eighths));
            for (std::size_t l = 0; l < lanes.size(); ++l)
            {
                const auto& lane = lanes[l];
                if (lane.steps.empty() || (phraseHit && (isTimekeeper (lane.note) || lane.note == crash)))
                    continue;
                add (s, stepAt (lane, (std::size_t) step), lane.note, beat, bar, step, stepsPerBeat, range);
            }
            if (phraseHit) // a crash lands the fill
                add (s, 'X', crash, beat, bar, step, stepsPerBeat, range);
        }
    }

    void add (const GrooveSettings& s, char symbol, int note, double beat, std::int64_t bar, int step, int stepsPerBeat, const Range& range)
    {
        // Ghosts and extras appear one by one as Complexity goes up, always in the same order.
        const float rank = unitRandom ((std::uint64_t) (note * 64 + step));
        float velocity = 0.0f;
        switch (symbol)
        {
            case 'X': velocity = 0.95f; break;
            case 'x': velocity = 0.74f; break;
            case 'g': velocity = s.complexity > 0.05f + 0.35f * rank ? 0.3f : 0.0f; break;
            case 'o': velocity = s.complexity > 0.52f + 0.4f * rank ? 0.66f : 0.0f; break;
            default: break;
        }
        if (velocity <= 0.0f)
            return;

        const auto seed = scramble ((std::uint64_t) bar * 4096u + (std::uint64_t) (step * 128 + note) + 1u);
        velocity *= 0.4f + 0.857f * s.intensity;
        velocity *= 1.0f + 0.35f * s.humanize * (unitRandom (seed) - 0.6f);
        // The main beats stay on the grid; everything else may arrive slightly late.
        if (step % stepsPerBeat != 0)
            beat += 0.035 * s.humanize * unitRandom (seed + 1u);

        if (beat >= range.from && beat < range.to && count < (int) events.size())
            events[(std::size_t) count++] = { beat, note, std::clamp (velocity, 0.05f, 1.0f), 0 };
    }

    std::array<Event, 64> events;
    int count = 0;
    Transport transport;
    bool running = false;
    double position = 0.0, cursor = 0.0;
};
} // namespace taqueria::molcajete
