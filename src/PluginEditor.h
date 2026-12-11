#pragma once
#include "PluginProcessor.h"
#include "UiContext.h"

namespace zoe
{
namespace ui { class Header; class Rail; class LanePanel; class Reel; }

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;

    static constexpr int designWidth = 1120, designHeight = 720;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void tick(); // one frame: reads the telemetry and repaints what moved
    ui::Context& context() { return *ui; }

private:
    void timerCallback() override { tick(); }

    Processor& processor;
    ui::Theme theme;
    std::unique_ptr<ui::Context> ui;
    juce::Component content; // laid out at the design size, then scaled to the window
    std::unique_ptr<ui::Header> header;
    std::unique_ptr<ui::Rail> rail;
    std::unique_ptr<ui::LanePanel> lanePanel;
    std::unique_ptr<ui::Reel> reel;
    juce::TooltipWindow tooltips { this, 600 };
    bool remembersScale = false; // not while the constructor sets the first size

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
