#include "UiLanePanel.h"

namespace zoe::ui
{
namespace
{
const std::array<int, 9> grids { 2, 3, 4, 6, 8, 12, 16, 24, 32 };

juce::String hz (double v) { return v >= 1000.0 ? juce::String (v / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }

void setRange (juce::Slider& s, const KnobSpec& k)
{
    if (! k.choices.empty())
    {
        s.setNormalisableRange ({ 0.0, static_cast<double> (k.choices.size() - 1), 1.0 });
        return;
    }
    juce::NormalisableRange<double> range (k.min, k.max);
    if (k.middle > k.min && k.middle < k.max)
        range.setSkewForCentre (k.middle);
    s.setNormalisableRange (range);
}
}

// The frequency band a lane works in: a two-thumb slider on a log scale.
class LanePanel::Band final : public juce::Component
{
public:
    Band()
    {
        slider.setSliderStyle (juce::Slider::TwoValueHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        juce::NormalisableRange<double> range (20.0, 20000.0);
        range.setSkewForCentre (632.0);
        slider.setNormalisableRange (range);
        slider.setMinAndMaxValues (20.0, 20000.0, juce::dontSendNotification);
        slider.setTitle ("Band");
        slider.setTooltip ("The lane only touches sound between these two frequencies. Double-click for the full range.");
        slider.setColour (juce::Slider::backgroundColourId, colour::hairline);
        slider.setColour (juce::Slider::thumbColourId, colour::text);
        addAndMakeVisible (slider);
        slider.addMouseListener (this, false);
    }

    void setAccent (juce::Colour c) { slider.setColour (juce::Slider::trackColourId, c); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        g.setColour (colour::muted);
        g.setFont (font (Weight::medium, 13.0f));
        g.drawText ("Band", r.removeFromTop (18), juce::Justification::centred, false);
        const auto lo = slider.getMinValue(), hi = slider.getMaxValue();
        const auto full = lo <= 20.5 && hi >= 19950.0;
        g.setColour (colour::text);
        g.setFont (font (Weight::bold, 14.0f));
        g.drawText (full ? juce::String ("Full range") : hz (lo) + " to " + hz (hi), r.removeFromBottom (18), juce::Justification::centred, false);
        g.setColour (colour::muted.withAlpha (0.7f));
        g.setFont (font (Weight::medium, 11.0f));
        const auto scale = slider.getBounds().reduced (7, 0).withTrimmedTop (slider.getHeight() / 2 + 8).withHeight (12);
        g.drawText ("20 Hz", scale, juce::Justification::centredLeft, false);
        g.drawText ("20 kHz", scale, juce::Justification::centredRight, false);
    }

    void resized() override { slider.setBounds (getLocalBounds().reduced (0, 20).withTrimmedBottom (10)); }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (onReset)
            onReset();
    }

    std::function<void()> onReset;

