// Mole: plays a chord progression in time with the song. Like Milpa, the music is
// a pure function of the settings, the seed and the song position.
//
// Every strike ends the one before it and all its notes end before the next
// strike, so two copies of a note can never overlap.
#pragma once

#include "MoleHarmony.h"

#include <limits>

namespace taqueria
{
enum class MoleKeys { passThrough, transpose, trigger };

struct MoleSettings
{
    mole::Recipe recipe;
    int rhythm = -1;             // -1: the style's
    double barsPerChord = 1.0;
    double beatsPerBar = 4.0;    // in quarter notes
    float strumMs = 12.0f;       // from the first to the last note
    float gate = 0.9f;
    float humanize = 0.2f;
    float variation = 0.1f;      // chance of swapped chords and changed strokes
    MoleKeys keys = MoleKeys::passThrough;
};

// One bar in sixteenths. D and d are downstrokes, U and u upstrokes; capitals are accents.
struct MolePattern { const char* strokes; double longestStroke; int arpeggioStep; };
inline constexpr MolePattern molePatterns[mole::numRhythms] {
    { "D...............", 1.0e9, 0 }, // Sustained: once per chord
    { "D...d...D...d...", 1.0e9, 0 },
    { "D.d.d.d.D.d.d.d.", 1.0e9, 0 },
    { "D...d.u...u.d.u.", 1.0e9, 0 },
    { "D.....d.....D...", 0.25, 0 },
    { "..u...U...u...U.", 0.25, 0 },
    { "D..d..d.D..d..d.", 1.0e9, 0 },
    { "D.ddD.ddD.ddD.dd", 1.0e9, 0 },
    { "D..d..d....d.D..", 0.5, 0 },
    { "D..d..d...D.d...", 0.5, 0 },
    { "D.d.d.d.D.d.d.d.", 1.0e9, 2 },
    { "D.d.d.d.D.d.d.d.", 1.0e9, 2 },
    { "DdddddddDddddddd", 1.0e9, 1 },
    { "D.d.d.d.D.d.d.d.", 1.0e9, 2 },
};

class MoleEngine
{
public:
    static constexpr double stepBeats = 0.25;

    // emit (int sampleOffset, bool isNoteOn, int note, float velocity)
    template <typename Emit>
    void process (const MoleSettings& settings, bool playing, double startBeat, double bpm, double sampleRate, int numSamples, Emit&& emit)
    {
        begin (settings, playing, startBeat, bpm, sampleRate, numSamples, emit);
        end (emit);
    }

    // To feed played keys: begin(), then key() in time order, then end().
    template <typename Emit>
    void begin (const MoleSettings& settings, bool playing, double startBeat, double bpm, double sampleRate, int numSamples, Emit&& emit)
    {
        const bool keysChanged = settings.keys != s.keys;
        if (keysChanged || settings.recipe.root != s.recipe.root)
            transposedRoot = -1;
        s = settings;

        blockStart = startBeat;
        blockSize = numSamples;
        beatsPerMs = std::clamp (std::isfinite (bpm) ? bpm : 120.0, 1.0, 999.0) / 60000.0;
        beatsPerSample = beatsPerMs * 1000.0 / std::max (1.0, sampleRate);
        stepsPerBar = std::max (1, (int) std::lround (std::clamp (s.beatsPerBar, 0.25, 64.0) * 4.0));
        stepsPerChord = std::max (1, (int) std::lround (stepsPerBar * s.barsPerChord));
        // Hosts may round a key that sits on the beat to a sample after it. Waiting
        // two milliseconds lets the key decide the chord struck on that beat.
        gridDelay = s.keys == MoleKeys::passThrough ? 0.0 : 2.0 * beatsPerMs;

        if (! playing || ! std::isfinite (startBeat) || std::abs (startBeat) > 1.0e9)
        {
            silence (0, emit);
            if (running)
                transposedRoot = -1;
            running = catchUp = false;
            position = -1;
            updatePlan();
            return;
        }

        const bool jumped = ! running || std::abs (startBeat - expectedBeat) > 0.01;
        if (jumped || keysChanged)
        {
            silence (0, emit);
            if (jumped)
                nextStep = (std::int64_t) std::ceil (startBeat / stepBeats - 1.0e-6);
            struck = {};
            triggerStep = nextStep; // a key still held starts again on the grid
            triggerWaiting = true;
            catchUp = true;
        }
        running = true;
        expectedBeat = startBeat + numSamples * beatsPerSample;
        updatePlan();
    }

