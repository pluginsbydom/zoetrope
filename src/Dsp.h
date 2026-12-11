#pragma once
#include "Model.h"
#include <array>
#include <memory>
#include <vector>

// Building blocks for the engine's eight effects. Everything allocates in prepare() and nowhere else.
namespace zoe::dsp
{
constexpr int maxChunk = 64; // the engine never hands an effect more samples than this at once

// What an effect needs to know about time, for one chunk.
struct Block
{
    double sampleRate = 48000.0;
    double samplesPerQuarter = 24000.0;
    const float* phase = nullptr; // per sample, 0..1 through this lane's curve
    bool restart = false;         // the curve starts again at the chunk's first sample
};

class Effect
{
public:
    virtual ~Effect() = default;
    virtual void prepare (double sampleRate) = 0;
    virtual void reset() = 0;
    // In place on two channels; v is the curve value per sample.
    virtual void process (float* l, float* r, int n, const Lane&, const float* v, const Block&) = 0;
    // The lane is bypassed: keep any history the effect reads later.
    virtual void listen (const float*, const float*, int) {}
    // Time-domain effects follow the curve in hard steps; the rest get the lane's smoothing.
    virtual bool smoothed() const { return true; }
    // Effects with a tail are gated at their send, so the tail rings on after the lane turns off.
    virtual bool hasTail() const { return false; }
    virtual bool ringing() const { return false; }
};

// One effect per LaneId, in LaneId order.
std::array<std::unique_ptr<Effect>, numLanes> makeEffects();

// Splits off the part of the spectrum a lane works on, and sums the rest back phase-coherently.
class BandSplit
{
public:
    void prepare (double sampleRate);
    void reset();
    static bool needed (const Lane& lane) { return lane.bandLow > 20.5f || lane.bandHigh < 19999.0f; }
    // Moves everything outside the band out of l/r into the side buffers.
    void split (float* l, float* r, int n, const Lane&);
    void join (float* l, float* r, int n) const;

private:
    using Filter = juce::dsp::LinkwitzRileyFilter<float>;
    Filter lowCross, highCross, lowAllpass;
    float lowHz = 0, highHz = 0;
    bool useLow = false, useHigh = false;
    double rate = 48000.0;
    std::array<float, maxChunk> belowL {}, belowR {}, aboveL {}, aboveR {};
};
}
