#include "MachaEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
// Saved projects store these by position: only add new ones at the end.
const juce::StringArray amps { "Clean", "Alternative", "Classic Rock", "Punk Rock", "Hardcore", "Metalcore" };
const juce::StringArray cabinets { "Off", "1x12 Open", "2x12 Combo", "4x12 Vintage", "4x12 Modern", "8x10 Bass" };

ProcessorBase::Layout makeLayout()
{
    return { param::decibels ("input", "Input", -24.0f, 24.0f, 0.0f),
             param::decibels ("gate", "Gate", -80.0f, -20.0f, -62.0f),
             param::percent ("overdrive", "Overdrive", 0.0f),
             param::hertz ("tight", "Tight", 20.0f, 500.0f, 80.0f),
             param::choice ("amp", "Amp", amps, 1),
             param::percent ("gain", "Gain", 0.5f),
             param::decibels ("bass", "Bass", -12.0f, 12.0f, 0.0f),
             param::decibels ("mid", "Mid", -12.0f, 12.0f, 0.0f),
             param::decibels ("treble", "Treble", -12.0f, 12.0f, 0.0f),
             param::decibels ("presence", "Presence", -12.0f, 12.0f, 0.0f),
             param::percent ("power", "Power", 0.3f),
             param::choice ("cabinet", "Cabinet", cabinets, 3),
             param::percent ("mic", "Mic", 0.3f),
             param::percent ("reverb", "Reverb", 0.1f),
             param::decibels ("output", "Output", -24.0f, 12.0f, 0.0f) };
}

std::vector<Preset> makePresets()
{
    return { { "Sesame Clean", { { "amp", 0.0f }, { "gain", 0.35f }, { "cabinet", 2.0f }, { "treble", 1.5f }, { "mic", 0.25f }, { "reverb", 0.22f }, { "gate", -72.0f } } },
             { "Post-Rock Smoke", { { "amp", 1.0f }, { "gain", 0.22f }, { "cabinet", 1.0f }, { "mid", -1.5f }, { "presence", 1.5f }, { "reverb", 0.75f }, { "gate", -74.0f }, { "output", 0.5f } } },
             { "Alternative Garlic", { { "amp", 1.0f }, { "gain", 0.65f }, { "overdrive", 0.15f }, { "cabinet", 2.0f }, { "mid", 1.5f }, { "reverb", 0.12f } } },
             { "Classic Rock Cantina", { { "amp", 2.0f }, { "gain", 0.5f }, { "power", 0.55f }, { "bass", 1.0f }, { "presence", 1.0f }, { "reverb", 0.14f }, { "output", 1.0f } } },
             { "Punk Rock Serrano", { { "amp", 3.0f }, { "gain", 0.45f }, { "power", 0.45f }, { "tight", 95.0f }, { "mid", 2.0f }, { "treble", 1.0f }, { "mic", 0.2f }, { "reverb", 0.05f }, { "gate", -56.0f }, { "output", 1.0f } } },
             { "Hardcore Habanero", { { "amp", 4.0f }, { "gain", 0.55f }, { "overdrive", 0.25f }, { "tight", 110.0f }, { "bass", 2.0f }, { "mid", 1.5f }, { "mic", 0.35f }, { "reverb", 0.03f }, { "gate", -52.0f } } },
             { "Metalcore Morita", { { "amp", 5.0f }, { "gain", 0.5f }, { "overdrive", 0.35f }, { "tight", 150.0f }, { "bass", 2.0f }, { "mid", -1.0f }, { "presence", 1.5f }, { "power", 0.2f }, { "cabinet", 4.0f }, { "reverb", 0.0f }, { "gate", -48.0f }, { "output", -1.0f } } },
             { "Bass in Oil", { { "amp", 2.0f }, { "gain", 0.3f }, { "tight", 25.0f }, { "bass", 3.0f }, { "mid", 1.0f }, { "power", 0.4f }, { "cabinet", 5.0f }, { "reverb", 0.0f }, { "gate", -70.0f } } },
             { "Burnt Synth", { { "amp", 3.0f }, { "gain", 0.3f }, { "input", -6.0f }, { "tight", 40.0f }, { "treble", 2.0f }, { "cabinet", 1.0f }, { "mic", 0.0f }, { "reverb", 0.3f }, { "gate", -80.0f }, { "output", 1.0f } } } };
}
} // namespace

