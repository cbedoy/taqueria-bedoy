#include "CenoteEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
const juce::StringArray spaces { "Room", "Plate", "Hall", "Cenote" };
const juce::StringArray divisions { "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/8D", "1/4" };
constexpr double divisionBeats[] { 0.0625, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0 };

ProcessorBase::Layout makeLayout()
{
    return { param::choice ("space", "Space", spaces, 2),
             param::percent ("size", "Size", 0.5f),
             param::seconds ("decay", "Decay", 0.2f, 30.0f, 2.5f),
             param::percent ("modulation", "Modulation", 0.35f),
             param::percent ("shimmer", "Shimmer", 0.0f),
             param::toggle ("freeze", "Freeze", false),
             param::seconds ("predelay", "Pre-delay", 0.001f, 0.5f, 0.02f),
             param::toggle ("sync", "Tempo Sync", false),
             param::choice ("division", "Division", divisions, 3),
             param::percent ("lowdamp", "Low Damp", 0.2f),
             param::percent ("highdamp", "High Damp", 0.4f),
             param::hertz ("lowcut", "Low Cut", 20.0f, 1000.0f, 80.0f),
             param::hertz ("highcut", "High Cut", 1000.0f, 20000.0f, 12000.0f),
             param::percent ("ducking", "Ducking", 0.0f),
             param::percent ("width", "Width", 1.0f),
             param::percent ("mix", "Mix", 0.3f) };
}

std::vector<Preset> makePresets()
{
    return { { "Rehearsal Room", { { "space", 0.0f }, { "size", 0.45f }, { "decay", 0.7f }, { "predelay", 0.004f }, { "modulation", 0.2f }, { "highdamp", 0.35f }, { "mix", 0.28f } } },
             { "Punk Basement", { { "space", 0.0f }, { "size", 0.15f }, { "decay", 0.35f }, { "predelay", 0.001f }, { "modulation", 0.15f }, { "highdamp", 0.6f }, { "lowcut", 150.0f }, { "highcut", 7000.0f }, { "mix", 0.35f } } },
             { "Silver Voice", { { "space", 1.0f }, { "size", 0.5f }, { "decay", 1.8f }, { "predelay", 0.045f }, { "lowdamp", 0.4f }, { "highdamp", 0.25f }, { "lowcut", 200.0f }, { "ducking", 0.35f }, { "mix", 0.27f } } },
             { "Clean Strings", { { "space", 2.0f }, { "size", 0.55f }, { "decay", 3.2f }, { "predelay", 0.025f }, { "modulation", 0.45f }, { "lowcut", 140.0f }, { "ducking", 0.2f }, { "mix", 0.35f } } },
             { "Sacred Well", { { "space", 3.0f }, { "size", 0.5f }, { "decay", 5.0f }, { "modulation", 0.4f }, { "highdamp", 0.55f }, { "mix", 0.38f } } },
             { "Post-Rock Horizon", { { "space", 3.0f }, { "size", 0.75f }, { "decay", 10.0f }, { "modulation", 0.6f }, { "shimmer", 0.35f }, { "lowdamp", 0.4f }, { "lowcut", 160.0f }, { "ducking", 0.3f }, { "mix", 0.48f } } },
             { "Choir of Bats", { { "space", 2.0f }, { "size", 0.7f }, { "decay", 7.0f }, { "modulation", 0.5f }, { "shimmer", 0.8f }, { "lowdamp", 0.5f }, { "highdamp", 0.3f }, { "lowcut", 220.0f }, { "highcut", 9000.0f }, { "mix", 0.42f } } },
             { "After the Breakdown", { { "space", 3.0f }, { "size", 0.6f }, { "decay", 6.0f }, { "sync", 1.0f }, { "division", 3.0f }, { "lowdamp", 0.6f }, { "lowcut", 250.0f }, { "ducking", 0.85f }, { "mix", 0.5f } } },
             { "Bottomless", { { "space", 3.0f }, { "size", 1.0f }, { "decay", 30.0f }, { "modulation", 0.8f }, { "shimmer", 0.15f }, { "lowdamp", 0.3f }, { "highdamp", 0.5f }, { "lowcut", 120.0f }, { "highcut", 8000.0f }, { "mix", 0.6f } } } };
}
} // namespace

