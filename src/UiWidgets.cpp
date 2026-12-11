#include "UiWidgets.h"

namespace zoe::ui
{
Segmented::Segmented (const juce::String& title)
{
    setTitle (title);
    setAccessible (true);
    setFocusContainerType (FocusContainerType::focusContainer);
}

void Segmented::setOptions (const juce::StringArray& names, juce::Colour accent)
{
    buttons.clear();
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = buttons.add (std::make_unique<juce::TextButton> (names[i]));
        b->setTitle (names[i]);
        b->setTooltip (tooltip);
        b->setColour (juce::TextButton::buttonOnColourId, accent);
        b->setColour (juce::TextButton::textColourOnId, colour::ink);
        b->setColour (juce::TextButton::textColourOffId, colour::muted);
        b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < names.size() ? juce::Button::ConnectedOnRight : 0));
        b->setToggleState (i == selected, juce::dontSendNotification);
        b->onClick = [this, i]
        {
            if (i == selected)
                return;
            setSelected (i);
            if (onChange)
                onChange (i);
        };
        addAndMakeVisible (b);
    }
    resized();
}

void Segmented::setSelected (int index)
{
    selected = index;
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, juce::dontSendNotification);
}

void Segmented::setTooltip (const juce::String& text)
{
    tooltip = text;
    for (auto* b : buttons)
        b->setTooltip (text);
}

int Segmented::idealWidth() const
{
    int total = 0;
    for (auto* b : buttons)
        total += juce::GlyphArrangement::getStringWidthInt (font (Weight::bold, 14.0f), b->getButtonText()) + 22;
    return total;
}

void Segmented::resized()
{
    if (buttons.isEmpty())
        return;
    std::vector<float> widths;
    float total = 0;
    for (auto* b : buttons)
        total += widths.emplace_back (static_cast<float> (juce::GlyphArrangement::getStringWidthInt (font (Weight::bold, 14.0f), b->getButtonText()) + 22));
    const auto scale = static_cast<float> (getWidth()) / total;
    float x = 0;
    for (size_t i = 0; i < widths.size(); ++i)
    {
        const auto next = i + 1 == widths.size() ? static_cast<float> (getWidth()) : x + widths[i] * scale;
        buttons[static_cast<int> (i)]->setBounds (juce::roundToInt (x), 0, juce::roundToInt (next) - juce::roundToInt (x), getHeight());
        x = next;
    }
}

Knob::Knob (Size s) : size (s)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (220);
    slider.setColour (juce::Slider::rotarySliderFillColourId, colour::text);
    slider.textFromValueFunction = [this] (double v) { return format (v); };
    slider.onValueChange = [this] { repaint(); };
    if (size == Size::small)
        slider.setPopupDisplayEnabled (true, true, nullptr, 900);
    addAndMakeVisible (slider);
}

void Knob::setLabel (const juce::String& name, const juce::String& tooltip)
{
    label = name;
    slider.setTitle (name);
    slider.setTooltip (tooltip);
    repaint();
}

void Knob::setAccent (juce::Colour c)
{
    slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    slider.repaint();
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    if (size == Size::small)
    {
        g.setColour (colour::muted);
        g.setFont (font (Weight::medium, 12.0f));
        g.drawText (label, r.removeFromBottom (14), juce::Justification::centred, false);
        return;
    }
    g.setColour (colour::muted);
    g.setFont (font (Weight::medium, 13.0f));
    g.drawText (label, r.removeFromTop (18), juce::Justification::centred, false);
    g.setColour (colour::text);
    g.setFont (font (Weight::bold, 14.0f));
    g.drawText (format (slider.getValue()), r.removeFromBottom (18), juce::Justification::centred, false);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    if (size == Size::small)
    {
        r.removeFromBottom (14);
        slider.setBounds (r.withSizeKeepingCentre (r.getHeight(), r.getHeight()));
        return;
    }
    r.removeFromTop (20);
    r.removeFromBottom (20);
    slider.setBounds (r.withSizeKeepingCentre (r.getHeight(), r.getHeight()));
}

std::unique_ptr<juce::TextButton> makeButton (const juce::String& text, const juce::String& title, const juce::String& tooltip)
{
    auto b = std::make_unique<juce::TextButton> (text);
    b->setTitle (title);
    b->setTooltip (tooltip);
    return b;
}
}
