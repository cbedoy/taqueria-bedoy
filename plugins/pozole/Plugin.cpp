#include "PozoleEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
const juce::StringArray keys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const juce::StringArray scaleNames { "Chromatic", "Major", "Minor", "Harmonic Minor", "Phrygian", "Major Pentatonic", "Minor Pentatonic" };
const juce::StringArray divisions { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" };
constexpr double divisionBeats[] { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };

// A control whose lowest position reads "Off".
param::Ptr withOff (const char* id, const char* name, float min, float max, float defaultValue, float scale, const char* unit)
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (min, max), defaultValue,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([=] (float v, int)
            {
                const int shown = juce::roundToInt (v * scale);
                return shown <= juce::roundToInt (min * scale) ? juce::String ("Off") : juce::String (shown) + " " + unit;
            })
            .withValueFromStringFunction ([=] (const juce::String& s)
            { return s.trim().equalsIgnoreCase ("off") ? min : s.getFloatValue() / scale; }));
}

ProcessorBase::Layout makeLayout()
{
    return { param::hertz ("lowcut", "Low Cut", 20.0f, 300.0f, 90.0f),
             withOff ("gate", "Gate", -80.0f, -20.0f, -80.0f, 1.0f, "dB"),
             param::choice ("key", "Key", keys, 0),
             param::choice ("scale", "Scale", scaleNames, 0),
             withOff ("tune", "Tune", 0.0f, 1.0f, 0.0f, 100.0f, "%"),
             param::percent ("speed", "Tune Speed", 0.3f),
             param::percent ("deess", "De-Ess", 0.35f),
             param::percent ("compress", "Compress", 0.4f),
             param::percent ("grit", "Grit", 0.0f),
             param::decibels ("body", "Body", -9.0f, 9.0f, 0.0f),
             param::decibels ("presence", "Presence", -9.0f, 9.0f, 1.5f),
             param::decibels ("air", "Air", -9.0f, 9.0f, 1.5f),
             param::percent ("width", "Width", 0.0f),
             param::percent ("echo", "Echo", 0.0f),
             param::choice ("division", "Echo Time", divisions, 4),
             param::percent ("reverb", "Reverb", 0.12f),
             param::decibels ("output", "Output", -24.0f, 12.0f, 0.0f) };
}

std::vector<Preset> makePresets()
{
    return { { "Plain Broth", { { "tune", 0.6f }, { "speed", 0.15f }, { "compress", 0.3f }, { "presence", 1.0f }, { "air", 2.0f }, { "reverb", 0.15f } } },
             { "Metalcore Red Chile", { { "lowcut", 130.0f }, { "gate", -42.0f }, { "deess", 0.3f }, { "compress", 0.8f }, { "grit", 0.55f }, { "body", 2.0f }, { "presence", 4.0f }, { "air", 1.0f }, { "width", 0.3f }, { "reverb", 0.1f } } },
             { "Metalcore Big Chorus", { { "lowcut", 120.0f }, { "tune", 1.0f }, { "speed", 0.65f }, { "deess", 0.55f }, { "compress", 0.65f }, { "grit", 0.15f }, { "body", -1.5f }, { "presence", 2.5f }, { "air", 4.0f }, { "width", 0.65f }, { "echo", 0.22f }, { "division", 4.0f }, { "reverb", 0.3f } } },
             { "Punk Rock Gulp", { { "lowcut", 140.0f }, { "gate", -50.0f }, { "tune", 0.0f }, { "compress", 0.7f }, { "grit", 0.35f }, { "body", -2.0f }, { "presence", 4.5f }, { "width", 0.2f }, { "echo", 0.12f }, { "division", 0.0f }, { "reverb", 0.08f } } },
             { "Alternative Rock Hominy", { { "tune", 0.7f }, { "speed", 0.3f }, { "compress", 0.55f }, { "grit", 0.2f }, { "body", 1.5f }, { "presence", 2.0f }, { "width", 0.35f }, { "echo", 0.2f }, { "division", 3.0f }, { "reverb", 0.2f } } },
             { "Classic Rock Ladle", { { "lowcut", 80.0f }, { "compress", 0.5f }, { "grit", 0.25f }, { "body", 2.5f }, { "presence", 1.0f }, { "air", -1.0f }, { "echo", 0.28f }, { "division", 0.0f }, { "reverb", 0.22f } } },
             { "Hardcore Bark", { { "lowcut", 160.0f }, { "gate", -40.0f }, { "deess", 0.2f }, { "compress", 0.9f }, { "grit", 0.75f }, { "body", 1.0f }, { "presence", 5.0f }, { "air", -2.0f }, { "reverb", 0.05f } } },
             { "Post-Rock Steam", { { "tune", 0.5f }, { "speed", 0.1f }, { "deess", 0.5f }, { "compress", 0.5f }, { "presence", -1.0f }, { "air", 3.0f }, { "width", 0.8f }, { "echo", 0.5f }, { "division", 5.0f }, { "reverb", 0.85f }, { "output", -1.5f } } },
             { "Robot Radish", { { "tune", 1.0f }, { "speed", 1.0f }, { "deess", 0.5f }, { "compress", 0.7f }, { "grit", 0.1f }, { "presence", 2.5f }, { "air", 4.0f }, { "width", 0.5f }, { "echo", 0.2f }, { "division", 2.0f }, { "reverb", 0.15f } } } };
}
} // namespace

