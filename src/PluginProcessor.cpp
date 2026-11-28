#include "PluginProcessor.h"
#include "PluginEditor.h"

DefBoxProcessor::DefBoxProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

bool DefBoxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void DefBoxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    buffer.clear();
}

juce::AudioProcessorEditor* DefBoxProcessor::createEditor() { return new DefBoxEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DefBoxProcessor(); }