    // Returns true if the event should also reach the instrument.
    template <typename Emit>
    bool key (int offset, bool on, int channel, int note, float velocity, Emit&& emit)
    {
        if (note < 0 || note > 127)
            return false;
        const double beat = blockStart + offset * beatsPerSample;
        if (running)
            advance (beat - 1.0e-4 * beatsPerSample, emit); // strikes on the same sample come after the key

        const auto bit = (std::uint16_t) (1u << (channel & 15));
        auto& passed = passedOn[(std::size_t) note];
        const int previousTop = topKey();
        const bool wasHeld = removeKey (note);
        if (on)
        {
            heldKeys[(std::size_t) numHeld++] = note;
            if (s.keys == MoleKeys::passThrough)
            {
                stopNote (note, offset, emit); // the player takes the note over
                passed |= bit;
                return true;
            }
            if (s.keys == MoleKeys::transpose)
            {
                transposedRoot = note % 12;
                updatePlan();
            }
            else
            {
                keyVelocity = velocity;
                if (running)
                    trigger (beat, emit);
            }
            return false;
        }

        if (s.keys == MoleKeys::trigger && running && wasHeld && previousTop == note)
        {
            if (numHeld > 0)
                trigger (beat, emit);
            else
            {
                silence (offset, emit);
                position = -1;
            }
        }
        const bool wasPassed = (passed & bit) != 0;
        passed &= (std::uint16_t) ~bit;
        return wasPassed || (! wasHeld && ! isSounding (note));
    }

    template <typename Emit>
    void end (Emit&& emit)
    {
        if (running)
            advance (blockStart + blockSize * beatsPerSample, emit);
    }

    // For "all notes off" messages: forgets the held keys too.
    template <typename Emit>
    void allNotesOff (int offset, Emit&& emit)
    {
        if (running)
            advance (blockStart + offset * beatsPerSample, emit);
        silence (offset, emit);
        passedOn.fill (0);
        numHeld = 0;
    }

    void reset()
    {
        numVoices = numHeld = 0;
        passedOn.fill (0);
        running = catchUp = false;
        transposedRoot = position = -1;
        lastTriggered.count = 0;
    }

    const mole::Plan& currentPlan() const { return plan; }
    int currentPosition() const { return position; } // in the progression, -1 if none is playing
    mole::Chord currentChord() const { return chord; }
    bool hasChord() const { return position >= 0 || (running && s.keys == MoleKeys::trigger && numHeld > 0); }
    bool isSounding (int note) const
    {
        for (int i = 0; i < numVoices; ++i)
            if (voices[(std::size_t) i].sounding && voices[(std::size_t) i].note == note)
                return true;
        return false;
    }

private:
    struct Voice { int note = 0; float velocity = 0.0f; double on = 0.0, off = 0.0; bool started = false, sounding = false; };
    struct Struck // which chord a sustained strike belongs to
    {
        std::int64_t chord = std::numeric_limits<std::int64_t>::min();
        int version = 0, length = 0;
        bool operator== (const Struck&) const = default;
    };

    static std::int64_t floorDiv (std::int64_t a, std::int64_t b) { return a / b - (a % b != 0 && a < 0 ? 1 : 0); }
    static float fraction (std::uint64_t random) { return (float) (random % 10007) / 10007.0f; }
    std::uint64_t randomAt (std::int64_t place, std::uint64_t purpose) const
    {
        return mole::mix (mole::mix ((std::uint64_t) s.recipe.seed * 16u + purpose) + (std::uint64_t) place);
    }

    double gridBeat (std::int64_t step) const { return (double) step * stepBeats + gridDelay; }
    int offsetOf (double beat) const
    {
        return std::clamp ((int) std::floor ((beat - blockStart) / beatsPerSample + 1.0e-4), 0, std::max (0, blockSize - 1));
    }
    int rhythm() const { return s.rhythm < 0 ? mole::styleAt (s.recipe.style).rhythm : std::min (s.rhythm, mole::numRhythms - 1); }
    float centre() const { return mole::registerCentre (plan.type, s.recipe.octave); }

