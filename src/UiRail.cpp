#include "UiRail.h"

namespace zoe::ui
{
namespace
{
// The punched hole that turns a lane on: light shows through it when the lane is on.
class Eyelet final : public juce::Button
{
public:
    explicit Eyelet (juce::Colour paperColour) : juce::Button ({}), paper (paperColour) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto on = getToggleState();
        const auto c = getLocalBounds().toFloat().getCentre();
        const auto hole = juce::Rectangle<float> (12.0f, 12.0f).withCentre (c);
        if (on)
        {
            g.setColour (colour::slit.withAlpha (0.35f));
            g.fillEllipse (hole.expanded (3.0f));
        }
        g.setColour (on ? colour::slit : colour::drum);
        g.fillEllipse (hole);
        g.setColour (on ? colour::ink : paper.withAlpha (highlighted ? 1.0f : 0.75f));
        g.drawEllipse (hole.expanded (1.5f), highlighted ? 2.5f : 2.0f);
    }

private:
    juce::Colour paper;
};

// Six dots to grab the strip by.
class Handle final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (const juce::MouseEvent&)> onDown, onDrag, onUp;
    bool dark = true;

    void paint (juce::Graphics& g) override
    {
        g.setColour ((dark ? colour::ink : colour::muted).withAlpha (isMouseOver() ? 0.9f : 0.5f));
        const auto c = getLocalBounds().toFloat().getCentre();
        for (int col = 0; col < 2; ++col)
            for (int row = 0; row < 3; ++row)
                g.fillEllipse (c.x - 3.5f + static_cast<float> (col) * 5.0f, c.y - 6.5f + static_cast<float> (row) * 5.0f, 2.5f, 2.5f);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { onDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { onDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { onUp (e); }
};
}

class Rail::Strip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Strip (Rail& r, LaneId laneId)
        : rail (r), ui (r.ui), id (laneId), eyelet (paper (laneId)),
          amountAttachment (*ui.processor.parameters.getParameter (ids::amount (laneId)), amount)
    {
        const juce::String name (spec (id).name);
        setTitle (name);
        setTooltip (spec (id).blurb);

        eyelet.setTitle (name + " on");
        eyelet.setClickingTogglesState (true); // so screen readers hear on or off; update() keeps it equal to the lane
        eyelet.setTooltip ("Turn " + name.toLowerCase() + " on or off");
        eyelet.onClick = [this] { ui.editOnce ([this] (Bank& b) { auto& l = b.scenes[static_cast<size_t> (ui.scene())].lanes[static_cast<size_t> (id)]; l.on = ! l.on; }); };
        addAndMakeVisible (eyelet);

        amount.setSliderStyle (juce::Slider::LinearHorizontal);
        amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        amount.setTitle (name + " amount");
        amount.setTooltip ("How much of the " + name.toLowerCase() + " lane you hear. Double-click for 100%.");
        amount.setDoubleClickReturnValue (true, 100.0);
        amount.onValueChange = [this] { repaint (textArea()); };
        addAndMakeVisible (amount);

        handle.setTitle ("Move " + name.toLowerCase());
        handle.setTooltip ("Drag up or down to change the order sound passes through the lanes");
        handle.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        handle.onDown = [this] (const juce::MouseEvent& e) { rail.startMove (id, e.getEventRelativeTo (&rail)); };
        handle.onDrag = [this] (const juce::MouseEvent& e) { rail.move (e.getEventRelativeTo (&rail)); };
        handle.onUp = [this] (const juce::MouseEvent&) { rail.endMove(); };
        addAndMakeVisible (handle);
        update();
    }

    void update()
    {
        const auto& lane = ui.currentScene().lanes[static_cast<size_t> (id)];
        eyelet.setToggleState (lane.on, juce::dontSendNotification);
        const auto onPaper = lane.on;
        amount.setColour (juce::Slider::backgroundColourId, onPaper ? colour::ink.withAlpha (0.18f) : colour::text.withAlpha (0.12f));
        amount.setColour (juce::Slider::trackColourId, onPaper ? colour::ink.withAlpha (0.75f) : colour::muted);
        amount.setColour (juce::Slider::thumbColourId, onPaper ? colour::ink : colour::muted);
        handle.dark = onPaper;
        repaint();
    }

    void setPhase (float p)
    {
        if (std::abs (p - phase) < 0.001f)
            return;
        const auto area = curveArea();
        auto at = [&] (float v) { return juce::Rectangle<float> (area.getX() + v * area.getWidth() - 9.0f, area.getY() - 1.0f, 18.0f, area.getHeight() + 2.0f); };
        repaint (at (phase).getSmallestIntegerContainer());
        repaint (at (p).getSmallestIntegerContainer());
        phase = p;
    }

    void resized() override
    {
        auto r = getLocalBounds();
        eyelet.setBounds (r.removeFromLeft (34));
        handle.setBounds (r.removeFromRight (22));
        amount.setBounds (r.removeFromBottom (16).reduced (0, 1).withTrimmedRight (2).withTrimmedLeft (-6));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& lane = ui.currentScene().lanes[static_cast<size_t> (id)];
        const auto selected = ui.lane() == id;
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (lane.on ? paper (id) : dullPaper (id));
        g.fillRoundedRectangle (bounds, 6.0f);
        if (! lane.on)
        {
            g.setColour (paper (id));
            g.fillRect (bounds.withWidth (3.0f).reduced (0, 6.0f));
        }
        if (selected)
        {
            g.setColour (colour::text);
            g.drawRoundedRectangle (bounds.expanded (0.5f), 7.0f, 2.0f);
        }

        const auto textColour = lane.on ? colour::ink : colour::text;
        auto text = textArea();
        g.setColour (textColour);
        g.setFont (font (Weight::bold, 15.0f));
        g.drawText (spec (id).name, text, juce::Justification::centredLeft, false);
        g.setColour (textColour.withAlpha (0.7f));
        g.setFont (font (Weight::medium, 12.0f));
        g.drawText (juce::String (juce::roundToInt (amount.getValue())) + "%", text, juce::Justification::centredRight, false);

        const auto area = curveArea();
        g.setColour (lane.on ? colour::ink.withAlpha (0.1f) : colour::text.withAlpha (0.06f));
        g.fillRoundedRectangle (area.expanded (0, 1.0f), 2.0f);
        g.setColour (lane.on ? colour::ink.withAlpha (0.88f) : colour::muted.withAlpha (0.55f));
        g.fillPath (silhouette (lane.curve, area));

        const auto sounding = ui.processor.engine.telemetry.scene.load (std::memory_order_relaxed) == ui.scene() && lane.on;
        const auto x = area.getX() + phase * area.getWidth();
        juce::ColourGradient glow (colour::slit.withAlpha (0.0f), x - 8.0f, 0, colour::slit.withAlpha (0.0f), x + 8.0f, 0, false);
        glow.addColour (0.5, colour::slit.withAlpha (sounding ? 0.55f : 0.2f));
        g.setGradientFill (glow);
        g.fillRect (x - 8.0f, area.getY() - 1.0f, 16.0f, area.getHeight() + 2.0f);
        g.setColour (colour::slit.withAlpha (sounding ? 1.0f : 0.45f));
        g.fillRect (x - 0.75f, area.getY() - 1.0f, 1.5f, area.getHeight() + 2.0f);
    }

    void mouseDown (const juce::MouseEvent&) override { ui.selectLane (id); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
            juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { ui.selectLane (id); }));
    }

    const LaneId id;

