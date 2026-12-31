#include "TortilleraEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
juce::NormalisableRange<float> skewed (float min, float max, float centre)
{
    juce::NormalisableRange<float> range (min, max);
    range.setSkewForCentre (centre);
    return range;
}

param::Ptr ratioParameter()
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "ratio", 1 }, "Ratio", skewed (1.0f, 20.0f, 4.0f), 3.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + ":1"; })
                                             .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); }));
}

// Fast enough to need decimals. Stored in seconds, typed in milliseconds.
param::Ptr attackParameter()
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "attack", 1 }, "Attack", skewed (0.0001f, 0.1f, 0.005f), 0.01f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v * 1000.0f, v < 0.01f ? 1 : 0) + " ms"; })
                                             .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue() * 0.001f; }));
}

ProcessorBase::Layout makeLayout()
{
    return { param::choice ("character", "Character", { "Clean", "Punchy", "Smooth", "Smashed" }, 0),
             param::decibels ("threshold", "Threshold", -60.0f, 0.0f, -18.0f),
             ratioParameter(),
             param::decibels ("knee", "Knee", 0.0f, 24.0f, 6.0f),
             attackParameter(),
             param::seconds ("release", "Release", 0.02f, 2.0f, 0.15f),
             param::toggle ("autorelease", "Auto Release", false),
             param::hertz ("lowcut", "Detector Low Cut", 20.0f, 500.0f, 20.0f),
             param::toggle ("autogain", "Auto Gain", true),
             param::decibels ("makeup", "Makeup", -12.0f, 24.0f, 0.0f),
             param::percent ("mix", "Mix", 1.0f) };
}

std::vector<Preset> makePresets()
{
    return { { "Mix Bus Masa", { { "threshold", -16.0f }, { "ratio", 2.0f }, { "knee", 10.0f }, { "attack", 0.03f }, { "autorelease", 1.0f }, { "lowcut", 90.0f } } },
             { "Metalcore Drum Bus", { { "character", 1.0f }, { "threshold", -20.0f }, { "ratio", 4.0f }, { "knee", 4.0f }, { "attack", 0.025f }, { "release", 0.09f }, { "lowcut", 70.0f } } },
             { "Punk Rock Tostada", { { "character", 3.0f }, { "threshold", -22.0f }, { "ratio", 6.0f }, { "knee", 4.0f }, { "attack", 0.004f }, { "release", 0.12f }, { "lowcut", 60.0f }, { "mix", 0.5f } } },
             { "Crushed Drum Room", { { "character", 3.0f }, { "threshold", -32.0f }, { "ratio", 12.0f }, { "knee", 2.0f }, { "attack", 0.001f } } },
             { "Snare Snap", { { "character", 1.0f }, { "ratio", 4.0f }, { "knee", 2.0f }, { "attack", 0.012f }, { "release", 0.08f }, { "lowcut", 120.0f } } },
             { "Bass Burrito", { { "character", 2.0f }, { "threshold", -22.0f }, { "ratio", 4.0f }, { "attack", 0.001f }, { "release", 0.12f } } },
             { "Soft Vocal Tortilla", { { "character", 2.0f }, { "threshold", -22.0f }, { "knee", 8.0f }, { "attack", 0.008f }, { "autorelease", 1.0f }, { "lowcut", 100.0f } } },
             { "Parallel Quesadilla", { { "threshold", -38.0f }, { "ratio", 10.0f }, { "attack", 0.0002f }, { "release", 0.12f }, { "mix", 0.4f } } },
             { "Flat as a Tortilla", { { "threshold", -14.0f }, { "ratio", 20.0f }, { "knee", 2.0f }, { "attack", 0.0002f }, { "release", 0.08f } } } };
}
} // namespace

class TortilleraProcessor : public ProcessorBase
{
public:
    TortilleraProcessor()
        : ProcessorBase (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                          .withOutput ("Output", juce::AudioChannelSet::stereo()),
                         makeLayout(), makePresets())
    {
    }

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

        engine.set ({ (int) character.load(), threshold.load(), ratio.load(), knee.load(), attack.load(), release.load(),
                      autoRelease.load() > 0.5f, lowCut.load(), autoGain.load() > 0.5f, makeup.load(), mix.load() });
        engine.process (buffer.getWritePointer (0), buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr,
                        buffer.getNumSamples());
        reduction = engine.meterReading();
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Compressor that flattens and glues";
        spec.theme = { juce::Colour (0xff2a2817), juce::Colour (0xff3e3b23), juce::Colour (0xff5fd6b4), juce::Colour (0xffffe6bd) };
        spec.sections = { { "PRESS", { { "character", "Character", 2 }, { "threshold", "Threshold" }, { "ratio", "Ratio" }, { "knee", "Knee" } } },
                          { "TIME", { { "attack", "Attack" }, { "release", "Release" }, { "autorelease", "Auto Release" } } },
                          { "DETECTOR", { { "lowcut", "Low Cut" } }, true },
                          { "OUTPUT", { { "autogain", "Auto Gain" }, { "makeup", "Makeup" }, { "mix", "Mix" } } } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double) { drawPress (g, area); };
        return new Editor (*this, std::move (spec));
    }

