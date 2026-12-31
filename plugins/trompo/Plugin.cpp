#include "TrompoEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
ProcessorBase::Layout makeLayout()
{
    return { param::percent ("shape", "Shape", 0.0f),
             param::percent ("spread", "Spread", 0.35f),
             param::hertz ("spin", "Spin", 0.02f, 4.0f, 0.25f),
             param::percent ("sub", "Sub", 0.3f),
             param::hertz ("cutoff", "Cutoff", 60.0f, 18000.0f, 2500.0f),
             param::percent ("resonance", "Resonance", 0.2f),
             param::percent ("filterEnv", "Filter Envelope", 0.3f),
             param::decibels ("output", "Output", -36.0f, 0.0f, -6.0f),
             param::seconds ("attack", "Attack", 0.001f, 5.0f, 0.005f),
             param::seconds ("decay", "Decay", 0.01f, 5.0f, 0.4f),
             param::percent ("sustain", "Sustain", 0.7f),
             param::seconds ("release", "Release", 0.01f, 8.0f, 0.3f) };
}

std::vector<Preset> makePresets()
{
    return { { "Al Pastor Lead", { { "spread", 0.45f }, { "spin", 0.6f }, { "cutoff", 4200.0f }, { "resonance", 0.3f }, { "sub", 0.15f } } },
             { "Slow Roast Pad", { { "attack", 1.2f }, { "release", 2.5f }, { "sustain", 0.9f }, { "spread", 0.7f }, { "spin", 0.12f }, { "cutoff", 1100.0f }, { "filterEnv", 0.2f } } },
             { "Carbon Bass", { { "shape", 0.4f }, { "spread", 0.08f }, { "sub", 0.9f }, { "cutoff", 260.0f }, { "filterEnv", 0.55f }, { "resonance", 0.35f }, { "decay", 0.25f }, { "sustain", 0.35f }, { "release", 0.12f } } },
             { "Pineapple Pluck", { { "decay", 0.22f }, { "sustain", 0.0f }, { "release", 0.25f }, { "cutoff", 500.0f }, { "filterEnv", 0.75f }, { "resonance", 0.45f }, { "spread", 0.25f }, { "sub", 0.1f } } },
             { "Hollow Organ", { { "shape", 1.0f }, { "spread", 0.12f }, { "spin", 2.4f }, { "sustain", 1.0f }, { "cutoff", 3000.0f }, { "filterEnv", 0.0f }, { "release", 0.08f } } },
             { "Dizzy", { { "spread", 1.0f }, { "spin", 3.2f }, { "shape", 0.5f }, { "cutoff", 5000.0f }, { "sub", 0.0f }, { "attack", 0.05f }, { "release", 0.9f } } } };
}
} // namespace

class TrompoProcessor : public ProcessorBase
{
public:
    TrompoProcessor()
        : ProcessorBase (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo()), makeLayout(), makePresets())
    {
    }

    double getTailLengthSeconds() const override { return 8.0; }

    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        return layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void prepareToPlay (double sampleRate, int) override { engine.prepare (sampleRate); }
    void reset() override { engine.reset(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() < 2)
            return;

        engine.set ({ shape.load(), spread.load(), spin.load(), sub.load(), cutoff.load(), resonance.load(), filterEnv.load(),
                      { attack.load(), decay.load(), sustain.load(), release.load() }, output.load() });

        int position = 0;
        const auto renderUntil = [&] (int end)
        {
            if (end > position)
                engine.render (buffer.getWritePointer (0, position), buffer.getWritePointer (1, position), end - position);
            position = juce::jmax (position, end);
        };
        for (const auto metadata : midi)
        {
            renderUntil (juce::jlimit (0, buffer.getNumSamples(), metadata.samplePosition));
            handle (metadata.getMessage());
        }
        renderUntil (buffer.getNumSamples());

        activeVoices = engine.activeVoices();
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Oscillators that orbit the note";
        spec.theme = { juce::Colour (0xff2a0f12), juce::Colour (0xff3d171a), juce::Colour (0xffe8503a), juce::Colour (0xffffc93c) };
        spec.sections = { { "OSCILLATORS", { { "shape", "Shape" }, { "spread", "Spread" }, { "spin", "Spin" }, { "sub", "Sub" } } },
                          { "FILTER", { { "cutoff", "Cutoff" }, { "resonance", "Resonance" }, { "filterEnv", "Envelope" }, { "output", "Output" } } },
                          { "ENVELOPE", { { "attack", "Attack" }, { "decay", "Decay" }, { "sustain", "Sustain" }, { "release", "Release" } } } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double seconds) { drawSpit (g, area, seconds); };
        return new Editor (*this, std::move (spec));
    }

