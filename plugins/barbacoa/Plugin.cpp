#include "BarbacoaEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
const juce::StringArray notes { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
// Same order as bassScales.
const juce::StringArray scaleNames { "Major", "Minor", "Dorian", "Phrygian", "Harmonic Minor", "Minor Pentatonic", "Major Pentatonic",
                                     "Mixolydian", "Blues", "Phrygian Dominant" };
const juce::StringArray tunings { "Std E", "Drop D", "Drop C", "Low B", "Drop A" };
constexpr int lowestNotes[] { 28, 26, 24, 23, 21 };
const juce::StringArray fills { "Off", "2 Bars", "4 Bars", "8 Bars" };
constexpr int fillBars[] { 0, 2, 4, 8 };

template <typename Items>
juce::StringArray namesOf (const Items& items)
{
    juce::StringArray result;
    for (const auto& item : items)
        result.add (item.name);
    return result;
}

ProcessorBase::Layout makeLayout()
{
    return { param::choice ("tone", "Tone", namesOf (bassGenres), 0),
             param::choice ("attack", "Attack", { "Auto", "Pick", "Finger", "Slap" }, 0),
             param::choice ("tuning", "Tuning", tunings, 2),
             param::percent ("mute", "Palm Mute", 0.0f),
             param::percent ("sustain", "Sustain", 0.5f),
             param::seconds ("glide", "Glide", 0.001f, 0.5f, 0.04f),
             param::percent ("drive", "Drive", 0.5f),
             param::percent ("bright", "Brightness", 0.5f),
             param::percent ("low", "Clean Low", 0.5f),
             param::percent ("compression", "Compression", 0.5f),
             param::percent ("chorus", "Chorus", 0.0f),
             param::decibels ("output", "Output", -36.0f, 0.0f, -6.0f),
             param::percent ("swing", "Swing", 0.0f),
             param::percent ("humanize", "Humanize", 0.2f),
             param::toggle ("play", "Play Line", true),
             param::choice ("genre", "Line Genre", namesOf (bassGenres), 0),
             param::integer ("line", "Line", 1, 5, 1),
             param::percent ("complexity", "Complexity", 0.5f),
             param::percent ("variation", "Variation", 0.2f),
             param::choice ("fill", "Fill Every", fills, 2),
             param::integer ("seed", "Seed", 1, 999, 1),
             param::choice ("root", "Root", notes, 0),
             param::choice ("scale", "Scale", scaleNames, 1),
             param::choice ("progression", "Progression", namesOf (bassProgressions), 0),
             param::choice ("chordBars", "Chord Length", { "1 Bar", "2 Bars" }, 0),
             param::choice ("keys", "MIDI Keys", { "Play the Bass", "Set the Root", "Hold to Play" }, 0) };
}

std::vector<Preset> makePresets()
{
    // Indices: genres 0 Metalcore .. 6 Synth Bass, tunings 0 E .. 4 Drop A, roots 0 C .. 11 B.
    return { { "Pit Breakdown", { { "line", 3.0f }, { "tuning", 4.0f }, { "root", 9.0f }, { "scale", 3.0f }, { "drive", 0.6f }, { "progression", 8.0f }, { "variation", 0.1f } } },
             { "Galloping Goat", { { "line", 2.0f }, { "progression", 6.0f }, { "scale", 4.0f } } },
             { "Three Chords, One Taco", { { "tone", 1.0f }, { "genre", 1.0f }, { "tuning", 0.0f }, { "root", 4.0f }, { "scale", 0.0f }, { "progression", 2.0f } } },
             { "Skate to the Stand", { { "tone", 1.0f }, { "genre", 1.0f }, { "line", 3.0f }, { "tuning", 1.0f }, { "root", 2.0f }, { "scale", 0.0f }, { "progression", 4.0f }, { "complexity", 0.7f }, { "drive", 0.6f } } },
             { "Consomme Groove", { { "tone", 2.0f }, { "genre", 2.0f }, { "line", 2.0f }, { "tuning", 0.0f }, { "root", 4.0f }, { "progression", 1.0f }, { "chordBars", 1.0f }, { "variation", 0.35f } } },
             { "Loud Quiet Lamb", { { "tone", 2.0f }, { "genre", 2.0f }, { "line", 4.0f }, { "tuning", 1.0f }, { "root", 2.0f }, { "progression", 7.0f }, { "drive", 0.65f }, { "chorus", 0.25f } } },
             { "Slow-Cooked Shuffle", { { "tone", 3.0f }, { "genre", 3.0f }, { "tuning", 0.0f }, { "root", 9.0f }, { "scale", 7.0f }, { "progression", 10.0f }, { "swing", 0.9f }, { "humanize", 0.4f }, { "fill", 0.0f } } },
             { "Extra Salsa Two-Step", { { "tone", 4.0f }, { "genre", 4.0f }, { "progression", 8.0f }, { "scale", 3.0f }, { "drive", 0.6f }, { "complexity", 0.7f } } },
             { "Embers at Dawn", { { "tone", 5.0f }, { "genre", 5.0f }, { "line", 4.0f }, { "tuning", 1.0f }, { "root", 2.0f }, { "scale", 0.0f }, { "progression", 3.0f }, { "sustain", 0.8f }, { "chorus", 0.5f }, { "glide", 0.12f }, { "fill", 0.0f } } },
             { "Neon Maguey", { { "tone", 6.0f }, { "genre", 6.0f }, { "line", 4.0f }, { "tuning", 0.0f }, { "root", 9.0f }, { "progression", 5.0f }, { "variation", 0.3f }, { "chorus", 0.2f } } },
             { "Your Hands: Slap", { { "play", 0.0f }, { "tone", 5.0f }, { "attack", 3.0f }, { "tuning", 0.0f }, { "compression", 0.7f }, { "sustain", 0.4f }, { "bright", 0.6f } } } };
}
} // namespace

