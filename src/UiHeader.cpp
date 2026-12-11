#include "UiHeader.h"

namespace zoe::ui
{
namespace
{
juce::File bankFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Zoetrope"); }
}

// A small button drawn as a glyph.
class Header::Icon final : public juce::Button
{
public:
    enum class Glyph { previous, next, undo, redo };

    Icon (Glyph g, const juce::String& title, const juce::String& tooltip) : juce::Button (title), glyph (g)
    {
        setTitle (title);
        setTooltip (tooltip);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        const auto left = ! isConnectedOnLeft(), right = ! isConnectedOnRight();
        juce::Path shape;
        shape.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), 4.0f, 4.0f, left, right, left, right);
        g.setColour (down ? colour::hairline.brighter (0.1f) : highlighted && isEnabled() ? colour::hairline : colour::panel);
        g.fillPath (shape);
        g.setColour (colour::hairline);
        g.strokePath (shape, juce::PathStrokeType (1.0f));

        const auto c = bounds.getCentre();
        juce::Path p;
        switch (glyph)
        {
            case Glyph::previous:
            case Glyph::next:
            {
                const auto s = glyph == Glyph::next ? 1.0f : -1.0f;
                p.startNewSubPath (c.x - 2.0f * s, c.y - 4.5f);
                p.lineTo (c.x + 2.5f * s, c.y);
                p.lineTo (c.x - 2.0f * s, c.y + 4.5f);
                break;
            }
            case Glyph::undo:
            case Glyph::redo:
            {
                // A hook: a half turn with a short barb at its open end.
                const auto s = glyph == Glyph::redo ? -1.0f : 1.0f;
                const auto r = 5.0f;
                p.addCentredArc (c.x, c.y + 1.0f, r, r, 0.0f, s * juce::MathConstants<float>::pi * -0.5f, s * juce::MathConstants<float>::pi * 0.75f, true);
                const auto tip = juce::Point<float> (c.x - s * r, c.y + 1.0f);
                p.startNewSubPath (tip.translated (s * -0.5f, -4.5f));
                p.lineTo (tip);
                p.lineTo (tip.translated (s * 4.5f, -0.5f));
                break;
            }
        }
        g.setColour (isEnabled() ? colour::text : colour::muted.withAlpha (0.45f));
        g.strokePath (p, juce::PathStrokeType (1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    Glyph glyph;
};

Header::Header (Context& context) : ui (context)
{
    setTitle ("Header");
    auto& params = ui.processor.parameters;

    previous = std::make_unique<Icon> (Icon::Glyph::previous, "Previous bank", "Previous factory bank");
    next = std::make_unique<Icon> (Icon::Glyph::next, "Next bank", "Next factory bank");
    previous->setConnectedEdges (juce::Button::ConnectedOnRight);
    next->setConnectedEdges (juce::Button::ConnectedOnLeft);
    previous->onClick = [this] { stepBank (-1); };
    next->onClick = [this] { stepBank (1); };
    addAndMakeVisible (*previous);
    addAndMakeVisible (*next);

    bank.setTitle ("Bank");
    bank.setTooltip ("The bank of twelve scenes. Choosing one replaces every scene; Undo brings them back.");
    for (size_t i = 0; i < factoryBanks().size(); ++i)
        bank.addItem (factoryBanks()[i].name, static_cast<int> (i) + 1);
    bank.onChange = [this]
    {
        const auto index = bank.getSelectedId() - 1;
        if (index < 0 || index >= static_cast<int> (factoryBanks().size()))
            return;
        const auto& chosen = factoryBanks()[static_cast<size_t> (index)];
        if (juce::String (chosen.name) != ui.processor.document.bankName() || ! (chosen.bank == ui.bank()))
            ui.processor.document.replace (chosen.bank, chosen.name, true);
    };
    addAndMakeVisible (bank);

    saveButton = makeButton ("Save", "Save bank", "Save all twelve scenes to a .zoetrope file");
    loadButton = makeButton ("Load", "Load bank", "Load a .zoetrope file");
    saveButton->onClick = [this] { save(); };
    loadButton->onClick = [this] { load(); };
    addAndMakeVisible (*saveButton);
    addAndMakeVisible (*loadButton);

    undo = std::make_unique<Icon> (Icon::Glyph::undo, "Undo", "Undo (Ctrl+Z)");
    redo = std::make_unique<Icon> (Icon::Glyph::redo, "Redo", "Redo (Ctrl+Shift+Z)");
    undo->onClick = [this] { ui.processor.document.undo(); };
    redo->onClick = [this] { ui.processor.document.redo(); };
    addAndMakeVisible (*undo);
    addAndMakeVisible (*redo);

    trigger.setOptions ({ "Always on", "Keys" }, colour::text);
    trigger.setTooltip ("Always on: the selected scene plays all the time. Keys: sound passes untouched until you hold a key, C for scene 1 up to B for scene 12.");
    addAndMakeVisible (trigger);
    triggerAttachment = std::make_unique<juce::ParameterAttachment> (*params.getParameter (ids::trigger), [this] (float v) { trigger.setSelected (juce::roundToInt (v)); });
    trigger.onChange = [this] (int index) { triggerAttachment->setValueAsCompleteGesture (static_cast<float> (index)); };
    triggerAttachment->sendInitialUpdate();

    quantise.setTitle ("Start on");
    quantise.setTooltip ("A key press or a scene change waits for the next beat of this length");
    quantise.addItemList (params.getParameter (ids::quantise)->getAllValueStrings(), 1);
    addAndMakeVisible (quantise);
    quantiseAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*params.getParameter (ids::quantise), quantise);

    restartButton = makeButton ("Restart", "Restart on key", "A key press starts every curve from its beginning");
    restartButton->setClickingTogglesState (true);
    addAndMakeVisible (*restartButton);
    restartAttachment = std::make_unique<juce::ButtonParameterAttachment> (*params.getParameter (ids::restart), *restartButton);

    auto setUp = [&] (Knob& k, const char* id, const juce::String& name, const juce::String& tip, double reset, std::function<juce::String (double)> format)
    {
        k.setLabel (name, tip);
        k.format = std::move (format);
        k.slider.setDoubleClickReturnValue (true, reset);
        addAndMakeVisible (k);
        return std::make_unique<juce::SliderParameterAttachment> (*params.getParameter (id), k.slider);
    };
    const auto db = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; };
    mixAttachment = setUp (mix, ids::mix, "Mix", "Dry and wet mix of the whole plugin", 100.0, [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; });
    inputAttachment = setUp (input, ids::input, "In", "Input gain", 0.0, db);
    outputAttachment = setUp (output, ids::output, "Out", "Output gain", 0.0, db);
    for (auto* k : { &mix, &input, &output })
        k->slider.textFromValueFunction = [k] (double v) { return k->format (v); };