private:
    void handle (const juce::MidiMessage& m)
    {
        if (m.isNoteOn()) engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
        else if (m.isPitchWheel()) engine.setBend (2.0f * (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
        else if (m.isSustainPedalOn()) engine.setPedal (true);
        else if (m.isSustainPedalOff()) engine.setPedal (false);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.releaseAll();
    }

    // The spit: Spin turns it, Spread fattens the slices, playing notes lights it up.
    void drawSpit (juce::Graphics& g, juce::Rectangle<float> area, double seconds) const
    {
        const float turn = (float) std::fmod (seconds * spin.load(), 1.0) * juce::MathConstants<float>::twoPi;
        const float lit = juce::jmin (1.0f, 0.25f * (float) activeVoices.load());
        const float cx = area.getCentreX();

        g.setColour (juce::Colour (0xffb8b0a8));
        g.fillRoundedRectangle (juce::Rectangle<float> (6.0f, area.getHeight()).withCentre (area.getCentre()), 3.0f);

        constexpr int slices = 12;
        const float top = area.getY() + 0.17f * area.getHeight();
        const float step = 0.74f * area.getHeight() / (float) slices;
        for (int i = slices - 1; i >= 0; --i)
        {
            const float t = (float) i / (float) (slices - 1);
            const float angle = turn + 2.4f * (float) i;
            const float width = area.getWidth() * (0.78f - 0.42f * t) * (0.94f + 0.06f * std::sin (angle));
            const float sway = 14.0f * spread.load() * std::cos (angle);
            const auto slice = juce::Rectangle<float> (width, step * 1.7f).withCentre ({ cx + sway, top + step * ((float) i + 0.5f) });
            const auto meat = juce::Colour (0xffa8321f).interpolatedWith (juce::Colour (0xffe8703a), 0.5f + 0.5f * std::sin (angle));
            g.setColour (meat.interpolatedWith (juce::Colour (0xffffc93c), 0.45f * lit));
            g.fillEllipse (slice);
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.drawEllipse (slice, 1.5f);
        }

        // Pineapple on top.
        const auto pineapple = juce::Rectangle<float> (46.0f, 40.0f).withCentre ({ cx, area.getY() + 0.12f * area.getHeight() });
        juce::Path leaves;
        for (float lean : { -14.0f, 0.0f, 14.0f })
            leaves.addTriangle (cx - 7.0f, pineapple.getY() + 6.0f, cx + 7.0f, pineapple.getY() + 6.0f, cx + lean, pineapple.getY() - 16.0f);
        g.setColour (juce::Colour (0xff5fa845));
        g.fillPath (leaves);
        g.setColour (juce::Colour (0xffffc93c));
        g.fillEllipse (pineapple);
    }

    std::atomic<float>&shape = value ("shape"), &spread = value ("spread"), &spin = value ("spin"), &sub = value ("sub"),
                      &cutoff = value ("cutoff"), &resonance = value ("resonance"), &filterEnv = value ("filterEnv"),
                      &output = value ("output"), &attack = value ("attack"), &decay = value ("decay"),
                      &sustain = value ("sustain"), &release = value ("release");
    TrompoEngine engine;
    std::atomic<int> activeVoices { 0 };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::TrompoProcessor(); }
