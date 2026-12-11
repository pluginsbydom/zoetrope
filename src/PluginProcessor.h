#pragma once
#include "Document.h"
#include "Engine.h"

namespace zoe
{
namespace ids
{
inline constexpr auto trigger = "trigger";   // choice: 0 always on, 1 while a key is held
inline constexpr auto scene = "scene";       // choice: 0..11
inline constexpr auto quantise = "quantise"; // choice: At once, 1/16, 1/8, 1/4, 1 bar
inline constexpr auto restart = "restart";   // bool
inline constexpr auto mix = "mix";           // 0..100
inline constexpr auto input = "input";       // dB, -24..24
inline constexpr auto output = "output";     // dB, -24..24
inline juce::String amount (LaneId id) { return juce::String (spec (id).key) + "_amount"; } // 0..100
}

class Processor final : public juce::AudioProcessor
{
public:
    Processor();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void reset() override { engine.reset(); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Zoetrope"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState parameters;
    Engine engine;
    Document document;
    std::atomic<int> auditionScene { -1 }; // the scene key the editor holds down with the mouse; -1 when none

private:
    EngineSettings settings() const;

    std::array<std::atomic<float>*, numLanes> amountValues {};
    juce::AudioBuffer<float> monoScratch;
    juce::MidiBuffer midi;
    int auditioning = -1;
    double quarters = 0.0; // keeps time when the host is stopped or has no clock
    double bpm = 120.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
