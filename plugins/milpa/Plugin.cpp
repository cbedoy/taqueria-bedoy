#include "MilpaEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
const juce::StringArray notes { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
// Same order as MilpaEngine::scales().
const juce::StringArray scaleNames { "Major", "Minor", "Dorian", "Phrygian", "Harmonic Minor", "Minor Pentatonic", "Major Pentatonic" };
const juce::StringArray rates { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
constexpr double rateBeats[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };

ProcessorBase::Layout makeLayout()
{
    return { param::integer ("cornPulses", "Corn Pulses", 0, 16, 5),
             param::integer ("cornSteps", "Corn Steps", 1, 16, 16),
             param::integer ("cornOctave", "Corn Octave", -3, 3, -1),
             param::integer ("beansPulses", "Beans Pulses", 0, 16, 7),
             param::integer ("beansSteps", "Beans Steps", 1, 16, 12),
             param::integer ("beansOctave", "Beans Octave", -3, 3, 1),
             param::integer ("squashPulses", "Squash Pulses", 0, 16, 2),
             param::integer ("squashSteps", "Squash Steps", 1, 16, 16),
             param::integer ("squashOctave", "Squash Octave", -3, 3, 0),
             param::choice ("root", "Root", notes, 0),
             param::choice ("scale", "Scale", scaleNames, 1),
             param::choice ("rate", "Rate", rates, 3),
             param::percent ("gate", "Gate", 0.6f),
             param::integer ("seed", "Seed", 1, 999, 1),
             param::percent ("mutation", "Mutation", 0.1f) };
}

std::vector<Preset> makePresets()
{
    return { { "Slow Harvest", { { "rate", 1.0f }, { "cornPulses", 2.0f }, { "beansPulses", 3.0f }, { "beansSteps", 8.0f }, { "squashPulses", 1.0f }, { "gate", 0.95f }, { "scale", 2.0f } } },
             { "Tresillo", { { "cornPulses", 3.0f }, { "cornSteps", 8.0f }, { "beansPulses", 5.0f }, { "beansSteps", 8.0f }, { "squashPulses", 1.0f }, { "scale", 5.0f }, { "mutation", 0.05f } } },
             { "Three Against Four", { { "cornPulses", 4.0f }, { "beansPulses", 3.0f }, { "beansSteps", 12.0f }, { "squashPulses", 3.0f }, { "squashSteps", 14.0f }, { "scale", 6.0f } } },
             { "Acid Rain", { { "cornPulses", 11.0f }, { "beansPulses", 0.0f }, { "squashPulses", 0.0f }, { "gate", 0.4f }, { "scale", 3.0f }, { "mutation", 0.3f }, { "seed", 7.0f } } },
             { "Wild Field", { { "cornPulses", 7.0f }, { "cornSteps", 15.0f }, { "beansPulses", 9.0f }, { "beansSteps", 13.0f }, { "squashPulses", 3.0f }, { "squashSteps", 11.0f }, { "mutation", 0.8f }, { "scale", 4.0f } } } };
}

constexpr const char* laneIds[3][3] { { "cornPulses", "cornSteps", "cornOctave" },
                                      { "beansPulses", "beansSteps", "beansOctave" },
                                      { "squashPulses", "squashSteps", "squashOctave" } };
} // namespace

class MilpaProcessor : public ProcessorBase
{
public:
    MilpaProcessor() : ProcessorBase (BusesProperties(), makeLayout(), makePresets())
    {
        for (size_t lane = 0; lane < 3; ++lane)
            for (size_t i = 0; i < 3; ++i)
                laneValues[lane][i] = &value (laneIds[lane][i]);
    }

    void prepareToPlay (double, int) override { engine.reset(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const int numSamples = buffer.getNumSamples();
        const double sampleRate = getSampleRate();
        if (sampleRate <= 0.0)
            return;

        // The app on its own has no transport, so it plays continuously at 120 BPM.
        bool playing = wrapperType == wrapperType_Standalone;
        double bpm = 120.0, beat = freeRunningBeat;
        if (! playing)
            if (auto* playHead = getPlayHead())
                if (const auto position = playHead->getPosition())
                {
                    bpm = position->getBpm().orFallback (120.0);
                    if (const auto ppq = position->getPpqPosition())
                    {
                        beat = *ppq;
                        playing = position->getIsPlaying();
                    }
                }

        const auto s = settings();
        engine.process (s, playing, beat, bpm, sampleRate, numSamples, [&midi] (int offset, bool on, int note, float velocity)
        {
            midi.addEvent (on ? juce::MidiMessage::noteOn (1, note, velocity) : juce::MidiMessage::noteOff (1, note), offset);
        });
        freeRunningBeat = beat + numSamples * bpm / (60.0 * sampleRate);
        shownStep = playing ? (int) std::floor (beat / s.stepBeats) : -1;
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Three rhythms growing together";
        spec.theme = { juce::Colour (0xff10201a), juce::Colour (0xff1a3027), juce::Colour (0xff7cc46b), juce::Colour (0xffffd65a) };
        spec.sections = { { "CORN (BASS)", { { "cornPulses", "Pulses" }, { "cornSteps", "Steps" }, { "cornOctave", "Octave" } } },
                          { "KEY", { { "root", "Root" }, { "scale", "Scale", 2 } }, true },
                          { "BEANS (MELODY)", { { "beansPulses", "Pulses" }, { "beansSteps", "Steps" }, { "beansOctave", "Octave" } } },
                          { "RHYTHM", { { "rate", "Rate" }, { "gate", "Gate" } }, true },
                          { "SQUASH (LONG NOTES)", { { "squashPulses", "Pulses" }, { "squashSteps", "Steps" }, { "squashOctave", "Octave" } } },
                          { "CHANCE", { { "seed", "Seed" }, { "mutation", "Mutation" } }, true } };
        spec.picture = [this] (juce::Graphics& g, juce::Rectangle<float> area, double) { drawField (g, area); };
        return new Editor (*this, std::move (spec));
    }

private:
    MilpaSettings settings() const
    {
        MilpaSettings s;
        for (size_t lane = 0; lane < 3; ++lane)
            s.lanes[lane] = { (int) laneValues[lane][0]->load(), (int) laneValues[lane][1]->load(), (int) laneValues[lane][2]->load() };
        s.root = (int) root.load();
        s.scale = (int) scale.load();
        s.stepBeats = rateBeats[juce::jlimit (0, 5, (int) rate.load())];
        s.gate = gate.load();
        s.seed = (int) seed.load();
        s.mutation = mutation.load();
        return s;
    }

    // One ring per lane: big dots are pulses, the playing step lights up.
    void drawField (juce::Graphics& g, juce::Rectangle<float> area) const
    {
        const auto s = settings();
        const juce::Colour colours[] { juce::Colour (0xffffd65a), juce::Colour (0xffc4573a), juce::Colour (0xfff2954a) };
        const float outer = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 10.0f;
        const auto centre = area.getCentre();

        for (int lane = 0; lane < 3; ++lane)
        {
            const auto& l = s.lanes[(size_t) lane];
            const float radius = outer * (1.0f - 0.3f * (float) lane);
            g.setColour (colours[lane].withAlpha (0.18f));
            g.drawEllipse (juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre), 1.5f);

            const int step = shownStep.load();
            for (int i = 0; i < l.steps; ++i)
            {
                const bool hit = euclidHit (l.pulses, l.steps, i);
                const bool now = step >= 0 && step % l.steps == i;
                const float size = (hit ? 14.0f : 5.0f) + (now ? 5.0f : 0.0f);
                const auto dot = centre.getPointOnCircumference (radius, juce::MathConstants<float>::twoPi * (float) i / (float) l.steps);
                g.setColour (now ? juce::Colours::white : colours[lane].withAlpha (hit ? 1.0f : 0.45f));
                g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (dot));
            }
        }
    }

    std::atomic<float>*laneValues[3][3] {};
    std::atomic<float>&root = value ("root"), &scale = value ("scale"), &rate = value ("rate"), &gate = value ("gate"),
                      &seed = value ("seed"), &mutation = value ("mutation");
    MilpaEngine engine;
    double freeRunningBeat = 0.0;
    std::atomic<int> shownStep { -1 };
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::MilpaProcessor(); }
