#include "MoleEngine.h"
#include "plugin/Editor.h"

#include <bit>

namespace taqueria
{
namespace
{
const juce::StringArray notes { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
// The lists below follow the order of the enums and tables in MoleHarmony.h.
const juce::StringArray scaleNames { "From Style", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Harmonic Minor" };
const juce::StringArray progressionNames { "1", "2", "3", "4", "5", "6", "Seed" };
const juce::StringArray chordNames { "From Style", "Power Chords", "Triads", "Sus 2", "Sus 4", "Add 9", "Sevenths", "Ninths" };
const juce::StringArray voicingNames { "Smooth", "Smooth + Bass", "Open", "Root Position" };
const juce::StringArray rhythmNames { "From Style", "Sustained", "Quarters", "Eighths", "Campfire Strum", "Stabs", "Offbeats", "Syncopated",
                                      "Gallop", "Breakdown", "Clave", "Arpeggio Up", "Arpeggio Up-Down", "Arpeggio 1/16", "Broken Chords" };
const juce::StringArray keysNames { "Pass Through", "Transpose", "Trigger Chords" };
const juce::StringArray barNames { "1/2", "1", "2", "4" };
constexpr double barLengths[] { 0.5, 1.0, 2.0, 4.0 };

juce::StringArray styleNames()
{
    juce::StringArray names;
    for (const auto& style : mole::styles)
        names.add (style.name);
    return names;
}

ProcessorBase::Layout makeLayout()
{
    return { param::choice ("root", "Root", notes, 0),
             param::choice ("scale", "Scale", scaleNames, 0),
             param::choice ("style", "Style", styleNames(), 2),
             param::choice ("progression", "Progression", progressionNames, 0),
             param::choice ("bars", "Bars per Chord", barNames, 1),
             param::choice ("chords", "Chords", chordNames, 0),
             param::choice ("voicing", "Voicing", voicingNames, 0),
             param::integer ("octave", "Octave", -1, 2, 0),
             param::choice ("rhythm", "Rhythm", rhythmNames, 0),
             std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "strum", 1 }, "Strum", 0, 120, 12,
                 juce::AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return juce::String (v) + " ms"; })),
             param::percent ("gate", "Gate", 0.9f),
             param::percent ("humanize", "Humanize", 0.2f),
             param::integer ("seed", "Seed", 1, 999, 1),
             param::percent ("variation", "Variation", 0.1f),
             param::choice ("keys", "Keys", keysNames, 0) };
}

std::vector<Preset> makePresets()
{
    return { { "Black Mole Breakdown", { { "style", 0.0f }, { "progression", 4.0f }, { "root", 2.0f }, { "rhythm", 9.0f }, { "strum", 4.0f }, { "gate", 0.7f }, { "variation", 0.15f } } },
             { "Three Chords, Extra Salsa", { { "style", 1.0f }, { "progression", 1.0f }, { "root", 9.0f }, { "strum", 6.0f }, { "humanize", 0.35f }, { "variation", 0.0f } } },
             { "Garage in Puebla", { { "style", 2.0f }, { "progression", 1.0f }, { "root", 7.0f }, { "strum", 22.0f }, { "humanize", 0.4f } } },
             { "Twelve-Bar Cazuela", { { "style", 3.0f }, { "progression", 1.0f }, { "root", 4.0f }, { "chords", 6.0f }, { "rhythm", 2.0f }, { "voicing", 1.0f }, { "gate", 0.6f } } },
             { "Pit Sauce", { { "style", 4.0f }, { "progression", 0.0f }, { "root", 4.0f }, { "bars", 0.0f }, { "rhythm", 8.0f }, { "strum", 3.0f }, { "gate", 0.65f } } },
             { "Slow Simmer", { { "style", 5.0f }, { "progression", 0.0f }, { "root", 2.0f }, { "bars", 2.0f }, { "octave", 1.0f }, { "gate", 1.0f }, { "humanize", 0.4f }, { "variation", 0.2f } } },
             { "Grandma's Bolero", { { "style", 6.0f }, { "progression", 3.0f }, { "root", 5.0f }, { "chords", 7.0f }, { "voicing", 1.0f }, { "strum", 30.0f }, { "variation", 0.05f } } },
             { "Candles on the Table", { { "style", 7.0f }, { "progression", 2.0f }, { "chords", 5.0f }, { "voicing", 1.0f }, { "rhythm", 1.0f }, { "strum", 60.0f }, { "gate", 0.95f }, { "variation", 0.0f } } },
             { "Secret Recipe", { { "style", 2.0f }, { "progression", 6.0f }, { "seed", 28.0f }, { "root", 9.0f }, { "chords", 5.0f }, { "voicing", 2.0f }, { "rhythm", 14.0f }, { "variation", 0.35f } } } };
}
} // namespace

