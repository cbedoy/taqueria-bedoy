#include "ComalEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
const juce::StringArray divisions { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" };
constexpr double divisionBeats[] { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };

ProcessorBase::Layout makeLayout()
{
    return { param::percent ("heat", "Heat", 0.35f),
             param::decibels ("output", "Output", -24.0f, 12.0f, 0.0f),
             param::toggle ("sync", "Tempo Sync", false),
             param::choice ("division", "Division", divisions, 3),
             param::seconds ("time", "Time", 0.02f, 1.5f, 0.35f),
             param::percent ("feedback", "Feedback", 0.4f, 0.95f),
             param::hertz ("tone", "Tone", 500.0f, 16000.0f, 5000.0f),
             param::percent ("wobble", "Wobble", 0.2f),
             param::percent ("mix", "Mix", 0.3f) };
}

std::vector<Preset> makePresets()
{
    return { { "Warm Tortilla", { { "heat", 0.3f }, { "mix", 0.0f } } },
             { "Slapback", { { "time", 0.11f }, { "feedback", 0.1f }, { "mix", 0.35f }, { "wobble", 0.1f } } },
             { "Dotted Salsa", { { "sync", 1.0f }, { "division", 3.0f }, { "feedback", 0.5f }, { "mix", 0.35f }, { "heat", 0.2f } } },
             { "Worn Cassette", { { "heat", 0.55f }, { "tone", 2200.0f }, { "wobble", 0.85f }, { "time", 0.28f }, { "feedback", 0.55f }, { "mix", 0.45f } } },
             { "Burnt", { { "heat", 1.0f }, { "output", -3.0f }, { "tone", 3000.0f }, { "time", 0.19f }, { "feedback", 0.6f }, { "mix", 0.25f } } },
             { "Endless Smoke", { { "heat", 0.25f }, { "tone", 1800.0f }, { "time", 0.62f }, { "feedback", 0.92f }, { "wobble", 0.6f }, { "mix", 0.5f } } } };
}
} // namespace

class ComalProcessor : public ProcessorBase
{
public:
    ComalProcessor()
        : ProcessorBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                          .withOutput ("Output", juce::AudioChannelSet::stereo()),
                         makeLayout(), makePresets())
    {
    }

    double getTailLengthSeconds() const override { return 20.0; }

    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        const auto out = layout.getMainOutputChannelSet();
        return layout.getMainInputChannelSet() == out
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void prepareToPlay (double sampleRate, int) override { engine.prepare (sampleRate); }
    void reset() override { engine.reset(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        const juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() == 0)
            return;

        double seconds = time.load();
        if (sync.load() > 0.5f)
        {
            double bpm = 120.0;
            if (auto* playHead = getPlayHead())
                if (const auto position = playHead->getPosition())
                    bpm = position->getBpm().orFallback (120.0);
            seconds = divisionBeats[juce::jlimit (0, 6, (int) division.load())] * 60.0 / juce::jmax (1.0, bpm);
        }

        engine.set ({ heat.load(), tone.load(), (float) seconds, feedback.load(), wobble.load(), mix.load(), output.load() });
        engine.process (buffer.getWritePointer (0), buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr,
                        buffer.getNumSamples());

        const float peak = juce::jmin (1.0f, buffer.getMagnitude (0, buffer.getNumSamples()));
        level = juce::jmax (peak, level.load() * 0.96f);
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Tape heat and delay";
        spec.theme = { juce::Colour (0xff1b1817), juce::Colour (0xff282321), juce::Colour (0xffff7a2f), juce::Colour (0xffffd9a0) };
        spec.sections = { { "HEAT", { { "heat", "Heat" }, { "output", "Output" }, { "mix", "Mix" }, { "wobble", "Wobble" } } },
                          { "DELAY", { { "time", "Time" }, { "feedback", "Feedback" }, { "tone", "Tone" }, { "sync", "Sync" }, { "division", "Division" } } } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double seconds) { drawGriddle (g, area, seconds); };
        return new Editor (*this, std::move (spec));
    }

private:
    // A griddle from above: heat makes it glow, the signal makes it flare.
    void drawGriddle (juce::Graphics& g, juce::Rectangle<float> area, double seconds) const
    {
        const float size = juce::jmin (area.getWidth(), area.getHeight());
        const auto disc = juce::Rectangle<float> (size, size).withCentre (area.getCentre());
        const float glow = juce::jlimit (0.0f, 1.0f, 0.15f + 0.6f * heat.load() + 0.4f * level.load());
        const juce::Colour iron (0xff36302d), ember (0xffff5a1f);

        g.setColour (iron);
        g.fillEllipse (disc);
        g.setGradientFill ({ ember.interpolatedWith (juce::Colour (0xffffc04d), glow * 0.6f).withAlpha (glow), disc.getCentre(),
                             ember.withAlpha (0.0f), { disc.getCentreX(), disc.getY() }, true });
        g.fillEllipse (disc);

        for (int i = 1; i <= 6; ++i)
        {
            const float breathe = 1.0f + 0.012f * wobble.load() * std::sin ((float) std::fmod (seconds * 3.0, 6.28318530718) + (float) i);
            const float ring = size * (float) i / 6.5f * breathe;
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawEllipse (juce::Rectangle<float> (ring, ring).withCentre (disc.getCentre()), 2.0f);
        }
    }

    std::atomic<float>&heat = value ("heat"), &tone = value ("tone"), &time = value ("time"), &feedback = value ("feedback"),
                      &wobble = value ("wobble"), &mix = value ("mix"), &output = value ("output"), &sync = value ("sync"),
                      &division = value ("division");
    ComalEngine engine;
    std::atomic<float> level { 0.0f };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::ComalProcessor(); }
