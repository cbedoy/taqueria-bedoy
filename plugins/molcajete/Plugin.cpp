#include "MolcajeteEngine.h"
#include "plugin/Editor.h"

namespace taqueria
{
namespace
{
juce::StringArray kitNames()
{
    juce::StringArray names;
    for (const auto& kit : molcajete::kits)
        names.add (kit.name);
    return names;
}

juce::StringArray grooveNames()
{
    juce::StringArray names { "Off" };
    for (const auto& groove : molcajete::grooves)
        names.add (groove.name);
    return names;
}

constexpr int fillBars[] { 0, 2, 4, 8, 16 };
const juce::StringArray fillNames { "Off", "2 Bars", "4 Bars", "8 Bars", "16 Bars" };

// Same order as molcajete::Group.
constexpr const char* levelIds[] { "kick", "snare", "hats", "toms", "cymbals" };

ProcessorBase::Layout makeLayout()
{
    return { param::choice ("kit", "Kit", kitNames(), 0),
             param::integer ("tune", "Tune", -12, 12, 0),
             param::percent ("snap", "Snap", 0.5f),
             param::percent ("decay", "Decay", 0.5f),
             param::percent ("drive", "Drive", 0.5f),
             param::percent ("glue", "Glue", 0.5f),
             param::percent ("room", "Room", 0.5f),
             param::choice ("groove", "Groove", grooveNames(), 1),
             param::choice ("fills", "Fills", fillNames, 3),
             param::percent ("intensity", "Intensity", 0.7f),
             param::percent ("complexity", "Complexity", 0.5f),
             param::percent ("swing", "Swing", 0.0f),
             param::percent ("humanize", "Humanize", 0.3f),
             param::decibels ("kick", "Kick Level", -36.0f, 6.0f, 0.0f),
             param::decibels ("snare", "Snare Level", -36.0f, 6.0f, 0.0f),
             param::decibels ("hats", "Hats Level", -36.0f, 6.0f, 0.0f),
             param::decibels ("toms", "Toms Level", -36.0f, 6.0f, 0.0f),
             param::decibels ("cymbals", "Cymbals Level", -36.0f, 6.0f, 0.0f),
             param::decibels ("output", "Output", -36.0f, 0.0f, -3.0f),
             param::toggle ("appPlay", "App Play (standalone only)", false),
             param::integer ("appTempo", "App Tempo (standalone only)", 60, 240, 130) };
}

float kit (const char* name) { return (float) juce::jmax (0, kitNames().indexOf (name)); }
float groove (const char* name) { return (float) juce::jmax (0, grooveNames().indexOf (name)); }

std::vector<Preset> makePresets()
{
    return { { "Volcanic Breakdown", { { "kit", kit ("Metalcore") }, { "groove", groove ("Metalcore: Syncopated Breakdown") }, { "fills", 2.0f }, { "intensity", 0.9f }, { "complexity", 0.7f }, { "appTempo", 135.0f } } },
             { "Double Habanero", { { "kit", kit ("Metalcore") }, { "groove", groove ("Metalcore: Double Kick") }, { "intensity", 0.8f }, { "humanize", 0.15f }, { "appTempo", 175.0f } } },
             { "Three-Chord Taco", { { "kit", kit ("Punk Rock") }, { "groove", groove ("Punk: Two and Four") }, { "fills", 2.0f }, { "intensity", 0.85f }, { "appTempo", 190.0f } } },
             { "D-Beat Dungeon", { { "kit", kit ("Punk Rock") }, { "groove", groove ("Punk: D-Beat") }, { "drive", 0.75f }, { "humanize", 0.45f }, { "intensity", 0.9f }, { "appTempo", 185.0f } } },
             { "Flannel and Lime", { { "kit", kit ("Alternative Rock") }, { "groove", groove ("Alternative: Driving Eighths") }, { "complexity", 0.6f }, { "appTempo", 128.0f } } },
             { "Stadium Esquites", { { "kit", kit ("Alternative Rock") }, { "groove", groove ("Alternative: Loud Chorus") }, { "intensity", 0.9f }, { "room", 0.7f }, { "appTempo", 140.0f } } },
             { "Grandpa's Vinyl", { { "kit", kit ("Classic Rock") }, { "groove", groove ("Classic Rock: Half-Time Shuffle") }, { "complexity", 0.75f }, { "humanize", 0.5f }, { "intensity", 0.6f }, { "appTempo", 90.0f } } },
             { "Knuckle Torta", { { "kit", kit ("Hardcore") }, { "groove", groove ("Hardcore: Two-Step") }, { "intensity", 0.95f }, { "fills", 2.0f }, { "appTempo", 165.0f } } },
             { "Fog Over Popocatepetl", { { "kit", kit ("Post-Rock") }, { "groove", groove ("Post-Rock: Crescendo") }, { "intensity", 0.65f }, { "room", 0.65f }, { "fills", 4.0f }, { "appTempo", 110.0f } } },
             { "Garage Guacamole", { { "kit", kit ("Garage Rock") }, { "groove", groove ("Garage Rock: Stomp") }, { "humanize", 0.6f }, { "appTempo", 145.0f } } },
             { "Robot Taquero", { { "kit", kit ("Electronic") }, { "groove", groove ("Electronic: Four on the Floor") }, { "humanize", 0.0f }, { "complexity", 0.7f }, { "appTempo", 124.0f } } },
             { "Bring Your Own Beat", { { "kit", kit ("Alternative Rock") }, { "groove", 0.0f } } } };
}

const juce::Colour stone { 0xff6f7480 }, onion { 0xffe06aa8 }, lime { 0xffc9e265 };
} // namespace

class MolcajeteProcessor : public ProcessorBase
{
public:
    MolcajeteProcessor()
        : ProcessorBase (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo()), makeLayout(), makePresets())
    {
        for (size_t i = 0; i < levels.size(); ++i)
            levels[i] = &value (levelIds[i]);
    }