class MoleProcessor : public ProcessorBase
{
public:
    MoleProcessor() : ProcessorBase (BusesProperties(), makeLayout(), makePresets()) {}

    void prepareToPlay (double, int) override
    {
        incoming.ensureSize (16384);
        engine.reset();
        freeRunningBeat = 0.0;
    }

    void releaseResources() override
    {
        shownPosition = shownTonic = -1;
        shownActive = false;
        shownLow = shownHigh = 0;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const int numSamples = buffer.getNumSamples();
        const double sampleRate = getSampleRate();
        if (sampleRate <= 0.0)
            return;

        // The app on its own has no transport, so it plays continuously at 120 BPM.
        bool playing = wrapperType == wrapperType_Standalone;
        double bpm = 120.0, beat = freeRunningBeat, beatsPerBar = 4.0;
        if (! playing)
            if (auto* playHead = getPlayHead())
                if (const auto position = playHead->getPosition())
                {
                    bpm = position->getBpm().orFallback (120.0);
                    if (const auto meter = position->getTimeSignature(); meter && meter->denominator > 0)
                        beatsPerBar = 4.0 * meter->numerator / meter->denominator;
                    if (const auto ppq = position->getPpqPosition(); ppq && position->getIsPlaying())
                    {
                        beat = *ppq;
                        playing = true;
                    }
                }

        const auto s = settings (beatsPerBar);
        // Triggered chords also answer while the song is stopped.
        playing = playing || s.keys == MoleKeys::trigger;

        incoming.clear();
        incoming.addEvents (midi, 0, -1, 0);
        midi.clear();
        const auto emit = [&midi] (int offset, bool on, int note, float velocity)
        {
            midi.addEvent (on ? juce::MidiMessage::noteOn (1, note, velocity) : juce::MidiMessage::noteOff (1, note), offset);
        };

        engine.begin (s, playing, beat, bpm, sampleRate, numSamples, emit);
        for (const auto event : incoming)
        {
            const auto message = event.getMessage();
            const int offset = event.samplePosition;
            bool pass = true;
            if (message.isNoteOnOrOff())
                pass = engine.key (offset, message.isNoteOn(), message.getChannel() - 1, message.getNoteNumber(), message.getFloatVelocity(), emit);
            else if (message.isAllNotesOff() || message.isAllSoundOff())
                engine.allNotesOff (offset, emit);
            else if (message.isAftertouch()) // belongs to a note, so it goes where the note went
                pass = s.keys == MoleKeys::passThrough;
            if (pass)
                midi.addEvent (message, offset);
        }
        engine.end (emit);

        freeRunningBeat = beat + numSamples * bpm / (60.0 * sampleRate);
        publish();
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Chord progressions with many ingredients";
        spec.theme = { juce::Colour (0xff1d1210), juce::Colour (0xff33201b), juce::Colour (0xff6fa6e8), juce::Colour (0xfff7e6c4) };
        spec.sections = { { "KEY", { { "root", "Root" }, { "scale", "Scale", 2 } } },
                          { "PROGRESSION", { { "style", "Style", 2 }, { "progression", "Number" }, { "bars", "Bars Each" } }, true },
                          { "CHORDS", { { "chords", "Type", 2 }, { "voicing", "Voicing", 2 }, { "octave", "Octave" } } },
                          { "PLAYED KEYS", { { "keys", "Keys", 2 } }, true },
                          { "RHYTHM", { { "rhythm", "Pattern", 2 }, { "strum", "Strum" }, { "gate", "Gate" }, { "humanize", "Humanize" } } },
                          { "CHANCE", { { "seed", "Seed" }, { "variation", "Variation" } }, true } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double seconds) { drawTable (g, area, (float) seconds); };
        return new Editor (*this, std::move (spec));
    }

private:
    MoleSettings settings (double beatsPerBar) const
    {
        MoleSettings s;
        s.recipe.root = (int) root.load();
        s.recipe.scale = (int) scale.load() - 1;
        s.recipe.style = (int) style.load();
        s.recipe.progression = (int) progression.load();
        s.recipe.chords = (int) chords.load() - 1;
        s.recipe.voicing = (int) voicing.load();
        s.recipe.octave = (int) octave.load();
        s.recipe.seed = (int) seed.load();
        s.rhythm = (int) rhythm.load() - 1;
        s.barsPerChord = barLengths[juce::jlimit (0, 3, (int) bars.load())];
        s.beatsPerBar = beatsPerBar;
        s.strumMs = strum.load();
        s.gate = gate.load();
        s.humanize = humanize.load();
        s.variation = variation.load();
        s.keys = (MoleKeys) juce::jlimit (0, 2, (int) keys.load());
        return s;
    }

