#include "PluginEditor.h"

namespace zoe
{
Editor::Editor (Processor& p) : AudioProcessorEditor (p) { setSize (1100, 700); }
void Editor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }
}
