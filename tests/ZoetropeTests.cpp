#include "../src/PluginProcessor.h"
#include <cmath>
#include <iostream>
#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <pthread.h>
#endif

using namespace zoe;

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    if (! ok)
    {
        ++failures;
        std::cout << "FAIL " << what << std::endl;
    }
}

using Signal = std::vector<float>;
struct Stereo { Signal l, r; };
struct Event { int sample; juce::MidiMessage message; };

Stereo noise (int n, float amplitude, int seed = 1)
{
    juce::Random random (seed);
    Stereo s { Signal (static_cast<size_t> (n)), Signal (static_cast<size_t> (n)) };
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        s.l[i] = amplitude * (2.0f * random.nextFloat() - 1.0f);
        s.r[i] = amplitude * (2.0f * random.nextFloat() - 1.0f);
    }
    return s;
}

Stereo sine (int n, double hz, double rate, float amplitude)
{
    Stereo s { Signal (static_cast<size_t> (n)), Signal (static_cast<size_t> (n)) };
    for (size_t i = 0; i < s.l.size(); ++i)
        s.l[i] = s.r[i] = amplitude * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * hz * static_cast<double> (i) / rate));
    return s;
}

int rateIndex (const char* name)
{
    for (size_t i = 0; i < rates().size(); ++i)
        if (juce::String (rates()[i].name) == name)
            return static_cast<int> (i);
    jassertfalse;
    return 0;
}

int divisionIndex (const char* name)
{
    for (size_t i = 0; i < divisions().size(); ++i)
        if (juce::String (divisions()[i].name) == name)
            return static_cast<int> (i);
    jassertfalse;
    return 0;
}

Curve shape (const char* name)
{
    for (const auto& s : shapes())
        if (juce::String (s.name) == name)
            return Curve::from (s.points);
    jassertfalse;
    return {};
}

Curve flat (float y) { return Curve::from ({ { 0, y, 0 }, { 1, y, 0 } }); }
Curve ramp01() { return Curve::from ({ { 0, 0.02f, 0 }, { 1, 1, 0 } }); }

Lane& lane (Bank& bank, int scene, LaneId id) { return bank.scenes[static_cast<size_t> (scene)].lanes[static_cast<size_t> (id)]; }

// Plays a signal through an Engine in blocks, keeping time the way the Processor does.
struct Rig
{
    Engine engine;
    EngineSettings settings;
    double rate, bpm = 120.0, quarters = 0.0;

    Rig (const Bank& bank, double sampleRate = 48000.0, int maxBlock = 512) : rate (sampleRate)
    {
        engine.setBank (bank);
        engine.prepare (sampleRate, maxBlock);
        settings.amounts.fill (1.0f);
        settings.quantiseQuarters = 0.0;
    }

    double samplesPerQuarter() const { return rate * 60.0 / bpm; }

    void run (Stereo& s, int block, const std::vector<Event>& events = {})
    {
        const auto total = static_cast<int> (s.l.size());
        for (int start = 0; start < total; start += block)
        {
            const auto n = juce::jmin (block, total - start);
            float* channels[] { s.l.data() + start, s.r.data() + start };
            juce::AudioBuffer<float> buffer (channels, 2, n);
            juce::MidiBuffer midi;
            for (const auto& e : events)
                if (e.sample >= start && e.sample < start + n)
                    midi.addEvent (e.message, e.sample - start);
            engine.process (buffer, midi, settings, { bpm, quarters });
            quarters += n * bpm / 60.0 / rate;
        }
    }
};

float rms (const Signal& s, int from, int to)
{
    double sum = 0;
    for (int i = from; i < to; ++i)
        sum += static_cast<double> (s[static_cast<size_t> (i)]) * s[static_cast<size_t> (i)];
    return static_cast<float> (std::sqrt (sum / juce::jmax (1, to - from)));
}

