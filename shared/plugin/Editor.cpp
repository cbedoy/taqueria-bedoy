#include "Editor.h"
#include "Signature.h"

namespace taqueria
{
namespace
{
constexpr int margin = 20, headerHeight = 64, footerHeight = 34, pictureWidth = 230;
constexpr int cellWidth = 92, rowHeight = 134, sectionTitleHeight = 24, panelPadding = 10, gap = 10;

juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions ("Avenir Next", height, bold ? juce::Font::bold : juce::Font::plain));
}
} // namespace

Look::Look (const Theme& t) : theme (t)
{
    setColour (juce::Slider::textBoxTextColourId, t.text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, t.text);
    setColour (juce::ComboBox::backgroundColourId, t.background);
    setColour (juce::ComboBox::outlineColourId, t.accent.withAlpha (0.5f));
    setColour (juce::ComboBox::textColourId, t.text);
    setColour (juce::ComboBox::arrowColourId, t.accent);
    setColour (juce::PopupMenu::backgroundColourId, t.panel);
    setColour (juce::PopupMenu::textColourId, t.text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, t.accent);
    setColour (juce::PopupMenu::highlightedTextColourId, t.background);
    setColour (juce::HyperlinkButton::textColourId, t.text.withAlpha (0.85f));
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float position, float start, float end, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto centre = area.getCentre();
    const float angle = start + position * (end - start);
    const auto stroke = juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track, filled;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, end, true);
    g.setColour (theme.text.withAlpha (0.12f));
    g.strokePath (track, stroke);

    const auto& range = slider.getNormalisableRange();
    const float zero = range.start < 0.0 && range.end > 0.0 ? (float) range.convertTo0to1 (0.0) : 0.0f;
    filled.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start + zero * (end - start), angle, true);
    g.setColour (theme.accent);
    g.strokePath (filled, stroke);

    g.setColour (theme.background.brighter (slider.isMouseOverOrDragging() ? 0.22f : 0.12f));
    g.fillEllipse (juce::Rectangle<float> (2.0f * radius - 12.0f, 2.0f * radius - 12.0f).withCentre (centre));
    g.setColour (theme.highlight);
    g.drawLine ({ centre.getPointOnCircumference (radius * 0.32f, angle), centre.getPointOnCircumference (radius * 0.68f, angle) }, 3.0f);
}

void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool over, bool)
{
    const auto area = juce::Rectangle<float> (44.0f, 24.0f).withCentre (button.getLocalBounds().toFloat().getCentre());
    const bool on = button.getToggleState();
    g.setColour (on ? theme.accent : theme.text.withAlpha (over ? 0.22f : 0.14f));
    g.fillRoundedRectangle (area, 12.0f);
    g.setColour (on ? theme.background : theme.text);
    g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ on ? area.getRight() - 12.0f : area.getX() + 12.0f, area.getCentreY() }));
}

// One labelled control. The widget depends on the parameter's type.
struct Editor::Knob : juce::Component
{
    using State = juce::AudioProcessorValueTreeState;

    Knob (State& state, const EditorSpec::Control& control)
    {
        auto* parameter = state.getParameter (control.id);
        jassert (parameter != nullptr);

        label.setText (control.label, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (font (13.5f, true));
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);

        if (auto* choices = dynamic_cast<juce::AudioParameterChoice*> (parameter))
        {
            auto box = std::make_unique<juce::ComboBox>();
            box->addItemList (choices->choices, 1);
            comboAttachment = std::make_unique<State::ComboBoxAttachment> (state, control.id, *box);
            widget = std::move (box);
        }
        else if (dynamic_cast<juce::AudioParameterBool*> (parameter) != nullptr)
        {
            auto button = std::make_unique<juce::ToggleButton>();
            buttonAttachment = std::make_unique<State::ButtonAttachment> (state, control.id, *button);
            widget = std::move (button);
        }
        else
        {
            auto slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            // Set here because the text box is created before the editor's look applies.
            slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, cellWidth - 8, 18);
            sliderAttachment = std::make_unique<State::SliderAttachment> (state, control.id, *slider);
            slider->setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
            isSlider = true;
            widget = std::move (slider);
        }
        widget->setTitle (parameter->getName (64)); // for screen readers
        addAndMakeVisible (*widget);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        label.setBounds (area.removeFromTop (20));
        widget->setBounds (isSlider ? area : area.withSizeKeepingCentre (area.getWidth() - 8, 28).translated (0, -8));
    }

    juce::Label label;
    std::unique_ptr<juce::Component> widget;
    // Declared after the widget so that they detach before it goes away.
    std::unique_ptr<State::SliderAttachment> sliderAttachment;
    std::unique_ptr<State::ComboBoxAttachment> comboAttachment;
    std::unique_ptr<State::ButtonAttachment> buttonAttachment;
    bool isSlider = false;
};

