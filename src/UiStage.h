#pragma once
#include "UiContext.h"

namespace zoe::ui
{
// The selected lane's strip, big, where its curve is drawn.
class Stage final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Stage (Context&);

    void frame (const Telemetry&); // at frame rate; repaints only when the slit or the scope moved
    void paint (juce::Graphics&) override;
    void resized() override {}

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr float gutter = 64.0f; // room for the axis labels at the left
    juce::Point<float> toScreen (float x, float y) const; // a curve position, in pixels

private:
    struct Hit
    {
        enum class Kind { none, point, segment } kind = Kind::none;
        int index = -1;
        bool operator== (const Hit&) const = default;
    };
    struct Drag
    {
        Hit::Kind kind;
        int index;
        Curve start;
    };

    juce::Rectangle<float> paperArea() const;
    juce::Rectangle<float> curveArea() const;
    juce::Point<float> toCurve (juce::Point<float>, bool snapped) const;
    bool snapping (const juce::MouseEvent&) const;
    Hit find (juce::Point<float>) const;
    void setHover (Hit);
    void paintCells (juce::Point<float> from, juce::Point<float> to);
    void showMenu();
    void paintScope (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float wetAlpha, float dryAlpha) const;
    void paintPaper (juce::Graphics&, juce::Rectangle<float> paper, const juce::Path& paperShape, juce::Rectangle<float> area,
                     juce::Colour paperColour, juce::Colour inkColour, const Curve&) const;

    Context& ui;
    Hit hover;
    std::optional<juce::Point<float>> mouse;
    std::optional<Drag> drag;
    juce::Point<float> lastPaint;

    float phase = 0.0f;
    bool sounding = false;
    std::array<float, Telemetry::bins> wet {}, dry {};
};
}
