#include "UiReel.h"

namespace zoe::ui
{
namespace
{
constexpr int sprocketBand = 15;
constexpr int holdToAudition = 220; // ms

}

class Reel::Frame final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    Frame (Reel& r, int sceneIndex) : reel (r), ui (r.ui), index (sceneIndex)
    {
        setTitle ("Scene " + juce::String (index + 1));
        setTooltip ("Click to edit this scene. Hold to hear it. Play " + keyName (index) + " on any octave to play it.");
        setRepaintsOnMouseActivity (true);
    }

    ~Frame() override { release(); }

    void paint (juce::Graphics& g) override
    {
        const auto& scene = ui.bank().scenes[static_cast<size_t> (index)];
        const auto selected = ui.scene() == index;
        const auto isSounding = reel.sounding == index;
        const auto isHeld = reel.held == index;
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);

        if (isSounding || isHeld)
        {
            const auto strength = isHeld ? 0.35f + 0.3f * reel.pulse : 0.3f;
            g.setColour (colour::slit.withAlpha (strength));
            g.fillRoundedRectangle (bounds.expanded (1.0f), 5.0f);
        }

        const auto fill = selected ? colour::text : isMouseOver() ? colour::hairline : colour::panel;
        g.setColour (fill);
        g.fillRoundedRectangle (bounds.reduced (isSounding || isHeld ? 2.0f : 0.0f), 4.0f);

        auto r = getLocalBounds().reduced (9, 6);
        const auto ink = selected ? colour::ink : colour::text;
        g.setColour (ink);
        g.setFont (font (Weight::bold, 17.0f));
        g.drawText (keyName (index), r.removeFromTop (22), juce::Justification::centredLeft, false);
        if (isSounding || isHeld)
        {
            // The slit of light through the frame that is sounding.
            const auto slitArea = juce::Rectangle<float> (static_cast<float> (getWidth()) - 14.0f, 9.0f, 4.0f, 14.0f);
            g.setColour (colour::slit.withAlpha (isHeld ? 0.6f + 0.4f * reel.pulse : 1.0f));
            g.fillRoundedRectangle (slitArea, 2.0f);
            if (selected)
            {
                g.setColour (colour::ink.withAlpha (0.6f));
                g.drawRoundedRectangle (slitArea.expanded (0.5f), 2.0f, 1.0f);
            }
        }
        g.setColour (selected ? colour::ink.withAlpha (0.75f) : colour::muted);
        g.setFont (font (Weight::medium, 13.0f));
        g.drawFittedText (scene.getName(), r.removeFromTop (32), juce::Justification::topLeft, 2, 0.9f);

        // Which lanes are on, in the order sound passes through them.
        auto ticks = getLocalBounds().reduced (9, 0).removeFromBottom (14).withHeight (5).toFloat();
        const auto w = (ticks.getWidth() - 2.0f * (numLanes - 1)) / static_cast<float> (numLanes);
        for (size_t slot = 0; slot < numLanes; ++slot)
        {
            const auto lane = static_cast<LaneId> (juce::jlimit<int> (0, numLanes - 1, scene.order[slot]));
            const auto on = scene.lanes[static_cast<size_t> (lane)].on;
            g.setColour (on ? paper (lane) : (selected ? colour::ink.withAlpha (0.15f) : colour::hairline));
            g.fillRoundedRectangle (ticks.removeFromLeft (w), 1.5f);
            ticks.removeFromLeft (2.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            showMenu();
            return;
        }
        ui.selectScene (index);
        startTimer (holdToAudition);
    }

    void mouseUp (const juce::MouseEvent&) override { release(); }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
            juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { ui.selectScene (index); }));
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
        {
            release();
            reel.rename (index);
        }
    }

    const int index;

private:
    void timerCallback() override
    {
        stopTimer();
        if (isMouseButtonDown())
            ui.processor.auditionScene = 60 + index;
    }

    void release()
    {
        stopTimer();
        if (ui.processor.auditionScene.load() == 60 + index)
            ui.processor.auditionScene = -1;
    }

    void showMenu()
    {
        juce::PopupMenu menu;
        const auto at = static_cast<size_t> (index);
        menu.addItem ("Rename", [this] { reel.rename (index); });
        menu.addItem ("Copy", [this, at] { ui.copiedScene = ui.bank().scenes[at]; });
        menu.addItem ("Paste", ui.copiedScene.has_value(), false, [this, at]
        {
            if (! ui.copiedScene)
                return;
            const auto pasted = *ui.copiedScene;
            ui.editOnce ([&] (Bank& b) { b.scenes[at] = pasted; });
        });
        menu.addItem ("Duplicate to next", index + 1 < numScenes, false, [this, at]
        {
            ui.editOnce ([&] (Bank& b) { b.scenes[at + 1] = b.scenes[at]; });
            ui.selectScene (index + 1);
        });
        menu.addSeparator();
        menu.addItem ("Reset", [this, at]
        {
            ui.editOnce ([&] (Bank& b) { b.scenes[at] = emptyScene ("Scene " + juce::String (index + 1)); });
        });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    Reel& reel;
    Context& ui;
};