float maxDifference (const Stereo& a, const Stereo& b, int from, int to)
{
    float worst = 0;
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<size_t> (i);
        worst = juce::jmax (worst, std::abs (a.l[k] - b.l[k]), std::abs (a.r[k] - b.r[k]));
    }
    return worst;
}

// ---- Bank files ----

void testJson()
{
    for (const auto& factory : factoryBanks())
    {
        const auto back = bankFromJson (toJson (factory.bank));
        check (back != nullptr && *back == factory.bank, juce::String ("JSON round trip of ") + factory.name);
    }

    for (const auto* junk : { "", "not json", "{}", "[]", "{\"zoetrope\":1}", "{\"scenes\":[]}", "{\"zoetrope\":1,\"scenes\":7}" })
        check (bankFromJson (junk) == nullptr, juce::String ("rejects junk: ") + junk);

    auto wild = bankFromJson (R"({"zoetrope":1,"scenes":[{"name":"Wild","lanes":{"filter":{"on":true,"mode":42,"rate":"bogus","smooth":-3,
        "low":5,"high":1e9,"knobs":[1e9,-5,500],"curve":[[-1,2,0],[0.5,0.5,9],[2,-1,0]]}}}]})");
    check (wild != nullptr, "parses a bank with out-of-range values");
    if (wild)
    {
        const auto& f = lane (*wild, 0, LaneId::filter);
        const auto& s = spec (LaneId::filter);
        check (f.on && f.mode == static_cast<int> (s.modes.size()) - 1, "clamps the mode");
        check (f.smoothMs == 0.0f && f.bandLow == 20.0f && f.bandHigh == 20000.0f, "clamps smoothing and band");
        for (size_t k = 0; k < numKnobs; ++k)
            check (f.knobs[k] >= s.knobs[k].min && f.knobs[k] <= s.knobs[k].max, "clamps knob " + juce::String (static_cast<int> (k)));
        check (f.knobs[0] == s.knobs[0].max && f.knobs[1] == s.knobs[1].min, "clamps knobs to their nearest end");
        const auto& c = f.curve;
        auto valid = c.size >= 2 && c.points[0].x == 0.0f && c.points[static_cast<size_t> (c.size - 1)].x == 1.0f;
        for (int i = 0; i < c.size; ++i)
        {
            const auto& p = c.points[static_cast<size_t> (i)];
            valid = valid && p.y >= 0 && p.y <= 1 && p.bend >= -1 && p.bend <= 1 && (i == 0 || p.x >= c.points[static_cast<size_t> (i - 1)].x);
        }
        check (valid, "clamps the curve into a valid one");
    }
}

// ---- Engine ----

void testBypass()
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        for (const auto block : { 1, 64, 512, 4097 })
        {
            Rig rig (*emptyBank(), rate, block);
            const auto input = noise (static_cast<int> (rate * 0.5), 0.5f, block);
            auto output = input;
            rig.run (output, block);
            check (maxDifference (input, output, 0, static_cast<int> (input.l.size())) <= 1.0e-6f,
                   "every lane off passes sound through at " + juce::String (rate) + " Hz, block " + juce::String (block));
        }
}

void testVolumePulse()
{
    const auto owned = emptyBank();
    auto& bank = *owned;
    auto& v = lane (bank, 0, LaneId::volume);
    v.on = true;
    v.rate = rateIndex ("1/4");
    v.curve = shape ("Pulse"); // up for the first half of each beat, down for the second
    Rig rig (bank);
    const auto input = noise (48000 * 2, 0.5f);
    auto output = input;
    rig.run (output, 256);

    const auto beat = static_cast<int> (rig.samplesPerQuarter()), margin = 720; // 15 ms for the 2 ms smoothing to settle
    const auto inputRms = rms (input.l, 0, static_cast<int> (input.l.size()));
    float worstLow = 0, worstHigh = 0;
    for (int b = 0; b < 3; ++b)
    {
        const auto at = b * beat;
        worstHigh = juce::jmax (worstHigh, std::abs (rms (output.l, at + margin, at + beat / 2 - margin) / inputRms - 1.0f));
        worstLow = juce::jmax (worstLow, rms (output.l, at + beat / 2 + margin, at + beat - margin) / inputRms);
    }
    check (worstHigh < 0.05f, "volume pulse: the high half keeps the input level (off by " + juce::String (worstHigh) + ")");
    check (worstLow < 0.01f, "volume pulse: the low half is near silent (" + juce::String (worstLow) + " of input)");
}

