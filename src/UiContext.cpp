#include "UiContext.h"

namespace zoe::ui
{
namespace { const juce::Identifier laneProperty { "editorLane" }; }

Context::Context (Processor& p)
    : processor (p),
      sceneParameter (*p.parameters.getParameter (ids::scene), [this] (float value)
      {
          sceneIndex = juce::jlimit (0, numScenes - 1, juce::roundToInt (value));
          changed();
      })
{
    *mirror = processor.document.snapshot();
    processor.document.addChangeListener (this);
    sceneParameter.sendInitialUpdate();
    processor.engine.telemetry.scopeLane = static_cast<int> (lane());
}

Context::~Context() { processor.document.removeChangeListener (this); }

LaneId Context::lane() const
{
    return static_cast<LaneId> (juce::jlimit (0, numLanes - 1, static_cast<int> (processor.parameters.state.getProperty (laneProperty, 0))));
}

void Context::selectScene (int index)
{
    if (index != sceneIndex)
        sceneParameter.setValueAsCompleteGesture (static_cast<float> (index));
}

void Context::selectLane (LaneId id)
{
    processor.parameters.state.setProperty (laneProperty, static_cast<int> (id), nullptr);
    processor.engine.telemetry.scopeLane = static_cast<int> (id);
    changed();
}

void Context::edit (const std::function<void (Bank&)>& change)
{
    processor.document.edit (change);
    reload(); // views see the edit at once, not a message later
}

void Context::editScene (const std::function<void (Scene&)>& change)
{
    const auto index = static_cast<size_t> (scene());
    edit ([&] (Bank& b) { change (b.scenes[index]); });
}

void Context::editLane (const std::function<void (Lane&)>& change)
{
    const auto id = static_cast<size_t> (lane());
    editScene ([&] (Scene& s) { change (s.lanes[id]); });
}

void Context::watch (std::function<void()> watcher) { watchers.push_back (std::move (watcher)); }

void Context::changed()
{
    for (auto& w : watchers)
        w();
}

void Context::changeListenerCallback (juce::ChangeBroadcaster*) { reload(); }

void Context::reload()
{
    *mirror = processor.document.snapshot();
    changed();
}
}
