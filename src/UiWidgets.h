#pragma once
#include "UiTheme.h"

namespace zoe::ui
{
// A row of joined buttons, one of which is chosen.
class Segmented final : public juce::Component
{
public:
    explicit Segmented (const juce::String& title);
    void setOptions (const juce::StringArray& names, juce::Colour accent);
    void setSelected (int);
    void setTooltip (const juce::String&);
    int getSelected() const { return selected; }
    int idealWidth() const;
    void resized() override;

    std::function<void (int)> onChange;

private:
    juce::OwnedArray<juce::TextButton> buttons;
    int selected = -1;
    juce::String tooltip;
};

// A rotary knob with its name above and its value below.
class Knob final : public juce::Component
{
public:
    enum class Size { regular, small };
    explicit Knob (Size = Size::regular);

    void setLabel (const juce::String& name, const juce::String& tooltip);
    void setAccent (juce::Colour);
    void paint (juce::Graphics&) override;
    void resized() override;

    juce::Slider slider;
    std::function<juce::String (double)> format = [] (double v) { return juce::String (v, 1); };

private:
    Size size;
    juce::String label;
};

// A text button with a plain accessible title.
std::unique_ptr<juce::TextButton> makeButton (const juce::String& text, const juce::String& title, const juce::String& tooltip);
}
