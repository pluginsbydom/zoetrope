// Draws the editor to PNG files, for a person to look at: ZoetropeSnapshot <folder>
#include "../src/PluginEditor.h"
#include "../src/UiRail.h"
#include "../src/UiStage.h"
#include <cmath>
#include <iostream>

namespace
{
using namespace zoe;

// A drum loop's peaks, by position in the bar: kicks on the beats, a snare on 2 and 4, hats between.
float drums (float phase)
{
    const auto beat = std::fmod (phase * 4.0f, 1.0f);
    const auto eighth = std::fmod (phase * 8.0f, 1.0f);
    const auto beatIndex = static_cast<int> (phase * 4.0f);
    const auto kick = std::exp (-beat * 9.0f);
    const auto snare = (beatIndex % 2 == 1) ? 0.8f * std::exp (-beat * 6.0f) : 0.0f;
    const auto hat = 0.3f * std::exp (-eighth * 20.0f);
    return juce::jlimit (0.0f, 1.0f, 0.06f + juce::jmax (kick * 0.95f, snare, hat));
}

void fakeTelemetry (Processor& p, LaneId scoped, int sounding, int held)
{
    auto& t = p.engine.telemetry;
    const auto bank = *p.document.snapshot();
    const auto& lane = bank.scenes[static_cast<size_t> (juce::jmax (0, sounding))].lanes[static_cast<size_t> (scoped)];
    for (size_t i = 0; i < Telemetry::bins; ++i)
    {
        const auto phase = static_cast<float> (i) / Telemetry::bins;
        const auto dry = drums (phase);
        t.dryPeak[i] = dry;
        t.wetPeak[i] = dry * (lane.on ? 0.25f + 0.75f * lane.curve.at (phase) : 1.0f);
    }
    for (size_t i = 0; i < numLanes; ++i)
    {
        t.phase[i] = std::fmod (0.37f + 0.11f * static_cast<float> (i), 1.0f);
        t.value[i] = 0.5f;
    }
    t.scene = sounding;
    t.heldKey = held;
    t.outputPeak = 0.55f;
}

bool write (Editor& editor, const juce::File& file, juce::Rectangle<int> area = {}, float scale = 1.0f)
{
    for (int i = 0; i < 3; ++i)
        editor.tick();
    const auto image = editor.createComponentSnapshot (area.isEmpty() ? editor.getLocalBounds() : area, true, scale);
    file.deleteFile();
    juce::FileOutputStream out (file);
    if (! out.openedOk() || ! juce::PNGImageFormat().writeImageToStream (image, out))
    {
        std::cerr << "Could not write " << file.getFullPathName() << "\n";
        return false;
    }
    std::cout << file.getFullPathName() << "\n";
    return true;
}

void setParameter (Processor& p, const char* id, float value)
{
    auto* param = p.parameters.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

// ---- Interaction checks: drive the editor's controls the way a mouse does and read the document back ----

juce::Component* findTitled (juce::Component& root, const juce::String& title)
{
    if (root.getTitle() == title)
        return &root;
    for (auto* child : root.getChildren())
        if (auto* found = findTitled (*child, title))
            return found;
    return nullptr;
}

juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> at, juce::Point<float> down, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0,
             &c, &c, now, down, now, clicks, at != down };
}

void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, int steps = 6)
{
    c.mouseDown (mouseAt (c, from, from));
    for (int i = 1; i <= steps; ++i)
        c.mouseDrag (mouseAt (c, from + (to - from) * (static_cast<float> (i) / static_cast<float> (steps)), from));
    c.mouseUp (mouseAt (c, to, from));
}