class CenoteProcessor : public ProcessorBase
{
public:
    CenoteProcessor()
        : ProcessorBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                          .withOutput ("Output", juce::AudioChannelSet::stereo()),
                         makeLayout(), makePresets())
    {
    }

    double getTailLengthSeconds() const override { return 40.0; }

    // Mono, stereo, or a mono track that opens up to stereo.
    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        const auto in = layout.getMainInputChannelSet(), out = layout.getMainOutputChannelSet();
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        return (in == mono || in == stereo) && (out == in || out == stereo);
    }

    void prepareToPlay (double sampleRate, int) override { engine.prepare (sampleRate); }
    void reset() override { engine.reset(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        const juce::ScopedNoDenormals noDenormals;
        const int samples = buffer.getNumSamples();
        if (buffer.getNumChannels() == 0)
            return;
        if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1)
            buffer.copyFrom (1, 0, buffer, 0, 0, samples);

        double wait = preDelay.load();
        if (sync.load() > 0.5f)
        {
            double bpm = 120.0;
            if (auto* playHead = getPlayHead())
                if (const auto position = playHead->getPosition())
                    bpm = position->getBpm().orFallback (120.0);
            wait = divisionBeats[juce::jlimit (0, 7, (int) division.load())] * 60.0 / juce::jmax (1.0, bpm);
        }

        engine.set ({ .space = (int) space.load(), .size = size.load(), .decaySeconds = decay.load(),
                      .preDelaySeconds = (float) wait, .lowDamp = lowDamp.load(), .highDamp = highDamp.load(),
                      .modulation = modulation.load(), .shimmer = shimmer.load(), .ducking = ducking.load(),
                      .width = width.load(), .lowCutHz = lowCut.load(), .highCutHz = highCut.load(),
                      .mix = mix.load(), .freeze = freeze.load() > 0.5f });
        engine.process (buffer.getWritePointer (0), buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr, samples);
        tail = engine.tailLevel();
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Deep limestone reverb";
        spec.theme = { juce::Colour (0xff0a1c30), juce::Colour (0xff112a44), juce::Colour (0xff35c9dc), juce::Colour (0xffe6f7ff) };
        spec.sections = { { "SPACE", { { "space", "Space" }, { "size", "Size" }, { "decay", "Decay" }, { "modulation", "Modulation" }, { "shimmer", "Shimmer" }, { "freeze", "Freeze" } } },
                          { "PRE-DELAY", { { "predelay", "Time" }, { "sync", "Sync" }, { "division", "Division" } } },
                          { "DAMPING", { { "lowdamp", "Low Damp" }, { "highdamp", "High Damp" } }, true },
                          { "TONE", { { "lowcut", "Low Cut" }, { "highcut", "High Cut" } } },
                          { "OUTPUT", { { "ducking", "Ducking" }, { "width", "Width" }, { "mix", "Mix" } }, true } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double seconds) { drawCenote (g, area, seconds); };
        return new Editor (*this, std::move (spec));
    }

