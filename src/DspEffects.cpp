#include "Dsp.h"
#include <cmath>

namespace zoe::dsp
{
namespace
{
constexpr float pi = juce::MathConstants<float>::pi;

float dbToGain (float db) { return std::exp (db * 0.11512925f); }
float knob (const Lane& lane, int k) { return lane.knobs[static_cast<size_t> (k)]; }
int choice (const Lane& lane, int k, int count) { return juce::jlimit (0, count - 1, juce::roundToInt (knob (lane, k))); }
float onePoleCoefficient (double hz, double sampleRate) { return static_cast<float> (std::exp (-2.0 * juce::MathConstants<double>::pi * hz / sampleRate)); }
float msToSamples (float ms, double sampleRate) { return static_cast<float> (ms * 0.001 * sampleRate); }
float softClip (float x) { return std::abs (x) < 1.0f ? x : std::tanh (x); } // transparent below 1, bounded above

// A power-of-two circular buffer. Positions are absolute sample counts; reads look back from the newest sample.
class Ring
{
public:
    void prepare (double samples)
    {
        size_t size = 16;
        while (static_cast<double> (size) < samples)
            size <<= 1;
        data.assign (size, 0.0f);
        mask = size - 1;
        write = 0;
    }
    void clear() { std::fill (data.begin(), data.end(), 0.0f); }
    int capacity() const { return static_cast<int> (data.size()); }
    void push (float x) { data[write++ & mask] = x; }
    float at (juce::int64 position) const { return data[static_cast<size_t> (position) & mask]; }
    juce::int64 newest() const { return static_cast<juce::int64> (write) - 1; }

    // delay 0 is the newest sample. Cubic Hermite between samples.
    float delayed (float delay) const
    {
        const auto whole = static_cast<int> (delay);
        const auto t = delay - static_cast<float> (whole);
        const auto base = newest() - whole;
        const auto y0 = at (base + 1), y1 = at (base), y2 = at (base - 1), y3 = at (base - 2);
        const auto c1 = 0.5f * (y2 - y0);
        const auto c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const auto c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    float delayedLinear (float delay) const
    {
        const auto whole = static_cast<int> (delay);
        const auto t = delay - static_cast<float> (whole);
        const auto base = newest() - whole;
        return at (base) + t * (at (base - 1) - at (base));
    }

private:
    std::vector<float> data;
    size_t mask = 0, write = 0;
};

// Read heads into a pair of rings, by delay. When the read position jumps, the old head joins the
// fading ones and the new head takes the weight they give up, so jumps fade however close they come.
class Heads
{
public:
    void reset() { count = 0; }

    void jump (float from, int samples)
    {
        auto primary = 1.0f;
        for (int k = 0; k < count; ++k)
            primary -= fading[static_cast<size_t> (k)].gain;
        if (primary <= 0.0f)
            return;
        if (count == static_cast<int> (fading.size())) // drop the quietest
        {
            const auto quietest = std::min_element (fading.begin(), fading.end(), [] (auto& a, auto& b) { return a.gain < b.gain; });
            *quietest = fading[static_cast<size_t> (--count)];
        }
        fading[static_cast<size_t> (count++)] = { from, primary, primary / static_cast<float> (juce::jmax (1, samples)) };
    }

    void read (float delay, const Ring& l, const Ring& r, float& outL, float& outR)
    {
        auto primary = 1.0f;
        outL = outR = 0.0f;
        for (int k = 0; k < count;)
        {
            auto& head = fading[static_cast<size_t> (k)];
            outL += head.gain * l.delayed (head.delay);
            outR += head.gain * r.delayed (head.delay);
            primary -= head.gain;
            head.gain -= head.step;
            if (head.gain <= 0.0f)
                head = fading[static_cast<size_t> (--count)];
            else
                ++k;
        }
        outL += primary * l.delayed (delay);
        outR += primary * r.delayed (delay);
    }

