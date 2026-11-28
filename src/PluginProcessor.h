#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "Engine.h"

class DefBoxProcessor : public juce::AudioProcessor
{
public:
    DefBoxProcessor();

    void prepareToPlay(double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Def Box 55"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Panel interface (message thread).
    void requestStart() { ++pendingStart; }
    void requestStop() { ++pendingStop; }
    void requestClear() { ++pendingClear; }   // selected rhythm's pattern
    void requestReset() { ++pendingReset; }   // selected rhythm back to its starter
    std::atomic<int> uiStep { -1 };
    std::atomic<bool> uiRunning { false }, uiBeatLight { false };
    std::atomic<bool> uiHostDriven { false }; // the DAW drives the sequencer (Tempo knob inactive)
    std::atomic<bool> uiKeysActive { true };  // START/STOP do something (WRITE, or a free-running sequencer)

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    defbox::EngineParams readParams() const;

    defbox::Engine engine;
    std::atomic<int> pendingStart { 0 }, pendingStop { 0 }, pendingClear { 0 }, pendingReset { 0 };
    defbox::MidiHit hits[256];

    std::atomic<float>* pVolume = nullptr; std::atomic<float>* pTone = nullptr;
    std::atomic<float>* pAccent = nullptr; std::atomic<float>* pTempo = nullptr;
    std::atomic<float>* pRhythm = nullptr; std::atomic<float>* pVariation = nullptr;
    std::atomic<float>* pHihat = nullptr; std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pSound = nullptr;
    std::atomic<float>* pSeqMode = nullptr;
    std::atomic<float>* pOwn[4] = {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DefBoxProcessor)
};
