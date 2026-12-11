#pragma once
#include <JuceHeader.h>
#include <array>
#include <memory>
#include <vector>

// The whole document. Everything here is plain fixed-size data, so the audio thread can copy a Bank without allocating.
namespace zoe
{
constexpr int numLanes = 8;
constexpr int numScenes = 12;
constexpr int maxPoints = 130;
constexpr int numKnobs = 3;

enum class LaneId { stutter, time, filter, drive, crush, volume, pan, space };

// One segment starts at each point. x and y are 0..1. bend is -1..1, 0 is a straight line.
// Two points may share an x: that is a vertical jump, and the later point wins at that x.
struct Point
{
    float x = 0.0f, y = 0.0f, bend = 0.0f;
    bool operator== (const Point&) const = default;
};

// Invariant: at least two points, x never decreases, first x is 0, last x is 1.
struct Curve
{
    std::array<Point, maxPoints> points {};
    int size = 0;

    static Curve from (std::vector<Point>); // sorts, clamps and completes the ends, so the result is always valid
    float at (float x) const;               // x in 0..1
    bool operator== (const Curve&) const;
};

float bendSegment (const Point& from, const Point& to, float x);

struct Lane
{
    bool on = false;
    int mode = 0; // index into LaneSpec::modes
    int rate = 0; // index into rates()
    float smoothMs = 2.0f;
    float bandLow = 20.0f, bandHigh = 20000.0f; // the effect touches only this range; 20..20000 means all
    std::array<float, numKnobs> knobs {};       // real units, see KnobSpec
    Curve curve;
    bool operator== (const Lane&) const = default;
};

struct Scene
{
    std::array<char, 24> name {};
    std::array<Lane, numLanes> lanes;           // indexed by LaneId
    std::array<juce::uint8, numLanes> order {}; // a permutation of lane indices: the order audio passes through
    juce::String getName() const { return juce::String::fromUTF8 (name.data()); }
    void setName (const juce::String&);
    bool operator== (const Scene&) const = default;
};

struct Bank
{
    std::array<Scene, numScenes> scenes;
    bool operator== (const Bank&) const = default;
};

Lane defaultLane (LaneId);
Scene emptyScene (const juce::String& name);
std::unique_ptr<Bank> emptyBank();

juce::String toJson (const Bank&);
std::unique_ptr<Bank> bankFromJson (const juce::String&); // clamps every value; nullptr if it is not a bank

// ---- Tables the engine and the editor both read ----

struct Division { const char* name; double quarters; };
const std::vector<Division>& rates();     // how long one pass of a curve takes
const std::vector<Division>& divisions(); // short note lengths, for the stutter and echo knobs

struct KnobSpec
{
    const char* name;
    float min, max, initial;
    float middle;                     // value at the knob's centre; 0 means linear
    const char* unit;                 // "%", "dB", "Hz", "ms", "bits"
    std::vector<const char*> choices; // when not empty, the value is an index into it
    juce::String format (float value) const;
};

struct ModeSpec { const char* name; const char* top; const char* bottom; }; // what the curve means at 1 and at 0

struct LaneSpec
{
    LaneId id;
    const char* key; // stable, used in saved files and parameter ids
    const char* name;
    const char* blurb; // one sentence for tooltips
    std::vector<ModeSpec> modes; // at least one
    std::vector<KnobSpec> knobs; // exactly numKnobs
};
const std::vector<LaneSpec>& laneSpecs(); // numLanes of them, in LaneId order
inline const LaneSpec& spec (LaneId id) { return laneSpecs()[static_cast<size_t> (id)]; }

struct Shape { const char* name; std::vector<Point> points; };
const std::vector<Shape>& shapes();             // starting curves for the editor's menu
Curve repeated (const Curve&, int times);       // squeezed and repeated; returned unchanged if it would not fit
Curve steps (const std::vector<float>& levels); // equal-width flat steps

struct FactoryBank { const char* name; Bank bank; };
const std::vector<FactoryBank>& factoryBanks(); // Factory.cpp; at least one
}