private:
    // Inside the cave: light falls through the opening onto the water. The tail
    // brightens the light and raises the ripples; freezing stops them.
    void drawCenote (juce::Graphics& g, juce::Rectangle<float> area, double seconds) const
    {
        const bool frozen = freeze.load() > 0.5f;
        const float energy = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (tail.load(), -60.0f) / 48.0f);
        const float time = frozen ? 0.0f : (float) std::fmod (seconds, 1000.0);
        const float w = area.getWidth(), h = area.getHeight(), cx = area.getCentreX();
        const auto at = [&] (float x, float y) { return juce::Point<float> (area.getX() + x * w, area.getY() + y * h); };
        const juce::Colour light = frozen ? juce::Colour (0xffd9ecff) : juce::Colour (0xffc9fbff);
        const juce::Colour water = frozen ? juce::Colour (0xff6fa6cf) : juce::Colour (0xff17a8b8);
        const float surface = 0.66f; // where the back edge of the water meets the wall

        juce::Path frame;
        frame.addRoundedRectangle (area, 8.0f);
        const juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (frame);

        g.setGradientFill ({ juce::Colour (0xff2b5a74), at (0.5f, 0.0f), juce::Colour (0xff071525), at (0.5f, surface), false });
        g.fillRect (area);

        // Layers of limestone.
        for (int i = 0; i < 6; ++i)
        {
            const float y = 0.2f + 0.085f * (float) i;
            juce::Path ledge;
            ledge.startNewSubPath (at (0.0f, y));
            for (int k = 1; k <= 12; ++k)
                ledge.lineTo (at ((float) k / 12.0f, y + 0.012f * std::sin ((float) (k * (i + 2)) * 1.7f)));
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.strokePath (ledge, juce::PathStrokeType (2.5f));
        }

        // Water, brightest under the opening.
        const auto pool = juce::Rectangle<float> (area.getX(), area.getY() + surface * h, w, (1.0f - surface) * h);
        g.setGradientFill ({ water.withMultipliedBrightness (0.55f + 0.45f * energy), { cx, pool.getY() + 0.35f * pool.getHeight() },
                             juce::Colour (0xff06293d), { cx + 0.75f * w, pool.getBottom() }, true });
        g.fillRect (pool);

        // Ripples spread from where the light lands.
        {
            const juce::Graphics::ScopedSaveState clipped (g);
            g.reduceClipRegion (pool.toNearestInt());
            const juce::Point<float> drop (cx, pool.getY() + 0.42f * pool.getHeight());
            for (int i = 0; i < 6; ++i)
            {
                const float age = wrapPhase (0.16f * time + (float) i / 6.0f);
                const float width2 = w * (0.08f + 1.25f * age);
                g.setColour (light.withAlpha ((1.0f - age) * (0.16f + 0.7f * energy)));
                g.drawEllipse (juce::Rectangle<float> (width2, 0.3f * width2).withCentre (drop), 1.2f + 2.2f * energy * (1.0f - age));
            }
        }

        // The rim of the opening, with the sky behind and roots hanging down.
        juce::Path rim;
        rim.addRectangle (area.withHeight (0.17f * h));
        rim.addEllipse (juce::Rectangle<float> (0.56f * w, 0.115f * h).withCentre (at (0.5f, 0.075f)));
        rim.setUsingNonZeroWinding (false);
        g.setGradientFill ({ juce::Colour (0xffd4f7ff), at (0.5f, 0.02f), juce::Colour (0xff62c3dc), at (0.5f, 0.13f), false });
        g.fillEllipse (juce::Rectangle<float> (0.57f * w, 0.12f * h).withCentre (at (0.5f, 0.075f)));
        g.setColour (juce::Colour (0xff0b1b28));
        g.fillPath (rim);
        for (int i = 0; i < 11; ++i) // stalactites hang from the rock
        {
            const float x = 0.02f + 0.096f * (float) i, reach = 0.05f + 0.07f * std::abs (std::sin (2.7f * (float) i + 0.6f));
            const float half = 0.035f + 0.03f * std::abs (std::sin (1.9f * (float) i));
            juce::Path spike;
            spike.startNewSubPath (at (x - half, 0.168f));
            spike.quadraticTo (at (x - 0.2f * half, 0.18f), at (x, 0.168f + reach));
            spike.quadraticTo (at (x + 0.2f * half, 0.18f), at (x + half, 0.168f));
            g.fillPath (spike);
        }

        // Shafts of light, swaying slowly.
        for (int i = 0; i < 4; ++i)
        {
            const float sway = 0.03f * std::sin (0.35f * time + 1.9f * (float) i);
            const float top = 0.35f + 0.1f * (float) i, bottom = 0.14f + 0.24f * (float) i + sway;
            juce::Path shaft;
            shaft.startNewSubPath (at (top - 0.05f, 0.09f));
            shaft.lineTo (at (top + 0.05f, 0.09f));
            shaft.lineTo (at (bottom + 0.09f, 0.84f));
            shaft.lineTo (at (bottom - 0.09f, 0.84f));
            shaft.closeSubPath();
            const float strength = (0.13f + 0.3f * energy) * (0.75f + 0.25f * std::sin (0.6f * time + 2.3f * (float) i));
            g.setGradientFill ({ light.withAlpha (strength), at (0.5f, 0.09f), light.withAlpha (0.0f), at (0.5f, 0.84f), false });
            g.fillPath (shaft);
        }

        for (int i = 0; i < 7; ++i)
        {
            const float x = 0.09f + 0.137f * (float) i, length = 0.18f + 0.13f * std::abs (std::sin (4.1f * (float) i + 1.0f));
            const float sway = 0.012f * std::sin (0.8f * time + 1.3f * (float) i);
            juce::Path root;
            root.startNewSubPath (at (x, 0.15f));
            root.quadraticTo (at (x + 0.02f, 0.15f + 0.5f * length), at (x + sway, 0.15f + length));
            g.setColour (juce::Colour (0xff3f6b62));
            g.strokePath (root, juce::PathStrokeType (1.4f));
        }
    }

    std::atomic<float>&space = value ("space"), &size = value ("size"), &decay = value ("decay"), &modulation = value ("modulation"),
                      &shimmer = value ("shimmer"), &freeze = value ("freeze"), &preDelay = value ("predelay"), &sync = value ("sync"),
                      &division = value ("division"), &lowDamp = value ("lowdamp"), &highDamp = value ("highdamp"),
                      &lowCut = value ("lowcut"), &highCut = value ("highcut"), &ducking = value ("ducking"),
                      &width = value ("width"), &mix = value ("mix");
    CenoteEngine engine;
    std::atomic<float> tail { 0.0f };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::CenoteProcessor(); }
