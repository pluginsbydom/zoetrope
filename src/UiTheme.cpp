#include "UiTheme.h"
#include "ZoetropeFonts.h"

namespace zoe::ui
{
struct Theme::Faces
{
    static juce::Typeface::Ptr load (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size)); }
    juce::Typeface::Ptr medium = load (ZoetropeFonts::BricolageGrotesqueMedium_ttf, ZoetropeFonts::BricolageGrotesqueMedium_ttfSize);
    juce::Typeface::Ptr bold = load (ZoetropeFonts::BricolageGrotesqueBold_ttf, ZoetropeFonts::BricolageGrotesqueBold_ttfSize);
    juce::Typeface::Ptr extraBold = load (ZoetropeFonts::BricolageGrotesqueExtraBold_ttf, ZoetropeFonts::BricolageGrotesqueExtraBold_ttfSize);
};

juce::Colour paper (LaneId id)
{
    static constexpr std::array<juce::uint32, numLanes> table { 0xfff2b84b, 0xfff08a6b, 0xff6fb8a8, 0xffe0566b, 0xff9c8ce0, 0xffb9c95a, 0xff7da9e8, 0xffd89bc9 };
    return juce::Colour (table[static_cast<size_t> (id)]);
}

juce::Colour dullPaper (LaneId id) { return paper (id).interpolatedWith (colour::panel, 0.7f); }

juce::Font font (Weight weight, float height)
{
    const juce::SharedResourcePointer<Theme::Faces> faces;
    const auto& face = weight == Weight::medium ? faces->medium : weight == Weight::bold ? faces->bold : faces->extraBold;
    return juce::Font (juce::FontOptions (face).withHeight (height));
}

namespace
{
template <typename Emit>
void walk (const Curve& curve, juce::Rectangle<float> area, Emit&& emit)
{
    auto toScreen = [&] (float x, float y) { return juce::Point<float> (area.getX() + x * area.getWidth(), area.getBottom() - y * area.getHeight()); };
    const auto& p = curve.points;
    emit (toScreen (p[0].x, p[0].y));
    for (int i = 0; i + 1 < curve.size; ++i)
    {
        const auto& a = p[static_cast<size_t> (i)];
        const auto& b = p[static_cast<size_t> (i + 1)];
        const auto pixels = (b.x - a.x) * area.getWidth();
        const auto steps = std::abs (a.bend) > 0.001f && a.y != b.y ? juce::jlimit (2, 48, static_cast<int> (pixels / 3.0f)) : 1;
        for (int s = 1; s <= steps; ++s)
        {
            const auto x = a.x + (b.x - a.x) * static_cast<float> (s) / static_cast<float> (steps);
            emit (toScreen (x, s == steps ? b.y : bendSegment (a, b, x)));
        }
    }
}
}

juce::Path silhouette (const Curve& curve, juce::Rectangle<float> area)
{
    juce::Path path;
    path.startNewSubPath (area.getBottomLeft());
    walk (curve, area, [&] (juce::Point<float> p) { path.lineTo (p); });
    path.lineTo (area.getBottomRight());
    path.closeSubPath();
    return path;
}

juce::Path outline (const Curve& curve, juce::Rectangle<float> area)
{
    juce::Path path;
    bool first = true;
    walk (curve, area, [&] (juce::Point<float> p)
    {
        if (std::exchange (first, false))
            path.startNewSubPath (p);
        else
            path.lineTo (p);
    });
    return path;
}

juce::String valueText (LaneId id, const Lane& lane, float y)
{
    const auto& s = spec (id);
    const auto percent = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    switch (id)
    {
        case LaneId::stutter:
        {
            if (y < 0.02f)
                return "Through";
            const auto slow = lane.knobs[0], fast = lane.knobs[1];
            return s.knobs[0].format (slow + (fast - slow) * y) + " repeats";
        }
        case LaneId::time: return y < 0.005f ? juce::String ("Now") : percent (y) + " of a pass ago";
        case LaneId::filter:
        {
            const auto low = juce::jmax (20.0f, lane.knobs[0]), high = juce::jmax (20.0f, lane.knobs[1]);
            return s.knobs[0].format (low * std::pow (high / low, y));
        }
        case LaneId::drive: return y < 0.005f ? juce::String ("Clean") : "+" + juce::String (y * lane.knobs[0], 1) + " dB";
        case LaneId::crush: return y < 0.005f ? juce::String ("Clean") : juce::String (16.0f + (lane.knobs[0] - 16.0f) * y, 1) + " bits";
        case LaneId::volume: return y < 0.002f ? juce::String ("Silent") : juce::String (juce::Decibels::gainToDecibels (y), 1) + " dB";
        case LaneId::pan:
        {
            if (lane.mode == 1)
                return y < 0.005f ? juce::String ("Mono") : percent (y) + " wide";
            const auto side = juce::roundToInt ((y - 0.5f) * 200.0f);
            return side == 0 ? juce::String ("Centre") : (side < 0 ? "Left " : "Right ") + juce::String (std::abs (side)) + "%";
        }
        case LaneId::space: return y < 0.005f ? juce::String ("Dry") : percent (y) + " sent";
    }
    return percent (y);
}