int runChecks()
{
    Processor processor;
    std::unique_ptr<Editor> editor (dynamic_cast<Editor*> (processor.createEditor()));
    auto& ui = editor->context();
    auto& doc = processor.document;
    int failures = 0;
    auto check = [&] (bool good, const char* what)
    {
        std::cout << (good ? "pass  " : "FAIL  ") << what << "\n";
        failures += good ? 0 : 1;
    };
    auto undo = [&]
    {
        doc.undo();
        doc.dispatchPendingMessages();
    };
    auto lane = [&] (LaneId id) -> const Lane& { return ui.bank().scenes[static_cast<size_t> (ui.scene())].lanes[static_cast<size_t> (id)]; };
    auto near = [] (float a, float b) { return std::abs (a - b) < 0.01f; };

    ui.selectLane (LaneId::filter);
    auto* stage = dynamic_cast<ui::Stage*> (findTitled (*editor, "Stage"));
    check (stage != nullptr, "the stage is found by its title");
    if (stage == nullptr)
        return failures;

    // Point tool: a click in empty space adds a point, the same drag moves it, and one undo takes both back.
    const auto before = lane (LaneId::filter).curve;
    drag (*stage, stage->toScreen (0.25f, 0.95f), stage->toScreen (0.3125f, 0.8f));
    const auto& added = lane (LaneId::filter).curve;
    const auto moved = std::any_of (added.points.begin(), added.points.begin() + added.size, [&] (const zoe::Point& p) { return near (p.x, 0.3125f) && near (p.y, 0.8f); });
    check (added.size == before.size + 1 && moved, "click adds a point and dragging moves it, on the grid");
    undo();
    check (lane (LaneId::filter).curve == before, "one undo takes back the whole drag");

    // Dragging a point.
    const auto middle = before.points[1];
    drag (*stage, stage->toScreen (middle.x, middle.y), stage->toScreen (0.625f, 0.5f));
    check (near (lane (LaneId::filter).curve.points[1].x, 0.625f) && near (lane (LaneId::filter).curve.points[1].y, 0.5f), "dragging a point moves it");
    undo();

    // Bending a slope: drag the middle of the first segment up.
    {
        const auto& a = before.points[0];
        const auto& b = before.points[1];
        const auto mx = (a.x + b.x) * 0.5f;
        const auto from = stage->toScreen (mx, bendSegment (a, b, mx));
        drag (*stage, from, from.translated (0, -60.0f));
        const auto& bent = lane (LaneId::filter).curve;
        check (bent.size == before.size && bent.points[0].bend != a.bend && bent.at (mx) > before.at (mx), "dragging a slope up bends it upward");
        undo();
    }

    // Double-click deletes a point.
    {
        const auto at = stage->toScreen (middle.x, middle.y);
        stage->mouseDoubleClick (mouseAt (*stage, at, at, juce::ModifierKeys::leftButtonModifier, 2));
        check (lane (LaneId::filter).curve.size == before.size - 1, "double-click deletes a point");
        undo();
        check (lane (LaneId::filter).curve == before, "undo brings the point back");
    }

    // Step tool: paint four cells at half height.
    ui.tool = ui::Tool::step;
    ui.changed();
    drag (*stage, stage->toScreen (0.26f, 0.5f), stage->toScreen (0.49f, 0.5f));
    {
        const auto& c = lane (LaneId::filter).curve;
        bool flat = true;
        for (auto x : { 0.26f, 0.32f, 0.4f, 0.48f })
            flat = flat && near (c.at (x), 0.5f);
        check (flat && near (c.at (0.1f), before.at (0.1f)) && near (c.at (0.8f), before.at (0.8f)), "the step tool paints flat cells and leaves the rest");
    }
    undo();
    check (lane (LaneId::filter).curve == before, "one undo takes back a painted stroke");

    // Ramp tool: one cell rises from the floor to the mouse.
    ui.tool = ui::Tool::ramp;
    ui.changed();
    drag (*stage, stage->toScreen (0.53f, 0.75f), stage->toScreen (0.55f, 0.75f), 1);
    {
        const auto& c = lane (LaneId::filter).curve;
        check (c.at (0.5f + 0.001f) < 0.05f && near (c.at (0.5625f - 0.0001f), 0.75f), "the ramp tool paints a rising ramp in the cell");
    }
    undo();
    ui.tool = ui::Tool::point;
    ui.changed();

    // Toolbar.
    if (auto* flip = dynamic_cast<juce::Button*> (findTitled (*editor, "Flip")))
    {
        flip->onClick();
        check (near (lane (LaneId::filter).curve.points[1].y, 1.0f - middle.y), "flip turns the curve upside down");
        undo();
    }
    if (auto* repeat = dynamic_cast<juce::Button*> (findTitled (*editor, "Repeat twice")))
    {
        repeat->onClick();
        check (near (lane (LaneId::filter).curve.at (0.25f), before.at (0.5f)), "repeat squeezes the curve into each half");
        undo();
    }

    // Lane rail: the eyelet turns a lane on, the handle moves it.
    if (auto* eyelet = dynamic_cast<juce::Button*> (findTitled (*editor, "Drive on")))
    {
        const auto was = lane (LaneId::drive).on;
        eyelet->onClick();
        check (lane (LaneId::drive).on != was, "the eyelet turns its lane on and off");
        undo();
    }
    auto* rail = findTitled (*editor, "Lanes");
    if (auto* handle = findTitled (*editor, "Move stutter"); handle != nullptr && rail != nullptr)
    {
        // The handle moves with the strip, so each event is placed where the mouse is now, as JUCE does.
        const auto order = ui.currentScene().order;
        const auto start = rail->getLocalPoint (handle, juce::Point<float> (10.0f, 20.0f));
        const auto local = [&] (float dy) { return handle->getLocalPoint (rail, start.translated (0, dy)); };
        const auto down = local (0);
        handle->mouseDown (mouseAt (*handle, down, down));
        for (int i = 1; i <= 6; ++i)
            handle->mouseDrag (mouseAt (*handle, local (static_cast<float> (i) * 0.5f * ui::Rail::pitch), down));
        handle->mouseUp (mouseAt (*handle, local (3.0f * ui::Rail::pitch), down));
        const auto& now = ui.currentScene().order;
        check (now[3] == static_cast<juce::uint8> (LaneId::stutter) && now[0] == order[1], "dragging a strip's handle moves it down the order");
        undo();
        check (ui.currentScene().order == order, "one undo puts the order back");
    }

    // Knobs write the lane, and each turn is one undo step.
    if (auto* resonance = dynamic_cast<juce::Slider*> (findTitled (*editor, "Resonance")))
    {
        resonance->setValue (80.0, juce::sendNotificationSync);
        check (near (lane (LaneId::filter).knobs[2], 80.0f), "a lane knob writes its value");
        undo();
        check (near (lane (LaneId::filter).knobs[2], spec (LaneId::filter).knobs[2].initial), "undo puts the knob back");
    }

    // Scene reel: a click selects the scene through the host parameter.
    if (auto* frame = findTitled (*editor, "Scene 3"))
    {
        frame->mouseDown (mouseAt (*frame, { 10, 10 }, { 10, 10 }));
        frame->mouseUp (mouseAt (*frame, { 10, 10 }, { 10, 10 }));
        check (ui.scene() == 2 && juce::roundToInt (processor.parameters.getRawParameterValue (ids::scene)->load()) == 2, "clicking a frame selects its scene");
    }

    editor.reset();
    return failures;
}
}

