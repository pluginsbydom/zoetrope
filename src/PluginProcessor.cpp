#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace zoe
{
namespace
{
auto ranged (const juce::String& id, const juce::String& name, float lo, float hi, float initial, const juce::String& unit)
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.1f), initial,
        juce::AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); }));
}

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using Choice = juce::AudioParameterChoice;
    juce::StringArray scenes;
    for (int i = 1; i <= numScenes; ++i)
        scenes.add ("Scene " + juce::String (i));
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    result.add (std::make_unique<Choice> (juce::ParameterID { ids::scene, 1 }, "Scene", scenes, 0));
    result.add (std::make_unique<Choice> (juce::ParameterID { ids::trigger, 1 }, "Trigger", juce::StringArray { "Always on", "While a key is held" }, 0));
    result.add (std::make_unique<Choice> (juce::ParameterID { ids::quantise, 1 }, "Start on", juce::StringArray { "At once", "1/16", "1/8", "1/4", "1 bar" }, 1));
    result.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::restart, 1 }, "Restart on key", true));
    result.add (ranged (ids::mix, "Mix", 0, 100, 100, "%"));
    result.add (ranged (ids::input, "Input", -24, 24, 0, "dB"));
    result.add (ranged (ids::output, "Output", -24, 24, 0, "dB"));
    for (const auto& lane : laneSpecs())
        result.add (ranged (ids::amount (lane.id), juce::String (lane.name) + " amount", 0, 100, 100, "%"));
    return result;
}
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      parameters (*this, nullptr, "parameters", layout())
{
    for (size_t i = 0; i < numLanes; ++i)
        amountValues[i] = parameters.getRawParameterValue (ids::amount (static_cast<LaneId> (i)));
    document.onPublish = [this] (const Bank& bank) { engine.setBank (bank); };
    engine.setBank (*document.snapshot());
}

void Processor::prepareToPlay (double sampleRate, int maxBlock)
{
    engine.prepare (sampleRate, maxBlock);
    monoScratch.setSize (2, juce::jmax (1, maxBlock));
    midi.ensureSize (4096);
}

bool Processor::isBusesLayoutSupported (const BusesLayout& buses) const
{
    const auto in = buses.getMainInputChannelSet();
    return in == buses.getMainOutputChannelSet() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

EngineSettings Processor::settings() const
{
    static constexpr std::array<double, 5> quantise { 0.0, 0.25, 0.5, 1.0, 4.0 };
    auto raw = [this] (const char* id) { return parameters.getRawParameterValue (id)->load(); };
    auto index = [&] (const char* id, int count) { return juce::jlimit (0, count - 1, juce::roundToInt (raw (id))); };
    EngineSettings s;
    s.keysOnly = index (ids::trigger, 2) == 1;
    s.scene = index (ids::scene, numScenes);
    s.mix = raw (ids::mix) * 0.01f;
    s.inputGain = juce::Decibels::decibelsToGain (raw (ids::input));
    s.outputGain = juce::Decibels::decibelsToGain (raw (ids::output));
    s.quantiseQuarters = quantise[static_cast<size_t> (index (ids::quantise, 5))];
    s.restartOnKey = raw (ids::restart) > 0.5f;
    for (size_t i = 0; i < numLanes; ++i)
        s.amounts[i] = amountValues[i]->load() * 0.01f;
    return s;
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& incoming)
{
    const juce::ScopedNoDenormals noDenormals;
    const auto samples = buffer.getNumSamples();

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            bpm = juce::jlimit (20.0, 999.0, position->getBpm().orFallback (bpm));
            if (position->getIsPlaying())
                quarters = position->getPpqPosition().orFallback (quarters);
        }
    const Transport transport { bpm, quarters };
    quarters += samples * bpm / (60.0 * juce::jmax (1.0, getSampleRate()));

    midi.clear();
    midi.addEvents (incoming, 0, samples, 0);
    if (const auto wanted = auditionScene.load(); wanted != auditioning)
    {
        constexpr int channel = 16;
        if (auditioning >= 0)
            midi.addEvent (juce::MidiMessage::noteOff (channel, auditioning), 0);
        if (wanted >= 0)
            midi.addEvent (juce::MidiMessage::noteOn (channel, wanted, 1.0f), 0);
        auditioning = wanted;
    }

    if (buffer.getNumChannels() >= 2)
    {
        engine.process (buffer, midi, settings(), transport);
        return;
    }
    if (buffer.getNumChannels() == 0 || samples > monoScratch.getNumSamples())
        return;
    juce::AudioBuffer<float> both (monoScratch.getArrayOfWritePointers(), 2, samples);
    both.copyFrom (0, 0, buffer, 0, 0, samples);
    both.copyFrom (1, 0, buffer, 0, 0, samples);
    engine.process (both, midi, settings(), transport);
    buffer.copyFrom (0, 0, both.getReadPointer (0), samples, 0.5f);
    buffer.addFrom (0, 0, both, 1, 0, samples, 0.5f);
}

void Processor::getStateInformation (juce::MemoryBlock& out)
{
    auto state = parameters.copyState();
    state.setProperty ("bank", toJson (*document.snapshot()), nullptr);
    state.setProperty ("bankName", document.bankName(), nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, out);
}

void Processor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    const auto bank = bankFromJson (state["bank"].toString());
    const auto name = state["bankName"].toString();
    state.removeProperty ("bank", nullptr);
    state.removeProperty ("bankName", nullptr);
    parameters.replaceState (state);
    if (bank)
        document.replace (*bank, name, false);
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new zoe::Processor(); }
