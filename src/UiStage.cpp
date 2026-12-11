#include "UiStage.h"

namespace zoe::ui
{
namespace
{
constexpr float pointRadius = 8.0f; // how near the mouse must be to pick a point
constexpr float notchBand = 22.0f;  // the slit band along the top of the strip

std::vector<Point> pointsOf (const Curve& c) { return { c.points.begin(), c.points.begin() + c.size }; }

// Drops points that add nothing: repeats, the middle of three on one vertical, the middle of three on one level.
std::vector<Point> simplify (std::vector<Point> p)
{
    for (bool again = true; again;)
    {
        again = false;
        for (size_t i = 1; i + 1 < p.size(); ++i)
        {
            const auto& a = p[i - 1];
            const auto& b = p[i];
            const auto& c = p[i + 1];
            const auto repeat = a.x == b.x && a.y == b.y;
            const auto vertical = a.x == b.x && b.x == c.x;
            const auto level = a.y == b.y && b.y == c.y;
            if (repeat || vertical || level)
            {
                // A repeat keeps the later point, which carries the bend of the slope that follows.
                p.erase (p.begin() + static_cast<std::ptrdiff_t> (repeat ? i - 1 : i));
                again = true;
                break;
            }
        }
    }
    return p;
}

// Adds a point at x without changing the curve's shape: a bent slope splits into two bent slopes.
std::vector<Point> cut (std::vector<Point> p, float x)
{
    for (size_t i = 0; i + 1 < p.size(); ++i)
    {
        auto& a = p[i];
        const auto& b = p[i + 1];
        if (a.x < x && x < b.x)
        {
            const auto s = (x - a.x) / (b.x - a.x);
            const Point middle { x, bendSegment (a, b, x), a.bend * (1.0f - s) };
            a.bend *= s;
            p.insert (p.begin() + static_cast<std::ptrdiff_t> (i + 1), middle);
            break;
        }
    }
    return p;
}

// Replaces x0..x1 with a straight piece from y0 to y1, jumping in and out of it.
Curve paintCell (const Curve& c, float x0, float x1, float y0, float y1)
{
    const auto p = cut (cut (pointsOf (c), x0), x1);
    std::vector<Point> out;
    for (const auto& q : p)
        if (q.x < x0)
            out.push_back (q);
    const auto arrival = std::find_if (p.begin(), p.end(), [&] (const Point& q) { return q.x == x0; }); // the first point at x0
    if (x0 > 0.0f && arrival != p.end())
        out.push_back ({ x0, arrival->y, 0.0f });
    out.push_back ({ x0, y0, 0.0f });
    out.push_back ({ x1, y1, 0.0f });
    const auto departure = std::find_if (p.rbegin(), p.rend(), [&] (const Point& q) { return q.x == x1; }); // the last point at x1
    if (x1 < 1.0f && departure != p.rend())
        out.push_back (*departure);
    for (const auto& q : p)
        if (q.x > x1)
            out.push_back (q);
    return Curve::from (simplify (std::move (out)));
}

bool bendable (const Point& a, const Point& b) { return b.x - a.x > 0.002f && std::abs (b.y - a.y) > 0.002f; }

juce::String toolTip (Tool tool)
{
    switch (tool)
    {
        case Tool::point: return "Click to add a point, drag to move it, double-click or right-click to delete it. Drag the middle of a slope to bend it. Hold Alt or Shift to move off the grid.";
        case Tool::step: return "Drag to paint flat steps, one grid cell wide.";
        case Tool::ramp: return "Drag to paint rising ramps, one grid cell wide.";
    }
    return {};
}
}

Stage::Stage (Context& context) : ui (context)
{
    setTitle ("Stage");
    setWantsKeyboardFocus (true); // so Ctrl+Z reaches the editor after drawing
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    setDescription ("The selected lane's curve");
    setRepaintsOnMouseActivity (false);
    ui.watch ([this]
    {
        setTooltip (toolTip (ui.tool));
        repaint();
    });
    setTooltip (toolTip (ui.tool));
}

juce::Rectangle<float> Stage::paperArea() const { return getLocalBounds().toFloat().withTrimmedLeft (gutter).withTrimmedRight (8.0f).withTrimmedBottom (8.0f); }
juce::Rectangle<float> Stage::curveArea() const { return paperArea().withTrimmedTop (notchBand + 6.0f); }

juce::Point<float> Stage::toScreen (float x, float y) const
{
    const auto a = curveArea();
    return { a.getX() + x * a.getWidth(), a.getBottom() - y * a.getHeight() };
}

juce::Point<float> Stage::toCurve (juce::Point<float> p, bool snapped) const
{
    const auto a = curveArea();
    auto x = juce::jlimit (0.0f, 1.0f, (p.x - a.getX()) / a.getWidth());
    auto y = juce::jlimit (0.0f, 1.0f, (a.getBottom() - p.y) / a.getHeight());
    if (snapped)
    {
        x = std::round (x * static_cast<float> (ui.grid)) / static_cast<float> (ui.grid);
        const auto quarter = std::round (y * 4.0f) / 4.0f; // a light pull towards the quarter lines
        if (std::abs (quarter - y) * a.getHeight() < 5.0f)
            y = quarter;
    }
    return { x, y };
}

bool Stage::snapping (const juce::MouseEvent& e) const { return ui.snap && ! e.mods.isAltDown() && ! e.mods.isShiftDown(); }

Stage::Hit Stage::find (juce::Point<float> at) const
{
    const auto& curve = ui.currentLane().curve;
    if (ui.tool != Tool::point || ! curveArea().expanded (pointRadius).contains (at))
        return {};

    int best = -1;
    auto bestDistance = pointRadius;
    for (int i = 0; i < curve.size; ++i)
    {
        const auto& p = curve.points[static_cast<size_t> (i)];
        const auto d = toScreen (p.x, p.y).getDistanceFrom (at);
        if (d <= bestDistance) // the later of two equal points wins, so a jump's top can be pulled away
        {
            best = i;
            bestDistance = d;
        }
    }
    if (best >= 0)
        return { Hit::Kind::point, best };

    const auto x = toCurve (at, false).x;
    for (int i = 0; i + 1 < curve.size; ++i)
    {
        const auto& a = curve.points[static_cast<size_t> (i)];
        const auto& b = curve.points[static_cast<size_t> (i + 1)];
        if (! bendable (a, b))
            continue;
        const auto t = (x - a.x) / (b.x - a.x);
        if (t < 0.2f || t > 0.8f)
            continue;
        if (std::abs (toScreen (x, bendSegment (a, b, x)).y - at.y) < 7.0f)
            return { Hit::Kind::segment, i };
    }
    return {};
}

void Stage::setHover (Hit h)
{
    if (h == hover)
        return;
    hover = h;
    setMouseCursor (h.kind == Hit::Kind::point ? juce::MouseCursor::DraggingHandCursor
                    : h.kind == Hit::Kind::segment ? juce::MouseCursor::UpDownResizeCursor
                                                   : juce::MouseCursor::CrosshairCursor);
}

void Stage::frame (const Telemetry& t)
{
    const auto id = static_cast<size_t> (ui.lane());
    const auto nextPhase = juce::jlimit (0.0f, 1.0f, t.phase[id].load (std::memory_order_relaxed));
    const auto nextSounding = t.scene.load (std::memory_order_relaxed) == ui.scene();

    bool scopeMoved = false;
    for (size_t i = 0; i < Telemetry::bins; ++i)
    {
        const auto w = t.wetPeak[i].load (std::memory_order_relaxed), d = t.dryPeak[i].load (std::memory_order_relaxed);
        scopeMoved = scopeMoved || w != wet[i] || d != dry[i];
        wet[i] = w;
        dry[i] = d;
    }
    if (scopeMoved || nextSounding != sounding)
    {
        phase = nextPhase;
        sounding = nextSounding;
        repaint();
        return;
    }
    if (std::abs (nextPhase - phase) < 0.0002f)
        return;
    // Only the slit moved: repaint where it was and where it is, and the notch band.
    const auto paper = paperArea();
    const auto slitArea = [&] (float p) { return juce::Rectangle<float> (toScreen (p, 0).x - 24.0f, paper.getY(), 48.0f, paper.getHeight()); };
    repaint (slitArea (phase).getSmallestIntegerContainer());
    repaint (slitArea (nextPhase).getSmallestIntegerContainer());
    repaint (paper.withHeight (notchBand).getSmallestIntegerContainer());
    phase = nextPhase;
}

void Stage::paintScope (juce::Graphics& g, juce::Rectangle<float> a, juce::Colour c, float wetAlpha, float dryAlpha) const
{
    const auto cy = a.getCentreY();
    const auto shape = [] (float v) { return std::pow (juce::jlimit (0.0f, 1.0f, v), 0.75f); };
    for (auto x = a.getX() + 1.0f; x < a.getRight() - 1.0f; x += 3.0f)
    {
        const auto bin = juce::jlimit (0, Telemetry::bins - 1, static_cast<int> ((x - a.getX()) / a.getWidth() * Telemetry::bins));
        const auto d = shape (dry[static_cast<size_t> (bin)]) * a.getHeight() * 0.92f;
        const auto w = shape (wet[static_cast<size_t> (bin)]) * a.getHeight() * 0.92f;
        if (d > 0.5f)
        {
            g.setColour (c.withAlpha (dryAlpha));
            g.fillRect (x, cy - d * 0.5f, 1.0f, d);
        }
        if (w > 0.5f)
        {
            g.setColour (c.withAlpha (wetAlpha));
            g.fillRect (x + 1.0f, cy - w * 0.5f, 1.0f, w);
        }
    }
}

void Stage::paint (juce::Graphics& g)
{
    const auto id = ui.lane();
    const auto& lane = ui.currentLane();
    const auto& mode = spec (id).modes[static_cast<size_t> (juce::jlimit (0, static_cast<int> (spec (id).modes.size()) - 1, lane.mode))];
    const auto paper = paperArea();
    const auto area = curveArea();
    const auto colourPaper = lane.on ? ui::paper (id) : dullPaper (id);

    // Axis labels at the left: what the top and the bottom of the strip mean.
    g.setFont (font (Weight::medium, 13.0f));
    g.setColour (colour::muted);
    const auto labelWidth = gutter - 10.0f;
    g.drawFittedText (mode.top, juce::Rectangle<float> (0, area.getY() - 4.0f, labelWidth, 34.0f).toNearestInt(), juce::Justification::topRight, 2, 1.0f);
    g.drawFittedText (mode.bottom, juce::Rectangle<float> (0, area.getBottom() - 32.0f, labelWidth, 34.0f).toNearestInt(), juce::Justification::bottomRight, 2, 1.0f);
    g.setColour (colour::hairline);
    for (auto y : { 0.25f, 0.5f, 0.75f })
        g.fillRect (labelWidth + 2.0f, toScreen (0, y).y - 0.5f, 6.0f, 1.0f);

    juce::Path paperShape;
    paperShape.addRoundedRectangle (paper, 6.0f);
    g.setColour (colourPaper);
    g.fillPath (paperShape);
    if (! lane.on)
    {
        g.setColour (ui::paper (id));
        g.fillRect (paper.withWidth (3.0f).reduced (0, 6.0f));
    }

    paintPaper (g, paper, paperShape, area, colourPaper, lane.on, lane.curve);

    // The hovered slope, with its bend handle.
    if (hover.kind == Hit::Kind::segment && hover.index + 1 < lane.curve.size)
    {
        const auto& a = lane.curve.points[static_cast<size_t> (hover.index)];
        const auto& b = lane.curve.points[static_cast<size_t> (hover.index + 1)];
        Curve piece;
        piece.points[0] = a;
        piece.points[1] = b;
        piece.size = 2;
        auto path = outline (piece, area);
        g.setColour (colour::slit);
        g.strokePath (path, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const auto mx = (a.x + b.x) * 0.5f;
        const auto handle = toScreen (mx, bendSegment (a, b, mx));
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (handle));
        g.setColour (colour::ink);
        g.drawEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (handle), 1.5f);
    }