class BarbacoaProcessor : public ProcessorBase
{
public:
    BarbacoaProcessor()
        : ProcessorBase (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo()), makeLayout(), makePresets())
    {
    }

    double getTailLengthSeconds() const override { return 1.0; }

    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        return layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void prepareToPlay (double sampleRate, int) override { engine.prepare (sampleRate); }
    void reset() override { engine.reset(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() < 2 || getSampleRate() <= 0.0)
            return;

        const int numSamples = buffer.getNumSamples();
        const auto s = settings();
        const auto song = songPosition (s, numSamples);
        engine.set (s);
        engine.setTransport (song);

        int position = 0;
        const auto renderUntil = [&] (int end)
        {
            if (end > position)
                engine.render (buffer.getWritePointer (0, position), buffer.getWritePointer (1, position), end - position);
            position = juce::jmax (position, end);
        };
        for (const auto metadata : midi)
        {
            renderUntil (juce::jlimit (0, numSamples, metadata.samplePosition));
            handle (metadata.getMessage());
        }
        renderUntil (numSamples);

        shownLevel = juce::jmax (0.9f * shownLevel.load(), buffer.getMagnitude (0, 0, numSamples));
        shownPitch = engine.currentPitch();
        shownRoot = engine.lineSettings().root;
        const int perBar = BassLinePlayer::stepsPerBar (song);
        shownStepsPerBar = perBar;
        shownStep = song.playing && s.playLine ? (int) std::floor ((song.beat - song.barOrigin) / BassLinePlayer::stepBeats) : -1;
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Bass lines, slow-cooked over the pit";
        spec.theme = { juce::Colour (0xff14142b), juce::Colour (0xff20213f), juce::Colour (0xff58c7b4), juce::Colour (0xffff7d9c) };
        spec.sections = { { "BASS", { { "tone", "Tone", 2 }, { "attack", "Attack" }, { "tuning", "Tuning" }, { "mute", "Palm Mute" }, { "sustain", "Sustain" }, { "glide", "Glide" } } },
                          { "AMP", { { "drive", "Drive" }, { "bright", "Brightness" }, { "low", "Clean Low" }, { "compression", "Compress" }, { "chorus", "Chorus" }, { "output", "Output" } } },
                          { "FEEL", { { "swing", "Swing" }, { "humanize", "Humanize" } }, true },
                          { "LINE", { { "play", "Play Line" }, { "genre", "Genre", 2 }, { "line", "Line" }, { "complexity", "Complexity" }, { "variation", "Variation" }, { "fill", "Fill Every" }, { "seed", "Seed" } } },
                          { "HARMONY", { { "root", "Root" }, { "scale", "Scale", 2 }, { "progression", "Progression", 2 }, { "chordBars", "Chord" }, { "keys", "MIDI Keys", 2 } } } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double seconds) { drawPit (g, area, seconds); };
        return new Editor (*this, std::move (spec));
    }

