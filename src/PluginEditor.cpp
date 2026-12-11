#include "PluginEditor.h"
#include "UiHeader.h"
#include "UiLanePanel.h"
#include "UiRail.h"
#include "UiReel.h"

namespace zoe
{
namespace
{
const juce::Identifier scaleProperty { "editorScale" };
const juce::Rectangle<int> headerArea { 0, 0, Editor::designWidth, 64 };
const juce::Rectangle<int> railArea { 16, 80, 250, 8 * ui::Rail::pitch - 6 };
const juce::Rectangle<int> laneArea { 290, 80, Editor::designWidth - 290 - 8, railArea.getHeight() }; // the stage reaches 8 more to the right, for the points on its edge
const juce::Rectangle<int> reelArea { 16, 604, Editor::designWidth - 32, 104 };
}

Editor::Editor (Processor& p) : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&theme);
    ui = std::make_unique<ui::Context> (p);

    header = std::make_unique<ui::Header> (*ui);
    rail = std::make_unique<ui::Rail> (*ui);
    lanePanel = std::make_unique<ui::LanePanel> (*ui);
    reel = std::make_unique<ui::Reel> (*ui);
    header->setBounds (headerArea);
    rail->setBounds (railArea);
    lanePanel->setBounds (laneArea);
    reel->setBounds (reelArea);
    for (auto* c : { static_cast<juce::Component*> (header.get()), static_cast<juce::Component*> (rail.get()),
                     static_cast<juce::Component*> (lanePanel.get()), static_cast<juce::Component*> (reel.get()) })
        content.addAndMakeVisible (c);
    content.setBounds (0, 0, designWidth, designHeight);
    content.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (content);

    setTitle ("Zoetrope");
    setWantsKeyboardFocus (true);
    const auto scale = juce::jlimit (0.75, 1.5, static_cast<double> (processor.parameters.state.getProperty (scaleProperty, 1.0)));
    setResizable (true, true);
    setResizeLimits (designWidth * 3 / 4, designHeight * 3 / 4, designWidth * 3 / 2, designHeight * 3 / 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (designWidth) / designHeight);
    setSize (juce::roundToInt (designWidth * scale), juce::roundToInt (designHeight * scale));
    remembersScale = true;
    startTimerHz (30);
}

Editor::~Editor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void Editor::paint (juce::Graphics& g)
{
    g.fillAll (ui::colour::drum);
    g.addTransform (content.getTransform());
    g.setColour (ui::colour::hairline);
    g.fillRect (0, headerArea.getBottom(), designWidth, 1);
}

void Editor::resized()
{
    const auto scale = static_cast<float> (getWidth()) / static_cast<float> (designWidth);
    content.setTransform (juce::AffineTransform::scale (scale));
    if (remembersScale)
        processor.parameters.state.setProperty (scaleProperty, scale, nullptr);
}

bool Editor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (! mods.isCommandDown())
        return false;
    const auto code = key.getKeyCode();
    if (code == 'Z' && ! mods.isShiftDown())
    {
        processor.document.undo();
        return true;
    }
    if ((code == 'Z' && mods.isShiftDown()) || code == 'Y')
    {
        processor.document.redo();
        return true;
    }
    return false;
}

void Editor::tick()
{
    auto& t = processor.engine.telemetry;
    t.scopeLane.store (static_cast<int> (ui->lane()), std::memory_order_relaxed);
    header->frame (t);
    rail->frame (t);
    lanePanel->frame (t);
    reel->frame (t);
}
}