    // The points, as small eyelets on the ink's edge.
    if (ui.tool == Tool::point)
    {
        const auto dense = lane.curve.size > 40;
        for (int i = 0; i < lane.curve.size; ++i)
        {
            const auto& p = lane.curve.points[static_cast<size_t> (i)];
            const auto active = (hover.kind == Hit::Kind::point && hover.index == i) || (drag && drag->kind == Hit::Kind::point && drag->index == i);
            const auto r = active ? 6.5f : dense ? 3.0f : 4.5f;
            const auto at = toScreen (p.x, p.y);
            g.setColour (active ? colour::slit : colourPaper);
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (at));
            g.setColour (colour::ink);
            g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (at), 1.75f);
        }
    }
    if (! lane.on)
    {
        g.setFont (font (Weight::bold, 14.0f));
        const auto text = juce::String (spec (id).name) + " is off";
        const auto w = static_cast<float> (juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text)) + 20.0f;
        const auto tag = juce::Rectangle<float> (paper.getRight() - w - 10.0f, paper.getY() + notchBand + 6.0f, w, 24.0f);
        g.setColour (colour::panel);
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (colour::text);
        g.drawText (text, tag, juce::Justification::centred, false);
    }

    // The value under the mouse, in the lane's own units.
    if (mouse && area.expanded (4.0f).contains (*mouse) && (! drag || drag->kind == Hit::Kind::point))
    {
        auto y = toCurve (*mouse, false).y;
        if (hover.kind == Hit::Kind::point && hover.index < lane.curve.size)
            y = lane.curve.points[static_cast<size_t> (hover.index)].y;
        else if (drag && drag->kind == Hit::Kind::point && drag->index < lane.curve.size)
            y = lane.curve.points[static_cast<size_t> (drag->index)].y;
        const auto text = valueText (id, lane, y);
        g.setFont (font (Weight::bold, 13.0f));
        const auto w = static_cast<float> (juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text)) + 16.0f;
        auto tag = juce::Rectangle<float> (mouse->x + 14.0f, mouse->y - 30.0f, w, 22.0f);
        if (tag.getRight() > paper.getRight() - 4.0f)
            tag.setX (mouse->x - 14.0f - w);
        if (tag.getY() < paper.getY() + notchBand)
            tag.setY (mouse->y + 14.0f);
        g.setColour (colour::ink);
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (colourPaper.withAlpha (0.6f));
        g.drawRoundedRectangle (tag.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (colour::text);
        g.drawText (text, tag, juce::Justification::centred, false);
    }
}