    void updatePlan()
    {
        auto wanted = s.recipe;
        if (transposedRoot >= 0)
            wanted.root = transposedRoot;
        if (version != 0 && wanted == planned)
            return;
        planned = wanted;
        plan = mole::makePlan (wanted);
        ++version;
    }

    // --- Keys ---

    int topKey() const { return numHeld > 0 ? heldKeys[(std::size_t) (numHeld - 1)] : -1; }
    bool removeKey (int note)
    {
        const auto last = heldKeys.begin() + numHeld;
        const auto kept = std::remove (heldKeys.begin(), last, note);
        const bool found = kept != last;
        numHeld = (int) (kept - heldKeys.begin());
        return found;
    }

    // The progression's own chord on that root if it has one, else the scale's.
    // Keys outside the scale play the chord just below.
    void prepareTriggered()
    {
        const int wanted = mole::wrap (topKey() - plan.tonic, 12);
        int found = -1, degree = 0;
        for (int i = 0; i < plan.count && found < 0; ++i)
            if (mole::wrap (plan.chords[(std::size_t) i].pitch - plan.tonic, 12) == wanted)
                found = i;
        for (int d = 0; d < 7; ++d)
            if (mole::scaleNotes[plan.scale][d] <= wanted)
                degree = d;
        chord = found >= 0 ? plan.chords[(std::size_t) found] : mole::makeChord (plan.tonic, plan.scale, plan.scale, degree, plan.type);
        position = -1;
        lastTriggered = mole::nearestVoicing (chord, s.recipe.voicing, centre(), lastTriggered.count > 0 ? &lastTriggered : nullptr);
        notes = mole::withBass (lastTriggered, chord, s.recipe.voicing);
        triggeredVersion = version;
    }

    // Answers at once, and counts the rhythm from the nearest sixteenth.
    template <typename Emit>
    void trigger (double beat, Emit& emit)
    {
        prepareTriggered();
        triggerStep = (std::int64_t) std::llround (beat / stepBeats);
        triggerWaiting = false;
        strikeTriggered (beat, 0, 'D', emit);
    }

    template <typename Emit>
    void strikeTriggered (double beat, std::int64_t phase, char stroke, Emit& emit)
    {
        const bool hold = rhythm() == mole::sustained;
        const double until = hold ? std::numeric_limits<double>::infinity()
                                  : gridBeat (triggerStep + nextStroke (triggerStep, phase, phase + 64));
        strike (beat, until, stroke, triggerStep + phase, phase, 0, emit);
    }

    // --- Timing ---

    // Plays everything that happens before `limit`.
    template <typename Emit>
    void advance (double limit, Emit& emit)
    {
        if (catchUp && limit > blockStart)
        {
            catchUp = false;
            // Playback can start in the middle of a long chord.
            if (s.keys != MoleKeys::trigger && rhythm() == mole::sustained)
                sustain (floorDiv ((std::int64_t) std::floor (blockStart / stepBeats + 1.0e-6), stepsPerChord), blockStart, emit);
        }
        for (; gridBeat (nextStep) < limit; ++nextStep)
        {
            playVoices (gridBeat (nextStep), emit);
            if (s.keys == MoleKeys::trigger)
                triggeredStep (nextStep, emit);
            else
                progressionStep (nextStep, emit);
        }
        playVoices (limit, emit);
    }

    template <typename Emit>
    void progressionStep (std::int64_t step, Emit& emit)
    {
        const auto index = floorDiv (step, stepsPerChord);
        if (rhythm() == mole::sustained)
        {
            sustain (index, gridBeat (step), emit);
            return;
        }
        struck = {};
        const auto start = index * stepsPerChord;
        const auto phase = step - start;
        const char stroke = strokeAt (step, phase);
        if (phase == 0 || stroke != '.')
            chooseChord (index);
        if (stroke != '.')
            strike (gridBeat (step), gridBeat (start + nextStroke (start, phase, stepsPerChord)), stroke, step, phase, index, emit);
    }