Reel::Reel (Context& context) : ui (context)
{
    setTitle ("Scenes");
    for (int i = 0; i < numScenes; ++i)
    {
        frames[static_cast<size_t> (i)] = std::make_unique<Frame> (*this, i);
        addAndMakeVisible (*frames[static_cast<size_t> (i)]);
    }

    nameEditor.setTitle ("Scene name");
    nameEditor.setFont (font (Weight::bold, 14.0f));
    nameEditor.setJustification (juce::Justification::centredLeft);
    nameEditor.setInputRestrictions (23);
    nameEditor.setIndents (6, 0);
    nameEditor.onReturnKey = [this]
    {
        if (renaming >= 0)
        {
            const auto at = static_cast<size_t> (renaming);
            const auto text = nameEditor.getText().trim();
            renaming = -1;
            if (text.isNotEmpty() && text != ui.bank().scenes[at].getName())
                ui.editOnce ([&] (Bank& b) { b.scenes[at].setName (text); });
        }
        nameEditor.setVisible (false);
    };
    nameEditor.onFocusLost = nameEditor.onReturnKey;
    nameEditor.onEscapeKey = [this]
    {
        renaming = -1;
        nameEditor.setVisible (false);
    };
    addChildComponent (nameEditor);

    ui.watch ([this] { repaint(); });
}

Reel::~Reel() = default;

void Reel::rename (int scene)
{
    renaming = scene;
    const auto& f = *frames[static_cast<size_t> (scene)];
    nameEditor.setBounds (f.getBounds().reduced (4).withTrimmedTop (24).withHeight (24));
    nameEditor.setText (ui.bank().scenes[static_cast<size_t> (scene)].getName(), false);
    nameEditor.setVisible (true);
    nameEditor.toFront (true);
    nameEditor.selectAll();
}

void Reel::frame (const Telemetry& t)
{
    const auto nextSounding = t.scene.load (std::memory_order_relaxed);
    const auto nextHeld = t.heldKey.load (std::memory_order_relaxed);
    const auto nextPulse = 0.5f + 0.5f * std::sin (static_cast<float> (juce::Time::getMillisecondCounterHiRes() * 0.008));
    const auto changed = nextSounding != sounding || nextHeld != held;
    auto touch = [this] (int i)
    {
        if (i >= 0 && i < numScenes)
            frames[static_cast<size_t> (i)]->repaint();
    };
    if (changed)
    {
        touch (sounding);
        touch (held);
    }
    sounding = nextSounding;
    held = nextHeld;
    pulse = nextPulse;
    if (changed || held >= 0)
    {
        touch (sounding);
        touch (held);
    }
}

void Reel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (colour::ink);
    g.fillRoundedRectangle (bounds, 6.0f);

    // Sprocket holes along both edges of the film.
    g.setColour (colour::drum);
    for (float x = 12.0f; x < bounds.getRight() - 12.0f; x += 18.0f)
    {
        g.fillRoundedRectangle (x, 4.0f, 8.0f, 6.0f, 1.5f);
        g.fillRoundedRectangle (x, bounds.getBottom() - 10.0f, 8.0f, 6.0f, 1.5f);
    }
}

void Reel::resized()
{
    auto r = getLocalBounds().reduced (8, sprocketBand);
    constexpr int gap = 6;
    const auto w = static_cast<float> (r.getWidth() - gap * (numScenes - 1)) / static_cast<float> (numScenes);
    for (int i = 0; i < numScenes; ++i)
    {
        const auto x0 = juce::roundToInt (static_cast<float> (r.getX()) + static_cast<float> (i) * (w + gap));
        const auto x1 = juce::roundToInt (static_cast<float> (r.getX()) + static_cast<float> (i) * (w + gap) + w);
        frames[static_cast<size_t> (i)]->setBounds (x0, r.getY(), x1 - x0, r.getHeight());
    }
}
}