void Stage::paintPaper (juce::Graphics& g, juce::Rectangle<float> paper, const juce::Path& paperShape, juce::Rectangle<float> area,
                        juce::Colour colourPaper, bool on, const Curve& curve) const
{
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (paperShape);

    // The slits punched along the top, one per grid step. The one the light passes through glows.
    const auto cells = ui.grid;
    const auto cellWidth = area.getWidth() / static_cast<float> (cells);
    const auto lit = juce::jlimit (0, cells - 1, static_cast<int> (phase * static_cast<float> (cells)));
    for (int c = 0; c < cells; ++c)
    {
        const auto w = juce::jlimit (3.0f, 12.0f, cellWidth * 0.3f);
        const auto r = juce::Rectangle<float> (w, 11.0f).withCentre ({ area.getX() + (static_cast<float> (c) + 0.5f) * cellWidth, paper.getY() + 11.0f });
        g.setColour (c == lit ? colour::slit.withAlpha (sounding ? 1.0f : 0.55f) : colour::drum);
        g.fillRoundedRectangle (r, 2.0f);
    }

    // The grid, printed faintly.
    for (int c = 1; c < cells; ++c)
    {
        const auto x = area.getX() + static_cast<float> (c) * cellWidth;
        const auto strong = cells % 4 == 0 && c % (cells / 4) == 0;
        g.setColour (colour::ink.withAlpha (strong ? 0.16f : 0.08f));
        g.fillRect (x - 0.5f, area.getY(), 1.0f, area.getHeight());
    }
    for (auto y : { 0.25f, 0.5f, 0.75f })
    {
        g.setColour (colour::ink.withAlpha (0.07f));
        g.fillRect (area.getX(), toScreen (0, y).y - 0.5f, area.getWidth(), 1.0f);
    }
    g.setColour (colour::ink.withAlpha (0.12f));
    g.fillRect (area.getX(), area.getY() - 0.5f, area.getWidth(), 1.0f);

    // The sound, as fine hatching behind the ink, and pale through it.
    paintScope (g, area, colour::ink, 0.2f, 0.07f);
    const auto ink = silhouette (curve, area);
    g.setColour (on ? colour::ink : colour::ink.withAlpha (0.55f));
    g.fillPath (ink);
    if (! on) // a pale line keeps the curve readable on dull paper
    {
        g.setColour (colourPaper.brighter (0.6f).withAlpha (0.7f));
        g.strokePath (outline (curve, area), juce::PathStrokeType (1.5f));
    }
    {
        juce::Graphics::ScopedSaveState inside (g);
        g.reduceClipRegion (ink);
        paintScope (g, area, colourPaper, 0.22f, 0.08f);
    }

    // The light slit: where the drum is now.
    {
        const auto x = toScreen (phase, 0).x;
        const auto strength = sounding && ui.currentLane().on ? 1.0f : 0.4f;
        juce::ColourGradient glow (colour::slit.withAlpha (0.0f), x - 22.0f, 0, colour::slit.withAlpha (0.0f), x + 22.0f, 0, false);
        glow.addColour (0.5, colour::slit.withAlpha (0.5f * strength));
        g.setGradientFill (glow);
        g.fillRect (x - 22.0f, paper.getY() + notchBand, 44.0f, paper.getHeight() - notchBand);
        g.setColour (colour::slit.withAlpha (strength));
        g.fillRect (x - 1.0f, paper.getY() + notchBand, 2.0f, paper.getHeight() - notchBand);
    }
}