private:
    juce::Rectangle<int> textArea() const { return { 34, 5, getWidth() - 34 - 22, 18 }; }
    juce::Rectangle<float> curveArea() const { return { 34.0f, 25.0f, static_cast<float> (getWidth() - 34 - 22), 16.0f }; }

    Rail& rail;
    Context& ui;
    Eyelet eyelet;
    Handle handle;
    juce::Slider amount;
    juce::SliderParameterAttachment amountAttachment;
    float phase = 0.0f;
};

Rail::Rail (Context& context) : ui (context)
{
    setTitle ("Lanes");
    for (size_t i = 0; i < numLanes; ++i)
    {
        strips[i] = std::make_unique<Strip> (*this, static_cast<LaneId> (i));
        addAndMakeVisible (*strips[i]);
    }
    ui.watch ([this]
    {
        for (auto& s : strips)
            s->update();
        resized();
    });
}

Rail::~Rail() = default;

void Rail::frame (const Telemetry& t)
{
    for (size_t i = 0; i < numLanes; ++i)
        strips[i]->setPhase (juce::jlimit (0.0f, 1.0f, t.phase[i].load (std::memory_order_relaxed)));
}

void Rail::resized()
{
    const auto& order = ui.currentScene().order;
    for (size_t slot = 0; slot < numLanes; ++slot)
    {
        auto& strip = *strips[juce::jlimit<size_t> (0, numLanes - 1, order[slot])];
        const auto y = moving == strip.id ? juce::roundToInt (movingY) : static_cast<int> (slot) * pitch;
        strip.setBounds (0, y, getWidth(), stripHeight);
    }
    if (moving)
        strips[static_cast<size_t> (*moving)]->toFront (false);
}

void Rail::startMove (LaneId id, const juce::MouseEvent& e)
{
    moving = id;
    grab = e.position.y - static_cast<float> (strips[static_cast<size_t> (id)]->getY());
    movingY = static_cast<float> (strips[static_cast<size_t> (id)]->getY());
    ui.beginGesture();
}

void Rail::move (const juce::MouseEvent& e)
{
    if (! moving)
        return;
    movingY = juce::jlimit (0.0f, static_cast<float> ((numLanes - 1) * pitch), e.position.y - grab);
    const auto target = juce::jlimit (0, numLanes - 1, juce::roundToInt (movingY / static_cast<float> (pitch)));
    const auto& order = ui.currentScene().order;
    const auto from = static_cast<int> (std::find (order.begin(), order.end(), static_cast<juce::uint8> (*moving)) - order.begin());
    if (from != target && from < numLanes)
        ui.editScene ([&] (Scene& s)
        {
            const auto lane = s.order[static_cast<size_t> (from)];
            std::vector<juce::uint8> list (s.order.begin(), s.order.end());
            list.erase (list.begin() + from);
            list.insert (list.begin() + target, lane);
            std::copy (list.begin(), list.end(), s.order.begin());
        });
    resized();
}

void Rail::endMove()
{
    moving.reset();
    resized();
}
}