void testStutterRepeats()
{
    const auto owned = emptyBank();
    auto& bank = *owned;
    auto& s = lane (bank, 0, LaneId::stutter);
    s.on = true;
    s.rate = rateIndex ("1 bar");
    s.knobs = { static_cast<float> (divisionIndex ("1/16")), static_cast<float> (divisionIndex ("1/16")), 100.0f };
    s.curve = flat (1.0f);
    Rig rig (bank);
    const auto input = noise (static_cast<int> (rig.samplesPerQuarter() * 4), 0.5f);
    auto output = input;
    rig.run (output, 128);

    const auto slice = static_cast<int> (rig.samplesPerQuarter() / 4), declick = 200;
    check (maxDifference (input, output, 0, slice) < 1.0e-6f, "stutter: the first repetition is the live sound");
    float worst = 0, moved = 0;
    for (int k = 1; k < 16; ++k)
        for (int i = declick; i < slice; ++i)
        {
            const auto at = static_cast<size_t> (k * slice + i);
            worst = juce::jmax (worst, std::abs (output.l[at] - input.l[static_cast<size_t> (i)]));
            moved = juce::jmax (moved, std::abs (output.l[at] - input.l[at]));
        }
    check (worst < 1.0e-6f, "stutter: every later 1/16 repeats the first one (off by " + juce::String (worst) + ")");
    check (moved > 0.1f, "stutter: the repeats differ from the live sound");
}

// The biggest jump between neighbouring samples, a crude click detector.
float roughness (const Stereo& s, int from, int to)
{
    float worst = 0;
    for (int i = juce::jmax (1, from); i < to; ++i)
    {
        const auto k = static_cast<size_t> (i);
        worst = juce::jmax (worst, std::abs (s.l[k] - s.l[k - 1]), std::abs (s.r[k] - s.r[k - 1]));
    }
    return worst;
}

// An accelerating roll on a low sine: every jump back into the slice is crossfaded.
void testStutterRollsDoNotClick()
{
    for (const auto mode : { 0, 1 })
    {
        const auto owned = emptyBank();
        auto& bank = *owned;
        auto& s = lane (bank, 0, LaneId::stutter);
        s.on = true;
        s.mode = mode;
        s.rate = rateIndex ("1 bar");
        s.knobs = { static_cast<float> (divisionIndex ("1/8")), static_cast<float> (divisionIndex ("1/64")), 100.0f };
        s.curve = ramp01();
        Rig rig (bank);
        auto output = sine (static_cast<int> (rig.samplesPerQuarter() * 8), 110.0, rig.rate, 0.3f);
        rig.run (output, 256);
        const auto jump = roughness (output, 1, static_cast<int> (output.l.size()));
        check (jump < 0.02f, juce::String (mode == 0 ? "snapped" : "gliding") + " stutter roll on a sine jumps by " + juce::String (jump));
    }
}

int zeroCrossings (const Signal& s, int from, int to)
{
    int count = 0;
    for (int i = from + 1; i < to; ++i)
        count += (s[static_cast<size_t> (i - 1)] < 0) != (s[static_cast<size_t> (i)] < 0);
    return count;
}

