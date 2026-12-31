#include "ProcessorBase.h"

namespace taqueria
{
ProcessorBase::ProcessorBase (const BusesProperties& buses, Layout layout, std::vector<Preset> factoryPresets)
    : AudioProcessor (buses),
      parameters (*this, nullptr, "TaqueriaState", std::move (layout)),
      presets (std::move (factoryPresets))
{
    presets.insert (presets.begin(), { "Default", {} });
}

void ProcessorBase::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets.size()))
        return;

    currentPreset = index;
    const auto& preset = presets[(size_t) index];
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            float target = ranged->getDefaultValue();
            for (const auto& [id, v] : preset.values)
                if (ranged->paramID == id)
                    target = ranged->convertTo0to1 (v);
            ranged->setValueNotifyingHost (target);
        }
}

const juce::String ProcessorBase::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets.size()) ? presets[(size_t) index].name : juce::String();
}

void ProcessorBase::getStateInformation (juce::MemoryBlock& destination)
{
    auto state = parameters.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destination);
}

void ProcessorBase::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    currentPreset = juce::jlimit (0, (int) presets.size() - 1, (int) state.getProperty ("preset", 0));
    parameters.replaceState (state);
}

namespace param
{
using FloatParam = juce::AudioParameterFloat;
using Attributes = juce::AudioParameterFloatAttributes;

static juce::NormalisableRange<float> skewed (float min, float max)
{
    juce::NormalisableRange<float> range (min, max);
    range.setSkewForCentre (std::sqrt (min * max));
    return range;
}

Ptr percent (const char* id, const char* name, float defaultValue, float max)
{
    return std::make_unique<FloatParam> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, max), defaultValue,
        Attributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
                    .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue() / 100.0f; }));
}

Ptr hertz (const char* id, const char* name, float min, float max, float defaultValue)
{
    return std::make_unique<FloatParam> (juce::ParameterID { id, 1 }, name, skewed (min, max), defaultValue,
        Attributes().withStringFromValueFunction ([] (float v, int)
                    {
                        if (v >= 1000.0f) return juce::String (v / 1000.0f, 1) + " kHz";
                        return juce::String (v, v < 20.0f ? 2 : 0) + " Hz";
                    })
                    .withValueFromStringFunction ([] (const juce::String& s)
                    { return s.getFloatValue() * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); }));
}

Ptr seconds (const char* id, const char* name, float min, float max, float defaultValue)
{
    return std::make_unique<FloatParam> (juce::ParameterID { id, 1 }, name, skewed (min, max), defaultValue,
        Attributes().withStringFromValueFunction ([] (float v, int)
                    {
                        if (v >= 1.0f) return juce::String (v, 2) + " s";
                        return juce::String (juce::roundToInt (v * 1000.0f)) + " ms";
                    })
                    .withValueFromStringFunction ([] (const juce::String& s)
                    { return s.getFloatValue() * (s.containsIgnoreCase ("ms") ? 0.001f : 1.0f); }));
}

Ptr decibels (const char* id, const char* name, float min, float max, float defaultValue)
{
    return std::make_unique<FloatParam> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (min, max), defaultValue,
        Attributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; }));
}

Ptr integer (const char* id, const char* name, int min, int max, int defaultValue)
{
    return std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, min, max, defaultValue);
}

Ptr choice (const char* id, const char* name, juce::StringArray options, int defaultIndex)
{
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, std::move (options), defaultIndex);
}

Ptr toggle (const char* id, const char* name, bool defaultValue)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, defaultValue);
}
} // namespace param
} // namespace taqueria