    ui.watch ([this] { update(); });
    update();
}

Header::~Header() = default;

void Header::update()
{
    const auto name = ui.processor.document.bankName();
    int found = 0;
    for (size_t i = 0; i < factoryBanks().size(); ++i)
        if (name == factoryBanks()[i].name)
            found = static_cast<int> (i) + 1;
    if (found > 0)
        bank.setSelectedId (found, juce::dontSendNotification);
    else
        bank.setText (name, juce::dontSendNotification);
    undo->setEnabled (ui.processor.document.canUndo());
    redo->setEnabled (ui.processor.document.canRedo());
}

void Header::stepBank (int delta)
{
    const auto count = static_cast<int> (factoryBanks().size());
    const auto current = bank.getSelectedId() > 0 ? bank.getSelectedId() - 1 : (delta > 0 ? -1 : 0);
    bank.setSelectedId ((current + delta + count) % count + 1, juce::sendNotificationSync);
}

void Header::save()
{
    bankFolder().createDirectory();
    const auto suggested = bankFolder().getChildFile (juce::File::createLegalFileName (ui.processor.document.bankName()) + ".zoetrope");
    chooser = std::make_unique<juce::FileChooser> ("Save bank", suggested, "*.zoetrope");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, safe = juce::Component::SafePointer<Header> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File())
                                  return;
                              const auto file = fc.getResult().withFileExtension ("zoetrope");
                              if (file.replaceWithText (toJson (ui.processor.document.snapshot())))
                                  ui.say ("Saved " + file.getFileName());
                              else
                                  ui.say ("Could not write " + file.getFileName());
                          });
}

void Header::load()
{
    bankFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Load bank", bankFolder(), "*.zoetrope");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, safe = juce::Component::SafePointer<Header> (this)] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (safe == nullptr || file == juce::File())
                                  return;
                              const auto loaded = file.getSize() < 8 * 1024 * 1024 ? bankFromJson (file.loadFileAsString()) : std::nullopt;
                              if (! loaded)
                              {
                                  ui.say (file.getFileName() + " is not a Zoetrope bank");
                                  return;
                              }
                              ui.processor.document.replace (*loaded, file.getFileNameWithoutExtension(), true);
                              ui.say ("Loaded " + file.getFileNameWithoutExtension());
                          });
}