void testHalfSpeed()
{
    const auto owned = emptyBank();
    auto& bank = *owned;
    auto& t = lane (bank, 0, LaneId::time);
    t.on = true;
    t.rate = rateIndex ("1 bar");
    t.curve = shape ("Half speed");
    Rig rig (bank);
    const auto pass = static_cast<int> (rig.samplesPerQuarter() * 4);
    const auto input = sine (pass, 440.0, rig.rate, 0.5f);
    auto output = input;
    rig.run (output, 512);
    const auto from = pass / 10, to = pass - pass / 10;
    const auto ratio = static_cast<float> (zeroCrossings (output.l, from, to)) / static_cast<float> (zeroCrossings (input.l, from, to));
    check (ratio > 0.47f && ratio < 0.53f, "time lane at half speed drops a sine an octave (crossing ratio " + juce::String (ratio) + ")");
}

void testBand()
{
    const auto owned = emptyBank();
    auto& bank = *owned;
    auto& v = lane (bank, 0, LaneId::volume);
    v.on = true;
    v.curve = flat (0.0f); // mutes whatever it touches
    v.bandLow = 1000.0f;
    for (const auto [hz, kept] : { std::pair { 110.0, true }, std::pair { 8000.0, false } })
    {
        Rig rig (bank);
        const auto input = sine (48000, hz, rig.rate, 0.5f);
        auto output = input;
        rig.run (output, 256);
        const auto ratio = rms (output.l, 4800, 48000) / rms (input.l, 4800, 48000);
        check (kept ? std::abs (ratio - 1.0f) < 0.03f : ratio < 0.05f,
               "band 1 kHz and up: a " + juce::String (hz) + " Hz sine keeps " + juce::String (ratio) + " of its level");
    }
}

void testKeysOnly()
{
    const auto owned = emptyBank();
    auto& bank = *owned;
    auto& v = lane (bank, 0, LaneId::volume);
    v.on = true;
    v.curve = flat (0.0f); // engaged means silent
    Rig rig (bank);
    rig.settings.keysOnly = true;
    rig.settings.quantiseQuarters = 1.0;
    const auto beat = static_cast<int> (rig.samplesPerQuarter());
    const auto press = beat * 3 / 10, release = beat * 2 + beat / 3, settle = 480; // 10 ms
    const auto input = noise (beat * 3, 0.5f);

    auto output = input;
    rig.run (output, 64);
    check (maxDifference (input, output, 0, beat * 3) == 0.0f, "keys only: with no key the sound passes untouched");
    check (rig.engine.telemetry.scene.load() == -1, "keys only: telemetry reports idle");

    Rig keyed (bank);
    keyed.settings = rig.settings;
    output = input;
    keyed.run (output, 64, { { press, juce::MidiMessage::noteOn (1, 60, 1.0f) } });
    check (keyed.engine.telemetry.scene.load() == 0 && keyed.engine.telemetry.heldKey.load() == 0, "keys only: C engages scene 1");

    Rig played (bank);
    played.settings = rig.settings;
    output = input;
    played.run (output, 64, { { press, juce::MidiMessage::noteOn (1, 60, 1.0f) }, { release, juce::MidiMessage::noteOff (1, 60) } });
    const auto fade = static_cast<int> (0.005 * played.rate);
    check (maxDifference (input, output, 0, beat - fade) == 0.0f, "keys only: the scene waits for the next beat");
    check (rms (output.l, beat + settle, release) < 1.0e-6f, "keys only: the scene sounds from the beat on");
    check (maxDifference (input, output, release + settle, beat * 3) == 0.0f, "keys only: note off returns to dry");
    check (played.engine.telemetry.scene.load() == -1 && played.engine.telemetry.heldKey.load() == -1, "keys only: telemetry is idle after release");

    Rig early (bank);
    early.settings = rig.settings;
    early.quarters = 0.5; // half a beat before the grid line
    output = input;
    early.run (output, 512, { { 0, juce::MidiMessage::noteOn (1, 60, 1.0f) } });
    check (maxDifference (input, output, 0, beat / 2 - fade) == 0.0f && rms (output.l, beat / 2 + settle, beat * 3) < 1.0e-6f,
           "keys only: a key held from the first sample still waits for the grid");
}