    float longest (float delay) const
    {
        for (int k = 0; k < count; ++k)
            delay = juce::jmax (delay, fading[static_cast<size_t> (k)].delay);
        return delay;
    }

private:
    struct Head { float delay, gain, step; };
    std::array<Head, 4> fading {};
    int count = 0;
};

struct OnePole
{
    float state = 0;
    float process (float x, float coefficient) { return state = x + coefficient * (state - x); }
};

// ---- 1. Stutter ----
// The first repetition of a slice is the live sound; later ones replay it from the ring.
class Stutter final : public Effect
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        left.prepare (sampleRate * 8.0);
        right.prepare (sampleRate * 8.0);
        reset();
    }
    void reset() override
    {
        left.clear();
        right.clear();
        heads.reset();
        now = 0;
        active = false;
        lastDelay = 0;
        lastPhase = 0;
    }
    bool smoothed() const override { return false; }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block& block) override
    {
        const auto& divs = divisions();
        const auto count = static_cast<int> (divs.size());
        const auto slowest = choice (lane, 0, count), fastest = choice (lane, 1, count);
        const auto gate = juce::jlimit (0.05f, 1.0f, knob (lane, 2) * 0.01f);
        const auto declick = juce::jmax (8, static_cast<int> (rate * 0.0025));
        const auto keepWriting = left.capacity() / 2;

        // Each repetition keeps the length it started with, so a rising curve speeds up on the next repeat.
        const auto sliceFor = [&] (float value)
        {
            const auto t = juce::jlimit (0.0f, 1.0f, (value - 0.01f) / 0.99f);
            const auto quarters = lane.mode == 0 ? divs[static_cast<size_t> (juce::roundToInt (slowest + (fastest - slowest) * t))].quarters
                                                 : std::exp (std::log (divs[static_cast<size_t> (slowest)].quarters) * (1.0 - t)
                                                             + std::log (divs[static_cast<size_t> (fastest)].quarters) * t);
            return juce::jmax (16, static_cast<int> (quarters * block.samplesPerQuarter + 0.5));
        };

        for (int i = 0; i < n; ++i)
        {
            const auto wrapped = (block.restart && i == 0) || block.phase[i] < lastPhase;
            lastPhase = block.phase[i];
            if (v[i] < 0.01f)
                active = false;
            else if (! active || wrapped)
            {
                active = true;
                captureStart = repeatStart = now;
                slice = sliceFor (v[i]);
            }
            else if (now - repeatStart >= slice)
            {
                repeatStart = now;
                slice = sliceFor (v[i]);
            }

            // While a slice repeats, stop writing once the ring could overwrite it.
            if (! active || now - captureStart < keepWriting)
            {
                left.push (l[i]);
                right.push (r[i]);
            }
            else
                left.push (left.at (now)), right.push (right.at (now));

            juce::int64 target = now;
            float envelope = 1.0f;
            if (active)
            {
                const auto position = static_cast<int> (now - repeatStart);
                target = captureStart + position;
                if (gate < 0.999f)
                {
                    const auto open = gate * static_cast<float> (slice);
                    const auto ramp = juce::jmin (static_cast<float> (declick), open * 0.5f);
                    envelope = juce::jlimit (0.0f, 1.0f, juce::jmin (static_cast<float> (position + 1), open - static_cast<float> (position)) / ramp);
                }
            }

            const auto delay = static_cast<float> (now - target);
            if (delay != lastDelay)
                heads.jump (lastDelay, active ? juce::jlimit (1, declick, slice / 3) : declick);
            lastDelay = delay;

            float outL, outR;
            heads.read (delay, left, right, outL, outR);
            l[i] = outL * envelope;
            r[i] = outR * envelope;
            ++now;
        }
    }

private:
    Ring left, right;
    double rate = 48000.0;
    Heads heads;
    juce::int64 now = 0, captureStart = 0, repeatStart = 0;
    bool active = false;
    int slice = 16;
    float lastDelay = 0, lastPhase = 0;
};

