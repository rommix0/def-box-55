#pragma once
#include "PluginProcessor.h"

// A row of radio buttons bound to one choice parameter (HI-HAT, VARIATION, MODE, SOUND).
class SwitchRow : public juce::Component
{
public:
    SwitchRow(juce::RangedAudioParameter& param, juce::StringArray labels, juce::Colour selected);
    void resized() override;

private:
    juce::OwnedArray<juce::TextButton> buttons;
    juce::ParameterAttachment attachment;
};

// The panel font, D-DIN (SIL OFL 1.1), compiled in so the panel looks the same on every OS.
juce::Typeface::Ptr panelTypeface(bool bold);

class DefBoxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DefBoxLookAndFeel();
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override; // dialogs, tooltips: D-DIN too
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
};

// START / STOP keys: a note (write a hit) or a rest (write a rest), as on the original's keys.
class KeyButton : public juce::Button
{
public:
    KeyButton(const juce::String& name, bool rest) : juce::Button(name), isRest(rest) {}
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;

private:
    bool isRest;
};

class DefBoxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DefBoxEditor(DefBoxProcessor&);
    ~DefBoxEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void setupKnob(juce::Slider&);

    DefBoxProcessor& processor;
    DefBoxLookAndFeel lnf;
    juce::TooltipWindow tooltips { this };

    juce::Slider volume, tempo, tone, accent, rhythm;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SA> volumeAtt, tempoAtt, toneAtt, accentAtt, rhythmAtt;

    SwitchRow hihat, variation, mode, sound, seqmode;
    SwitchRow outBd, outSd, outRs, outHh; // MAIN / OWN routing per voice
    KeyButton startButton { "START", false }, stopButton { "STOP", true };
    juce::TextButton clearButton { "CLEAR" }, resetButton { "RESET" };
    void confirmPatternAction(bool reset);

    std::unique_ptr<juce::Drawable> logo; // embedded assets/defbox_logo.svg, recoloured for the dark panel
    juce::Image decal;                    // Myrtle sticker, rendered once from assets/myrtle_decal.svg
    juce::HyperlinkButton sourceLink { "github.com/rommix0/def-box-55",
                                       juce::URL("https://github.com/rommix0/def-box-55") };
    bool ledOn = false;
    juce::Rectangle<int> ledArea { 252, 104, 16, 16 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DefBoxEditor)
};
