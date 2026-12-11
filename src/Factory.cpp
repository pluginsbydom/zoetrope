#include "Model.h"

namespace zoe
{
namespace
{
using enum LaneId;

int indexOf (const std::vector<Division>& table, const char* name)
{
    for (size_t i = 0; i < table.size(); ++i)
        if (juce::String (table[i].name) == name)
            return static_cast<int> (i);
    jassertfalse;
    return 0;
}

float note (const char* name) { return static_cast<float> (indexOf (divisions(), name)); }

Curve pump() { return Curve::from ({ { 0, 0, -0.35f }, { 0.6f, 1, 0 }, { 1, 1, 0 } }); }
Curve ramp (float from, float to, float bend = 0) { return Curve::from ({ { 0, from, bend }, { 1, to, 0 } }); }
Curve flat (float y) { return ramp (y, y); }
Curve pulse (float duty, float high = 1, float low = 0) { return Curve::from ({ { 0, high, 0 }, { duty, high, 0 }, { duty, low, 0 }, { 1, low, 0 } }); }
// Rests at `before` until x = from, then moves to `to` by the end of the pass.
Curve lateRamp (float from, float before, float to, float bend = 0) { return Curve::from ({ { 0, before, 0 }, { from, before, bend }, { 1, to, 0 } }); }

struct SceneMaker
{
    std::shared_ptr<Scene> scene; // on the heap: twelve scenes in one list would overflow a host thread's stack
    explicit SceneMaker (const char* name) : scene (std::make_shared<Scene> (emptyScene (name))) {}