void Header::frame (Telemetry& t)
{
    const auto peak = t.outputPeak.exchange (0.0f, std::memory_order_relaxed);
    const auto nextMeter = juce::jmax (peak, meter * 0.86f);
    const auto toPixels = [this] (float v)
    {
        const auto db = juce::jlimit (-48.0f, 6.0f, juce::Decibels::gainToDecibels (v, -48.0f));
        return juce::roundToInt ((db + 48.0f) / 54.0f * static_cast<float> (meterArea.getHeight()));
    };
    if (toPixels (nextMeter) != toPixels (meter))
        repaint (meterArea.expanded (1));
    meter = nextMeter < 0.0001f ? 0.0f : nextMeter;
}

void Header::paint (juce::Graphics& g)
{
    // The mark: a drum seen from above, with its slits.
    const auto mark = juce::Rectangle<float> (16.0f, 18.0f, 24.0f, 24.0f);
    g.setColour (colour::text);
    g.drawEllipse (mark.reduced (1.5f), 2.5f);
    for (int i = 0; i < 8; ++i)
    {
        const auto a = static_cast<float> (i) * juce::MathConstants<float>::twoPi / 8.0f;
        const auto c = mark.getCentre();
        g.setColour (i == 0 ? colour::slit : colour::text.withAlpha (0.55f));
        g.drawLine ({ c.getPointOnCircumference (4.0f, a), c.getPointOnCircumference (7.0f, a) }, i == 0 ? 2.0f : 1.5f);
    }
    g.setColour (colour::text);
    g.setFont (font (Weight::extraBold, 27.0f));
    g.drawText ("Zoetrope", juce::Rectangle<int> (48, 0, 130, getHeight()), juce::Justification::centredLeft, false);

    g.setColour (colour::muted);
    g.setFont (font (Weight::medium, 13.0f));
    g.drawText ("Start on", quantise.getBounds().withX (quantise.getX() - 58).withWidth (52), juce::Justification::centredRight, false);

    // The output meter.
    const auto r = meterArea.toFloat();
    g.setColour (colour::ink);
    g.fillRoundedRectangle (r, 2.0f);
    if (meter > 0.0f)
    {
        const auto db = juce::jlimit (-48.0f, 6.0f, juce::Decibels::gainToDecibels (meter, -48.0f));
        const auto h = (db + 48.0f) / 54.0f * r.getHeight();
        g.setColour (db > -0.1f ? paper (LaneId::drive) : colour::text.withAlpha (0.85f));
        g.fillRoundedRectangle (r.withTop (r.getBottom() - h), 2.0f);
    }
    g.setColour (colour::hairline);
    g.fillRect (r.getX() - 3.0f, r.getBottom() - 48.0f / 54.0f * r.getHeight(), 2.0f, 1.0f); // 0 dB
}

void Header::resized()
{
    auto r = getLocalBounds().reduced (16, 0);
    const auto row = [] (juce::Rectangle<int> a) { return a.withSizeKeepingCentre (a.getWidth(), 30); };

    r.removeFromLeft (164);
    previous->setBounds (row (r.removeFromLeft (26)));
    bank.setBounds (row (r.removeFromLeft (154)));
    next->setBounds (row (r.removeFromLeft (26)));
    r.removeFromLeft (12);
    saveButton->setBounds (row (r.removeFromLeft (52)));
    r.removeFromLeft (4);
    loadButton->setBounds (row (r.removeFromLeft (52)));
    r.removeFromLeft (12);
    undo->setBounds (row (r.removeFromLeft (32)));
    r.removeFromLeft (4);
    redo->setBounds (row (r.removeFromLeft (32)));

    meterArea = r.removeFromRight (6).withSizeKeepingCentre (6, 40);
    r.removeFromRight (10);
    for (auto* k : { &output, &input, &mix })
    {
        k->setBounds (r.removeFromRight (38).withSizeKeepingCentre (38, 50));
        r.removeFromRight (2);
    }
    r.removeFromRight (12);
    restartButton->setBounds (row (r.removeFromRight (70)));
    r.removeFromRight (8);
    quantise.setBounds (row (r.removeFromRight (82)));
    r.removeFromRight (64);
    trigger.setBounds (row (r.removeFromRight (juce::jmin (r.getWidth(), trigger.idealWidth()))));
}
}
