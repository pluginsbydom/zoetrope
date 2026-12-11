#include "Engine.h"
#include "Dsp.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace zoe
{
namespace
{
using dsp::maxChunk;
constexpr double fadeSeconds = 0.005; // fade out, switch, fade in: about 10 ms in all

// Evaluates a curve sample by sample, remembering the segment it was in last time.
struct CurveReader
{
    int segment = 0;
    float at (const Curve& c, float x)
    {
        const auto last = c.size - 1;
        if (segment >= last || c.points[static_cast<size_t> (segment)].x > x)
            segment = 0;
        while (segment < last && c.points[static_cast<size_t> (segment + 1)].x <= x)
            ++segment;
        if (segment >= last)
            return c.points[static_cast<size_t> (last)].y;
        return bendSegment (c.points[static_cast<size_t> (segment)], c.points[static_cast<size_t> (segment + 1)], x);
    }
};

// Scene keys held down, newest last.
struct KeyStack
{
    std::array<int, numScenes> keys {};
    int size = 0;
    void release (int scene)
    {
        const auto end = std::remove (keys.begin(), keys.begin() + size, scene);
        size = static_cast<int> (end - keys.begin());
    }
    void press (int scene)
    {
        release (scene);
        keys[static_cast<size_t> (size++)] = scene;
    }
    int top() const { return size > 0 ? keys[static_cast<size_t> (size - 1)] : -1; }
};

struct Sounding { int scene = -1; double origin = 0; }; // scene -1: idle, sound passes dry
struct Request { int scene; double startAt; bool restart; }; // waits for startAt, then fades over

struct LaneSlot
{
    std::unique_ptr<dsp::Effect> fx;
    dsp::BandSplit band;
    CurveReader reader;
    float smoothed = 0, gate = 0, amount = 0;
    bool awake = false, restart = true;
    std::array<float, maxChunk> phase {}, value {}, send {}, wet {}, inL {}, inR {};
};

float smoothTowards (float current, float target, float coefficient)
{
    const auto next = target + coefficient * (current - target);
    return std::abs (next - target) < 1.0e-6f ? target : next;
}

bool finite (const float* x, int n)
{
    float sum = 0;
    for (int i = 0; i < n; ++i)
        sum += x[i] * 0.0f;
    return sum == 0.0f; // inf * 0 and NaN * 0 are NaN
}
}

struct Engine::Impl
{
    Telemetry& telemetry;
    double rate = 48000.0;
    bool prepared = false;

    juce::SpinLock bankLock;
    std::unique_ptr<Bank> pending = std::make_unique<Bank> (emptyBank()), live = std::make_unique<Bank> (emptyBank());
    bool dirty = false;

    std::array<LaneSlot, numLanes> lanes;
    KeyStack keys;
    Sounding sounding;
    int lastScene = 0; // whose lanes play while idle, so tails keep their settings
    std::optional<Request> next;
    bool switching = false, fresh = true;

    float inputGain = 1, outputGain = 1, mix = 1;
    int scopeBin = -1;
    std::array<float, maxChunk> dryL {}, dryR {}, xL {}, xR {};

    explicit Impl (Telemetry& t) : telemetry (t)
    {
        auto effects = dsp::makeEffects();
        for (size_t i = 0; i < numLanes; ++i)
            lanes[i].fx = std::move (effects[i]);
    }

    void reset()
    {
        for (auto& lane : lanes)
        {
            lane.fx->reset();
            lane.band.reset();
            lane.smoothed = lane.gate = 0;
            lane.awake = false;
            lane.restart = true;
        }
        keys.size = 0;
        sounding = {};
        next.reset();
        switching = false;
        fresh = true;
        scopeBin = -1;
    }

    int desired (const EngineSettings& s) const { return keys.top() >= 0 ? keys.top() : (s.keysOnly ? -1 : juce::jlimit (0, numScenes - 1, s.scene)); }
    int heading() const { return next ? next->scene : sounding.scene; }

    void request (int scene, double now, const EngineSettings& s, bool quantise, bool fromKey)
    {
        const auto restart = fromKey && s.restartOnKey && scene >= 0;
        if (scene == heading() && ! restart)
            return;
        if (scene == sounding.scene && ! restart)
        {
            next.reset(); // back to what is already sounding: cancel the switch
            switching = false;
            return;
        }
        const auto grid = s.quantiseQuarters;
        const auto startAt = quantise && grid > 0 ? std::ceil (now / grid - 1.0e-9) * grid : now;
        next = Request { scene, startAt, restart };
    }

    void handleMidi (const juce::MidiMessage& m, double now, const EngineSettings& s)
    {
        if (m.isNoteOn())
        {
            keys.press (m.getNoteNumber() % 12);
            request (desired (s), now, s, true, true);
        }
        else if (m.isNoteOff())
        {
            keys.release (m.getNoteNumber() % 12);
            request (desired (s), now, s, false, keys.top() >= 0);
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            keys.size = 0;
            request (desired (s), now, s, false, false);
        }
    }

    void commit()
    {
        sounding = { next->scene, next->restart ? next->startAt : 0.0 };
        if (sounding.scene >= 0)
            lastScene = sounding.scene;
        next.reset();
        switching = false;
        for (auto& lane : lanes)
            lane.restart = true;
    }

    static int samplesUntil (double at, double now, double quartersPerSample)
    {
        return static_cast<int> (std::ceil ((at - now) / quartersPerSample - 1.0e-6));
    }

    // How many samples until the engagement state machine next needs to act; 0 means now.
    int samplesUntilAction (double now, double quartersPerSample, double fadeQuarters) const
    {
        if (! next)
            return std::numeric_limits<int>::max();
        auto wait = samplesUntil (switching ? next->startAt : next->startAt - fadeQuarters, now, quartersPerSample);
        if (switching)
            for (const auto& lane : lanes)
                wait = juce::jmax (wait, static_cast<int> (std::ceil (lane.gate * fadeQuarters / quartersPerSample)));
        return juce::jmax (0, wait);
    }

    void advanceEngagement (double now, double quartersPerSample, double fadeQuarters, double grid)
    {
        if (! next)
            return;
        if (next->startAt > now + grid + fadeQuarters) // the host jumped back: wait for the next grid line instead
            next->startAt = grid > 0 ? std::ceil (now / grid - 1.0e-9) * grid : now;
        if (fresh)
        {
            commit();
            return;
        }
        if (samplesUntil (next->startAt - fadeQuarters, now, quartersPerSample) <= 0)
            switching = true;
        const auto silent = std::all_of (lanes.begin(), lanes.end(), [] (const LaneSlot& l) { return l.gate <= 0.0f; });
        if (switching && silent && samplesUntil (next->startAt, now, quartersPerSample) <= 0)
            commit();
    }

    void computeCurves (const Scene& scene, double q0, double quartersPerSample, int n)
    {
        for (size_t i = 0; i < numLanes; ++i)
        {
            auto& slot = lanes[i];
            const auto& lane = scene.lanes[i];
            const auto passQuarters = rates()[static_cast<size_t> (juce::jlimit (0, static_cast<int> (rates().size()) - 1, lane.rate))].quarters;
            const auto smoothing = slot.fx->smoothed() && lane.smoothMs > 0.0f
                                       ? static_cast<float> (std::exp (-1.0 / (lane.smoothMs * 0.001 * rate)))
                                       : 0.0f;
            const auto start = (q0 - sounding.origin) / passQuarters, step = quartersPerSample / passQuarters;
            for (int k = 0; k < n; ++k)
            {
                const auto position = start + step * k;
                const auto phase = static_cast<float> (position - std::floor (position));
                slot.phase[static_cast<size_t> (k)] = phase >= 1.0f ? 0.0f : phase;
                const auto raw = slot.reader.at (lane.curve, slot.phase[static_cast<size_t> (k)]);
                slot.smoothed = raw + smoothing * (slot.smoothed - raw);
                slot.value[static_cast<size_t> (k)] = slot.smoothed;
            }
            telemetry.phase[i].store (slot.phase[static_cast<size_t> (n - 1)], std::memory_order_relaxed);
            telemetry.value[i].store (slot.smoothed, std::memory_order_relaxed);
        }
    }

    void runLane (size_t index, const Lane& lane, const EngineSettings& s, double samplesPerQuarter, double fadeStep, int n)
    {
        auto& slot = lanes[index];
        const auto gateTarget = sounding.scene >= 0 && ! switching && lane.on ? 1.0f : 0.0f;
        const auto amountTarget = juce::jlimit (0.0f, 1.0f, s.amounts[index]);
        const auto amountCoefficient = static_cast<float> (std::exp (-1.0 / (0.01 * rate)));
        const auto tail = slot.fx->hasTail();

        const auto engaged = slot.gate > 0.0f || gateTarget > 0.0f;
        const auto audible = slot.amount > 0.0f || amountTarget > 0.0f;
        if (! audible || ! (engaged || (tail && slot.fx->ringing())))
        {
            slot.fx->listen (xL.data(), xR.data(), n);
            slot.gate = gateTarget;
            slot.amount = amountTarget;
            slot.awake = false;
            return;
        }

        for (int k = 0; k < n; ++k)
        {
            slot.gate = juce::jlimit (0.0f, 1.0f, slot.gate + juce::jlimit (static_cast<float> (-fadeStep), static_cast<float> (fadeStep), gateTarget - slot.gate));
            slot.amount = smoothTowards (slot.amount, amountTarget, amountCoefficient);
            const auto i = static_cast<size_t> (k);
            slot.send[i] = tail ? slot.value[i] * slot.gate : slot.value[i];
            slot.wet[i] = tail ? slot.amount : slot.amount * slot.gate;
        }

        std::copy_n (xL.data(), n, slot.inL.data());
        std::copy_n (xR.data(), n, slot.inR.data());
        const dsp::Block block { rate, samplesPerQuarter, slot.phase.data(), slot.restart || ! slot.awake };
        const auto split = dsp::BandSplit::needed (lane);
        if (split)
            slot.band.split (xL.data(), xR.data(), n, lane);
        slot.fx->process (xL.data(), xR.data(), n, lane, slot.send.data(), block);
        if (split)
            slot.band.join (xL.data(), xR.data(), n);
        slot.restart = false;
        slot.awake = true;

        if (! finite (xL.data(), n) || ! finite (xR.data(), n))
        {
            slot.fx->reset();
            slot.band.reset();
            std::copy_n (slot.inL.data(), n, xL.data());
            std::copy_n (slot.inR.data(), n, xR.data());
            return;
        }
        for (int k = 0; k < n; ++k)
        {
            const auto i = static_cast<size_t> (k);
            xL[i] = slot.inL[i] + slot.wet[i] * (xL[i] - slot.inL[i]);
            xR[i] = slot.inR[i] + slot.wet[i] * (xR[i] - slot.inR[i]);
        }
    }

    void scope (const float* phase, int n, float& blockPeak)
    {
        for (int k = 0; k < n; ++k)
        {
            const auto i = static_cast<size_t> (k);
            const auto bin = juce::jlimit (0, Telemetry::bins - 1, static_cast<int> (phase[i] * Telemetry::bins));
            if (bin != scopeBin)
            {
                // Clear every bin the playhead passed, so skipped ones do not hold old peaks.
                auto b = scopeBin < 0 || bin < scopeBin || bin - scopeBin > Telemetry::bins / 4 ? bin : scopeBin + 1;
                for (; b != bin + 1; ++b)
                {
                    telemetry.dryPeak[static_cast<size_t> (b)].store (0.0f, std::memory_order_relaxed);
                    telemetry.wetPeak[static_cast<size_t> (b)].store (0.0f, std::memory_order_relaxed);
                }
                scopeBin = bin;
            }
            const auto dry = juce::jmax (std::abs (dryL[i]), std::abs (dryR[i]));
            const auto wet = juce::jmax (std::abs (xL[i]), std::abs (xR[i]));
            auto& dryBin = telemetry.dryPeak[static_cast<size_t> (bin)];
            auto& wetBin = telemetry.wetPeak[static_cast<size_t> (bin)];
            if (dry > dryBin.load (std::memory_order_relaxed))
                dryBin.store (dry, std::memory_order_relaxed);
            if (wet > wetBin.load (std::memory_order_relaxed))
                wetBin.store (wet, std::memory_order_relaxed);
            blockPeak = juce::jmax (blockPeak, wet);
        }
    }

    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const EngineSettings& s, const Transport& transport)
    {
        const auto total = buffer.getNumSamples();
        if (! prepared || buffer.getNumChannels() < 2 || total <= 0)
            return;
        {
            const juce::SpinLock::ScopedTryLockType lock (bankLock);
            if (lock.isLocked() && dirty)
            {
                std::swap (pending, live);
                dirty = false;
            }
        }

        const auto bpm = juce::jlimit (20.0, 999.0, std::isfinite (transport.bpm) ? transport.bpm : 120.0);
        const auto quartersPerSample = bpm / 60.0 / rate, samplesPerQuarter = 1.0 / quartersPerSample;
        const auto fadeSamples = fadeSeconds * rate, fadeQuarters = fadeSamples * quartersPerSample, fadeStep = 1.0 / fadeSamples;
        const auto smoothing = static_cast<float> (std::exp (-1.0 / (0.01 * rate)));
        const auto base = std::isfinite (transport.quarters) ? transport.quarters : 0.0;
        if (fresh)
        {
            inputGain = s.inputGain;
            outputGain = s.outputGain;
            mix = s.mix;
            for (size_t i = 0; i < numLanes; ++i)
                lanes[i].amount = juce::jlimit (0.0f, 1.0f, s.amounts[i]);
        }

        auto* outL = buffer.getWritePointer (0);
        auto* outR = buffer.getWritePointer (1);
        auto event = midi.cbegin();
        float blockPeak = 0;

        for (int start = 0; start < total;)
        {
            const auto now = base + start * quartersPerSample;
            for (; event != midi.cend() && (*event).samplePosition <= start; ++event)
                handleMidi ((*event).getMessage(), now, s);
            if (desired (s) != heading()) // the host changed the scene or the trigger mode
                request (desired (s), now, s, true, false);
            advanceEngagement (now, quartersPerSample, fadeQuarters, s.quantiseQuarters);

            auto n = juce::jmin (maxChunk, total - start);
            if (event != midi.cend())
                n = juce::jmin (n, juce::jmax (1, (*event).samplePosition - start));
            if (const auto wait = samplesUntilAction (now, quartersPerSample, fadeQuarters); wait > 0)
                n = juce::jmin (n, wait);

            const auto& scene = live->scenes[static_cast<size_t> (sounding.scene >= 0 ? sounding.scene : lastScene)];
            computeCurves (scene, now, quartersPerSample, n);
            if (fresh)
                for (size_t i = 0; i < numLanes; ++i)
                    lanes[i].gate = sounding.scene >= 0 && scene.lanes[i].on ? 1.0f : 0.0f;
            fresh = false;

            for (int k = 0; k < n; ++k)
            {
                inputGain = smoothTowards (inputGain, s.inputGain, smoothing);
                const auto i = static_cast<size_t> (k);
                xL[i] = dryL[i] = outL[start + k] * inputGain;
                xR[i] = dryR[i] = outR[start + k] * inputGain;
            }
            for (const auto index : scene.order)
            {
                const auto lane = static_cast<size_t> (juce::jlimit (0, numLanes - 1, static_cast<int> (index)));
                runLane (lane, scene.lanes[lane], s, samplesPerQuarter, fadeStep, n);
            }
            for (int k = 0; k < n; ++k)
            {
                mix = smoothTowards (mix, juce::jlimit (0.0f, 1.0f, s.mix), smoothing);
                outputGain = smoothTowards (outputGain, s.outputGain, smoothing);
                const auto i = static_cast<size_t> (k);
                xL[i] = ((1.0f - mix) * dryL[i] + mix * xL[i]) * outputGain;
                xR[i] = ((1.0f - mix) * dryR[i] + mix * xR[i]) * outputGain;
                outL[start + k] = xL[i];
                outR[start + k] = xR[i];
            }
            const auto scopeLane = static_cast<size_t> (juce::jlimit (0, numLanes - 1, telemetry.scopeLane.load (std::memory_order_relaxed)));
            scope (lanes[scopeLane].phase.data(), n, blockPeak);
            start += n;
        }

        telemetry.scene.store (sounding.scene, std::memory_order_relaxed);
        telemetry.heldKey.store (keys.top(), std::memory_order_relaxed);
        if (blockPeak > telemetry.outputPeak.load (std::memory_order_relaxed))
            telemetry.outputPeak.store (blockPeak, std::memory_order_relaxed);
    }
};

Engine::Engine() : impl (std::make_unique<Impl> (telemetry)) {}
Engine::~Engine() = default;

void Engine::prepare (double sampleRate, int)
{
    impl->rate = sampleRate > 0 ? sampleRate : 48000.0;
    for (auto& lane : impl->lanes)
    {
        lane.fx->prepare (impl->rate);
        lane.band.prepare (impl->rate);
    }
    impl->reset();
    impl->prepared = true;
}

void Engine::reset()
{
    if (impl->prepared)
        impl->reset();
}

void Engine::setBank (const Bank& bank)
{
    const juce::SpinLock::ScopedLockType lock (impl->bankLock);
    *impl->pending = bank;
    impl->dirty = true;
}

void Engine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const EngineSettings& settings, const Transport& transport)
{
    impl->process (buffer, midi, settings, transport);
}
}