class PozoleProcessor : public ProcessorBase
{
public:
    PozoleProcessor()
        : ProcessorBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                          .withOutput ("Output", juce::AudioChannelSet::stereo()),
                         makeLayout(), makePresets())
    {
    }

    double getTailLengthSeconds() const override { return 10.0; }

    // A mono voice may come out in stereo, for the width, echo and reverb.
    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        const auto in = layout.getMainInputChannelSet(), out = layout.getMainOutputChannelSet();
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
    }

    void prepareToPlay (double sampleRate, int) override
    {
        engine.prepare (sampleRate);
        setLatencySamples (engine.latencySamples());
    }
    void reset() override { engine.reset(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        const juce::ScopedNoDenormals noDenormals;
        const int samples = buffer.getNumSamples();
        if (buffer.getNumChannels() == 0 || samples == 0)
            return;
        const bool stereo = getMainBusNumOutputChannels() > 1 && buffer.getNumChannels() > 1;
        if (stereo && getMainBusNumInputChannels() == 1)
            buffer.copyFrom (1, 0, buffer, 0, 0, samples);

        double bpm = 120.0;
        if (auto* playHead = getPlayHead())
            if (const auto position = playHead->getPosition())
                bpm = position->getBpm().orFallback (120.0);
        double seconds = divisionBeats[juce::jlimit (0, 6, (int) division.load())] * 60.0 / juce::jmax (1.0, bpm);
        while (seconds > (double) PingPong::maxSeconds)
            seconds *= 0.5; // stay on the beat at very slow tempos

        PozoleSettings s;
        s.lowCutHz = lowCut.load();
        s.gateDb = gate.load();
        s.tuner = { (int) key.load(), (int) scale.load(), tune.load(), speed.load() };
        s.deEss = deEss.load();
        s.compress = compress.load();
        s.grit = grit.load();
        s.bodyDb = body.load();
        s.presenceDb = presence.load();
        s.airDb = air.load();
        s.width = width.load();
        s.echo = echo.load();
        s.echoSeconds = (float) seconds;
        s.reverb = reverb.load();
        s.outputDb = output.load();
        engine.set (s);
        engine.process (buffer.getWritePointer (0), stereo ? buffer.getWritePointer (1) : nullptr, samples);

        const float peak = juce::jmin (1.0f, buffer.getMagnitude (0, samples));
        level = juce::jmax (peak, level.load() * 0.96f);
        hertz = engine.detectedHz();
        cents = 100.0f * engine.correctionSemitones();
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "The whole vocal chain in one pot";
        // Hominy and broth: the only light window in the series.
        spec.theme = { juce::Colour (0xfff8eed9), juce::Colour (0xffecdaba), juce::Colour (0xffb02a1a), juce::Colour (0xff5a1f17), juce::Colour (0xff3a211a) };
        spec.sections = { { "CLEAN", { { "lowcut", "Low Cut" }, { "gate", "Gate" } } },
                          { "TUNE", { { "tune", "Amount" }, { "speed", "Speed" }, { "key", "Key" }, { "scale", "Scale", 2 } }, true },
                          { "CONTROL", { { "deess", "De-Ess" }, { "compress", "Compress" }, { "grit", "Grit" } } },
                          { "TONE", { { "body", "Body" }, { "presence", "Presence" }, { "air", "Air" } }, true },
                          { "SPACE", { { "width", "Width" }, { "echo", "Echo" }, { "division", "Echo Time" }, { "reverb", "Reverb" } } },
                          { "SERVE", { { "output", "Output" } }, true } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double seconds) { drawPot (g, area, seconds); };
        const auto text = spec.theme.text;
        auto* editor = new Editor (*this, std::move (spec));
        // The shared editor writes values in white, which a light window would hide.
        for (auto* knob : editor->getChildren())
            for (auto* widget : knob->getChildren())
                if (auto* slider = dynamic_cast<juce::Slider*> (widget))
                    slider->setColour (juce::Slider::textBoxTextColourId, text);
        return editor;
    }

private:
    // A clay pot of red pozole. The voice makes it bubble and steam, and the pot
    // shows the note it hears and how far it is being moved.
    void drawPot (juce::Graphics& g, juce::Rectangle<float> area, double seconds) const
    {
        const float loud = juce::jlimit (0.0f, 1.0f, level.load());
        const auto turn = [seconds] (double rate, double offset) { return (float) std::sin (std::fmod (seconds * rate + offset, juce::MathConstants<double>::twoPi)); };
        const float w = area.getWidth(), cx = area.getCentreX();
        const float rimY = area.getY() + 0.46f * area.getHeight(), bottom = area.getBottom() - 14.0f;
        const juce::Colour clay (0xffb5583a), broth (0xffc42a1c), hominy (0xfffff0d6), radish (0xffff5c93), glaze (0xff45c4b0);

        for (int i = 0; i < 4; ++i) // steam
        {
            const float x = cx + (float) (i - 1.5) * 0.19f * w, height = (0.55f + 0.45f * loud) * (rimY - area.getY());
            juce::Path steam;
            steam.startNewSubPath (x, rimY - 26.0f);
            for (int k = 1; k <= 16; ++k)
            {
                const float t = (float) k / 16.0f;
                steam.lineTo (x + 9.0f * t * turn (1.6, 5.0 * t + i * 1.9), rimY - 26.0f - t * (height - 26.0f));
            }
            g.setGradientFill ({ juce::Colours::white.withAlpha (0.55f + 0.4f * loud), x, rimY - 26.0f, juce::Colours::white.withAlpha (0.0f), x, rimY - height, false });
            g.strokePath (steam, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float half = 0.45f * w;
        juce::Path pot;
        pot.startNewSubPath (cx - half, rimY);
        pot.cubicTo (cx - half * 1.12f, bottom - 30.0f, cx - half * 0.75f, bottom, cx - half * 0.5f, bottom);
        pot.lineTo (cx + half * 0.5f, bottom);
        pot.cubicTo (cx + half * 0.75f, bottom, cx + half * 1.12f, bottom - 30.0f, cx + half, rimY);
        pot.closeSubPath();
        g.setGradientFill ({ clay.brighter (0.15f), cx - half, rimY, clay.darker (0.55f), cx + half, bottom, false });
        g.fillPath (pot);

        const auto rim = juce::Rectangle<float> (2.0f * half + 10.0f, 54.0f).withCentre ({ cx, rimY });
        g.setColour (clay.darker (0.25f));
        g.fillEllipse (rim);
        const auto soup = rim.reduced (9.0f, 7.0f);
        g.setGradientFill ({ broth.brighter (0.25f + 0.4f * loud), soup.getCentre(), broth.darker (0.35f), { soup.getX(), soup.getCentreY() }, true });
        g.fillEllipse (soup);

        for (int i = 0; i < 11; ++i) // hominy and radish, bobbing with the voice
        {
            const float angle = 2.399963f * (float) i, r = std::sqrt (((float) i + 0.6f) / 11.6f);
            const float x = cx + 0.41f * soup.getWidth() * r * std::cos (angle);
            const float y = rimY + 0.34f * soup.getHeight() * r * std::sin (angle) + (0.8f + 5.0f * loud) * turn (3.1, i * 1.7);
            if (i % 4 == 1)
            {
                const auto slice = juce::Rectangle<float> (23.0f, 12.0f).withCentre ({ x, y });
                g.setColour (radish);
                g.fillEllipse (slice);
                g.setColour (juce::Colours::white);
                g.fillEllipse (slice.reduced (2.5f, 1.8f));
            }
            else
            {
                g.setColour (hominy);
                g.fillEllipse (juce::Rectangle<float> (13.0f, 9.0f).withCentre ({ x, y }));
            }
        }

        const auto plate = juce::Rectangle<float> (104.0f, 62.0f).withCentre ({ cx, 0.5f * (rimY + 24.0f + bottom) });
        g.setColour (juce::Colour (0xff3a211a).withAlpha (0.9f));
        g.fillRoundedRectangle (plate, 14.0f);
        g.setColour (glaze);
        g.drawRoundedRectangle (plate, 14.0f, 2.0f);

        const float hz = hertz.load();
        juce::String noteName = "--", detail = tune.load() > 0.0f ? "listening" : "tuning off";
        if (hz > 0.0f)
        {
            const float pitch = 69.0f + 12.0f * std::log2 (hz / 440.0f);
            const int nearest = juce::roundToInt (pitch);
            noteName = keys[((nearest % 12) + 12) % 12] + juce::String (nearest / 12 - 1);
            if (tune.load() > 0.0f)
            {
                const int moved = juce::roundToInt (cents.load());
                detail = (moved > 0 ? "+" : "") + juce::String (moved) + " cents";
            }
        }
        g.setColour (hominy);
        g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 25.0f, juce::Font::bold)));
        g.drawText (noteName, plate.withTrimmedBottom (22.0f), juce::Justification::centred);
        g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 13.0f, juce::Font::plain)));
        g.drawText (detail, plate.withTrimmedTop (36.0f).translated (0.0f, -3.0f), juce::Justification::centred);
    }

    std::atomic<float>&lowCut = value ("lowcut"), &gate = value ("gate"), &key = value ("key"), &scale = value ("scale"),
                      &tune = value ("tune"), &speed = value ("speed"), &deEss = value ("deess"), &compress = value ("compress"),
                      &grit = value ("grit"), &body = value ("body"), &presence = value ("presence"), &air = value ("air"),
                      &width = value ("width"), &echo = value ("echo"), &division = value ("division"), &reverb = value ("reverb"),
                      &output = value ("output");
    PozoleEngine engine;
    std::atomic<float> level { 0.0f }, hertz { 0.0f }, cents { 0.0f };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::PozoleProcessor(); }
