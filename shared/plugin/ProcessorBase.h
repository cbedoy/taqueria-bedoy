// What every plugin has in common: parameters, factory presets and saved state.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <vector>

namespace taqueria
{
// Values are in real units (Hz, dB, ...). Anything not listed uses its default.
struct Preset
{
    juce::String name;
    std::vector<std::pair<const char*, float>> values;
};

class ProcessorBase : public juce::AudioProcessor
{
public:
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    // The first preset is always "Default", added automatically.
    ProcessorBase (const BusesProperties&, Layout, std::vector<Preset>);

    juce::AudioProcessorValueTreeState parameters;

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return JucePlugin_WantsMidiInput; }
    bool producesMidi() const override { return JucePlugin_ProducesMidiOutput; }
    bool isMidiEffect() const override { return JucePlugin_IsMidiEffect; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool hasEditor() const override { return true; }
    void releaseResources() override {}

    int getNumPrograms() override { return (int) presets.size(); }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

protected:
    // Audio-thread access to a parameter's current value, in real units.
    std::atomic<float>& value (const char* id) { return *parameters.getRawParameterValue (id); }

private:
    std::vector<Preset> presets;
    std::atomic<int> currentPreset { 0 };
};

// Parameter helpers, so that units read the same in the editor and in the host.
namespace param
{
using Ptr = std::unique_ptr<juce::RangedAudioParameter>;
Ptr percent (const char* id, const char* name, float defaultValue, float max = 1.0f);
Ptr hertz (const char* id, const char* name, float min, float max, float defaultValue);
Ptr seconds (const char* id, const char* name, float min, float max, float defaultValue);
Ptr decibels (const char* id, const char* name, float min, float max, float defaultValue);
Ptr integer (const char* id, const char* name, int min, int max, int defaultValue);
Ptr choice (const char* id, const char* name, juce::StringArray options, int defaultIndex);
Ptr toggle (const char* id, const char* name, bool defaultValue);
} // namespace param
} // namespace taqueria