juce::String keyName (int scene)
{
    static const juce::StringArray names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[scene];
}

// ---- Look and feel ----

Theme::Theme()
{
    using namespace colour;
    setColour (juce::ResizableWindow::backgroundColourId, drum);
    setColour (juce::TextButton::buttonColourId, panel);
    setColour (juce::TextButton::buttonOnColourId, text);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::ComboBox::backgroundColourId, panel);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, hairline);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, hairline);
    setColour (juce::PopupMenu::highlightedTextColourId, text);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::rotarySliderFillColourId, text);
    setColour (juce::Slider::trackColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, panel);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, hairline);
    setColour (juce::TextEditor::backgroundColourId, ink);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::highlightColourId, hairline);
    setColour (juce::TextEditor::highlightedTextColourId, text);
    setColour (juce::TextEditor::outlineColourId, hairline);
    setColour (juce::TextEditor::focusedOutlineColourId, slit);
    setColour (juce::CaretComponent::caretColourId, slit);
}

Theme::~Theme() = default;

juce::Font Theme::getTextButtonFont (juce::TextButton&, int) { return font (Weight::medium, 14.0f); }

void Theme::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& background, bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto on = button.getToggleState();
    auto fill = on ? button.findColour (juce::TextButton::buttonOnColourId) : background;
    if (! button.isEnabled())
        fill = fill.withMultipliedAlpha (0.5f);
    else if (down)
        fill = fill.brighter (0.12f);
    else if (highlighted)
        fill = on ? fill.brighter (0.06f) : colour::hairline;

    const auto left = ! button.isConnectedOnLeft(), right = ! button.isConnectedOnRight();
    juce::Path shape;
    shape.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), 4.0f, 4.0f, left, right, left, right);
    g.setColour (fill);
    g.fillPath (shape);
    if (! on)
    {
        g.setColour (colour::hairline);
        g.strokePath (shape, juce::PathStrokeType (1.0f));
    }
}

void Theme::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const auto on = button.getToggleState();
    auto colour = button.findColour (on ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    if (! button.isEnabled())
        colour = colour::muted.withAlpha (0.6f);
    g.setColour (colour);
    g.setFont (font (on ? Weight::bold : Weight::medium, 14.0f));
    g.drawText (button.getButtonText(), button.getLocalBounds().reduced (6, 0), juce::Justification::centred, false);
}

void Theme::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float> (0, 0, static_cast<float> (w), static_cast<float> (h)).reduced (0.5f);
    g.setColour (box.isMouseOver (true) ? colour::hairline : colour::panel);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (colour::hairline);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    // A small chevron, drawn rather than typed.
    const auto cx = static_cast<float> (w) - 12.0f, cy = static_cast<float> (h) * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath (cx - 3.5f, cy - 1.75f);
    chevron.lineTo (cx, cy + 1.75f);
    chevron.lineTo (cx + 3.5f, cy - 1.75f);
    g.setColour (box.isEnabled() ? colour::muted : colour::hairline);
    g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font Theme::getComboBoxFont (juce::ComboBox&) { return font (Weight::bold, 14.0f); }

void Theme::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (2, 0, box.getWidth() - 20, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setMinimumHorizontalScale (1.0f);
}

// A combo box with nothing chosen is a menu of actions, so it reads like a button.
void Theme::drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& box, juce::Label& label)
{
    g.setColour (colour::text);
    g.setFont (font (Weight::medium, 14.0f));
    g.drawText (box.getTextWhenNothingSelected(), label.getBounds().withTrimmedLeft (8), juce::Justification::centredLeft, false);
}

void Theme::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (colour::panel);
    g.setColour (colour::hairline);
    g.drawRect (0, 0, w, h);
}