    // Strikes a chord that lasts until the next one, unless it already plays.
    // Changing the key or the progression strikes the new chord right away.
    template <typename Emit>
    void sustain (std::int64_t index, double beat, Emit& emit)
    {
        const Struck now { index, version, stepsPerChord };
        if (now == struck)
            return;
        struck = now;
        const double until = gridBeat ((index + 1) * stepsPerChord);
        if (until - beat < 0.1)
            return;
        chooseChord (index);
        strike (beat, until, 'D', index * stepsPerChord, 0, index, emit);
    }

    template <typename Emit>
    void triggeredStep (std::int64_t step, Emit& emit)
    {
        const auto phase = step - triggerStep;
        const bool starting = phase == 0 && triggerWaiting;
        if (numHeld == 0 || phase < 0 || (phase == 0 && ! starting)) // trigger() already struck phase 0
            return;
        triggerWaiting = false;
        const bool harmonyChanged = triggeredVersion != version;
        if (starting || harmonyChanged)
            prepareTriggered();
        const bool hold = rhythm() == mole::sustained;
        const char stroke = starting || (hold && harmonyChanged) ? 'D' : (hold ? '.' : strokeAt (step, phase));
        if (stroke != '.')
            strikeTriggered (gridBeat (step), phase, stroke, emit);
    }

    // The pattern with its variations: '.', 'g' for a ghost stroke, or as in molePatterns.
    char strokeAt (std::int64_t step, std::int64_t phase) const
    {
        const auto& pattern = molePatterns[rhythm()];
        const char stroke = pattern.strokes[(phase % stepsPerBar) % 16];
        if (phase == 0 || pattern.arpeggioStep > 0)
            return stroke;
        const float chance = fraction (randomAt (step, 1));
        if (stroke != '.')
            return chance < 0.3f * s.variation ? '.' : stroke;
        return step % 2 == 0 && chance < 0.2f * s.variation ? 'g' : '.';
    }

    std::int64_t nextStroke (std::int64_t start, std::int64_t phase, std::int64_t end) const
    {
        for (++phase; phase < end && strokeAt (start + phase, phase) == '.'; ++phase) {}
        return phase;
    }

    // --- Chords ---

    void chooseChord (std::int64_t index)
    {
        const auto place = (std::size_t) (index - floorDiv (index, plan.count) * plan.count);
        position = (int) place;
        chord = plan.chords[place];
        auto voicing = plan.voicings[place];

        // Sometimes swap a chord for one a third away, which shares most of its notes.
        const auto random = randomAt (index, 2);
        if (place > 0 && ! plan.borrowed[place] && fraction (random) < 0.5f * s.variation)
        {
            const int third = (random >> 32) % 2 == 0 ? 5 : 2;
            const auto other = mole::makeChord (plan.tonic, plan.scale, plan.scale, (chord.degree + third) % 7, plan.type);
            const auto& before = plan.chords[place - 1];
            const auto& after = plan.chords[(place + 1) % (std::size_t) plan.count];
            if (other.fifth == 7 && other.pitch != before.pitch && other.pitch != after.pitch)
            {
                chord = other;
                voicing = mole::nearestVoicing (chord, s.recipe.voicing, centre(), &plan.voicings[place]);
            }
        }
        notes = mole::withBass (voicing, chord, s.recipe.voicing);
    }

    int arpeggioNote (std::int64_t step, std::int64_t phase, std::int64_t index) const
    {
        const auto count = (std::int64_t) notes.count;
        const auto n = phase / molePatterns[rhythm()].arpeggioStep;
        const auto random = randomAt (step, 3);
        if (phase > 0 && fraction (random) < 0.5f * s.variation)
            return (int) ((random >> 32) % (std::uint64_t) count);
        if (rhythm() == mole::arpUpDown && count > 1)
        {
            const auto k = n % (2 * count - 2);
            return (int) std::min (k, 2 * count - 2 - k);
        }
        if (rhythm() == mole::broken && n > 0) // the same order every time the chord comes round
        {
            const auto place = index - floorDiv (index, plan.count) * plan.count;
            return (int) ((randomAt (place * 64 + n % 8, 4) >> 32) % (std::uint64_t) count);
        }
        return (int) (n % count);
    }