void testSpaceTail()
{
    const auto owned = emptyBank();
    auto& bank = *owned;
    auto& s = lane (bank, 0, LaneId::space);
    s.on = true;
    s.curve = flat (1.0f);
    s.knobs[1] = 60.0f;
    Rig rig (bank);
    rig.settings.keysOnly = true;
    const auto beat = static_cast<int> (rig.samplesPerQuarter());
    auto output = noise (beat * 4, 0.5f);
    std::fill (output.l.begin() + beat, output.l.end(), 0.0f); // a beat of sound, then silence
    std::fill (output.r.begin() + beat, output.r.end(), 0.0f);
    rig.run (output, 256, { { 0, juce::MidiMessage::noteOn (1, 60, 1.0f) }, { beat, juce::MidiMessage::noteOff (1, 60) } });
    check (rms (output.l, beat * 2, beat * 3) > 0.01f, "space: the echo keeps ringing after the key is released");
}

void testFactoryScenes()
{
    constexpr double rate = 48000.0;
    const auto seconds = 10, length = static_cast<int> (rate) * seconds;
    auto input = noise (length, 0.15f, 7);
    const auto tone = sine (length, 110.0, rate, 0.3f);
    for (size_t i = 0; i < input.l.size(); ++i)
        input.l[i] += tone.l[i], input.r[i] += tone.r[i];

    for (const auto& factory : factoryBanks())
    {
        Rig rig (factory.bank, rate, 512);
        rig.settings.quantiseQuarters = 0.25;
        for (int scene = 0; scene < numScenes; ++scene)
        {
            rig.settings.scene = scene;
            auto output = input;
            rig.run (output, 512);
            const auto name = juce::String (factory.name) + " / " + factory.bank.scenes[static_cast<size_t> (scene)].getName();
            float peak = 0;
            auto finite = true;
            for (size_t i = 0; i < output.l.size(); ++i)
            {
                finite = finite && std::isfinite (output.l[i]) && std::isfinite (output.r[i]);
                peak = juce::jmax (peak, std::abs (output.l[i]), std::abs (output.r[i]));
            }
            check (finite, name + ": no NaN");
            check (peak < 4.0f, name + ": peak " + juce::String (peak) + " stays under 4");
            check (rms (output.l, 0, length) > 0.02f, name + ": not silent");
        }
    }
}

// Steps through every scene of a bank on a low sine, where a click stands out, and compares
// the biggest jump around each change with the biggest jump either scene makes on its own.
void testSceneChangesDoNotClick()
{
    constexpr double rate = 48000.0;
    const auto length = static_cast<int> (rate * 3), window = static_cast<int> (rate * 0.03);
    const auto input = sine (length, 110.0, rate, 0.3f);
    for (const auto& factory : factoryBanks())
    {
        Rig rig (factory.bank, rate, 512);
        rig.settings.quantiseQuarters = 0.25;
        Stereo previous;
        for (int scene = 0; scene < numScenes; ++scene)
        {
            rig.settings.scene = scene;
            auto output = input;
            rig.run (output, 512);
            if (scene > 0)
            {
                const auto steady = juce::jmax (roughness (previous, window, length - window), roughness (output, window, length - window));
                Stereo seam { Signal (previous.l.end() - window, previous.l.end()), Signal (previous.r.end() - window, previous.r.end()) };
                seam.l.insert (seam.l.end(), output.l.begin(), output.l.begin() + window);
                seam.r.insert (seam.r.end(), output.r.begin(), output.r.begin() + window);
                const auto jump = roughness (seam, 1, window * 2);
                check (jump <= steady * 1.25f + 0.01f, juce::String (factory.name) + ": changing to " + factory.bank.scenes[static_cast<size_t> (scene)].getName()
                                                          + " clicks (" + juce::String (jump) + " against " + juce::String (steady) + ")");
            }
            previous = std::move (output);
        }
    }
}