void Theme::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool separator, bool active, bool highlighted, bool ticked,
                               bool hasSubMenu, const juce::String& text, const juce::String&, const juce::Drawable*, const juce::Colour*)
{
    if (separator)
    {
        g.setColour (colour::hairline);
        g.fillRect (area.reduced (10, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.reduced (4, 1);
    if (highlighted && active)
    {
        g.setColour (colour::hairline);
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
    }
    r.removeFromLeft (8);
    if (ticked)
    {
        g.setColour (colour::slit);
        g.fillEllipse (r.removeFromLeft (8).withSizeKeepingCentre (6, 6).toFloat());
        r.removeFromLeft (6);
    }
    else
    {
        r.removeFromLeft (14);
    }
    g.setColour (active ? (ticked ? colour::text : colour::text.withAlpha (0.92f)) : colour::muted.withAlpha (0.6f));
    g.setFont (font (ticked ? Weight::bold : Weight::medium, 14.0f));
    g.drawText (text, r, juce::Justification::centredLeft, true);
    if (hasSubMenu)
    {
        const auto cx = static_cast<float> (r.getRight() - 8), cy = static_cast<float> (r.getCentreY());
        juce::Path chevron;
        chevron.startNewSubPath (cx - 1.75f, cy - 3.5f);
        chevron.lineTo (cx + 1.75f, cy);
        chevron.lineTo (cx - 1.75f, cy + 3.5f);
        g.setColour (colour::muted);
        g.strokePath (chevron, juce::PathStrokeType (1.5f));
    }
}

juce::Font Theme::getPopupMenuFont() { return font (Weight::medium, 14.0f); }

void Theme::getIdealPopupMenuItemSize (const juce::String& text, bool separator, int, int& w, int& h)
{
    if (separator)
    {
        w = 50;
        h = 9;
        return;
    }
    h = 26;
    w = juce::GlyphArrangement::getStringWidthInt (font (Weight::bold, 14.0f), text) + 44;
}

void Theme::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const auto radius = size * 0.5f - 2.0f;
    const auto thick = juce::jmax (2.5f, size * 0.07f);
    const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const auto angle = start + pos * (end - start);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0, start, end, true);
    g.setColour (colour::hairline);
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // A bipolar range fills from its middle; others fill from the start.
    const auto from = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0 ? start + (end - start) * static_cast<float> (slider.valueToProportionOfLength (0.0)) : start;
    if (std::abs (angle - from) > 0.001f)
    {
        juce::Path fill;
        fill.addCentredArc (centre.x, centre.y, radius, radius, 0, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (slider.isEnabled() ? accent : colour::muted);
        g.strokePath (fill, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const auto body = radius - thick - 2.0f;
    g.setColour (slider.isMouseOverOrDragging() ? colour::hairline : colour::panel);
    g.fillEllipse (juce::Rectangle<float> (body * 2.0f, body * 2.0f).withCentre (centre));
    g.setColour (colour::hairline);
    g.drawEllipse (juce::Rectangle<float> (body * 2.0f, body * 2.0f).withCentre (centre), 1.0f);

    const auto tip = centre.getPointOnCircumference (body - 1.0f, angle);
    const auto base = centre.getPointOnCircumference (body * 0.35f, angle);
    g.setColour (colour::text);
    g.drawLine ({ base, tip }, juce::jmax (2.0f, size * 0.05f));
}

void Theme::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float min, float max, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    const auto accent = slider.findColour (juce::Slider::trackColourId);
    const auto cy = static_cast<float> (y) + static_cast<float> (h) * 0.5f;
    const auto left = static_cast<float> (x), right = static_cast<float> (x + w);
    const auto thumbColour = slider.findColour (juce::Slider::thumbColourId);

    g.setColour (slider.findColour (juce::Slider::backgroundColourId));
    g.fillRoundedRectangle (left, cy - 2.0f, right - left, 4.0f, 2.0f);

    const auto two = style == juce::Slider::TwoValueHorizontal;
    const auto from = two ? min : left;
    const auto to = two ? max : pos;
    g.setColour (accent);
    g.fillRoundedRectangle (from, cy - 2.0f, juce::jmax (0.0f, to - from), 4.0f, 2.0f);

    auto thumb = [&] (float at)
    {
        const auto r = slider.isMouseOverOrDragging() ? 6.5f : 5.5f;
        g.setColour (thumbColour);
        g.fillEllipse (at - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour (colour::ink.withAlpha (0.5f));
        g.drawEllipse (at - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
    };
    if (two)
    {
        thumb (min);
        thumb (max);
    }
    else
    {
        thumb (pos);
    }
}

juce::Font Theme::getSliderPopupFont (juce::Slider&) { return font (Weight::bold, 14.0f); }

void Theme::drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>& body)
{
    g.setColour (colour::ink);
    g.fillRoundedRectangle (body, 4.0f);
    g.setColour (colour::hairline);
    g.drawRoundedRectangle (body.reduced (0.5f), 4.0f, 1.0f);
}

juce::Rectangle<int> Theme::getTooltipBounds (const juce::String& text, juce::Point<int> at, juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append (text, font (Weight::medium, 14.0f), colour::text);
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths (s, 280.0f);
    const auto w = static_cast<int> (layout.getWidth() + 22.0f), h = static_cast<int> (layout.getHeight() + 14.0f);
    return juce::Rectangle<int> (at.x > parent.getCentreX() ? at.x - (w + 12) : at.x + 12, at.y > parent.getCentreY() ? at.y - (h + 6) : at.y + 18, w, h)
        .constrainedWithin (parent);
}

void Theme::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto bounds = juce::Rectangle<float> (0, 0, static_cast<float> (w), static_cast<float> (h));
    g.setColour (colour::panel);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (colour::hairline);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
    juce::AttributedString s;
    s.append (text, font (Weight::medium, 14.0f), colour::text);
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths (s, 280.0f);
    layout.draw (g, bounds.reduced (11.0f, 7.0f));
}

juce::Font Theme::getLabelFont (juce::Label&) { return font (Weight::medium, 14.0f); }

void Theme::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& editor)
{
    g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (0, 0, static_cast<float> (w), static_cast<float> (h), 4.0f);
}

void Theme::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& editor)
{
    g.setColour (editor.findColour (editor.hasKeyboardFocus (true) ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId));
    g.drawRoundedRectangle (0.5f, 0.5f, static_cast<float> (w) - 1.0f, static_cast<float> (h) - 1.0f, 4.0f, 1.0f);
}
}