    double getTailLengthSeconds() const override { return 6.0; }

    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        return layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void prepareToPlay (double sampleRate, int) override
    {
        engine.set (settings());
        engine.prepare (sampleRate);
    }
    void reset() override { engine.reset(); }
    void releaseResources() override { shownBeat = -1.0f; }

    // Choosing a preset must not stop the standalone app, and opening it must not start it.
    void setCurrentProgram (int index) override
    {
        const bool wasPlaying = appPlay.load() > 0.5f;
        ProcessorBase::setCurrentProgram (index);
        if (wasPlaying)
            setAppPlay (true);
    }
    void setStateInformation (const void* data, int size) override
    {
        ProcessorBase::setStateInformation (data, size);
        if (wrapperType == wrapperType_Standalone)
            setAppPlay (false);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() < 2 || getSampleRate() <= 0.0)
            return;

        const auto transport = readTransport (buffer.getNumSamples());
        engine.set (settings());
        engine.setTransport (transport);

        int position = 0;
        const auto renderUntil = [&] (int end)
        {
            if (end > position)
                engine.render (buffer.getWritePointer (0, position), buffer.getWritePointer (1, position), end - position,
                               [this] (int group, int, float velocity) { report (group, velocity); });
            position = juce::jmax (position, end);
        };
        for (const auto metadata : midi)
        {
            renderUntil (juce::jlimit (0, buffer.getNumSamples(), metadata.samplePosition));
            const auto m = metadata.getMessage();
            if (m.isNoteOn())
                report (engine.noteOn (m.getNoteNumber(), m.getFloatVelocity()), m.getFloatVelocity());
            else if (m.isAllSoundOff())
                engine.choke();
        }
        renderUntil (buffer.getNumSamples());
        midi.clear();
        shownBeat = transport.playing ? (float) ((transport.beat - transport.barStart) + 4.0 * std::fmod (std::round (transport.barStart / transport.barBeats), 16.0)) : -1.0f;
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        EditorSpec spec;
        spec.tagline = "Drums ground in volcanic stone";
        spec.theme = { juce::Colour (0xff17191e), juce::Colour (0xff252830), onion, lime };
        spec.sections = { { "KIT", { { "kit", "Kit", 2 }, { "tune", "Tune" }, { "snap", "Snap" }, { "decay", "Decay" } } },
                          { "BUS", { { "drive", "Drive" }, { "glue", "Glue" }, { "room", "Room" } }, true },
                          { "GROOVE", { { "groove", "Groove", 3 }, { "fills", "Fills" }, { "intensity", "Intensity" }, { "complexity", "Complexity" }, { "swing", "Swing" }, { "humanize", "Humanize" } } },
                          { "LEVELS", { { "kick", "Kick" }, { "snare", "Snare" }, { "hats", "Hats" }, { "toms", "Toms" }, { "cymbals", "Cymbals" }, { "output", "Output" } } } };
        if (wrapperType == wrapperType_Standalone)
            spec.sections.push_back ({ "APP", { { "appPlay", "Play" }, { "appTempo", "Tempo" } }, true });