void Stage::mouseMove (const juce::MouseEvent& e)
{
    mouse = e.position;
    setHover (find (e.position));
    repaint();
}

void Stage::mouseExit (const juce::MouseEvent&)
{
    mouse.reset();
    setHover ({});
    repaint();
}

void Stage::mouseDown (const juce::MouseEvent& e)
{
    mouse = e.position;
    const auto hit = find (e.position);
    const auto& curve = ui.currentLane().curve;

    if (e.mods.isPopupMenu())
    {
        if (hit.kind == Hit::Kind::point && hit.index > 0 && hit.index + 1 < curve.size)
        {
            auto points = pointsOf (curve);
            points.erase (points.begin() + hit.index);
            ui.beginGesture();
            ui.editLane ([&] (Lane& l) { l.curve = Curve::from (points); });
            setHover ({});
            return;
        }
        showMenu();
        return;
    }

    ui.beginGesture();
    if (ui.tool != Tool::point)
    {
        lastPaint = e.position;
        paintCells (e.position, e.position);
        return;
    }

    if (hit.kind != Hit::Kind::none)
    {
        drag = Drag { hit.kind, hit.index, curve };
        return;
    }
    if (curve.size >= maxPoints - 2 || ! curveArea().expanded (pointRadius).contains (e.position))
        return;

    // Add a point where the mouse is, and keep dragging it.
    const auto at = toCurve (e.position, snapping (e));
    auto points = pointsOf (curve);
    const auto index = static_cast<int> (std::count_if (points.begin(), points.end(), [&] (const Point& p) { return p.x <= at.x; }));
    points.push_back ({ at.x, at.y, 0.0f });
    const auto next = Curve::from (points);
    ui.editLane ([&] (Lane& l) { l.curve = next; });
    drag = Drag { Hit::Kind::point, juce::jlimit (0, next.size - 1, index), next };
    setHover ({ Hit::Kind::point, drag->index });
    repaint();
}