Editor::Editor (ProcessorBase& p, EditorSpec s)
    : AudioProcessorEditor (p), owner (p), spec (std::move (s)), look (spec.theme),
      signature (signature::text(), juce::URL (signature::url))
{
    setLookAndFeel (&look);

    for (int i = 0; i < owner.getNumPrograms(); ++i)
        presetMenu.addItem (owner.getProgramName (i), i + 1);
    presetMenu.setSelectedId (owner.getCurrentProgram() + 1, juce::dontSendNotification);
    presetMenu.setTitle ("Preset");
    presetMenu.onChange = [this] { owner.setCurrentProgram (presetMenu.getSelectedId() - 1); };
    addAndMakeVisible (presetMenu);

    signature.setFont (font (14.0f), false, juce::Justification::centredRight);
    signature.setTooltip ({});
    addAndMakeVisible (signature);

    // Lay the sections out in rows, then stretch each row's last panel to the edge.
    const int left = margin + pictureWidth + margin;
    int row = -1, x = left, right = left;
    for (const auto& section : spec.sections)
    {
        if (row < 0 || ! section.besidePrevious)
        {
            ++row;
            x = left;
        }
        int cells = 0;
        auto& panel = panels.emplace_back();
        panel.name = section.name;
        for (const auto& control : section.controls)
        {
            auto& knob = *panel.knobs.emplace_back (std::make_unique<Knob> (owner.parameters, control));
            knob.setBounds (x + panelPadding + cells * cellWidth, headerHeight + row * rowHeight + sectionTitleHeight,
                            control.cells * cellWidth, rowHeight - gap - sectionTitleHeight - 4);
            addAndMakeVisible (knob);
            cells += control.cells;
        }
        panel.bounds = { x, headerHeight + row * rowHeight, 2 * panelPadding + cells * cellWidth, rowHeight - gap };
        x = panel.bounds.getRight() + gap;
        right = juce::jmax (right, panel.bounds.getRight());
    }
    for (size_t i = 0; i < panels.size(); ++i)
        if (i + 1 == panels.size() || panels[i + 1].bounds.getY() != panels[i].bounds.getY())
            panels[i].bounds.setRight (right);

    pictureArea = { margin, headerHeight, pictureWidth, (row + 1) * rowHeight - gap };
    setSize (right + margin, headerHeight + (row + 1) * rowHeight + footerHeight);
    startTimerHz (30);
}

Editor::~Editor() { setLookAndFeel (nullptr); }

void Editor::paint (juce::Graphics& g)
{
    const auto& t = spec.theme;
    g.fillAll (t.background);

    auto header = getLocalBounds().removeFromTop (headerHeight).reduced (margin, 0);
    const auto titleFont = font (32.0f, true);
    g.setColour (t.highlight);
    g.setFont (titleFont);
    g.drawText (owner.getName(), header, juce::Justification::centredLeft);
    header.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (titleFont, owner.getName()) + 14);
    g.setColour (t.text.withAlpha (0.75f));
    g.setFont (font (14.5f));
    g.drawText (spec.tagline, header.withTrimmedTop (7), juce::Justification::centredLeft);

    g.setColour (t.panel);
    g.fillRoundedRectangle (pictureArea.toFloat(), 12.0f);
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (pictureArea);
        spec.picture (g, pictureArea.toFloat().reduced (12.0f), juce::Time::getMillisecondCounterHiRes() * 0.001);
    }

    for (const auto& panel : panels)
    {
        g.setColour (t.panel);
        g.fillRoundedRectangle (panel.bounds.toFloat(), 12.0f);
        g.setColour (t.accent);
        g.setFont (font (13.0f, true));
        g.drawText (panel.name, panel.bounds.reduced (14, 4).removeFromTop (18), juce::Justification::centredLeft);
    }
}

void Editor::resized()
{
    presetMenu.setBounds (getWidth() - margin - 190, 18, 190, 28);
    signature.setBounds (getWidth() - margin - 200, getHeight() - footerHeight, 200, footerHeight - 6);
}

void Editor::timerCallback()
{
    // The host can change the preset too.
    if (! presetMenu.isPopupActive())
        presetMenu.setSelectedId (owner.getCurrentProgram() + 1, juce::dontSendNotification);
    repaint (pictureArea);
}
} // namespace taqueria