class MachaProcessor : public ProcessorBase
{
public:
    MachaProcessor()
        : ProcessorBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                          .withOutput ("Output", juce::AudioChannelSet::stereo()),
                         makeLayout(), makePresets())
    {
    }

    double getTailLengthSeconds() const override { return 2.0; }

    // Mono, stereo, or a mono guitar into stereo reverb.
    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        const auto in = layout.getMainInputChannelSet(), out = layout.getMainOutputChannelSet();
        return (in == mono && out == mono) || (in == mono && out == stereo) || (in == stereo && out == stereo);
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
        if (buffer.getNumChannels() == 0)
            return;

        engine.set ({ input.load(), gate.load(), overdrive.load(), tight.load(), (int) amp.load(), gain.load(),
                      bass.load(), mid.load(), treble.load(), presence.load(), power.load(), (int) cabinet.load(),
                      mic.load(), reverb.load(), output.load() });
        engine.process (buffer.getWritePointer (0), buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr,
                        buffer.getNumSamples(), getTotalNumInputChannels() == 1);

        const float peak = juce::jmin (1.0f, 2.0f * buffer.getMagnitude (0, buffer.getNumSamples()));
        level = juce::jmax (peak, level.load() * 0.96f);
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Dark, oily, very hot guitar amp";
        spec.theme = { juce::Colour (0xff15101c), juce::Colour (0xff231a2c), juce::Colour (0xffef3b52), juce::Colour (0xfff3dfbd) };
        spec.sections = { { "INPUT", { { "input", "Input" }, { "gate", "Gate" }, { "overdrive", "Overdrive" }, { "tight", "Tight" } } },
                          { "ROOM", { { "reverb", "Reverb" }, { "output", "Output" } }, true },
                          { "AMP", { { "amp", "Amp", 2 }, { "gain", "Gain" }, { "power", "Power" } } },
                          { "CABINET", { { "cabinet", "Cabinet", 2 }, { "mic", "Mic" } }, true },
                          { "TONE", { { "bass", "Bass" }, { "mid", "Mid" }, { "treble", "Treble" }, { "presence", "Presence" } } } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double seconds) { drawJar (g, area, seconds); };
        return new Editor (*this, std::move (spec));
    }

