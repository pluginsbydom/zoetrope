#pragma once
#include "UiContext.h"

namespace zoe::ui
{
// The twelve scenes as frames of film, one per key from C to B.
class Reel final : public juce::Component
{
public:
    explicit Reel (Context&);
    ~Reel() override;

    void frame (const Telemetry&);
    void paint (juce::Graphics&) override;
    void resized() override;

    void rename (int scene);

private:
    class Frame;

    Context& ui;
    std::array<std::unique_ptr<Frame>, numScenes> frames;
    juce::TextEditor nameEditor;
    int renaming = -1;
    int sounding = -1, held = -1; // from telemetry
    float pulse = 0.0f;
};
}
