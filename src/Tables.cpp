#include "Model.h"

namespace zoe
{
const std::vector<Division>& rates()
{
    static const std::vector<Division> table {
        { "1/32", 0.125 }, { "1/16", 0.25 }, { "1/8 triplet", 1.0 / 3.0 }, { "1/8", 0.5 }, { "1/4 triplet", 2.0 / 3.0 },
        { "1/8 dotted", 0.75 }, { "1/4", 1.0 }, { "1/4 dotted", 1.5 }, { "1/2", 2.0 }, { "1 bar", 4.0 },
        { "2 bars", 8.0 }, { "4 bars", 16.0 } };
    return table;
}

const std::vector<Division>& divisions()
{
    static const std::vector<Division> table {
        { "1/4", 1.0 }, { "1/8 dotted", 0.75 }, { "1/8", 0.5 }, { "1/8 triplet", 1.0 / 3.0 }, { "1/16", 0.25 },
        { "1/16 triplet", 1.0 / 6.0 }, { "1/32", 0.125 }, { "1/64", 0.0625 }, { "1/128", 0.03125 }, { "1/256", 0.015625 } };
    return table;
}

juce::String KnobSpec::format (float value) const
{
    if (! choices.empty())
        return choices[static_cast<size_t> (juce::jlimit (0, static_cast<int> (choices.size()) - 1, juce::roundToInt (value)))];
    const juce::String u (unit);
    if (u == "Hz")
        return value >= 1000.0f ? juce::String (value / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (value)) + " Hz";
    if (u == "%")
        return juce::String (juce::roundToInt (value)) + "%";
    return juce::String (value, 1) + " " + u;
}

const std::vector<LaneSpec>& laneSpecs()
{
    static const auto table = []
    {
        std::vector<const char*> notes;
        for (const auto& d : divisions())
            notes.push_back (d.name);
        auto note = [&] (const char* name, int initial) { return KnobSpec { name, 0, static_cast<float> (notes.size() - 1), static_cast<float> (initial), 0, "", notes }; };
        auto pct = [] (const char* name, float initial) { return KnobSpec { name, 0, 100, initial, 0, "%", {} }; };
        auto knob = [] (const char* name, float lo, float hi, float initial, float middle, const char* unit) { return KnobSpec { name, lo, hi, initial, middle, unit, {} }; };

        return std::vector<LaneSpec> {
            { LaneId::stutter, "stutter", "Stutter", "Grabs a slice and repeats it. Higher on the curve repeats faster. The floor lets sound through.",
              { { "Snapped", "Fastest", "Through" }, { "Gliding", "Fastest", "Through" } },
              { note ("Slowest", 2), note ("Fastest", 7), knob ("Gate", 5, 100, 100, 0, "%") } },
            { LaneId::time, "time", "Time", "Moves the playback head back in time. Ramps slow down or reverse, steps repeat.",
              { { "Head", "One pass ago", "Now" } },
              { pct ("Range", 100), knob ("Fade", 0.5f, 30, 4, 6, "ms"), pct ("Wow", 0) } },
            { LaneId::filter, "filter", "Filter", "Sweeps a filter between two frequencies.",
              { { "Low-pass", "High", "Low" }, { "High-pass", "High", "Low" }, { "Band-pass", "High", "Low" }, { "Notch", "High", "Low" }, { "Comb", "High", "Low" } },
              { knob ("Low", 20, 20000, 120, 640, "Hz"), knob ("High", 20, 20000, 14000, 640, "Hz"), pct ("Resonance", 25) } },
            { LaneId::drive, "drive", "Drive", "Distorts, and keeps the loudness roughly even.",
              { { "Soft", "Hot", "Clean" }, { "Hard", "Hot", "Clean" }, { "Fold", "Hot", "Clean" }, { "Fuzz", "Hot", "Clean" } },
              { knob ("Drive", 0, 48, 24, 0, "dB"), knob ("Tone", 500, 20000, 20000, 4000, "Hz"), knob ("Level", -24, 12, 0, 0, "dB") } },
            { LaneId::crush, "crush", "Crush", "Lowers the bit depth and the sample rate.",
              { { "Stepped", "Crushed", "Clean" }, { "Smooth", "Crushed", "Clean" } },
              { knob ("Bits", 1, 16, 5, 0, "bits"), knob ("Rate", 200, 20000, 3000, 3000, "Hz"), pct ("Jitter", 0) } },
            { LaneId::volume, "volume", "Volume", "Shapes loudness for gates, pumping and tremolo.",
              { { "Gain", "Full", "Silent" } },
              { pct ("Depth", 100), knob ("Hold", 0, 30, 0, 0, "ms"), knob ("Make-up", 0, 12, 0, 0, "dB") } },
            { LaneId::pan, "pan", "Pan", "Moves the sound sideways, or narrows and widens it.",
              { { "Pan", "Right", "Left" }, { "Width", "Wide", "Mono" } },
              { pct ("Depth", 100), knob ("Haas", 0, 20, 0, 0, "ms"), knob ("Mono below", 20, 500, 20, 120, "Hz") } },
            { LaneId::space, "space", "Space", "Throws the sound into an echo or a room.",
              { { "Echo", "Throw", "Dry" }, { "Ping-pong", "Throw", "Dry" }, { "Room", "Throw", "Dry" } },
              { note ("Time", 1), knob ("Decay", 0, 95, 55, 0, "%"), knob ("Tone", 500, 20000, 6000, 4000, "Hz") } },
        };
    }();
    return table;
}

const std::vector<Shape>& shapes()
{
    static const std::vector<Shape> table {
        { "Flat", { { 0, 1, 0 }, { 1, 1, 0 } } },
        { "Ramp up", { { 0, 0, 0 }, { 1, 1, 0 } } },
        { "Ramp down", { { 0, 1, 0 }, { 1, 0, 0 } } },
        { "Late rise", { { 0, 0, 0.5f }, { 1, 1, 0 } } },
        { "Early rise", { { 0, 0, -0.5f }, { 1, 1, 0 } } },
        { "Pluck", { { 0, 1, -0.6f }, { 1, 0, 0 } } },
        { "Triangle", { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } } },
        { "Hill", { { 0, 0, 0.25f }, { 0.25f, 0.5f, -0.25f }, { 0.5f, 1, 0.25f }, { 0.75f, 0.5f, -0.25f }, { 1, 0, 0 } } },
        { "Pulse", { { 0, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 0, 0 } } },
        { "Pump", { { 0, 0, -0.35f }, { 0.6f, 1, 0 }, { 1, 1, 0 } } },
        { "Stairs", { { 0, 0, 0 }, { 0.25f, 0, 0 }, { 0.25f, 0.25f, 0 }, { 0.5f, 0.25f, 0 }, { 0.5f, 0.5f, 0 }, { 0.75f, 0.5f, 0 }, { 0.75f, 0.75f, 0 }, { 1, 0.75f, 0 } } },
        { "Half speed", { { 0, 0, 0 }, { 1, 0.5f, 0 } } },
        { "Reverse", { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 1, 0 } } },
        { "Tape stop", { { 0, 0, 0.3f }, { 1, 1, 0 } } },
    };
    return table;
}
}
