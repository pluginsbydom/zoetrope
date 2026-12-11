#pragma once
#include "Model.h"
#include <atomic>
#include <memory>

namespace zoe
{
struct Transport { double bpm = 120.0; double quarters = 0.0; }; // quarters: position at the block's first sample

struct EngineSettings
{
    bool keysOnly = false;         // true: sound passes untouched unless a scene key is held
    int scene = 0;                 // the selected scene, 0..11
    float mix = 1.0f;              // 0..1
    float inputGain = 1.0f, outputGain = 1.0f;
    double quantiseQuarters = 0.0; // a key press or scene change waits for the next multiple of this; 0 = at once
    bool restartOnKey = true;      // a key press starts every curve from its beginning
    std::array<float, numLanes> amounts {}; // wet mix per lane, 0..1
};

// Written by the audio thread, read by the editor at frame rate. Torn reads across fields are harmless.
struct Telemetry
{
    static constexpr int bins = 512;
    std::atomic<int> scene { 0 };                      // what is sounding, or -1 while nothing is engaged
    std::atomic<int> heldKey { -1 };                   // scene of the newest held key, or -1
    std::array<std::atomic<float>, numLanes> phase {}; // 0..1 through each lane's curve
    std::array<std::atomic<float>, numLanes> value {}; // each curve's output after smoothing
    std::atomic<int> scopeLane { 0 };                  // set by the editor: whose phase the bins follow
    std::array<std::atomic<float>, bins> dryPeak {}, wetPeak {}; // peaks by phase of scopeLane, overwritten each pass
    std::atomic<float> outputPeak { 0.0f };            // the editor exchanges it with 0
};

class Engine
{
public:
    Engine();
    ~Engine();

    void prepare (double sampleRate, int maxBlock); // allocates everything the audio thread will need
    void reset();
    void setBank (const Bank&); // any thread but audio; heard from the next block that can take the lock

    // Realtime. Two channels in place, any length including 0 and longer than maxBlock.
    // A note's pitch class picks the scene: C is scene 1 ... B is scene 12.
    void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&, const EngineSettings&, const Transport&);

    Telemetry telemetry;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