// ---- 2. Time ----
// A delay line whose delay is the curve times one pass. Jumps crossfade over the Fade knob.
class Time final : public Effect
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        left.prepare (sampleRate * 20.5);
        right.prepare (sampleRate * 20.5);
        reset();
    }
    void reset() override
    {
        left.clear();
        right.clear();
        heads.reset();
        delay = 0;
        wowPhase = 0;
    }
    bool smoothed() const override { return false; }
    void listen (const float* l, const float* r, int n) override
    {
        for (int i = 0; i < n; ++i)
            left.push (l[i]), right.push (r[i]);
    }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block& block) override
    {
        const auto pass = rates()[static_cast<size_t> (juce::jlimit (0, static_cast<int> (rates().size()) - 1, lane.rate))].quarters * block.samplesPerQuarter;
        const auto range = knob (lane, 0) * 0.01f;
        const auto fadeLength = juce::jmax (1, static_cast<int> (msToSamples (knob (lane, 1), rate)));
        const auto wowDepth = knob (lane, 2) * 0.01f * msToSamples (3.0f, rate);
        const auto longest = static_cast<float> (left.capacity() - 8) - 2.0f * wowDepth;
        const auto wowStep = static_cast<float> (2.0 * juce::MathConstants<double>::pi / rate);

        for (int i = 0; i < n; ++i)
        {
            left.push (l[i]);
            right.push (r[i]);
            float wow = 0;
            if (wowDepth > 0)
            {
                wowPhase += wowStep;
                if (wowPhase > 1000.0f)
                    wowPhase -= 1000.0f * 2.0f * pi;
                wow = wowDepth * (1.0f + 0.6f * std::sin (0.55f * wowPhase) + 0.4f * std::sin (1.37f * wowPhase + 1.0f));
            }

            const auto target = juce::jlimit (0.0f, longest, static_cast<float> (v[i] * range * pass)) + wow;
            if (std::abs (target - delay) > 8.0f)
                heads.jump (delay, fadeLength);
            delay = target;
            heads.read (delay, left, right, l[i], r[i]);
        }
    }

private:
    Ring left, right;
    Heads heads;
    double rate = 48000.0;
    float delay = 0, wowPhase = 0;
};

// ---- 3. Filter ----
// A TPT state-variable filter, or a feedback comb tuned to the cutoff.
class Filter final : public Effect
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        combL.prepare (sampleRate / 20.0 + 8.0);
        combR.prepare (sampleRate / 20.0 + 8.0);
        reset();
    }
    void reset() override
    {
        state = {};
        combL.clear();
        combR.clear();
        logCutoff = -1.0f;
    }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block&) override
    {
        const auto low = std::log (knob (lane, 0)), high = std::log (knob (lane, 1));
        const auto resonance = juce::jlimit (0.0f, 1.0f, knob (lane, 2) * 0.01f);
        const auto k = 1.0f / (0.6f * std::pow (20.0f, resonance));
        const auto bandGain = std::sqrt (k);
        const auto glide = onePoleCoefficient (300.0, rate);
        const auto ceiling = std::log (static_cast<float> (rate * 0.45));
        const auto mode = lane.mode;
        const auto feedback = 0.92f * std::sqrt (resonance);
        const auto norm = std::sqrt (1.0f - feedback * feedback);
        float* io[2] { l, r };
        Ring* comb[2] { &combL, &combR };

        for (int i = 0; i < n; ++i)
        {
            const auto wanted = juce::jmin (ceiling, low + (high - low) * v[i]);
            logCutoff = logCutoff < 0 ? wanted : wanted + glide * (logCutoff - wanted);
            const auto cutoff = std::exp (logCutoff);

            if (mode == 4)
            {
                const auto period = juce::jlimit (2.0f, static_cast<float> (combL.capacity() - 4), static_cast<float> (rate) / cutoff);
                for (int c = 0; c < 2; ++c)
                {
                    const auto y = softClip (io[c][i] + feedback * comb[c]->delayedLinear (period - 1.0f));
                    comb[c]->push (y);
                    io[c][i] = y * norm;
                }
                continue;
            }

            const auto g = std::tan (pi * cutoff / static_cast<float> (rate));
            const auto a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            for (int c = 0; c < 2; ++c)
            {
                auto& s = state[static_cast<size_t> (c)];
                const auto x = io[c][i];
                const auto v3 = x - s[1];
                const auto v1 = a1 * s[0] + a2 * v3;
                const auto v2 = s[1] + a2 * s[0] + a3 * v3;
                s[0] = 2.0f * v1 - s[0];
                s[1] = 2.0f * v2 - s[1];
                switch (mode)
                {
                    case 0:  io[c][i] = v2; break;
                    case 1:  io[c][i] = x - k * v1 - v2; break;
                    case 2:  io[c][i] = bandGain * v1; break; // the peak rises with resonance, like a wah
                    default: io[c][i] = x - k * v1; break;
                }
            }
        }
    }

