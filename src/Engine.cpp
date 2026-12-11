#include "Engine.h"

namespace zoe
{
struct Engine::Impl {};
Engine::Engine() : impl (std::make_unique<Impl>()) {}
Engine::~Engine() = default;
void Engine::prepare (double, int) {}
void Engine::reset() {}
void Engine::setBank (const Bank&) {}
void Engine::process (juce::AudioBuffer<float>&, const juce::MidiBuffer&, const EngineSettings&, const Transport&) {}
}