    // What the picture needs, copied for the editor's thread.
    void publish()
    {
        shownChord = std::bit_cast<std::uint64_t> (engine.currentChord());
        shownPosition = engine.currentPosition();
        shownTonic = engine.currentPlan().tonic;
        shownActive = engine.hasChord();
        std::uint64_t low = 0, high = 0;
        for (int i = 0; i < 64; ++i)
        {
            low |= (std::uint64_t) engine.isSounding (i) << i;
            high |= (std::uint64_t) engine.isSounding (64 + i) << i;
        }
        shownLow = low;
        shownHigh = high;
    }
    bool isShownSounding (int note) const { return (((note < 64 ? shownLow : shownHigh).load() >> (note % 64)) & 1) != 0; }

    static juce::Font font (float height) { return juce::Font (juce::FontOptions ("Avenir Next", height, juce::Font::bold)); }

    void drawTable (juce::Graphics& g, juce::Rectangle<float> area, float seconds) const
    {
        auto recipe = settings (4.0).recipe;
        if (const int tonic = shownTonic.load(); tonic >= 0)
            recipe.root = tonic; // a played key may have transposed it
        const auto plan = mole::makePlan (recipe);
        const bool active = shownActive.load();
        const auto chord = active ? std::bit_cast<mole::Chord> (shownChord.load()) : plan.chords[0];

        drawKeyboard (g, area.removeFromBottom (34.0f));
        area.removeFromBottom (12.0f);
        drawPlate (g, area.removeFromTop (area.getWidth()), plan, chord, active, seconds);
        area.removeFromTop (10.0f);
        drawProgression (g, area, plan, active ? shownPosition.load() : -1);
    }

    // A Talavera plate of mole seen from above. The twelve notes sit around it in
    // the circle of fifths, and the chord joins its own.
    static void drawPlate (juce::Graphics& g, juce::Rectangle<float> area, const mole::Plan& plan, const mole::Chord& chord, bool active, float seconds)
    {
        constexpr float turn = juce::MathConstants<float>::twoPi;
        const juce::Colour cream (0xfff7e6c4), blue (0xff2f62b5), sky (0xff6fa6e8);
        const auto centre = area.getCentre();
        const float outer = area.getWidth() * 0.5f - 1.0f;
        const auto disc = [&] (float radius) { return juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre); };