int main (int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "Usage: ZoetropeSnapshot <folder>\n";
        return 2;
    }
    const juce::ScopedJuceInitialiser_GUI gui;
    const juce::File folder (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])));
    folder.createDirectory();

    const auto failures = runChecks();
    if (failures > 0)
        std::cerr << failures << " interaction checks failed\n";

    Processor processor;
    std::unique_ptr<Editor> editor (dynamic_cast<Editor*> (processor.createEditor()));
    auto& ui = editor->context();

    // The editor with the stub engine: every telemetry value at zero.
    bool ok = write (*editor, folder.getChildFile ("stub-engine.png"));

    // A scene with some lanes on, so both paper states show.
    ui.editOnce ([] (Bank& b)
    {
        for (auto id : { LaneId::stutter, LaneId::filter, LaneId::volume, LaneId::space })
            b.scenes[0].lanes[static_cast<size_t> (id)].on = true;
        b.scenes[0].setName ("Glitch drop");
        b.scenes[4] = b.scenes[0];
        b.scenes[4].setName ("Tape stop build");
        b.scenes[4].lanes[static_cast<size_t> (LaneId::time)].on = true;
        b.scenes[1].lanes[static_cast<size_t> (LaneId::drive)].on = true;
        b.scenes[1].setName ("Dirty");
    });

    fakeTelemetry (processor, ui.lane(), 0, -1);
    ok = write (*editor, folder.getChildFile ("default.png")) && ok;

    // Close-ups at twice the size, for checking type and alignment.
    const auto details = folder.getChildFile ("detail");
    details.createDirectory();
    ok = write (*editor, details.getChildFile ("header-left.png"), { 0, 0, 560, 64 }, 2.0f) && ok;
    ok = write (*editor, details.getChildFile ("header-right.png"), { 560, 0, 560, 64 }, 2.0f) && ok;
    ok = write (*editor, details.getChildFile ("rail.png"), { 0, 64, 290, 280 }, 2.0f) && ok;
    ok = write (*editor, details.getChildFile ("stage.png"), { 280, 64, 560, 330 }, 2.0f) && ok;
    ok = write (*editor, details.getChildFile ("knobs.png"), { 280, 460, 840, 140 }, 2.0f) && ok;
    ok = write (*editor, details.getChildFile ("reel.png"), { 0, 590, 600, 130 }, 2.0f) && ok;

    for (size_t i = 0; i < numLanes; ++i)
    {
        const auto id = static_cast<LaneId> (i);
        ui.selectLane (id);
        fakeTelemetry (processor, id, 0, -1);
        ok = write (*editor, folder.getChildFile ("lane-" + juce::String (spec (id).key) + ".png")) && ok;
    }

    // The stage under the mouse: a slope ready to bend, then a point with its value.
    ui.selectLane (LaneId::filter);
    fakeTelemetry (processor, LaneId::filter, 0, -1);
    if (auto* stage = dynamic_cast<ui::Stage*> (findTitled (*editor, "Stage")))
    {
        const auto& c = ui.currentLane().curve;
        const auto mx = (c.points[0].x + c.points[1].x) * 0.5f;
        const auto overSlope = stage->toScreen (mx, bendSegment (c.points[0], c.points[1], mx));
        const auto overPoint = stage->toScreen (c.points[1].x, c.points[1].y).translated (2.0f, -1.0f);
        const juce::Rectangle<int> area (280, 140, 840, 330);
        stage->mouseMove (mouseAt (*stage, overSlope, overSlope));
        ok = write (*editor, details.getChildFile ("hover-slope.png"), area, 1.5f) && ok;
        stage->mouseMove (mouseAt (*stage, overPoint, overPoint));
        ok = write (*editor, details.getChildFile ("hover-point.png"), area, 1.5f) && ok;
        stage->mouseExit (mouseAt (*stage, overPoint, overPoint));
        ui.say ("notes.txt is not a Zoetrope bank");
        ok = write (*editor, details.getChildFile ("message.png"), area, 1.5f) && ok;
        ui.say ({});
    }

    setParameter (processor, ids::trigger, 1.0f);
    fakeTelemetry (processor, LaneId::filter, 4, 4);
    ok = write (*editor, folder.getChildFile ("keys-held.png")) && ok;

    editor->setSize (Editor::designWidth * 3 / 2, Editor::designHeight * 3 / 2);
    ok = write (*editor, folder.getChildFile ("keys-held@1.5.png")) && ok;

    setParameter (processor, ids::trigger, 0.0f);
    ui.selectLane (LaneId::stutter);
    fakeTelemetry (processor, LaneId::stutter, 0, -1);
    ok = write (*editor, folder.getChildFile ("default@1.5.png")) && ok;

    editor->setSize (Editor::designWidth * 3 / 4, Editor::designHeight * 3 / 4);
    ok = write (*editor, folder.getChildFile ("default@0.75.png")) && ok;

    editor.reset();
    return ok && failures == 0 ? 0 : 1;
}
