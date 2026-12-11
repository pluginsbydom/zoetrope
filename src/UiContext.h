#pragma once
#include "PluginProcessor.h"
#include "UiTheme.h"

namespace zoe::ui
{
enum class Tool { point, step, ramp };

// What every view of the editor shares. The bank is read from a mirror of the document that is
// replaced whole on every change, and written only through the document.
class Context final : private juce::ChangeListener
{
public:
    explicit Context (Processor&);
    ~Context() override;

    Processor& processor;

    const Bank& bank() const { return *mirror; }
    int scene() const { return sceneIndex; }  // the scene being edited: the host's Scene parameter
    LaneId lane() const;                      // the lane on the stage
    const Scene& currentScene() const { return bank().scenes[static_cast<size_t> (scene())]; }
    const Lane& currentLane() const { return currentScene().lanes[static_cast<size_t> (lane())]; }

    void selectScene (int);
    void selectLane (LaneId);

    // Edits continue the open gesture; call beginGesture() at the start of each user action.
    void beginGesture() { processor.document.beginGesture(); }
    void edit (const std::function<void (Bank&)>&);
    void editScene (const std::function<void (Scene&)>&);
    void editLane (const std::function<void (Lane&)>&);
    void editOnce (const std::function<void (Bank&)>& change) { beginGesture(); edit (change); }

    // Editor-only view state.
    Tool tool = Tool::point;
    int grid = 16;
    bool snap = true;
    std::optional<Curve> copiedCurve;
    std::optional<Scene> copiedScene;

    // Watchers hear every change to the bank, the scene, the lane and the view state.
    void watch (std::function<void()>);
    void changed();

    // A short message shown over the stage.
    std::function<void (const juce::String&)> say;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void reload();

    std::unique_ptr<Bank> mirror = std::make_unique<Bank>();
    int sceneIndex = 0;
    juce::ParameterAttachment sceneParameter;
    std::vector<std::function<void()>> watchers;
};
}
