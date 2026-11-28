#include "PluginEditor.h"

DefBoxEditor::DefBoxEditor(DefBoxProcessor& p) : AudioProcessorEditor(p), processor(p)
{
    setSize(760, 400);
}

void DefBoxEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff1b1b1d));
}