private:
    double rate = 48000.0;
    std::array<std::array<float, 2>, 2> state {};
    Ring combL, combR;
    float logCutoff = -1.0f;
};

// ---- 4. Drive ----
class Drive final : public Effect
{
public:
    void prepare (double sampleRate) override { rate = sampleRate; reset(); }
    void reset() override { tone = {}; dcIn = dcOut = {}; }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block&) override
    {
        const auto toneCoefficient = onePoleCoefficient (juce::jmin (static_cast<double> (knob (lane, 1)), rate * 0.45), rate);
        const auto level = dbToGain (knob (lane, 2));
        const auto dcCoefficient = onePoleCoefficient (10.0, rate);
        const auto mode = lane.mode;
        constexpr float reference = 0.3f;
        float* io[2] { l, r };

        for (int i = 0; i < n; ++i)
        {
            const auto gain = dbToGain (v[i] * knob (lane, 0));
            const auto makeUp = reference / juce::jmax (1.0e-3f, std::tanh (gain * reference));
            const auto blend = juce::jmin (1.0f, v[i] * 10.0f);
            for (int c = 0; c < 2; ++c)
            {
                const auto x = io[c][i];
                const auto driven = x * gain;
                float y = 0;
                switch (mode)
                {
                    case 0:  y = std::tanh (driven); break;
                    case 1:  y = juce::jlimit (-1.0f, 1.0f, driven); break;
                    case 2:  y = std::sin (driven); break;
                    default:
                    {
                        y = std::tanh (driven + 0.3f) - 0.2913126f; // tanh (0.3): silence stays silent
                        auto& in = dcIn[static_cast<size_t> (c)];
                        auto& out = dcOut[static_cast<size_t> (c)];
                        const auto blocked = y - in + dcCoefficient * out;
                        in = y;
                        out = blocked;
                        y = blocked;
                        break;
                    }
                }
                const auto shaped = x + blend * (y * makeUp - x);
                io[c][i] = tone[static_cast<size_t> (c)].process (shaped, toneCoefficient) * level;
            }
        }
    }

private:
    double rate = 48000.0;
    std::array<OnePole, 2> tone;
    std::array<float, 2> dcIn {}, dcOut {};
};

// ---- 5. Crush ----
class Crush final : public Effect
{
public:
    void prepare (double sampleRate) override { rate = sampleRate; reset(); }
    void reset() override
    {
        clock = 1.0f;
        held = {};
        smoothA = smoothB = {};
        stretch = 1.0f;
    }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block&) override
    {
        const auto bitsAtFull = knob (lane, 0);
        const auto rateAtFull = juce::jmin (knob (lane, 1), static_cast<float> (rate));
        const auto jitter = knob (lane, 2) * 0.01f;
        const auto smooth = lane.mode == 1;
        float* io[2] { l, r };

        for (int i = 0; i < n; ++i)
        {
            if (v[i] < 0.001f)
            {
                clock = 1.0f;
                continue;
            }
            const auto bits = 24.0f - (24.0f - bitsAtFull) * v[i];
            const auto steps = std::exp2 (bits - 1.0f);
            const auto heldRate = static_cast<float> (rate) * std::pow (rateAtFull / static_cast<float> (rate), v[i]);
            clock += heldRate / static_cast<float> (rate) * stretch;
            if (clock >= 1.0f)
            {
                clock -= std::floor (clock);
                for (int c = 0; c < 2; ++c)
                    held[static_cast<size_t> (c)] = std::round (io[c][i] * steps) / steps;
                stretch = 1.0f / (1.0f + 2.0f * jitter * random.nextFloat());
            }
            const auto lowPass = smooth ? onePoleCoefficient (juce::jmin (heldRate * 0.45, rate * 0.45), rate) : 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                auto y = held[static_cast<size_t> (c)];
                if (smooth)
                    y = smoothB[static_cast<size_t> (c)].process (smoothA[static_cast<size_t> (c)].process (y, lowPass), lowPass);
                io[c][i] = y;
            }
        }
    }

