#pragma once
#include "UiStage.h"
#include "UiWidgets.h"

namespace zoe::ui
{
// Everything about the selected lane: its mode and rate, the curve tools, the stage and the knobs.
class LanePanel final : public juce::Component, private juce::Timer
{
public:
    explicit LanePanel (Context&);
    ~LanePanel() override;

    void frame (const Telemetry& t) { stage.frame (t); }
    void say (const juce::String&);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    class Band;

    void update();
    void timerCallback() override;
    void bindKnob (Knob&, std::function<float& (Lane&)> field);
    void transform (const std::function<Curve (const Curve&)>&);
    void showShapes();

    Context& ui;
    std::optional<LaneId> shown; // which lane the controls are set up for

    std::unique_ptr<juce::TextButton> onButton;
    Segmented modes { "Mode" };
    juce::ComboBox rate;
    std::unique_ptr<juce::TextButton> shapesButton, repeatButton, flipButton, mirrorButton, clearButton, snapButton;
    juce::ComboBox grid;
    Segmented tools { "Draw tool" };
    Stage stage;
    std::array<Knob, numKnobs> knobs;
    Knob smooth, amount;
    std::unique_ptr<Band> band;
    std::unique_ptr<juce::SliderParameterAttachment> amountAttachment;
    bool knobDragging = false;

    juce::String message;
};
}