private:
    // A jar of salsa macha: gain heats the oil and the signal stirs up chili, seeds and peanuts.
    void drawJar (juce::Graphics& g, juce::Rectangle<float> area, double seconds) const
    {
        const float stir = level.load(), heat = 0.25f + 0.55f * gain.load() + 0.2f * stir;
        const auto wave = [seconds] (double speed, float offset)
        { return std::sin ((float) std::fmod (seconds * speed, juce::MathConstants<double>::twoPi) + offset); };

        const float height = juce::jmin (area.getHeight(), area.getWidth() * 1.4f);
        const auto whole = juce::Rectangle<float> (height * 0.7f, height).withCentre (area.getCentre());
        auto jar = whole;
        const auto lid = jar.removeFromTop (height * 0.13f).reduced (height * 0.06f, 0.0f);
        jar.removeFromTop (height * 0.015f);
        const float corner = height * 0.09f;

        juce::Path glass;
        glass.addRoundedRectangle (jar, corner);
        g.setColour (juce::Colour (0xfff3dfbd).withAlpha (0.07f));
        g.fillPath (glass);

        {
            const juce::Graphics::ScopedSaveState saved (g);
            g.reduceClipRegion (glass);

            const float surface = jar.getY() + jar.getHeight() * 0.17f;
            juce::Path oil;
            oil.startNewSubPath (jar.getX(), jar.getBottom());
            for (int i = 0; i <= 24; ++i)
            {
                const float t = (float) i / 24.0f;
                const float ripple = (1.0f + 9.0f * stir) * (0.6f * wave (2.3, 7.0f * t) + 0.4f * wave (3.7, -12.0f * t));
                oil.lineTo (jar.getX() + t * jar.getWidth(), surface + ripple);
            }
            oil.lineTo (jar.getRight(), jar.getBottom());
            oil.closeSubPath();
            const auto hot = juce::Colour (0xff6d0d1c).interpolatedWith (juce::Colour (0xffff4a2b), juce::jlimit (0.0f, 1.0f, heat));
            g.setGradientFill ({ hot, jar.getCentreX(), surface, juce::Colour (0xff2a0610), jar.getCentreX(), jar.getBottom(), false });
            g.fillPath (oil);
            g.setColour (juce::Colour (0xffffb27a).withAlpha (0.55f));
            g.strokePath (oil, juce::PathStrokeType (1.6f));

            // Solids rest in a pile at the bottom and rise with the signal.
            juce::Random random (11);
            for (int i = 0; i < 110; ++i)
            {
                const float across = random.nextFloat(), depth = random.nextFloat(), lightness = random.nextFloat(), phase = 6.28f * random.nextFloat();
                const float rest = 0.36f * depth * depth, lifted = rest + stir * lightness * (0.72f - rest);
                const float x = jar.getX() + jar.getWidth() * (0.05f + 0.9f * across) + (1.0f + 6.0f * stir) * wave (0.7 + lightness, phase);
                const float y = jar.getBottom() - height * (0.035f + 0.76f * lifted) + (1.0f + 3.0f * stir) * wave (1.1 + depth, phase);
                const float angle = phase + 0.25f * wave (0.5 + 0.5 * lightness, phase);
                const float size = height * 0.013f * (0.8f + 0.5f * depth);

                juce::Path piece;
                if (i % 9 == 0) // peanut
                {
                    piece.addEllipse (-2.1f * size, -1.4f * size, 4.2f * size, 2.8f * size);
                    g.setColour (juce::Colour (0xffc98a4b));
                }
                else if (i % 3 == 0) // sesame
                {
                    piece.startNewSubPath (-1.3f * size, 0.0f);
                    piece.quadraticTo (0.3f * size, -1.2f * size, 1.0f * size, 0.0f);
                    piece.quadraticTo (0.3f * size, 1.2f * size, -1.3f * size, 0.0f);
                    g.setColour (juce::Colour (0xfff3dfbd));
                }
                else // chili flake
                {
                    piece.addQuadrilateral (-1.9f * size, -0.5f * size, 0.4f * size, -1.2f * size, 1.8f * size, 0.4f * size, -0.6f * size, 1.1f * size);
                    g.setColour (juce::Colour (i % 2 == 0 ? 0xffc4152c : 0xff7a0f1d));
                }
                g.fillPath (piece, juce::AffineTransform::rotation (angle).translated (x, y));
            }
        }

        g.setColour (juce::Colour (0xfff3dfbd).withAlpha (0.35f));
        g.strokePath (glass, juce::PathStrokeType (2.0f));
        g.setColour (juce::Colours::white.withAlpha (0.13f));
        g.fillRoundedRectangle (jar.getX() + 0.07f * jar.getWidth(), jar.getY() + 0.12f * jar.getHeight(), 0.05f * jar.getWidth(), 0.6f * jar.getHeight(), 5.0f);
        g.setColour (juce::Colour (0xffb8a27c));
        g.fillRoundedRectangle (lid, 5.0f);
        g.setColour (juce::Colours::black.withAlpha (0.2f));
        for (float x = lid.getX() + 7.0f; x < lid.getRight() - 4.0f; x += 7.0f)
            g.fillRect (x, lid.getY() + 5.0f, 1.5f, lid.getHeight() - 10.0f);
    }

    std::atomic<float>&input = value ("input"), &gate = value ("gate"), &overdrive = value ("overdrive"), &tight = value ("tight"),
                      &amp = value ("amp"), &gain = value ("gain"), &bass = value ("bass"), &mid = value ("mid"),
                      &treble = value ("treble"), &presence = value ("presence"), &power = value ("power"),
                      &cabinet = value ("cabinet"), &mic = value ("mic"), &reverb = value ("reverb"), &output = value ("output");
    MachaEngine engine;
    std::atomic<float> level { 0.0f };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::MachaProcessor(); }
