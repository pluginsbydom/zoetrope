#pragma once
#include "PluginProcessor.h"

namespace zoe
{
class Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Editor (Processor&);
    void paint (juce::Graphics&) override;
};
}
