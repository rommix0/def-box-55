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
    l.add(std::make_unique<C>(ID { "seqmode", 1 }, "Sequencer", juce::StringArray { "INT", "HOST", "OFF" }, 1));
    for (auto [id, name] : { std::pair { "out_bd", "BD Output" }, std::pair { "out_sd", "SD Output" },
                             std::pair { "out_rs", "RS Output" }, std::pair { "out_hh", "HH Output" } })
        l.add(std::make_unique<C>(ID { id, 1 }, name, juce::StringArray { "MAIN", "OWN" }, 0));
    return l;
}

DefBoxProcessor::DefBoxProcessor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Main", juce::AudioChannelSet::stereo(), true)
                         .withOutput("BD", juce::AudioChannelSet::stereo(), false) // extra outputs start disabled;
                         .withOutput("SD", juce::AudioChannelSet::stereo(), false) // the DAW enables them
                         .withOutput("RS", juce::AudioChannelSet::stereo(), false)
                         .withOutput("HH", juce::AudioChannelSet::stereo(), false)),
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
    pSeqMode = apvts.getRawParameterValue("seqmode");
    const char* ownIds[4] = { "out_bd", "out_sd", "out_rs", "out_hh" };
    for (int v = 0; v < 4; ++v) pOwn[v] = apvts.getRawParameterValue(ownIds[v]);
}

bool DefBoxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.outputBuses.size() != 5) return false;
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    for (int b = 1; b < 5; ++b) {
        const auto set = layouts.getChannelSet(false, b);
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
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
    p.seqMode = (SeqMode)juce::jlimit(0, 2, (int)pSeqMode->load());
    for (int v = 0; v < 4; ++v) p.own[v] = pOwn[v]->load() > 0.5f;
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

    // The DAW's transport. Valid only when it reports tempo, position and play state.
    HostTime host { false, false, 0.0, 0.0, false, 0.0, 0.0 };
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition()) {
            const auto bpm = pos->getBpm();
            const auto ppq = pos->getPpqPosition();
            host = { bpm.hasValue() && ppq.hasValue(), pos->getIsPlaying(), ppq.orFallback(0.0), bpm.orFallback(0.0) };
            if (const auto loop = pos->getLoopPoints(); loop.hasValue() && pos->getIsLooping()) {
                host.looping = true;
                host.loopStart = loop->ppqStart;
                host.loopEnd = loop->ppqEnd;
            }
        }

    // Main output plus whichever per-voice outputs the DAW has enabled (stereo; others nullptr).
    buffer.clear();
    auto mainBus = getBusBuffer(buffer, false, 0);
    float* own[4] = {};
    for (int v = 0; v < 4; ++v)
        if (auto* bus = getBus(false, v + 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == 2)
            own[v] = getBusBuffer(buffer, false, v + 1).getWritePointer(0);

    engine.process(mainBus.getWritePointer(0), own, n, hits, nHits, &host);
    for (int ch = 1; ch < mainBus.getNumChannels(); ++ch) mainBus.copyFrom(ch, 0, mainBus, 0, 0, n);
    for (int v = 0; v < 4; ++v)
        if (own[v] != nullptr) {
            auto ob = getBusBuffer(buffer, false, v + 1);
            ob.copyFrom(1, 0, ob, 0, 0, n);
        }

    uiRunning = engine.seq.running();
    uiStep = engine.seq.running() || engine.seq.writeMode() ? engine.seq.currentStep() : -1;
    uiBeatLight = engine.seq.beatLight();
    uiHostDriven = engine.hostDriven();
    uiKeysActive = engine.seq.writeMode() || engine.keysRunSequencer();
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