    // --- Notes ---

    template <typename Emit>
    void strike (double beat, double until, char stroke, std::int64_t step, std::int64_t phase, std::int64_t index, Emit& emit)
    {
        silence (offsetOf (beat), emit);

        const auto& pattern = molePatterns[rhythm()];
        const bool arpeggio = pattern.arpeggioStep > 0;
        const double room = std::min ((until - beat) * std::clamp ((double) s.gate, 0.05, 1.0), pattern.longestStroke);
        const double late = std::min (0.15 * room, 20.0 * beatsPerMs * s.humanize * fraction (randomAt (step, 5)));
        const double spread = std::min (0.35 * room, (double) std::max (0.0f, s.strumMs) * beatsPerMs);
        const bool upwards = stroke == 'U' || stroke == 'u' || stroke == 'g';
        const float strength = stroke == 'D' ? 0.88f : stroke == 'U' ? 0.82f : stroke == 'd' ? 0.74f : stroke == 'u' ? 0.66f : 0.45f;
        const float touch = s.keys == MoleKeys::trigger ? 0.4f + 0.7f * keyVelocity : 1.0f;

        const int only = arpeggio ? arpeggioNote (step, phase, index) : -1;
        const int count = arpeggio ? 1 : notes.count;
        for (int i = 0; i < count; ++i)
        {
            auto& v = voices[(std::size_t) numVoices++];
            v = {};
            v.note = notes[arpeggio ? only : (upwards ? count - 1 - i : i)];
            const float drift = 0.24f * s.humanize * (fraction (randomAt (step * 8 + i, 6)) - 0.5f);
            v.velocity = std::clamp (strength * touch + drift, 0.05f, 1.0f);
            v.on = beat + late + (count > 1 ? spread * i / (count - 1) : 0.0);
            v.off = beat + room;
        }
    }

    template <typename Emit>
    void playVoices (double limit, Emit& emit)
    {
        for (int i = 0; i < numVoices; ++i)
        {
            auto& v = voices[(std::size_t) i];
            if (! v.started && v.on < limit)
            {
                v.started = true;
                v.sounding = passedOn[(std::size_t) v.note] == 0; // leave notes the player holds alone
                if (v.sounding)
                    emit (offsetOf (v.on), true, v.note, v.velocity);
            }
            if (v.sounding && v.off < limit)
            {
                v.sounding = false;
                emit (offsetOf (v.off), false, v.note, 0.0f);
            }
        }
    }

    template <typename Emit>
    void stopNote (int note, int offset, Emit& emit)
    {
        for (int i = 0; i < numVoices; ++i)
            if (auto& v = voices[(std::size_t) i]; v.sounding && v.note == note)
            {
                v.sounding = false;
                emit (offset, false, note, 0.0f);
            }
    }

    // Ends every note and forgets those still to come.
    template <typename Emit>
    void silence (int offset, Emit& emit)
    {
        for (int i = 0; i < numVoices; ++i)
            if (voices[(std::size_t) i].sounding)
                emit (offset, false, voices[(std::size_t) i].note, 0.0f);
        numVoices = 0;
    }

    MoleSettings s;
    mole::Plan plan;
    mole::Recipe planned;
    int version = 0; // counts changes of the plan

    // The current block.
    double blockStart = 0.0, beatsPerMs = 0.002, beatsPerSample = 1.0, gridDelay = 0.0;
    int blockSize = 0, stepsPerBar = 16, stepsPerChord = 16;

    bool running = false, catchUp = false;
    double expectedBeat = 0.0;
    std::int64_t nextStep = 0;
    Struck struck;

    std::array<Voice, 6> voices;
    int numVoices = 0;
    mole::Chord chord;
    mole::Notes notes; // the chord being played
    int position = -1;

    std::array<int, 129> heldKeys {};
    int numHeld = 0, transposedRoot = -1;
    std::array<std::uint16_t, 128> passedOn {}; // channels on which the player holds each note
    std::int64_t triggerStep = 0;
    bool triggerWaiting = false;
    int triggeredVersion = 0;
    float keyVelocity = 0.8f;
    mole::Notes lastTriggered;
};
} // namespace taqueria