private:
    BarbacoaSettings settings() const
    {
        BarbacoaSettings s;
        s.tone = (int) tone.load();
        s.attack = (BassAttack) (int) attack.load();
        s.mute = mute.load();
        s.sustain = sustain.load();
        s.glideSeconds = glide.load();
        s.amp = { drive.load(), bright.load(), low.load(), compression.load(), chorus.load(), output.load() };
        s.playLine = play.load() > 0.5f;
        s.keys = (BassKeys) (int) keys.load();
        s.line = { (int) genre.load(), (int) line.load() - 1, complexity.load(), variation.load(),
                   fillBars[juce::jlimit (0, 3, (int) fill.load())], (int) seed.load(), swing.load(), humanize.load(),
                   (int) root.load(), (int) scale.load(), (int) progression.load(), (int) chordBars.load() + 1,
                   lowestNotes[juce::jlimit (0, 4, (int) tuning.load())] };
        return s;
    }

    SongPosition songPosition (const BarbacoaSettings& s, int numSamples)
    {
        SongPosition song;
        if (wrapperType == wrapperType_Standalone)
        {
            // The app has no transport: Play Line starts and stops it, at the genre's tempo.
            song.bpm = BassLinePlayer::genreOf (s.line).bpm;
            song.playing = s.playLine;
            song.beat = freeRunningBeat;
            freeRunningBeat = s.playLine ? freeRunningBeat + numSamples * song.bpm / (60.0 * getSampleRate()) : 0.0;
            return song;
        }
        if (auto* playHead = getPlayHead())
            if (const auto position = playHead->getPosition())
                if (const auto ppq = position->getPpqPosition())
                {
                    song.beat = *ppq;
                    song.bpm = position->getBpm().orFallback (120.0);
                    song.playing = position->getIsPlaying();
                    if (const auto signature = position->getTimeSignature())
                        if (signature->numerator > 0 && signature->denominator > 0)
                            song.barBeats = 4.0 * signature->numerator / signature->denominator;
                    // After a change of time signature, bars no longer line up with zero.
                    if (const auto bar = position->getPpqPositionOfLastBarStart())
                        if (std::abs (*ppq - *bar) <= song.barBeats + 0.01)
                        {
                            const double origin = *bar - song.barBeats * std::floor (*bar / song.barBeats + 1.0e-4);
                            song.barOrigin = origin < 1.0e-3 ? 0.0 : origin;
                        }
                }
        return song;
    }

    void handle (const juce::MidiMessage& m)
    {
        if (m.isNoteOn()) engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
        else if (m.isPitchWheel()) engine.setBend (2.0f * (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
        else if (m.isSustainPedalOn()) engine.setPedal (true);
        else if (m.isSustainPedalOff()) engine.setPedal (false);
        else if (m.isControllerOfType (1)) engine.setWheel ((float) m.getControllerValue() / 127.0f);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.releaseAll();
    }

    // The pit at night: maguey leaves around glowing embers, four strings above it, and
    // the current bar as a row of coals. The embers follow the level, the strings the note.
    void drawPit (juce::Graphics& g, juce::Rectangle<float> area, double seconds) const
    {
        const auto s = settings();
        const float glow = juce::jlimit (0.0f, 1.0f, 2.2f * shownLevel.load());
        const juce::Colour ember (0xffff4f6d), hot (0xffffd9a0), agave (0xff3f9c93), night (0xff14142b);

        const auto coals = area.removeFromBottom (26.0f);
        auto title = area.removeFromTop (40.0f);
        const auto pit = juce::Rectangle<float> (area.getWidth() * 0.86f, 104.0f).withCentre ({ area.getCentreX(), area.getBottom() - 74.0f });

        // Leaves fan out from behind the pit.
        for (int i = 0; i < 9; ++i)
        {
            const int order = i % 2 == 0 ? i / 2 : 8 - i / 2; // outer ones first
            const float lean = ((float) order - 4.0f) / 4.0f;
            const float sway = 0.02f * (float) std::sin (seconds * 0.8 + order);
            const float length = 235.0f - 75.0f * std::abs (lean);
            juce::Path leaf;
            leaf.startNewSubPath (-13.0f, 0.0f);
            leaf.quadraticTo (-19.0f, -0.45f * length, 0.0f, -length);
            leaf.quadraticTo (19.0f, -0.45f * length, 13.0f, 0.0f);
            leaf.closeSubPath();
            const auto place = juce::AffineTransform::rotation (0.95f * lean + sway).translated (pit.getCentreX() + 46.0f * lean, pit.getCentreY());
            const auto colour = agave.darker (0.25f + 0.5f * std::abs (lean)).interpolatedWith (ember, 0.12f * glow);
            g.setGradientFill ({ colour.darker (0.9f), pit.getCentre(), colour, pit.getCentre().translated (0.0f, -length), false });
            g.fillPath (leaf, place);
            g.setColour (night.withAlpha (0.55f));
            g.strokePath (leaf, juce::PathStrokeType (1.2f), place);
        }

        // The pit and its embers.
        g.setColour (juce::Colour (0xff4a4668));
        g.fillEllipse (pit.expanded (9.0f, 8.0f));
        g.setColour (juce::Colour (0xff0b0a18));
        g.fillEllipse (pit);
        g.setGradientFill ({ ember.withAlpha (0.30f + 0.5f * glow), pit.getCentre(), ember.withAlpha (0.0f), { pit.getRight(), pit.getCentreY() }, true });
        g.fillEllipse (pit);
        for (int i = 0; i < 34; ++i)
        {
            const float angle = 2.39996f * (float) i, reach = std::sqrt (((float) i + 0.5f) / 34.0f);
            const auto at = pit.getCentre() + juce::Point<float> (0.42f * pit.getWidth() * reach * std::cos (angle), 0.40f * pit.getHeight() * reach * std::sin (angle));
            const float flicker = 0.5f + 0.5f * (float) std::sin (seconds * (1.1 + 0.13 * i) + 2.0 * i);
            const float heat = juce::jlimit (0.0f, 1.0f, 0.25f + 0.25f * flicker + 0.8f * glow * (1.0f - 0.5f * reach));
            const float size = 9.0f + 4.0f * (float) ((i * 7) % 5) / 4.0f;
            g.setColour (juce::Colour (0xff5a1f3d).interpolatedWith (ember, juce::jmin (1.0f, 1.6f * heat)).interpolatedWith (hot, juce::jmax (0.0f, heat - 0.55f)));
            g.fillRoundedRectangle (juce::Rectangle<float> (size * 1.3f, size).withCentre (at), 3.5f);
        }

        // Four strings, thickest first. The one that plays swings.
        const int lowest = s.line.lowestNote;
        const int playing = glow > 0.004f ? juce::jlimit (0, 3, (int) ((shownPitch.load() - (float) lowest) / 5.5f)) : -1;
        const float top = title.getBottom() + 4.0f, bottom = pit.getBottom() - 6.0f;
        for (int i = 0; i < 4; ++i)
        {
            const float x = area.getCentreX() + 25.0f * ((float) i - 1.5f), thickness = 3.6f - 0.7f * (float) i;
            const bool plays = i == playing;
            const float travel = plays ? 3.0f + 9.0f * glow : 0.0f;
            int drawn = 0;
            const float moves = travel * (float) std::sin (seconds * 41.0);
            for (const float offset : { -travel, travel, moves })
            {
                juce::Path string;
                string.startNewSubPath (x, top);
                string.quadraticTo (x + 2.0f * offset, 0.5f * (top + bottom), x, bottom);
                g.setColour (juce::Colour (0xffe9dfd2).withAlpha (! plays ? 0.32f : (++drawn == 3 ? 1.0f : 0.25f)));
                g.strokePath (string, juce::PathStrokeType (thickness));
                if (! plays)
                    break;
            }
        }
        g.setColour (juce::Colour (0xff8f89b3));
        g.fillRoundedRectangle (juce::Rectangle<float> (112.0f, 5.0f).withCentre ({ area.getCentreX(), top }), 2.0f);
        g.fillRoundedRectangle (juce::Rectangle<float> (112.0f, 5.0f).withCentre ({ area.getCentreX(), bottom }), 2.0f);

        // What is playing: the line, and the chord's root.
        auto shown = s.line;
        shown.root = shownRoot.load();
        const int perBar = juce::jmax (1, shownStepsPerBar.load()), step = shownStep.load();
        const auto bar = BassLinePlayer::floorDivide (juce::jmax (0, step), perBar);
        g.setColour (juce::Colour (0xfff5ead8));
        g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 16.0f, juce::Font::bold)));
        g.drawText (s.playLine ? juce::String (BassLinePlayer::patternOf (shown).name) : juce::String ("Your hands"), title.removeFromTop (20.0f), juce::Justification::centred);
        g.setColour (juce::Colour (0xffff7d9c));
        g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 13.0f, juce::Font::plain)));
        g.drawText (s.playLine ? "over " + notes[BassLinePlayer::chordRoot (shown, bar) % 12] : juce::String ("MIDI plays the bass"), title.removeFromTop (17.0f), juce::Justification::centred);

        if (s.playLine)
            for (int i = 0; i < perBar; ++i)
            {
                const auto note = BassLinePlayer::noteAt (shown, bar * perBar + i, perBar);
                const bool now = step >= 0 && step % perBar == i;
                const float cell = coals.getWidth() / (float) perBar;
                const float size = juce::jmin (cell - 1.0f, note.note < 0 ? 4.0f : (note.muted || note.ghost ? 7.0f : 11.0f)) + (now ? 2.0f : 0.0f);
                g.setColour (now ? hot : (note.note < 0 ? agave.withAlpha (0.45f) : (note.muted ? ember.darker (0.6f) : ember)));
                g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ coals.getX() + cell * ((float) i + 0.5f), coals.getCentreY() }));
            }
    }

    std::atomic<float>&tone = value ("tone"), &attack = value ("attack"), &tuning = value ("tuning"), &mute = value ("mute"),
                      &sustain = value ("sustain"), &glide = value ("glide"), &drive = value ("drive"), &bright = value ("bright"),
                      &low = value ("low"), &compression = value ("compression"), &chorus = value ("chorus"), &output = value ("output"),
                      &swing = value ("swing"), &humanize = value ("humanize"), &play = value ("play"), &genre = value ("genre"),
                      &line = value ("line"), &complexity = value ("complexity"), &variation = value ("variation"), &fill = value ("fill"),
                      &seed = value ("seed"), &root = value ("root"), &scale = value ("scale"), &progression = value ("progression"),
                      &chordBars = value ("chordBars"), &keys = value ("keys");
    BarbacoaEngine engine;
    double freeRunningBeat = 0.0;
    std::atomic<float> shownLevel { 0.0f }, shownPitch { 40.0f };
    std::atomic<int> shownStep { -1 }, shownStepsPerBar { 16 }, shownRoot { 0 };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::BarbacoaProcessor(); }
