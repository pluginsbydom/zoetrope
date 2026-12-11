#pragma once
#include "UiContext.h"

namespace zoe::ui
{
// The eight lanes as paper strips, in the order sound passes through them.
class Rail final : public juce::Component
{
public:
    explicit Rail (Context&);
    ~Rail() override;

    void frame (const Telemetry&);
    void resized() override;

    static constexpr int stripHeight = 58, pitch = 64;

private:
    class Strip;
    friend class Strip;

    void startMove (LaneId, const juce::MouseEvent&);
    void move (const juce::MouseEvent&);
    void endMove();

    Context& ui;
    std::array<std::unique_ptr<Strip>, numLanes> strips;
    std::optional<LaneId> moving;
    float grab = 0.0f, movingY = 0.0f;
};
}