void Stage::mouseDrag (const juce::MouseEvent& e)
{
    mouse = e.position;
    if (e.mods.isPopupMenu())
        return;
    if (ui.tool != Tool::point)
    {
        paintCells (lastPaint, e.position);
        lastPaint = e.position;
        return;
    }
    if (! drag)
        return;

    auto points = pointsOf (drag->start);
    auto& p = points[static_cast<size_t> (drag->index)];
    if (drag->kind == Hit::Kind::point)
    {
        const auto at = toCurve (e.position, snapping (e));
        const auto last = static_cast<int> (points.size()) - 1;
        p.y = at.y;
        p.x = drag->index == 0 ? 0.0f
            : drag->index == last ? 1.0f
                                  : juce::jlimit (points[static_cast<size_t> (drag->index - 1)].x, points[static_cast<size_t> (drag->index + 1)].x, at.x);
    }
    else
    {
        // Dragging up lifts the middle of the slope, whichever way it runs.
        const auto& b = points[static_cast<size_t> (drag->index + 1)];
        const auto direction = b.y > p.y ? 1.0f : -1.0f;
        p.bend = juce::jlimit (-1.0f, 1.0f, p.bend + e.getDistanceFromDragStartY() / 140.0f * direction);
    }
    ui.editLane ([&] (Lane& l) { l.curve = Curve::from (points); });
}