        g.setColour (cream);
        g.fillEllipse (disc (outer));
        g.setColour (blue);
        g.drawEllipse (disc (outer - 2.5f), 2.5f);
        for (int i = 0; i < 24; ++i)
        {
            const float angle = turn * (float) i / 24.0f;
            const auto place = centre.getPointOnCircumference (outer - 11.0f, angle);
            juce::Path petal;
            if (i % 2 == 0)
                petal.addEllipse (-3.0f, -5.5f, 6.0f, 11.0f);
            else
                petal.addEllipse (-2.0f, -2.0f, 4.0f, 4.0f);
            g.setColour (i % 2 == 0 ? blue : juce::Colour (0xffd98a2b));
            g.fillPath (petal, juce::AffineTransform::rotation (angle).translated (place));
        }

        const float sauce = outer - 20.0f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6b3420), centre.translated (-sauce * 0.4f, -sauce * 0.5f),
                                                 juce::Colour (0xff35160e), centre.translated (sauce * 0.6f, sauce * 0.8f), true));
        g.fillEllipse (disc (sauce));
        g.setColour (blue);
        g.drawEllipse (disc (sauce), 1.5f);

        // Slow swirls left by the spoon, and sesame seeds.
        const float stir = seconds * (active ? 0.35f : 0.06f);
        for (int arm = 0; arm < 3; ++arm)
        {
            juce::Path swirl;
            for (int i = 0; i <= 40; ++i)
            {
                const float t = (float) i / 40.0f;
                const auto p = centre.getPointOnCircumference (sauce * (0.2f + 0.72f * t), stir + turn * ((float) arm / 3.0f + 0.55f * t));
                if (i == 0) swirl.startNewSubPath (p); else swirl.lineTo (p);
            }
            g.setColour (juce::Colour (0xffb0623a).withAlpha (0.28f));
            g.strokePath (swirl, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        for (int i = 0; i < 26; ++i)
        {
            const auto p = centre.getPointOnCircumference (sauce * (0.25f + 0.6f * std::fmod ((float) i * 0.618f, 1.0f)), stir * 0.6f + (float) i * 2.4f);
            juce::Path seed;
            seed.addEllipse (-1.3f, -2.4f, 2.6f, 4.8f);
            g.setColour (cream.withAlpha (0.35f));
            g.fillPath (seed, juce::AffineTransform::rotation ((float) i * 1.7f).translated (p));
        }

        const float ring = sauce - 13.0f;
        const auto placeOf = [&] (int pitch) { return centre.getPointOnCircumference (ring, turn * (float) (mole::wrap ((pitch - plan.tonic) * 7, 12)) / 12.0f); };
        std::array<bool, 12> inChord {};
        for (const int interval : { 0, (int) chord.third, (int) chord.fifth, (int) chord.seventh, (int) chord.ninth })
            inChord[(size_t) mole::wrap (chord.pitch + interval, 12)] = true;

        juce::Path shape;
        shape.startNewSubPath (placeOf (chord.pitch));
        for (int i = 1; i < 12; ++i)
            if (const int pitch = (chord.pitch + i * 7) % 12; inChord[(size_t) pitch])
                shape.lineTo (placeOf (pitch));
        shape.closeSubPath();
        g.setColour (sky.withAlpha (active ? 0.3f : 0.14f));
        g.fillPath (shape);
        g.setColour (sky.withAlpha (active ? 0.9f : 0.5f));
        g.strokePath (shape, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
        for (int pitch = 0; pitch < 12; ++pitch)
        {
            const bool on = inChord[(size_t) pitch], isRoot = pitch == chord.pitch;
            const float size = on ? (isRoot ? 15.0f : 11.0f) : 5.0f;
            g.setColour (on ? (isRoot ? juce::Colour (0xffffb545) : cream) : cream.withAlpha (0.4f));
            g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (placeOf (pitch)));
        }

        const auto label = disc (sauce * 0.62f).withSizeKeepingCentre (sauce * 1.5f, 38.0f).translated (0.0f, -6.0f);
        const juce::String name (mole::chordName (chord));
        g.setFont (font (name.length() > 6 ? 25.0f : 34.0f));
        g.setColour (juce::Colour (0xff1d1210).withAlpha (0.8f));
        g.drawText (name, label.translated (1.5f, 1.5f), juce::Justification::centred);
        g.setColour (cream.withAlpha (active ? 1.0f : 0.75f));
        g.drawText (name, label, juce::Justification::centred);
        g.setFont (font (15.0f));
        g.setColour (juce::Colour (0xffffb545));
        g.drawText (juce::String (mole::romanNumeral (chord, plan.tonic)), label.withHeight (18.0f).translated (0.0f, 36.0f), juce::Justification::centred);
    }

    static void drawProgression (juce::Graphics& g, juce::Rectangle<float> area, const mole::Plan& plan, int position)
    {
        const int rows = (plan.count + 3) / 4;
        const float height = juce::jmin (42.0f, area.getHeight() / (float) rows), width = area.getWidth() / 4.0f;
        area = area.withSizeKeepingCentre (area.getWidth(), height * (float) rows);
        for (int i = 0; i < plan.count; ++i)
        {
            auto box = juce::Rectangle<float> (area.getX() + width * (float) (i % 4), area.getY() + height * (float) (i / 4), width, height).reduced (2.0f);
            const bool now = i == position;
            const auto& chord = plan.chords[(size_t) i];
            g.setColour (now ? juce::Colour (0xff6fa6e8) : juce::Colour (0xff1d1210));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (now ? juce::Colour (0xff1d1210) : juce::Colour (0xfff7e6c4));
            box.reduce (2.0f, 2.0f);
            const auto degree = box.removeFromBottom (box.getHeight() * 0.42f);
            g.setFont (font (13.0f));
            g.drawFittedText (juce::String (mole::chordName (chord)), box.toNearestInt(), juce::Justification::centred, 1, 0.6f);
            g.setFont (font (10.0f));
            g.setColour (now ? juce::Colour (0xff1d1210) : juce::Colour (0xffd98a2b));
            g.drawText (juce::String (mole::romanNumeral (chord, plan.tonic)), degree, juce::Justification::centred);
        }
    }

    // Seven octaves from C1, with the sounding notes lit.
    void drawKeyboard (juce::Graphics& g, juce::Rectangle<float> area) const
    {
        const float width = area.getWidth() / 49.0f;
        const auto keyArea = [&] (int note)
        {
            constexpr int whiteBefore[12] { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
            const float x = area.getX() + width * (float) (7 * ((note - 24) / 12) + whiteBefore[note % 12]);
            const bool black = juce::MidiMessage::isMidiNoteBlack (note);
            return black ? juce::Rectangle<float> (x - width * 0.35f, area.getY(), width * 0.7f, area.getHeight() * 0.6f)
                         : juce::Rectangle<float> (x, area.getY(), width - 0.6f, area.getHeight());
        };
        for (const bool black : { false, true })
            for (int note = 24; note < 108; ++note)
                if (juce::MidiMessage::isMidiNoteBlack (note) == black)
                {
                    g.setColour (isShownSounding (note) ? juce::Colour (0xffffb545) : (black ? juce::Colour (0xff1d1210) : juce::Colour (0xffcdbb9b)));
                    g.fillRect (keyArea (note));
                }
    }

    std::atomic<float>&root = value ("root"), &scale = value ("scale"), &style = value ("style"), &progression = value ("progression"),
                      &bars = value ("bars"), &chords = value ("chords"), &voicing = value ("voicing"), &octave = value ("octave"),
                      &rhythm = value ("rhythm"), &strum = value ("strum"), &gate = value ("gate"), &humanize = value ("humanize"),
                      &seed = value ("seed"), &variation = value ("variation"), &keys = value ("keys");
    MoleEngine engine;
    juce::MidiBuffer incoming;
    double freeRunningBeat = 0.0;

    std::atomic<std::uint64_t> shownChord { 0 }, shownLow { 0 }, shownHigh { 0 };
    std::atomic<int> shownPosition { -1 }, shownTonic { -1 };
    std::atomic<bool> shownActive { false };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::MoleProcessor(); }
