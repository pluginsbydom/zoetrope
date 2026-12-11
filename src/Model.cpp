#include "Model.h"
#include <algorithm>
#include <cmath>

namespace zoe
{
namespace
{
float clean (float v, float lo, float hi, float fallback) { return std::isfinite (v) ? juce::jlimit (lo, hi, v) : fallback; }
}

float bendSegment (const Point& a, const Point& b, float x)
{
    const auto width = b.x - a.x;
    if (width <= 0.0f)
        return b.y;
    auto t = juce::jlimit (0.0f, 1.0f, (x - a.x) / width);
    if (std::abs (a.bend) > 0.001f)
    {
        const auto k = a.bend * 8.0f;
        t = std::expm1 (k * t) / std::expm1 (k);
    }
    return a.y + (b.y - a.y) * t;
}

Curve Curve::from (std::vector<Point> list)
{
    for (auto& p : list)
        p = { clean (p.x, 0, 1, 0), clean (p.y, 0, 1, 0), clean (p.bend, -1, 1, 0) };
    std::stable_sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.x < b.x; });
    if (list.size() > static_cast<size_t> (maxPoints - 2))
        list.resize (static_cast<size_t> (maxPoints - 2));
    if (list.empty())
        list.push_back ({ 0, 1, 0 });
    if (list.front().x > 0.0f)
        list.insert (list.begin(), { 0.0f, list.front().y, 0.0f });
    if (list.back().x < 1.0f || list.size() < 2)
        list.push_back ({ 1.0f, list.back().y, 0.0f });

    Curve curve;
    curve.size = static_cast<int> (list.size());
    std::copy (list.begin(), list.end(), curve.points.begin());
    return curve;
}

float Curve::at (float x) const
{
    const auto end = points.begin() + size;
    const auto next = std::upper_bound (points.begin(), end, x, [] (float value, const Point& p) { return value < p.x; });
    if (next == points.begin())
        return points[0].y;
    if (next == end)
        return points[static_cast<size_t> (size - 1)].y;
    return bendSegment (*(next - 1), *next, x);
}

bool Curve::operator== (const Curve& other) const
{
    return size == other.size && std::equal (points.begin(), points.begin() + size, other.points.begin());
}

void Scene::setName (const juce::String& text)
{
    name.fill (0);
    text.copyToUTF8 (name.data(), name.size());
}

Curve repeated (const Curve& source, int times)
{
    if (source.size * times > maxPoints - 2)
        return source;
    std::vector<Point> out;
    for (int n = 0; n < times; ++n)
        for (int i = 0; i < source.size; ++i)
        {
            auto p = source.points[static_cast<size_t> (i)];
            p.x = (static_cast<float> (n) + p.x) / static_cast<float> (times);
            out.push_back (p);
        }
    return Curve::from (std::move (out));
}

Curve steps (const std::vector<float>& levels)
{
    std::vector<Point> out;
    const auto n = static_cast<float> (levels.size());
    for (size_t i = 0; i < levels.size(); ++i)
    {
        out.push_back ({ static_cast<float> (i) / n, levels[i], 0 });
        out.push_back ({ static_cast<float> (i + 1) / n, levels[i], 0 });
    }
    return Curve::from (std::move (out));
}

Lane defaultLane (LaneId id)
{
    Lane lane;
    const auto& s = spec (id);
    for (size_t k = 0; k < numKnobs; ++k)
        lane.knobs[k] = s.knobs[k].initial;
    lane.rate = 9; // 1 bar
    switch (id)
    {
        case LaneId::stutter: lane.curve = steps ({ 0, 0, 0, 0.4f, 0, 0, 0.4f, 0.8f }); break;
        case LaneId::time:    lane.curve = steps ({ 0, 0.25f, 0, 0.25f }); break;
        case LaneId::filter:  lane.curve = Curve::from ({ { 0, 1, 0.3f }, { 0.5f, 0.2f, 0.3f }, { 1, 1, 0 } }); break;
        case LaneId::drive:
        case LaneId::crush:   lane.curve = Curve::from ({ { 0, 0, 0 }, { 1, 1, 0 } }); break;
        case LaneId::volume:  lane.curve = repeated (Curve::from ({ { 0, 0, -0.35f }, { 0.6f, 1, 0 }, { 1, 1, 0 } }), 4); break;
        case LaneId::pan:     lane.curve = Curve::from ({ { 0, 0.5f, 0 }, { 0.25f, 1, 0 }, { 0.75f, 0, 0 }, { 1, 0.5f, 0 } }); break;
        case LaneId::space:   lane.curve = steps ({ 0, 0, 0, 0, 0, 0, 0, 1 }); break;
    }
    return lane;
}

Scene emptyScene (const juce::String& name)
{
    Scene scene;
    scene.setName (name);
    for (size_t i = 0; i < numLanes; ++i)
    {
        scene.lanes[i] = defaultLane (static_cast<LaneId> (i));
        scene.order[i] = static_cast<juce::uint8> (i);
    }
    return scene;
}

std::unique_ptr<Bank> emptyBank()
{
    auto bank = std::make_unique<Bank>();
    for (size_t i = 0; i < numScenes; ++i)
        bank->scenes[i] = emptyScene ("Scene " + juce::String (static_cast<int> (i) + 1));
    return bank;
}