private:
    // The press seen from the side. The upper plate is the meter's needle: it
    // comes down with the gain reduction and flattens the ball of masa.
    void drawPress (juce::Graphics& g, juce::Rectangle<float> area) const
    {
        const float db = reduction.load();
        const auto closing = [] (float d) { return 1.0f - std::exp (-juce::jmax (0.0f, d) / 9.0f); };
        const juce::Colour iron (0xffa8a797), dark (0xff69684f), masa (0xffffe6bd), mint (0xff5fd6b4);

        auto readout = area.removeFromBottom (50.0f);
        const float ball = 124.0f, baseY = area.getBottom() - 34.0f, openY = baseY - ball;
        const float left = area.getX() + 34.0f, right = area.getRight() - 14.0f, centre = 0.5f * (left + right);
        const float travel = ball - 12.0f, plate = 14.0f;
        const float plateY = openY + travel * closing (db); // underside of the upper plate

        // Scale: where the plate stops at each amount.
        g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 12.0f, juce::Font::bold)));
        for (int mark : { 0, 3, 6, 10, 20 })
        {
            const float y = openY + travel * closing ((float) mark);
            g.setColour (masa.withAlpha (db + 0.05f >= (float) mark && db > 0.05f ? 1.0f : 0.45f));
            g.drawText (juce::String (mark), juce::Rectangle<float> (area.getX() - 4.0f, y - 8.0f, 22.0f, 16.0f), juce::Justification::centredRight);
            g.fillRect (area.getX() + 22.0f, y - 0.75f, 7.0f, 1.5f);
        }

        // Frame, lever and screw.
        g.setColour (dark);
        g.fillRoundedRectangle (centre - 7.0f, area.getY() + 26.0f, 14.0f, plateY - plate - area.getY() - 22.0f, 4.0f);
        const float turn = 0.45f - 0.9f * closing (db);
        const juce::Point<float> pivot (centre, area.getY() + 26.0f);
        const auto grip = pivot + juce::Point<float> (std::cos (turn), -std::sin (turn)) * 62.0f;
        g.setColour (iron);
        g.drawLine ({ pivot - (grip - pivot) * 0.35f, grip }, 8.0f);
        g.fillEllipse (juce::Rectangle<float> (22.0f, 22.0f).withCentre (pivot));
        g.setColour (mint);
        g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (grip));

        // The masa: a ball that spreads into a tortilla.
        const float height = baseY - plateY, width = ball + (right - left - 6.0f - ball) * (1.0f - (height - 12.0f) / travel);
        const juce::Rectangle<float> dough (centre - 0.5f * width, baseY - height, width, height);
        g.setGradientFill ({ masa, dough.getCentreX(), dough.getY(), masa.darker (0.35f), dough.getCentreX(), dough.getBottom(), false });
        g.fillRoundedRectangle (dough, 0.5f * height);

        // Plates.
        g.setColour (iron);
        g.fillRoundedRectangle (left, plateY - plate, right - left, plate, 5.0f);
        g.fillRoundedRectangle (left, baseY, right - left, plate, 5.0f);
        g.setColour (mint);
        g.fillRect (left + 4.0f, plateY - 3.0f, right - left - 8.0f, 3.0f);
        g.setColour (dark);
        g.fillRoundedRectangle (left + 12.0f, baseY + plate, 16.0f, 14.0f, 3.0f);
        g.fillRoundedRectangle (right - 28.0f, baseY + plate, 16.0f, 14.0f, 3.0f);

        g.setColour (masa);
        g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 24.0f, juce::Font::bold)));
        g.drawText (juce::String (db < 0.05f ? 0.0f : -db, 1) + " dB", readout.removeFromTop (30.0f), juce::Justification::centred);
        g.setColour (masa.withAlpha (0.7f));
        g.setFont (juce::Font (juce::FontOptions ("Avenir Next", 13.0f, juce::Font::plain)));
        g.drawText ("Gain reduction", readout, juce::Justification::centredTop);
    }

    std::atomic<float>&character = value ("character"), &threshold = value ("threshold"), &ratio = value ("ratio"),
                      &knee = value ("knee"), &attack = value ("attack"), &release = value ("release"),
                      &autoRelease = value ("autorelease"), &lowCut = value ("lowcut"), &autoGain = value ("autogain"),
                      &makeup = value ("makeup"), &mix = value ("mix");
    TortilleraEngine engine;
    std::atomic<float> reduction { 0.0f };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::TortilleraProcessor(); }
