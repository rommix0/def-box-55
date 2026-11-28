#pragma once
#include "PluginProcessor.h"

class DefBoxEditor : public juce::AudioProcessorEditor
{
public:
    explicit DefBoxEditor(DefBoxProcessor&);
    void paint(juce::Graphics&) override;

private:
    DefBoxProcessor& processor;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DefBoxEditor)
};
