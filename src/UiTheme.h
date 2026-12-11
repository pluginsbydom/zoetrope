#pragma once
#include "Model.h"

// Colours, type and drawing shared by every part of the editor.
namespace zoe::ui
{
namespace colour
{
inline const juce::Colour drum { 0xff241f3a }, panel { 0xff2e2848 }, hairline { 0xff3d3660 }, text { 0xffede6f7 },
    muted { 0xff9b93b5 }, ink { 0xff1a1626 }, slit { 0xfffff6d8 };
}

juce::Colour paper (LaneId);     // the lane's lithograph paper
juce::Colour dullPaper (LaneId); // the same paper when the lane is off

enum class Weight { medium, bold, extraBold };
juce::Font font (Weight, float height);

// The area under the curve, closed along the bottom of the area.
juce::Path silhouette (const Curve&, juce::Rectangle<float> area);
// The curve's top edge only.
juce::Path outline (const Curve&, juce::Rectangle<float> area);

// What a curve height means for this lane, in its own units where that is clear.
juce::String valueText (LaneId, const Lane&, float y);

juce::String keyName (int scene); // C, C#, ... B

class Theme final : public juce::LookAndFeel_V4
{
public:
    Theme();
    ~Theme() override;

    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawComboBoxTextWhenNothingSelected (juce::Graphics&, juce::ComboBox&, juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool separator, bool active, bool highlighted, bool ticked,
                            bool hasSubMenu, const juce::String&, const juce::String&, const juce::Drawable*, const juce::Colour*) override;
    juce::Font getPopupMenuFont() override;
    void getIdealPopupMenuItemSize (const juce::String&, bool separator, int standardHeight, int& w, int& h) override;

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 7; }
    juce::Font getSliderPopupFont (juce::Slider&) override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;

    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;

    juce::Font getLabelFont (juce::Label&) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;

    struct Faces;

private:
    juce::SharedResourcePointer<Faces> faces; // keeps the typefaces loaded while an editor is open
};
}