private:
    double rate = 48000.0;
    float clock = 1.0f, stretch = 1.0f;
    std::array<float, 2> held {};
    std::array<OnePole, 2> smoothA, smoothB;
    juce::Random random { 0x5eed };
};

// ---- 6. Volume ----
class Volume final : public Effect
{
public:
    void prepare (double sampleRate) override { rate = sampleRate; reset(); }
    void reset() override { held = 1.0f; holdLeft = 0; }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block&) override
    {
        const auto depth = knob (lane, 0) * 0.01f;
        const auto hold = static_cast<int> (msToSamples (knob (lane, 1), rate));
        const auto makeUp = dbToGain (knob (lane, 2));
        const auto release = onePoleCoefficient (160.0, rate);
        for (int i = 0; i < n; ++i)
        {
            const auto gain = juce::jmax (0.0f, 1.0f - depth * (1.0f - v[i]));
            if (gain >= held || hold == 0)
            {
                held = gain;
                holdLeft = hold;
            }
            else if (holdLeft > 0)
                --holdLeft;
            else
                held = gain + release * (held - gain);
            l[i] *= held * makeUp;
            r[i] *= held * makeUp;
        }
    }

private:
    double rate = 48000.0;
    float held = 1.0f;
    int holdLeft = 0;
};

// ---- 7. Pan ----
class Pan final : public Effect
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        haasL.prepare (sampleRate * 0.025);
        haasR.prepare (sampleRate * 0.025);
        const juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (maxChunk), 2 };
        mono.prepare (spec);
        reset();
    }
    void reset() override
    {
        haasL.clear();
        haasR.clear();
        mono.reset();
        monoHz = 0;
    }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block&) override
    {
        const auto depth = knob (lane, 0) * 0.01f;
        const auto haas = msToSamples (knob (lane, 1), rate);
        const auto monoBelow = juce::jmin (knob (lane, 2), static_cast<float> (rate * 0.4));
        const auto width = lane.mode == 1;
        if (monoBelow > 20.5f && std::abs (monoBelow - monoHz) > 0.01f)
            mono.setCutoffFrequency (monoHz = monoBelow);

        for (int i = 0; i < n; ++i)
        {
            const auto offset = (v[i] - 0.5f) * 2.0f; // -1..1
            auto L = l[i], R = r[i];
            if (width)
            {
                const auto mid = 0.5f * (L + R), side = 0.5f * (L - R) * (1.0f + offset * depth);
                L = mid + side;
                R = mid - side;
            }
            else
            {
                const auto angle = (juce::jlimit (-1.0f, 1.0f, offset * depth) + 1.0f) * pi * 0.25f;
                L *= std::cos (angle) * juce::MathConstants<float>::sqrt2;
                R *= std::sin (angle) * juce::MathConstants<float>::sqrt2;
            }
            if (haas > 0.0f)
            {
                haasL.push (L);
                haasR.push (R);
                const auto lag = std::abs (offset) * haas;
                // Delay the side the sound moves away from; in Width mode, always the right.
                if (! width && offset > 0)
                    L = haasL.delayedLinear (lag);
                else
                    R = haasR.delayedLinear (lag);
            }
            if (monoBelow > 20.5f)
            {
                float lowL, highL, lowR, highR;
                mono.processSample (0, L, lowL, highL);
                mono.processSample (1, R, lowR, highR);
                const auto lowMid = 0.5f * (lowL + lowR);
                L = lowMid + highL;
                R = lowMid + highR;
            }
            l[i] = L;
            r[i] = R;
        }
    }

private:
    double rate = 48000.0;
    Ring haasL, haasR;
    juce::dsp::LinkwitzRileyFilter<float> mono;
    float monoHz = 0;
};