    juce::Slider slider;
};

LanePanel::LanePanel (Context& context) : ui (context), stage (context), smooth (Knob::Size::regular), amount (Knob::Size::regular)
{
    setTitle ("Lane");

    onButton = makeButton ("On", "Selected lane on", "Turn this lane on or off");
    onButton->onClick = [this] { ui.editOnce ([this] (Bank& b) { auto& l = b.scenes[static_cast<size_t> (ui.scene())].lanes[static_cast<size_t> (ui.lane())]; l.on = ! l.on; }); };
    addAndMakeVisible (*onButton);

    modes.onChange = [this] (int index) { ui.beginGesture(); ui.editLane ([index] (Lane& l) { l.mode = index; }); };
    addAndMakeVisible (modes);

    rate.setTitle ("Rate");
    rate.setTooltip ("How long one pass of the curve takes");
    for (size_t i = 0; i < rates().size(); ++i)
        rate.addItem (rates()[i].name, static_cast<int> (i) + 1);
    rate.onChange = [this]
    {
        const auto index = rate.getSelectedId() - 1;
        if (index >= 0 && index != ui.currentLane().rate)
            ui.editOnce ([this, index] (Bank& b) { b.scenes[static_cast<size_t> (ui.scene())].lanes[static_cast<size_t> (ui.lane())].rate = index; });
    };
    addAndMakeVisible (rate);

    shapesBox.setTitle ("Shapes");
    shapesBox.setTooltip ("Start from a ready-made curve");
    shapesBox.setTextWhenNothingSelected ("Shapes");
    for (size_t i = 0; i < shapes().size(); ++i)
        shapesBox.addItem (shapes()[i].name, static_cast<int> (i) + 1);
    shapesBox.onChange = [this]
    {
        const auto index = shapesBox.getSelectedId() - 1;
        shapesBox.setSelectedId (0, juce::dontSendNotification); // a menu of actions, not a setting
        if (index >= 0)
            transform ([index] (const Curve&) { return Curve::from (shapes()[static_cast<size_t> (index)].points); });
    };
    addAndMakeVisible (shapesBox);
    repeatButton = makeButton (juce::String::fromUTF8 ("Repeat \xc3\x97" "2"), "Repeat twice", "Squeeze the curve to half and play it twice");
    repeatButton->onClick = [this]
    {
        const auto& curve = ui.currentLane().curve;
        if (repeated (curve, 2) == curve && curve.size * 2 > maxPoints - 2)
            say ("The curve has too many points to repeat");
        else
            transform ([] (const Curve& c) { return repeated (c, 2); });
    };
    flipButton = makeButton ("Flip", "Flip", "Turn the curve upside down");
    flipButton->onClick = [this]
    {
        transform ([] (const Curve& c)
        {
            std::vector<Point> p (c.points.begin(), c.points.begin() + c.size);
            for (auto& q : p)
            {
                q.y = 1.0f - q.y;
            }
            return Curve::from (p);
        });
    };
    mirrorButton = makeButton ("Mirror", "Mirror", "Play the curve backwards");
    mirrorButton->onClick = [this]
    {
        transform ([] (const Curve& c)
        {
            std::vector<Point> p;
            for (int i = c.size - 1; i >= 0; --i)
            {
                const auto& q = c.points[static_cast<size_t> (i)];
                const auto bend = i > 0 ? -c.points[static_cast<size_t> (i - 1)].bend : 0.0f; // a reversed slope bends the other way
                p.push_back ({ 1.0f - q.x, q.y, bend });
            }
            return Curve::from (p);
        });
    };
    clearButton = makeButton ("Clear", "Clear", "Set the curve flat");
    clearButton->onClick = [this] { transform ([] (const Curve&) { return Curve::from (shapes().front().points); }); };
    for (auto* b : { repeatButton.get(), flipButton.get(), mirrorButton.get(), clearButton.get() })
        addAndMakeVisible (b);

    grid.setTitle ("Grid");
    grid.setTooltip ("How many steps the strip is divided into");
    for (auto n : grids)
        grid.addItem (juce::String (n), n);
    grid.setSelectedId (ui.grid, juce::dontSendNotification);
    grid.onChange = [this]
    {
        ui.grid = grid.getSelectedId();
        ui.changed();
    };
    addAndMakeVisible (grid);

    snapButton = makeButton ("Snap", "Snap to grid", "Points land on the grid. Hold Alt or Shift while dragging to place them freely.");
    snapButton->setClickingTogglesState (true);
    snapButton->setToggleState (ui.snap, juce::dontSendNotification);
    snapButton->onClick = [this]
    {
        ui.snap = snapButton->getToggleState();
        ui.changed();
    };
    addAndMakeVisible (*snapButton);

    tools.setOptions ({ "Point", "Step", "Ramp" }, colour::text);
    tools.setSelected (static_cast<int> (ui.tool));
    tools.onChange = [this] (int index)
    {
        ui.tool = static_cast<Tool> (index);
        ui.changed();
    };
    addAndMakeVisible (tools);

    addAndMakeVisible (stage);

    for (size_t k = 0; k < numKnobs; ++k)
    {
        bindKnob (knobs[k], [k] (Lane& l) -> float& { return l.knobs[k]; });
        addAndMakeVisible (knobs[k]);
    }

    smooth.setLabel ("Smooth", "Rounds off the curve's jumps, so steps do not click");
    smooth.slider.setNormalisableRange ([] { juce::NormalisableRange<double> r (0.0, 100.0); r.setSkewForCentre (10.0); return r; }());
    smooth.slider.setDoubleClickReturnValue (true, 2.0);
    smooth.format = [] (double v) { return v < 10.0 ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; };
    bindKnob (smooth, [] (Lane& l) -> float& { return l.smoothMs; });
    addAndMakeVisible (smooth);

    band = std::make_unique<Band>();
    band->slider.onDragStart = [this] { ui.beginGesture(); knobDragging = true; };
    band->slider.onDragEnd = [this] { knobDragging = false; };
    band->slider.onValueChange = [this]
    {
        if (! knobDragging)
            ui.beginGesture();
        const auto lo = static_cast<float> (band->slider.getMinValue()), hi = static_cast<float> (band->slider.getMaxValue());
        ui.editLane ([&] (Lane& l) { l.bandLow = lo; l.bandHigh = hi; });
        band->repaint();
    };
    band->onReset = [this] { ui.editOnce ([this] (Bank& b) { auto& l = b.scenes[static_cast<size_t> (ui.scene())].lanes[static_cast<size_t> (ui.lane())]; l.bandLow = 20.0f; l.bandHigh = 20000.0f; }); };
    addAndMakeVisible (*band);

    amount.format = [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; };
    addAndMakeVisible (amount);

    ui.say = [this] (const juce::String& text) { say (text); };
    ui.watch ([this] { update(); });
    update();
}

LanePanel::~LanePanel()
{
    ui.say = nullptr;
    amountAttachment.reset();
}

void LanePanel::bindKnob (Knob& knob, std::function<float& (Lane&)> field)
{
    knob.slider.onDragStart = [this] { ui.beginGesture(); knobDragging = true; };
    knob.slider.onDragEnd = [this] { knobDragging = false; };
    knob.slider.onValueChange = [this, &knob, field]
    {
        if (! knobDragging)
            ui.beginGesture(); // a double-click or a key press is its own undo step
        const auto value = static_cast<float> (knob.slider.getValue());
        ui.editLane ([&] (Lane& l) { field (l) = value; });
        knob.repaint();
    };
}

void LanePanel::transform (const std::function<Curve (const Curve&)>& change)
{
    const auto next = change (ui.currentLane().curve);
    if (next == ui.currentLane().curve)
        return;
    ui.beginGesture();
    ui.editLane ([&] (Lane& l) { l.curve = next; });
}

void LanePanel::update()
{
    const auto id = ui.lane();
    const auto& s = spec (id);
    const auto& lane = ui.currentLane();
    const auto accent = paper (id);

    if (shown != id)
    {
        shown = id;
        juce::StringArray names;
        for (const auto& m : s.modes)
            names.add (m.name);
        modes.setOptions (names, accent);
        modes.setVisible (names.size() > 1);
        modes.setTitle (juce::String (s.name) + " mode");

        for (size_t k = 0; k < numKnobs; ++k)
        {
            const auto& spec = s.knobs[k];
            auto& knob = knobs[k];
            setRange (knob.slider, spec);
            knob.slider.setDoubleClickReturnValue (true, spec.initial);
            knob.format = [&spec] (double v) { return spec.format (static_cast<float> (v)); };
            knob.setLabel (spec.name, juce::String (s.name) + " " + juce::String (spec.name).toLowerCase() + ". Double-click to reset.");
            knob.setAccent (accent);
        }
        smooth.setAccent (accent);
        amount.setAccent (accent);
        band->setAccent (accent);

        amountAttachment.reset();
        amount.setLabel ("Amount", "How much of the " + juce::String (s.name).toLowerCase() + " lane you hear. Double-click for 100%.");
        amount.slider.setDoubleClickReturnValue (true, 100.0);
        amountAttachment = std::make_unique<juce::SliderParameterAttachment> (*ui.processor.parameters.getParameter (ids::amount (id)), amount.slider);
        resized();
    }

    onButton->setToggleState (lane.on, juce::dontSendNotification);
    onButton->setButtonText (lane.on ? "On" : "Off");
    onButton->setColour (juce::TextButton::buttonOnColourId, accent);
    modes.setSelected (lane.mode);
    rate.setSelectedId (lane.rate + 1, juce::dontSendNotification);
    for (size_t k = 0; k < numKnobs; ++k)
        knobs[k].slider.setValue (lane.knobs[k], juce::dontSendNotification);
    smooth.slider.setValue (lane.smoothMs, juce::dontSendNotification);
    band->slider.setMinAndMaxValues (lane.bandLow, lane.bandHigh, juce::dontSendNotification);
    for (auto& k : knobs)
        k.repaint();
    smooth.repaint();
    band->repaint();
    repaint (getLocalBounds().removeFromTop (34));
}

void LanePanel::say (const juce::String& text)
{
    message = text;
    repaint();
    startTimer (3200);
}

void LanePanel::timerCallback()
{
    stopTimer();
    message.clear();
    repaint();
}

void LanePanel::paint (juce::Graphics& g)
{
    const auto id = ui.lane();
    g.setColour (colour::text);
    g.setFont (font (Weight::bold, 24.0f));
    g.drawText (spec (id).name, juce::Rectangle<int> (0, 0, 120, 30), juce::Justification::centredLeft, false);

    g.setColour (colour::muted);
    g.setFont (font (Weight::medium, 13.0f));
    g.drawText ("Rate", rate.getBounds().withX (rate.getX() - 44).withWidth (38), juce::Justification::centredRight, false);
    g.drawText ("Grid", grid.getBounds().withX (grid.getX() - 40).withWidth (34), juce::Justification::centredRight, false);

    // Hairlines between the knob groups.
    g.setColour (colour::hairline);
    for (auto* c : { static_cast<juce::Component*> (&smooth), static_cast<juce::Component*> (band.get()), static_cast<juce::Component*> (&amount) })
        g.fillRect (c->getX() - 14, c->getY() + 14, 1, c->getHeight() - 28);
}

void LanePanel::paintOverChildren (juce::Graphics& g)
{
    if (message.isEmpty())
        return;
    g.setFont (font (Weight::bold, 14.0f));
    const auto w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), message) + 28;
    const auto paper = stage.getBounds().withTrimmedLeft (static_cast<int> (Stage::gutter));
    const auto r = juce::Rectangle<int> (w, 32).withCentre ({ paper.getCentreX(), paper.getY() + 48 }).toFloat();
    g.setColour (colour::ink);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (colour::slit);
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (colour::text);
    g.drawText (message, r, juce::Justification::centred, false);
}