    SceneMaker& lane (LaneId id, const char* rate, Curve curve, std::array<float, numKnobs> knobs, int mode = 0)
    {
        auto& l = scene->lanes[static_cast<size_t> (id)];
        l.on = true;
        l.rate = indexOf (rates(), rate);
        l.curve = curve;
        l.knobs = knobs;
        l.mode = mode;
        return *this;
    }
    SceneMaker& band (LaneId id, float low, float high)
    {
        scene->lanes[static_cast<size_t> (id)].bandLow = low;
        scene->lanes[static_cast<size_t> (id)].bandHigh = high;
        return *this;
    }
};

// Banks are large, so they are filled in place rather than returned.
void fill (Bank& bank, std::initializer_list<SceneMaker> scenes)
{
    jassert (scenes.size() == numScenes);
    for (size_t i = 0; i < numScenes; ++i)
        bank.scenes[i] = *(scenes.begin() + i)->scene;
}

constexpr int snapped = 0, gliding = 1;
constexpr int lowPass = 0, highPass = 1, bandPass = 2;
constexpr int soft = 0, hard = 1;
constexpr int stepped = 0;
constexpr int panMode = 0, widthMode = 1;
constexpr int echo = 0, pingPong = 1, room = 2;

void glitchReel (Bank& bank)
{
    fill (bank, {
        SceneMaker ("1/16 roll").lane (stutter, "1 bar", steps ({ 0, 0, 0, 0, 0, 0, 1, 1 }), { note ("1/16"), note ("1/16"), 100 }),
        SceneMaker ("1/32 roll").lane (stutter, "1 bar", steps ({ 0, 0, 0, 0, 0, 0, 1, 1 }), { note ("1/32"), note ("1/32"), 80 }),
        SceneMaker ("Triplet roll").lane (stutter, "1 bar", steps ({ 0, 0, 0, 0, 1, 1, 1, 1 }), { note ("1/16 triplet"), note ("1/16 triplet"), 90 }),
        SceneMaker ("Beat repeat").lane (stutter, "1 bar", steps ({ 0, 0, 0, 0, 1, 1, 1, 1 }), { note ("1/4"), note ("1/4"), 100 }),
        SceneMaker ("Build-up")
            .lane (stutter, "2 bars", steps ({ 0.02f, 0.02f, 0.35f, 0.35f, 0.6f, 0.6f, 0.85f, 1 }), { note ("1/4"), note ("1/64"), 100 })
            .lane (filter, "2 bars", ramp (0, 0.75f, 0.4f), { 20, 3000, 30 }, highPass),
        SceneMaker ("Tape stop")
            .lane (time, "1 bar", lateRamp (0.5f, 0, 1, 0.3f), { 19, 6, 0 })
            .lane (volume, "1 bar", lateRamp (0.5f, 1, 0, -0.4f), { 100, 0, 0 }),
        SceneMaker ("Reverse grab").lane (time, "1 bar", lateRamp (0.5f, 0, 1), { 100, 4, 0 }),
        SceneMaker ("Half speed").lane (time, "1/2", ramp (0, 0.5f), { 100, 6, 0 }),
        SceneMaker ("Crushed fill")
            .lane (crush, "1 bar", lateRamp (0.5f, 0, 1, 0.3f), { 4, 2500, 20 }, stepped)
            .lane (stutter, "1 bar", steps ({ 0, 0, 0, 0, 0, 0, 0, 1 }), { note ("1/32"), note ("1/32"), 100 }),
        SceneMaker ("Trance gate").lane (volume, "1 bar", steps ({ 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1 }), { 100, 2, 0 }),
        SceneMaker ("Glitch mix")
            .lane (stutter, "2 bars", steps ({ 0, 0, 0.7f, 0, 0, 1, 0, 0.4f, 0, 0, 0, 0.9f, 0, 0.5f, 1, 0 }), { note ("1/8"), note ("1/64"), 85 })
            .lane (pan, "2 bars", steps ({ 0.5f, 0.5f, 0.2f, 0.5f, 0.5f, 0.85f, 0.5f, 0.3f, 0.5f, 0.5f, 0.5f, 0.75f, 0.5f, 0.15f, 0.9f, 0.5f }), { 80, 0, 20 }, panMode),
        SceneMaker ("Warble")
            .lane (time, "1 bar", flat (0), { 100, 4, 100 })
            .lane (filter, "1 bar", flat (0.8f), { 200, 16000, 10 }, lowPass),
    });
}

void motion (Bank& bank)
{
    fill (bank, {
        SceneMaker ("Pump 1/4").lane (volume, "1/4", pump(), { 90, 0, 0 }),
        SceneMaker ("Pump 1/8").lane (volume, "1/8", pump(), { 75, 0, 0 }),
        SceneMaker ("Filter sweep").lane (filter, "2 bars", Curve::from ({ { 0, 0.2f, 0.4f }, { 0.5f, 1, -0.4f }, { 1, 0.2f, 0 } }), { 200, 18000, 35 }, lowPass),
        SceneMaker ("High-pass sweep").lane (filter, "4 bars", Curve::from ({ { 0, 0, 0.5f }, { 0.75f, 0.8f, 0 }, { 1, 0, 0 } }), { 20, 3000, 20 }, highPass),
        SceneMaker ("Wah 1/4").lane (filter, "1/4", Curve::from ({ { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } }), { 300, 3000, 60 }, bandPass),
        SceneMaker ("Auto-pan").lane (pan, "1/2", Curve::from ({ { 0, 0.5f, -0.3f }, { 0.25f, 1, 0.3f }, { 0.5f, 0.5f, -0.3f }, { 0.75f, 0, 0.3f }, { 1, 0.5f, 0 } }), { 80, 0, 20 }, panMode),
        SceneMaker ("Gated width").lane (pan, "1/8", pulse (0.5f, 1, 0.15f), { 100, 0, 150 }, widthMode),
        SceneMaker ("High chop 1/16").lane (volume, "1/16", Curve::from ({ { 0, 1, 0 }, { 0.5f, 0, 0 }, { 1, 1, 0 } }), { 80, 0, 1 }).band (volume, 2500, 20000),
        SceneMaker ("Dub throw")
            .lane (space, "1 bar", steps ({ 0, 0, 0, 0, 0, 0, 0, 1 }), { note ("1/8 dotted"), 60, 3000 }, echo)
            .lane (filter, "1 bar", flat (1), { 20, 9000, 10 }, lowPass),
        SceneMaker ("Ping-pong 2 & 4").lane (space, "1 bar", steps ({ 0, 0, 1, 0, 0, 0, 1, 0 }), { note ("1/8"), 45, 5000 }, pingPong),
        SceneMaker ("Drive pump")
            .lane (drive, "1/4", ramp (1, 0, -0.5f), { 18, 9000, -2 }, soft)
            .lane (volume, "1/4", pump(), { 70, 0, 0 }),
        SceneMaker ("Room swell").lane (space, "2 bars", ramp (0, 1, 0.5f), { note ("1/4"), 70, 6000 }, room),
    });
}

void transitions (Bank& bank)
{
    fill (bank, {
        SceneMaker ("Riser 2 bars")
            .lane (filter, "2 bars", ramp (0, 0.85f, 0.4f), { 20, 2500, 40 }, highPass)
            .lane (stutter, "2 bars", Curve::from ({ { 0, 0, 0 }, { 0.5f, 0, 0 }, { 0.5f, 0.02f, 0.3f }, { 1, 1, 0 } }), { note ("1/8"), note ("1/64"), 100 }, gliding)
            .lane (space, "2 bars", ramp (0, 0.7f, 0.5f), { note ("1/4"), 60, 7000 }, room),
        SceneMaker ("Riser 4 bars")
            .lane (filter, "4 bars", ramp (0, 0.9f, 0.4f), { 20, 4000, 45 }, highPass)
            .lane (stutter, "4 bars", steps ({ 0, 0.02f, 0.35f, 0.7f, 1 }), { note ("1/4"), note ("1/32"), 100 }, snapped)
            .lane (volume, "4 bars", ramp (0.6f, 1, -0.5f), { 100, 0, 0 }),
        SceneMaker ("Snare roll")
            .lane (stutter, "2 bars", steps ({ 0.02f, 0.34f, 0.67f, 1 }), { note ("1/4"), note ("1/32"), 100 }, snapped)
            .lane (filter, "2 bars", ramp (0.3f, 1, 0.3f), { 60, 18000, 25 }, lowPass),
        SceneMaker ("Drop out")
            .lane (volume, "1 bar", steps ({ 1, 1, 1, 0 }), { 100, 0, 0 })
            .lane (space, "1 bar", steps ({ 0, 0, 0, 0, 0, 1, 0, 0 }), { note ("1/8"), 55, 4000 }, echo),
        SceneMaker ("Washout")
            .lane (filter, "2 bars", ramp (1, 0.25f, -0.3f), { 150, 18000, 20 }, lowPass)
            .lane (volume, "2 bars", ramp (1, 0.35f, 0.3f), { 100, 0, 0 })
            .lane (space, "2 bars", ramp (0.3f, 1, -0.5f), { note ("1/4"), 90, 5000 }, room),
        SceneMaker ("Slow down")
            .lane (time, "2 bars", ramp (0, 1, 0.3f), { 9, 6, 0 })
            .lane (filter, "2 bars", ramp (1, 0.4f, 0.2f), { 200, 18000, 15 }, lowPass),
        SceneMaker ("Downlifter")
            .lane (filter, "2 bars", ramp (1, 0, 0.3f), { 80, 16000, 35 }, lowPass)
            .lane (space, "2 bars", ramp (0.2f, 0.8f), { note ("1/8 dotted"), 55, 4000 }, pingPong),
        SceneMaker ("Crush in")
            .lane (crush, "2 bars", ramp (0, 1, 0.4f), { 3, 1500, 10 }, stepped)
            .lane (drive, "2 bars", ramp (0, 0.6f, 0.4f), { 24, 8000, -3 }, hard),
        SceneMaker ("Freeze beat").lane (stutter, "1 bar", flat (0.02f), { note ("1/4"), note ("1/4"), 100 }),
        SceneMaker ("Gate 1/16")
            .lane (volume, "2 bars", repeated (pulse (0.5f), 32), { 100, 2, 0 })
            .lane (filter, "2 bars", ramp (0.2f, 1, 0.3f), { 20, 1500, 20 }, highPass),
        SceneMaker ("Reverse swell")
            .lane (time, "1 bar", lateRamp (0.5f, 0, 1), { 100, 4, 0 })
            .lane (space, "1 bar", lateRamp (0.5f, 0, 1, 0.3f), { note ("1/4"), 75, 6000 }, room),
        SceneMaker ("Impact")
            .lane (drive, "1 bar", steps ({ 1, 0, 0, 0, 0, 0, 0, 0 }), { 20, 12000, -4 }, hard)
            .lane (space, "1 bar", steps ({ 1, 0, 0, 0, 0, 0, 0, 0 }), { note ("1/4"), 85, 5000 }, room),
    });
}
}

const std::vector<FactoryBank>& factoryBanks()
{
    static const auto banks = []
    {
        std::vector<FactoryBank> list (3); // built on the heap: three banks would not fit on the stack
        list[0].name = "Glitch reel";
        glitchReel (list[0].bank);
        list[1].name = "Motion";
        motion (list[1].bank);
        list[2].name = "Transitions";
        transitions (list[2].bank);
        return list;
    }();
    return banks;
}
}