// ---- 8. Space ----
// Output is the input plus a tail. The curve is the send, so the tail rings on after it falls.
// The echo and the room each keep ringing when the mode changes, so a change never cuts a tail.
class Space final : public Effect
{
public:
    void prepare (double sampleRate) override
    {
        rate = sampleRate;
        left.prepare (sampleRate * 4.0);
        right.prepare (sampleRate * 4.0);
        room.setSampleRate (sampleRate);
        reset();
    }
    void reset() override
    {
        left.clear();
        right.clear();
        room.reset();
        loopL = loopR = {};
        delay = -1.0f;
        heads.reset();
        echoQuiet = roomQuiet = std::numeric_limits<int>::max() / 2;
    }
    bool hasTail() const override { return true; }
    bool ringing() const override { return echoRinging() || roomRinging(); }

    void process (float* l, float* r, int n, const Lane& lane, const float* v, const Block& block) override
    {
        std::fill_n (tailL.begin(), n, 0.0f);
        std::fill_n (tailR.begin(), n, 0.0f);
        const auto inRoom = lane.mode == 2;
        if (inRoom || roomRinging())
            runRoom (l, r, n, lane, inRoom ? v : nullptr);
        if (! inRoom || echoRinging())
            runEcho (l, r, n, lane, inRoom ? nullptr : v, block);
        for (int i = 0; i < n; ++i)
        {
            l[i] += tailL[static_cast<size_t> (i)];
            r[i] += tailR[static_cast<size_t> (i)];
        }
    }

private:
    static constexpr float silence = 1.0e-5f;

    float decay (const Lane& lane) const { return juce::jlimit (0.0f, 0.95f, knob (lane, 1) * 0.01f); }
    double toneHz (const Lane& lane) const { return juce::jmin (static_cast<double> (knob (lane, 2)), rate * 0.45); }

    // The echo holds sound while anything audible entered its line within one delay; the room, within 100 ms.
    bool echoRinging() const { return static_cast<float> (echoQuiet) < heads.longest (delay) + 4.0f; }
    bool roomRinging() const { return static_cast<double> (roomQuiet) < rate * 0.1; }

    // send is null when this engine only rings out.
    void runRoom (const float* l, const float* r, int n, const Lane& lane, const float* send)
    {
        juce::Reverb::Parameters p;
        p.roomSize = 0.35f + 0.6f * decay (lane) / 0.95f;
        p.damping = juce::jlimit (0.0f, 1.0f, 1.0f - static_cast<float> (std::log (toneHz (lane) / 500.0) / std::log (40.0)));
        p.wetLevel = 0.33f;
        p.dryLevel = 0.0f;
        p.width = 1.0f;
        if (p.roomSize != room.getParameters().roomSize || p.damping != room.getParameters().damping)
            room.setParameters (p);
        for (int i = 0; i < n; ++i)
        {
            const auto k = static_cast<size_t> (i);
            sendL[k] = send != nullptr ? l[i] * send[i] : 0.0f;
            sendR[k] = send != nullptr ? r[i] * send[i] : 0.0f;
            roomQuiet = juce::jmax (std::abs (sendL[k]), std::abs (sendR[k])) > silence ? 0 : roomQuiet + 1;
        }
        room.processStereo (sendL.data(), sendR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const auto k = static_cast<size_t> (i);
            tailL[k] += sendL[k];
            tailR[k] += sendR[k];
            if (juce::jmax (std::abs (sendL[k]), std::abs (sendR[k])) > silence)
                roomQuiet = 0;
        }
    }

