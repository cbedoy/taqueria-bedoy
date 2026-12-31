// Built once per plugin. Exercises the real processor and editor and, with
// `--export <folder>`, writes what the website documents: <slug>.json and <slug>.png.
#include "plugin/ProcessorBase.h"

#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    if (! ok)
    {
        ++failures;
        std::printf ("FAIL %s: %s\n", JucePlugin_Name, what.toRawUTF8());
    }
}

// Opens the editor and closes it the way a host does.
struct ScopedEditor
{
    explicit ScopedEditor (juce::AudioProcessor& p) : processor (p), editor (p.createEditorAndMakeActive()) {}
    ~ScopedEditor()
    {
        if (editor != nullptr)
            processor.editorBeingDeleted (editor.get());
    }
    juce::AudioProcessor& processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
};

struct FakeTransport : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (120.0);
        info.setPpqPosition (beat);
        info.setIsPlaying (true);
        return info;
    }
    double beat = 0.0;
};

static void run (juce::AudioProcessor& p, double sampleRate, int blockSize)
{
    FakeTransport transport;
    p.setPlayHead (&transport);
    p.setRateAndBufferSizeDetails (sampleRate, blockSize);
    p.prepareToPlay (sampleRate, blockSize);

    const int channels = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    float peak = 0.0f;
    bool finite = true;
    int notes = 0;
    juce::Random random (1);

    for (int done = 0; done < (int) (2.0 * sampleRate); done += blockSize)
    {
        juce::AudioBuffer<float> buffer (channels, blockSize);
        juce::MidiBuffer midi;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (c, i, random.nextFloat() - 0.5f);
        if (done == 0 && JucePlugin_IsSynth)
            midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.9f), 0);

        p.processBlock (buffer, midi);
        transport.beat += blockSize * 2.0 / sampleRate;
        notes += midi.getNumEvents();
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < blockSize; ++i)
            {
                const float x = buffer.getSample (c, i);
                finite = finite && std::isfinite (x);
                peak = juce::jmax (peak, std::abs (x));
            }
    }
    const auto where = p.getProgramName (p.getCurrentProgram()) + " at " + juce::String (sampleRate);
    check (finite, "output is finite, " + where);
    if (p.isMidiEffect())
        check (notes > 4, "generates notes, " + where);
    else
        check (peak > 0.001f && peak < 8.0f, "output level " + juce::String (peak) + ", " + where);
    p.setPlayHead (nullptr);
    p.releaseResources();
}

static void exportDocs (taqueria::ProcessorBase& p, const juce::File& folder)
{
    const juce::String slug = juce::String (JucePlugin_Name).toLowerCase();
    auto* root = new juce::DynamicObject();
    juce::var json (root);
    root->setProperty ("name", JucePlugin_Name);
    root->setProperty ("slug", slug);
    root->setProperty ("description", JucePlugin_Desc);
    root->setProperty ("version", JucePlugin_VersionString);
    root->setProperty ("kind", p.isMidiEffect() ? "Generator" : (JucePlugin_IsSynth ? "Instrument" : "Effect"));

    juce::Array<juce::var> parameters, presets;
    p.setCurrentProgram (0);
    for (auto* parameter : p.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", ranged->paramID);
            o->setProperty ("name", ranged->getName (64));
            o->setProperty ("default", ranged->getText (ranged->getDefaultValue(), 64));
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (ranged))
                o->setProperty ("choices", juce::var (choice->choices));
            else if (dynamic_cast<juce::AudioParameterBool*> (ranged) == nullptr)
            {
                o->setProperty ("min", ranged->getText (0.0f, 64));
                o->setProperty ("max", ranged->getText (1.0f, 64));
            }
            parameters.add (juce::var (o));
        }
    for (int i = 0; i < p.getNumPrograms(); ++i)
        presets.add (p.getProgramName (i));
    root->setProperty ("parameters", parameters);
    root->setProperty ("presets", presets);

    check (folder.createDirectory().wasOk(), "export folder exists");
    check (folder.getChildFile (slug + ".json").replaceWithText (juce::JSON::toString (json) + "\n", false, false, "\n"), "wrote JSON");

    const ScopedEditor scoped (p);
    const auto& editor = scoped.editor;
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    const auto file = folder.getChildFile (slug + ".png");
    file.deleteFile();
    juce::FileOutputStream stream (file);
    check (stream.openedOk() && juce::PNGImageFormat().writeImageToStream (image, stream), "wrote screenshot");
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const std::unique_ptr<juce::AudioProcessor> created (createPluginFilter());
    auto* p = dynamic_cast<taqueria::ProcessorBase*> (created.get());
    if (p == nullptr)
        return 1;

    for (int preset = 0; preset < p->getNumPrograms(); ++preset)
    {
        p->setCurrentProgram (preset);
        for (double sampleRate : { 44100.0, 96000.0 })
            run (*p, sampleRate, 512);
    }
    run (*p, 48000.0, 1);

    // Saved state survives a round trip into a new instance.
    p->setCurrentProgram (p->getNumPrograms() - 1);
    p->getParameters()[0]->setValueNotifyingHost (0.25f);
    juce::MemoryBlock state;
    p->getStateInformation (state);
    const std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
    other->setStateInformation (state.getData(), (int) state.getSize());
    for (int i = 0; i < p->getParameters().size(); ++i)
        check (std::abs (p->getParameters()[i]->getValue() - other->getParameters()[i]->getValue()) < 1.0e-4f,
               "state restores " + p->getParameters()[i]->getName (64));
    check (other->getCurrentProgram() == p->getCurrentProgram(), "state restores the preset name");

    {
        const ScopedEditor scoped (*p);
        check (scoped.editor != nullptr && scoped.editor->getWidth() > 0, "editor opens");
    }

    if (argc == 3 && juce::String (argv[1]) == "--export")
        exportDocs (*p, juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[2])));

    if (failures == 0)
        std::printf ("%s: all plugin checks passed\n", JucePlugin_Name);
    return failures == 0 ? 0 : 1;
}
