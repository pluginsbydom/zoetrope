#pragma once
#include "UiContext.h"
#include "UiWidgets.h"

namespace zoe::ui
{
// The top bar: the bank, files, undo, how scenes are triggered, and the master controls.
class Header final : public juce::Component
{
public:
    explicit Header (Context&);
    ~Header() override;

    void frame (Telemetry&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Icon;

    void update();
    void stepBank (int delta);
    void save();
    void load();

    Context& ui;
    std::unique_ptr<Icon> previous, next, undo, redo;
    juce::ComboBox bank;
    std::unique_ptr<juce::TextButton> saveButton, loadButton, restartButton;
    Segmented trigger { "Trigger" };
    juce::ComboBox quantise;
    Knob mix { Knob::Size::small }, input { Knob::Size::small }, output { Knob::Size::small };

    std::unique_ptr<juce::ParameterAttachment> triggerAttachment;
    std::unique_ptr<juce::ComboBoxParameterAttachment> quantiseAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> restartAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> mixAttachment, inputAttachment, outputAttachment;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> meterArea;
    float meter = 0.0f; // output peak, falling slowly
};
}
