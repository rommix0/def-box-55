#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace defbox;

juce::AudioProcessorValueTreeState::ParameterLayout DefBoxProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using C = juce::AudioParameterChoice;
    using ID = juce::ParameterID;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<F>(ID { "volume", 1 }, "Volume", 0.0f, 1.0f, 0.8f));
    l.add(std::make_unique<F>(ID { "tone", 1 }, "Tone", 0.0f, 1.0f, 1.0f));
    l.add(std::make_unique<F>(ID { "accent", 1 }, "Accent", 0.0f, 1.0f, 0.5f));
    l.add(std::make_unique<F>(ID { "tempo", 1 }, "Tempo", 0.0f, 1.0f, 0.5f));
    l.add(std::make_unique<C>(ID { "rhythm", 1 }, "Rhythm", juce::StringArray { "1", "2", "3", "4", "5", "6", "7", "8" }, 0));
    l.add(std::make_unique<C>(ID { "variation", 1 }, "Variation", juce::StringArray { "A", "AB", "B" }, 0));
    l.add(std::make_unique<C>(ID { "hihat", 1 }, "Hi-Hat", juce::StringArray { "OFF", "8", "16" }, 2));
    l.add(std::make_unique<C>(ID { "mode", 1 }, "Mode", juce::StringArray { "PLAY", "WRITE" }, 0));
    l.add(std::make_unique<C>(ID { "sound", 1 }, "Sound", juce::StringArray { "BD", "SD", "RS", "AC" }, 0));
    return l;
}

DefBoxProcessor::DefBoxProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "DefBox55", createLayout())
{
    pVolume = apvts.getRawParameterValue("volume");
    pTone = apvts.getRawParameterValue("tone");
    pAccent = apvts.getRawParameterValue("accent");
    pTempo = apvts.getRawParameterValue("tempo");
    pRhythm = apvts.getRawParameterValue("rhythm");
    pVariation = apvts.getRawParameterValue("variation");
    pHihat = apvts.getRawParameterValue("hihat");
    pMode = apvts.getRawParameterValue("mode");
    pSound = apvts.getRawParameterValue("sound");
}

bool DefBoxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void DefBoxProcessor::prepareToPlay(double sampleRate, int)
{
    engine.prepare(sampleRate);
    engine.setParams(readParams());
}

EngineParams DefBoxProcessor::readParams() const
{
    static constexpr Track sounds[] = { BD, SD, RS, AC };
    EngineParams p;
    p.volume = pVolume->load();
    p.tone = pTone->load();
    p.accent = pAccent->load();
    p.tempo = pTempo->load();
    p.rhythm = juce::jlimit(0, 7, (int)pRhythm->load());
    p.variation = (Variation)juce::jlimit(0, 2, (int)pVariation->load());
    p.hihat = (HatMode)juce::jlimit(0, 2, (int)pHihat->load());
    p.writeMode = pMode->load() > 0.5f;
    p.sound = sounds[juce::jlimit(0, 3, (int)pSound->load())];
    return p;
}

void DefBoxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    int nHits = 0;
    for (const auto m : midi) {
        const auto msg = m.getMessage();
        if (msg.isNoteOn() && nHits < (int)std::size(hits))
            hits[nHits++] = { m.samplePosition, msg.getNoteNumber(), msg.getVelocity() };
    }

    engine.setParams(readParams());
    if (pendingClear.exchange(0) > 0) engine.clearPattern();
    if (pendingReset.exchange(0) > 0) engine.resetPattern();
    for (int k = pendingStart.exchange(0); k > 0; --k) engine.pressStart();
    for (int k = pendingStop.exchange(0); k > 0; --k) engine.pressStop();

    float* out = buffer.getWritePointer(0);
    engine.process(out, n, hits, nHits);
    for (int ch = 1; ch < buffer.getNumChannels(); ++ch) buffer.copyFrom(ch, 0, out, n);

    uiRunning = engine.seq.running();
    uiStep = engine.seq.running() || engine.seq.writeMode() ? engine.seq.currentStep() : -1;
    uiBeatLight = engine.seq.beatLight();
}

void DefBoxProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    // ponytail: reads the pattern bytes while the audio thread may be writing one; worst case a
    // save catches a half-finished write-mode press. Snapshot through a FIFO if that ever matters.
    state.setProperty("pattern", juce::String(engine.seq.memToHex()), nullptr);
    state.setProperty("starters", 1, nullptr); // saved after starter patterns existed
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, dest);
}

void DefBoxProcessor::setStateInformation(const void* data, int size)
{
    auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml(*xml);
    suspendProcessing(true);
    engine.seq.memFromHex(state.getProperty("pattern").toString().toStdString()); // keeps starter patterns on failure
    // Saves from before every rhythm had a starter pattern: fill the slots they left empty.
    // Saves made since keep any slot the user emptied on purpose.
    if (!state.hasProperty("starters")) engine.seq.fillEmptySlotsWithStarters();
    suspendProcessing(false);
    state.removeProperty("pattern", nullptr);
    state.removeProperty("starters", nullptr);
    apvts.replaceState(state);
}

juce::AudioProcessorEditor* DefBoxProcessor::createEditor() { return new DefBoxEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DefBoxProcessor(); }