// ---- JSON ----

namespace
{
juce::var object() { return new juce::DynamicObject(); }
void put (const juce::var& o, const char* key, const juce::var& value) { o.getDynamicObject()->setProperty (key, value); }

float number (const juce::var& o, const char* key, float lo, float hi, float fallback)
{
    const auto& v = o[key];
    return v.isDouble() || v.isInt() || v.isInt64() ? clean (static_cast<float> (v), lo, hi, fallback) : fallback;
}

juce::var laneToVar (const Lane& lane)
{
    const auto o = object();
    put (o, "on", lane.on);
    put (o, "mode", lane.mode);
    put (o, "rate", juce::String (rates()[static_cast<size_t> (lane.rate)].name));
    put (o, "smooth", lane.smoothMs);
    put (o, "low", lane.bandLow);
    put (o, "high", lane.bandHigh);
    juce::Array<juce::var> knobs, points;
    for (auto k : lane.knobs)
        knobs.add (k);
    for (int i = 0; i < lane.curve.size; ++i)
    {
        const auto& p = lane.curve.points[static_cast<size_t> (i)];
        points.add (juce::Array<juce::var> { p.x, p.y, p.bend });
    }
    put (o, "knobs", knobs);
    put (o, "curve", points);
    return o;
}

Lane laneFromVar (const juce::var& o, LaneId id)
{
    auto lane = defaultLane (id);
    if (! o.isObject())
        return lane;
    const auto& s = spec (id);
    lane.on = static_cast<bool> (o["on"]);
    lane.mode = juce::roundToInt (number (o, "mode", 0, static_cast<float> (s.modes.size() - 1), 0));
    for (size_t i = 0; i < rates().size(); ++i)
        if (o["rate"].toString() == rates()[i].name)
            lane.rate = static_cast<int> (i);
    lane.smoothMs = number (o, "smooth", 0, 100, lane.smoothMs);
    lane.bandLow = number (o, "low", 20, 20000, 20);
    lane.bandHigh = juce::jmax (lane.bandLow, number (o, "high", 20, 20000, 20000));
    if (const auto* knobs = o["knobs"].getArray())
        for (size_t k = 0; k < numKnobs && k < static_cast<size_t> (knobs->size()); ++k)
            lane.knobs[k] = clean (static_cast<float> ((*knobs)[static_cast<int> (k)]), s.knobs[k].min, s.knobs[k].max, s.knobs[k].initial);
    if (const auto* points = o["curve"].getArray())
    {
        std::vector<Point> list;
        for (const auto& p : *points)
            if (const auto* xyz = p.getArray(); xyz != nullptr && xyz->size() >= 3)
                list.push_back ({ static_cast<float> ((*xyz)[0]), static_cast<float> ((*xyz)[1]), static_cast<float> ((*xyz)[2]) });
        if (! list.empty())
            lane.curve = Curve::from (std::move (list));
    }
    return lane;
}

std::optional<std::array<juce::uint8, numLanes>> orderFromVar (const juce::var& v)
{
    std::array<juce::uint8, numLanes> order {};
    size_t count = 0;
    if (const auto* keys = v.getArray())
        for (const auto& key : *keys)
            for (size_t i = 0; i < numLanes; ++i)
                if (key.toString() == laneSpecs()[i].key && count < numLanes
                    && std::find (order.begin(), order.begin() + static_cast<std::ptrdiff_t> (count), i) == order.begin() + static_cast<std::ptrdiff_t> (count))
                    order[count++] = static_cast<juce::uint8> (i);
    return count == numLanes ? std::optional (order) : std::nullopt;
}
}

juce::String toJson (const Bank& bank)
{
    juce::Array<juce::var> scenes;
    for (const auto& scene : bank.scenes)
    {
        const auto o = object(), lanes = object();
        juce::Array<juce::var> order;
        for (size_t i = 0; i < numLanes; ++i)
        {
            put (lanes, laneSpecs()[i].key, laneToVar (scene.lanes[i]));
            order.add (juce::String (laneSpecs()[scene.order[i]].key));
        }
        put (o, "name", scene.getName());
        put (o, "order", order);
        put (o, "lanes", lanes);
        scenes.add (o);
    }
    const auto root = object();
    put (root, "zoetrope", 1);
    put (root, "scenes", scenes);
    return juce::JSON::toString (root, true);
}

std::unique_ptr<Bank> bankFromJson (const juce::String& text)
{
    const auto root = juce::JSON::parse (text);
    const auto* scenes = root["scenes"].getArray();
    if (scenes == nullptr || ! root.hasProperty ("zoetrope"))
        return nullptr;

    auto bank = emptyBank();
    for (int n = 0; n < juce::jmin (numScenes, scenes->size()); ++n)
    {
        const auto& o = scenes->getReference (n);
        auto& scene = bank->scenes[static_cast<size_t> (n)];
        if (o["name"].isString())
            scene.setName (o["name"].toString());
        for (size_t i = 0; i < numLanes; ++i)
            scene.lanes[i] = laneFromVar (o["lanes"][laneSpecs()[i].key], static_cast<LaneId> (i));
        if (const auto order = orderFromVar (o["order"]))
            scene.order = *order;
    }
    return bank;
}
}