void testRealTime()
{
    const auto owned = emptyBank();
    auto& bank = *owned;
    auto& scene = bank.scenes[0];
    for (auto& l : scene.lanes)
        l.on = true;
    scene.lanes[static_cast<size_t> (LaneId::filter)].bandLow = 200.0f;
    scene.lanes[static_cast<size_t> (LaneId::filter)].bandHigh = 5000.0f;
    scene.lanes[static_cast<size_t> (LaneId::space)].mode = 2; // the room costs the most
    scene.lanes[static_cast<size_t> (LaneId::time)].knobs[2] = 50.0f;
    scene.lanes[static_cast<size_t> (LaneId::pan)].knobs[2] = 120.0f;

    Rig rig (bank, 48000.0, 256);
    auto signal = noise (48000 * 10, 0.3f, 3);
    const auto started = juce::Time::getMillisecondCounterHiRes();
    rig.run (signal, 256);
    const auto factor = (juce::Time::getMillisecondCounterHiRes() - started) / 10000.0;
    std::cout << "real-time factor, 8 lanes, 48 kHz, block 256: " << factor << std::endl;
    check (factor < 0.25, "all eight lanes run well inside real time");
}
}

// ---- The plugin on a host's thread ----

// Hosts create plugins and save projects on threads with ordinary stacks. A bank is about 155 KB, so one
// stray copy on the stack is enough to crash the host. This runs a processor's whole life on a 128 KB stack, smaller than one bank.
void testSmallStack()
{
    struct Life
    {
        bool finished = false;
        void run()
        {
            juce::MemoryBlock state;
            {
                Processor first;
                first.prepareToPlay (48000.0, 512);
                first.document.editOnce ([] (Bank& b) { b.scenes[3].lanes[0].on = ! b.scenes[3].lanes[0].on; });
                first.getStateInformation (state);
            }
            Processor second;
            second.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            finished = second.document.snapshot()->scenes[3].lanes[0].on != factoryBanks().front().bank.scenes[3].lanes[0].on;
        }
#if JUCE_WINDOWS
        static DWORD WINAPI entry (void* self) { static_cast<Life*> (self)->run(); return 0; }
#else
        static void* entry (void* self) { static_cast<Life*> (self)->run(); return nullptr; }
#endif
    } life;
    // juce::Thread and std::thread only set how much stack is committed. This reserves 128 KB in all.
#if JUCE_WINDOWS
    const auto thread = CreateThread (nullptr, 128 * 1024, &Life::entry, &life, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    const auto ended = thread != nullptr && WaitForSingleObject (thread, 20000) == WAIT_OBJECT_0;
    DWORD code = 1;
    if (thread != nullptr)
    {
        GetExitCodeThread (thread, &code);
        CloseHandle (thread);
    }
#else
    pthread_attr_t attributes;
    pthread_attr_init (&attributes);
    pthread_attr_setstacksize (&attributes, 128 * 1024);
    pthread_t thread;
    const auto ended = pthread_create (&thread, &attributes, &Life::entry, &life) == 0;
    pthread_attr_destroy (&attributes);
    if (ended)
        pthread_join (thread, nullptr);
    const int code = 0;
#endif
    check (ended && code == 0 && life.finished, "a processor lives, saves and reloads on a 128 KB stack, smaller than one bank");
}

int main()
{
    testSmallStack();
    testJson();
    testBypass();
    testVolumePulse();
    testStutterRepeats();
    testStutterRollsDoNotClick();
    testHalfSpeed();
    testBand();
    testKeysOnly();
    testSpaceTail();
    testFactoryScenes();
    testSceneChangesDoNotClick();
    testRealTime();
    std::cout << (failures == 0 ? "all tests passed" : juce::String (failures) + " failures") << std::endl;
    return failures == 0 ? 0 : 1;
}