        const auto seen = std::make_shared<Seen>();
        for (size_t i = 0; i < seen->counts.size(); ++i)
            seen->counts[i] = hits[i].count.load();
        spec.picture = [this, seen] (juce::Graphics& g, juce::Rectangle<float> area, double seconds)
        {
            auto pattern = area.removeFromBottom (108.0f);
            drawMortar (g, area.withTrimmedBottom (14.0f), seconds, *seen);
            drawPattern (g, pattern);
        };
        return new Editor (*this, std::move (spec));
    }

private:
    // Hits travel from the audio thread to the picture as a count and a velocity.
    struct Hits { std::atomic<unsigned> count { 0 }; std::atomic<float> velocity { 0.0f }; };
    struct Seen { std::array<unsigned, molcajete::numGroups> counts {}; std::array<double, molcajete::numGroups> times {}; };

    void report (int group, float velocity)
    {
        if (group < 0)
            return;
        auto& h = hits[(size_t) group];
        h.velocity = velocity;
        ++h.count;
    }

    void setAppPlay (bool on)
    {
        if (auto* p = parameters.getParameter ("appPlay"))
            p->setValueNotifyingHost (on ? 1.0f : 0.0f);
    }

    molcajete::Transport readTransport (int numSamples)
    {
        molcajete::Transport t;
        if (wrapperType == wrapperType_Standalone)
        {
            t.playing = appPlay.load() > 0.5f;
            t.bpm = appTempo.load();
            t.beat = t.playing ? appBeat : 0.0;
            appBeat = t.beat + (t.playing ? numSamples * t.bpm / (60.0 * getSampleRate()) : 0.0);
            return t;
        }
        if (auto* playHead = getPlayHead())
            if (const auto info = playHead->getPosition())
            {
                t.bpm = info->getBpm().orFallback (120.0);
                if (const auto signature = info->getTimeSignature())
                    if (signature->numerator > 0 && signature->denominator > 0)
                        t.barBeats = 4.0 * signature->numerator / signature->denominator;
                t.barStart = info->getPpqPositionOfLastBarStart().orFallback (0.0);
                if (const auto beat = info->getPpqPosition())
                {
                    t.beat = *beat;
                    t.playing = info->getIsPlaying();
                }
            }
        return t;
    }

    MolcajeteSettings settings() const
    {
        MolcajeteSettings s;
        s.kit = (int) kitChoice.load();
        s.tune = tune.load();
        s.snap = snap.load();
        s.decay = decay.load();
        s.drive = drive.load();
        s.glue = glue.load();
        s.room = room.load();
        for (size_t i = 0; i < levels.size(); ++i)
            s.levelsDb[i] = levels[i]->load();
        s.outputDb = output.load();
        s.groove = { (int) grooveChoice.load(), fillBars[juce::jlimit (0, 4, (int) fills.load())],
                     intensity.load(), complexity.load(), swing.load(), humanize.load() };
        return s;
    }

    // The mortar: the kick drops the pestle, the snare splashes, the hats spark,
    // the toms shake the stone and the cymbals send out rings.
    void drawMortar (juce::Graphics& g, juce::Rectangle<float> area, double seconds, Seen& seen) const
    {
        std::array<float, molcajete::numGroups> glow {}, age {};
        for (size_t i = 0; i < glow.size(); ++i)
        {
            const auto count = hits[i].count.load();
            if (count != seen.counts[i])
            {
                seen.counts[i] = count;
                seen.times[i] = seconds;
            }
            age[i] = (float) juce::jmin (10.0, seconds - seen.times[i]);
            glow[i] = seen.times[i] > 0.0 ? hits[i].velocity.load() * std::exp (-6.0f * age[i]) : 0.0f;
        }
        using namespace molcajete;
        const float cx = area.getCentreX() + 3.0f * glow[tomGroup] * std::sin (60.0f * age[tomGroup]);
        const float rimY = area.getY() + 0.52f * area.getHeight();
        const float half = 0.45f * area.getWidth(), depth = 0.17f * half;
        const float floorY = area.getBottom() - 6.0f;
        const auto rim = juce::Rectangle<float> (2.0f * half, 4.0f * depth).withCentre ({ cx, rimY });

        // Cymbal rings.
        if (glow[cymbalGroup] > 0.01f)
            for (int i = 0; i < 3; ++i)
            {
                const float grow = 1.0f + 0.9f * age[cymbalGroup] + 0.14f * (float) i;
                g.setColour (lime.withAlpha (0.5f * glow[cymbalGroup]));
                g.drawEllipse (rim.withSizeKeepingCentre (rim.getWidth() * grow, rim.getHeight() * grow * 1.3f), 2.0f);
            }

        // Three legs and the bowl.
        g.setColour (stone.darker (0.75f));
        for (float x : { -0.62f, 0.0f, 0.62f })
        {
            juce::Path leg;
            const float top = floorY - 34.0f, y = floorY - (std::abs (x) > 0.1f ? 5.0f : 0.0f);
            leg.addQuadrilateral (cx + x * half - 17.0f, top, cx + x * half + 17.0f, top, cx + x * half + 9.0f, y, cx + x * half - 9.0f, y);
            g.fillPath (leg);
        }
        juce::Path bowl;
        bowl.startNewSubPath (cx - half, rimY);
        bowl.cubicTo (cx - half, floorY - 28.0f, cx - 0.62f * half, floorY - 12.0f, cx, floorY - 12.0f);
        bowl.cubicTo (cx + 0.62f * half, floorY - 12.0f, cx + half, floorY - 28.0f, cx + half, rimY);
        bowl.closeSubPath();
        g.setGradientFill ({ stone.brighter (0.05f + 0.35f * glow[tomGroup]), cx - half, rimY, stone.darker (0.9f), cx + half, floorY, false });
        g.fillPath (bowl);
        {
            // The pores of the stone.
            juce::Graphics::ScopedSaveState saved (g);
            g.reduceClipRegion (bowl);
            juce::Random random (7);
            for (int i = 0; i < 90; ++i)
            {
                const float x = cx + half * (2.0f * random.nextFloat() - 1.0f), y = rimY + (floorY - rimY) * random.nextFloat(), size = 1.5f + 3.5f * random.nextFloat();
                g.setColour ((i % 4 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (i % 4 == 0 ? 0.12f : 0.3f));
                g.fillEllipse (x, y, size, size * 0.75f);
            }
        }
        g.setColour (stone.brighter (0.25f));
        g.fillEllipse (rim);
        g.setColour (juce::Colour (0xff24262c));
        g.fillEllipse (rim.reduced (11.0f, 6.0f));

        // Salsa, with onion and chile.
        const float dip = 4.0f * glow[kickGroup];
        const auto salsa = rim.reduced (20.0f, 11.0f).translated (0.0f, 4.0f + dip);
        g.setColour (juce::Colour (0xff8fae3a).interpolatedWith (lime, glow[snareGroup]));
        g.fillEllipse (salsa);
        for (int i = 0; i < 9; ++i)
        {
            const float angle = 2.4f * (float) i, reach = 0.15f + 0.065f * (float) i;
            const float x = salsa.getCentreX() + reach * 0.62f * salsa.getWidth() * std::cos (angle), y = salsa.getCentreY() + reach * 0.62f * salsa.getHeight() * std::sin (angle);
            g.setColour (i % 3 == 0 ? juce::Colour (0xffd8402f) : onion.withAlpha (0.9f));
            g.drawEllipse (x - 4.0f, y - 2.5f, 8.0f, 5.0f, 1.8f);
        }

        // Splashes from the snare, sparks from the hats.
        if (glow[snareGroup] > 0.01f)
            for (int i = 0; i < 11; ++i)
            {
                const float t = age[snareGroup] * 3.2f, side = ((float) i - 5.0f) / 5.0f;
                const float height = (70.0f + 26.0f * std::sin (4.0f * (float) i)) * (t - t * t);
                g.setColour (lime.withAlpha (juce::jmin (1.0f, 1.6f * glow[snareGroup])));
                g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ cx + side * half * (0.45f + 0.6f * t), rimY - juce::jmax (-10.0f, 1.8f * height) }));
            }
        if (glow[hatGroup] > 0.01f)
            for (int i = 0; i < 7; ++i)
            {
                const auto from = juce::Point<float> (cx - 0.86f * half, rimY - 6.0f);
                const float angle = -1.5f + 0.42f * (float) i, reach = 12.0f + 60.0f * age[hatGroup];
                g.setColour (juce::Colours::white.withAlpha (0.8f * glow[hatGroup]));
                g.drawLine ({ from.getPointOnCircumference (reach, angle), from.getPointOnCircumference (reach + 7.0f, angle) }, 1.8f);
            }

        // The pestle hangs above and lands with the kick.
        const float landed = juce::jmin (1.0f, 1.5f * glow[kickGroup]);
        juce::Path pestle;
        pestle.setUsingNonZeroWinding (true);
        pestle.addRoundedRectangle (-13.0f, -92.0f, 26.0f, 82.0f, 11.0f);
        pestle.addRoundedRectangle (-19.0f, -40.0f, 38.0f, 42.0f, 15.0f);
        const auto place = juce::AffineTransform::rotation (0.38f - 0.16f * landed).translated (cx + 10.0f - 6.0f * landed, rimY - 22.0f * (1.0f - landed) + 10.0f);
        g.setColour (stone.brighter (0.12f + 0.4f * landed));
        g.fillPath (pestle, place);
    }

    // The bar being played: one row per part of the kit.
    void drawPattern (juce::Graphics& g, juce::Rectangle<float> area) const
    {
        const int index = (int) grooveChoice.load() - 1;
        const bool hasGroove = juce::isPositiveAndBelow (index, molcajete::numGrooves);
        const auto& shown = molcajete::grooves[hasGroove ? index : 0];
        const int steps = 4 * shown.stepsPerBeat;
        const float beat = shownBeat.load();
        const int bar = beat >= 0.0f ? (int) (beat / 4.0f) % molcajete::barsOf (shown) : 0;
        const int now = beat >= 0.0f ? (int) (std::fmod (beat, 4.0f) * (float) shown.stepsPerBeat) : -1;
        const float width = area.getWidth() / (float) steps, height = area.getHeight() / 5.0f;
        constexpr int rowOrder[] { molcajete::cymbalGroup, molcajete::hatGroup, molcajete::tomGroup, molcajete::snareGroup, molcajete::kickGroup };

        for (int row = 0; row < 5; ++row)
            for (int step = 0; step < steps; ++step)
            {
                char symbol = '.';
                if (hasGroove)
                    for (const auto& lane : shown.lanes)
                        if (! lane.steps.empty() && molcajete::groupOf (lane.note) == rowOrder[row])
                            if (const char c = lane.steps[(size_t) (bar * steps + step) % lane.steps.size()]; c != '.')
                                symbol = c;
                const auto cell = juce::Rectangle<float> (area.getX() + (float) step * width, area.getY() + (float) row * height, width, height).reduced (1.5f, 4.0f);
                const float strength = symbol == 'X' ? 1.0f : symbol == 'x' ? 0.75f : symbol == '.' ? 0.0f : 0.35f;
                g.setColour (juce::Colours::white.withAlpha (step % shown.stepsPerBeat == 0 ? 0.11f : 0.06f));
                g.fillRoundedRectangle (cell, 2.5f);
                if (strength > 0.0f)
                {
                    g.setColour (onion.withAlpha (strength));
                    g.fillRoundedRectangle (cell, 2.5f);
                }
                if (hasGroove && step == now)
                {
                    g.setColour (lime.withAlpha (strength > 0.0f ? 1.0f : 0.25f));
                    g.fillRoundedRectangle (cell, 2.5f);
                }
            }
    }

    std::atomic<float>&kitChoice = value ("kit"), &tune = value ("tune"), &snap = value ("snap"), &decay = value ("decay"),
                      &drive = value ("drive"), &glue = value ("glue"), &room = value ("room"), &grooveChoice = value ("groove"),
                      &fills = value ("fills"), &intensity = value ("intensity"), &complexity = value ("complexity"),
                      &swing = value ("swing"), &humanize = value ("humanize"), &output = value ("output"),
                      &appPlay = value ("appPlay"), &appTempo = value ("appTempo");
    std::array<std::atomic<float>*, molcajete::numGroups> levels {};
    MolcajeteEngine engine;
    double appBeat = 0.0;
    std::array<Hits, molcajete::numGroups> hits;
    std::atomic<float> shownBeat { -1.0f }; // bar (modulo 16) times four, plus the beat within it
};
} // namespace taqueria

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new taqueria::MolcajeteProcessor(); }
