// One editor for the whole series. Each plugin describes its sections, its
// colours and an animated picture; the layout, knobs and signature are shared.
#pragma once

#include "ProcessorBase.h"

#include <functional>

namespace taqueria
{
struct Theme
{
    juce::Colour background, panel, accent, highlight, text { 0xfff5ead8 };
};

struct EditorSpec
{
    struct Control { const char* id; const char* label; int cells = 1; };
    struct Section { const char* name; std::vector<Control> controls; bool besidePrevious = false; };

    juce::String tagline;
    Theme theme;
    std::vector<Section> sections; // each starts a new row unless besidePrevious
    std::function<void (juce::Graphics&, juce::Rectangle<float>, double seconds)> picture;
};

class Look : public juce::LookAndFeel_V4
{
public:
    explicit Look (const Theme&);
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;

private:
    Theme theme;
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    Editor (ProcessorBase&, EditorSpec);
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob;
    void timerCallback() override;

    ProcessorBase& owner;
    EditorSpec spec;
    Look look;
    juce::ComboBox presetMenu;
    juce::HyperlinkButton signature;
    struct Panel { juce::String name; juce::Rectangle<int> bounds; std::vector<std::unique_ptr<Knob>> knobs; };
    std::vector<Panel> panels;
    juce::Rectangle<int> pictureArea;
};
} // namespace taqueria