void LanePanel::resized()
{
    auto r = getLocalBounds().withTrimmedRight (8);

    auto top = r.removeFromTop (30);
    top.removeFromLeft (static_cast<int> (Stage::gutter) + 50);
    onButton->setBounds (top.removeFromLeft (56).reduced (0, 1));
    top.removeFromLeft (12);
    rate.setBounds (top.removeFromRight (116).reduced (0, 1));
    top.removeFromRight (56);
    modes.setBounds (top.removeFromLeft (juce::jmin (top.getWidth(), modes.idealWidth())).reduced (0, 1));

    r.removeFromTop (12);
    auto tools2 = r.removeFromTop (28).withTrimmedLeft (static_cast<int> (Stage::gutter));
    auto place = [&] (juce::Component& c, int w)
    {
        c.setBounds (tools2.removeFromLeft (w));
        tools2.removeFromLeft (6);
    };
    place (shapesBox, 100);
    place (*repeatButton, 92);
    place (*flipButton, 52);
    place (*mirrorButton, 64);
    place (*clearButton, 56);
    tools.setBounds (tools2.removeFromRight (180));
    tools2.removeFromRight (12);
    snapButton->setBounds (tools2.removeFromRight (58));
    tools2.removeFromRight (6);
    grid.setBounds (tools2.removeFromRight (64));

    r.removeFromTop (12);
    auto knobRow = r.removeFromBottom (108);
    r.removeFromBottom (12);
    stage.setBounds (r.withTrimmedRight (-8).withTrimmedBottom (-8));

    knobRow.removeFromLeft (static_cast<int> (Stage::gutter) - 6);
    for (auto& k : knobs)
        k.setBounds (knobRow.removeFromLeft (92));
    knobRow.removeFromLeft (28);
    smooth.setBounds (knobRow.removeFromLeft (92));
    knobRow.removeFromLeft (28);
    amount.setBounds (knobRow.removeFromRight (92));
    knobRow.removeFromRight (28);
    band->setBounds (knobRow.reduced (8, 0));
}
}