void Stage::mouseUp (const juce::MouseEvent& e)
{
    drag.reset();
    mouse = e.position;
    setHover (find (e.position));
    repaint();
}

void Stage::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (ui.tool != Tool::point)
        return;
    const auto hit = find (e.position);
    const auto& curve = ui.currentLane().curve;
    if (hit.kind == Hit::Kind::segment)
    {
        ui.editOnce ([&] (Bank& b) { b.scenes[static_cast<size_t> (ui.scene())].lanes[static_cast<size_t> (ui.lane())].curve.points[static_cast<size_t> (hit.index)].bend = 0.0f; });
        return;
    }
    if (hit.kind != Hit::Kind::point || hit.index == 0 || hit.index + 1 >= curve.size)
        return;
    auto points = pointsOf (curve);
    points.erase (points.begin() + hit.index);
    ui.editOnce ([&] (Bank& b) { b.scenes[static_cast<size_t> (ui.scene())].lanes[static_cast<size_t> (ui.lane())].curve = Curve::from (points); });
    setHover (find (e.position));
}

void Stage::paintCells (juce::Point<float> from, juce::Point<float> to)
{
    const auto a = toCurve (from, false), b = toCurve (to, false);
    const auto cells = ui.grid;
    const auto cellOf = [&] (float x) { return juce::jlimit (0, cells - 1, static_cast<int> (x * static_cast<float> (cells))); };
    const auto first = cellOf (a.x), last = cellOf (b.x);
    auto curve = ui.currentLane().curve;
    const auto step = first <= last ? 1 : -1;
    for (int c = first;; c += step)
    {
        const auto t = first == last ? 1.0f : static_cast<float> (c - first) / static_cast<float> (last - first);
        const auto y = a.y + (b.y - a.y) * t;
        const auto x0 = static_cast<float> (c) / static_cast<float> (cells), x1 = static_cast<float> (c + 1) / static_cast<float> (cells);
        curve = paintCell (curve, x0, x1, ui.tool == Tool::ramp ? 0.0f : y, y);
        if (c == last)
            break;
    }
    if (! (curve == ui.currentLane().curve))
        ui.editLane ([&] (Lane& l) { l.curve = curve; });
}

void Stage::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("Copy curve", [this] { ui.copiedCurve = ui.currentLane().curve; });
    menu.addItem ("Paste curve", ui.copiedCurve.has_value(), false, [this]
    {
        if (ui.copiedCurve)
        {
            const auto pasted = *ui.copiedCurve;
            ui.beginGesture();
            ui.editLane ([&] (Lane& l) { l.curve = pasted; });
        }
    });
    menu.addSeparator();
    menu.addItem ("Clear curve", [this]
    {
        ui.beginGesture();
        ui.editLane ([] (Lane& l) { l.curve = Curve::from (shapes().front().points); });
    });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}
}