    void runEcho (const float* l, const float* r, int n, const Lane& lane, const float* send, const Block& block)
    {
        const auto& divs = divisions();
        const auto wanted = static_cast<float> (divs[static_cast<size_t> (choice (lane, 0, static_cast<int> (divs.size())))].quarters * block.samplesPerQuarter);
        const auto target = juce::jlimit (2.0f, static_cast<float> (left.capacity() - 8), wanted);
        const auto tone = onePoleCoefficient (toneHz (lane), rate);
        const auto feedback = decay (lane);
        const auto pingPong = lane.mode == 1;
        const auto fadeLength = static_cast<int> (rate * 0.03);
        if (delay < 0)
            delay = target;
        // A new echo time crossfades from the old one. Gliding would replay the tail at many times its speed.
        if (std::abs (target - delay) > 1.0f)
            heads.jump (delay - 1.0f, fadeLength);
        delay = target;

        for (int i = 0; i < n; ++i)
        {
            const auto gain = send != nullptr ? send[i] : 0.0f;
            float tapL, tapR;
            heads.read (delay - 1.0f, left, right, tapL, tapR);
            const auto backL = loopL.process (tapL, tone) * feedback, backR = loopR.process (tapR, tone) * feedback;
            const auto inL = softClip (pingPong ? 0.5f * (l[i] + r[i]) * gain + backR : l[i] * gain + backL);
            const auto inR = softClip (pingPong ? backL : r[i] * gain + backR);
            left.push (inL);
            right.push (inR);
            echoQuiet = juce::jmax (std::abs (inL), std::abs (inR)) > silence ? 0 : echoQuiet + 1;
            tailL[static_cast<size_t> (i)] += tapL;
            tailR[static_cast<size_t> (i)] += tapR;
        }
    }

    double rate = 48000.0;
    Ring left, right;
    OnePole loopL, loopR;
    juce::Reverb room;
    std::array<float, maxChunk> sendL {}, sendR {}, tailL {}, tailR {};
    Heads heads;
    float delay = -1.0f;
    int echoQuiet = 0, roomQuiet = 0; // samples since each engine last heard or held sound
};
}

std::array<std::unique_ptr<Effect>, numLanes> makeEffects()
{
    return { std::make_unique<Stutter>(), std::make_unique<Time>(), std::make_unique<Filter>(), std::make_unique<Drive>(),
             std::make_unique<Crush>(), std::make_unique<Volume>(), std::make_unique<Pan>(), std::make_unique<Space>() };
}

// ---- Band split ----

void BandSplit::prepare (double sampleRate)
{
    rate = sampleRate;
    const juce::dsp::ProcessSpec spec { sampleRate, static_cast<juce::uint32> (maxChunk), 2 };
    for (auto* f : { &lowCross, &highCross, &lowAllpass })
        f->prepare (spec);
    lowAllpass.setType (Filter::Type::allpass);
    lowHz = highHz = 0;
}

void BandSplit::reset()
{
    for (auto* f : { &lowCross, &highCross, &lowAllpass })
        f->reset();
}

void BandSplit::split (float* l, float* r, int n, const Lane& lane)
{
    const auto top = static_cast<float> (rate * 0.45);
    useLow = lane.bandLow > 20.5f && lane.bandLow < top;
    useHigh = lane.bandHigh < 19999.0f && lane.bandHigh < top;
    if (useLow && lane.bandLow != lowHz)
        lowCross.setCutoffFrequency (lowHz = lane.bandLow);
    if (useHigh && lane.bandHigh != highHz)
    {
        highCross.setCutoffFrequency (highHz = lane.bandHigh);
        lowAllpass.setCutoffFrequency (highHz);
    }

    float* io[2] { l, r };
    float* below[2] { belowL.data(), belowR.data() };
    float* above[2] { aboveL.data(), aboveR.data() };
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            float low = 0, rest = io[c][i], mid = rest, high = 0;
            if (useLow)
                lowCross.processSample (c, io[c][i], low, rest);
            mid = rest;
            if (useHigh)
            {
                highCross.processSample (c, rest, mid, high);
                if (useLow)
                    low = lowAllpass.processSample (c, low);
            }
            below[c][i] = low;
            above[c][i] = high;
            io[c][i] = mid;
        }
}

void BandSplit::join (float* l, float* r, int n) const
{
    for (int i = 0; i < n; ++i)
    {
        l[i] += belowL[static_cast<size_t> (i)] + aboveL[static_cast<size_t> (i)];
        r[i] += belowR[static_cast<size_t> (i)] + aboveR[static_cast<size_t> (i)];
    }
}
}
