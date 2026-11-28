#include "PluginEditor.h"

namespace {
const juce::Colour kBody { 0xff1b1b1d }, kPanel { 0xff26262a }, kInk { 0xffe9e4d8 }, kDim { 0xff8f8a80 },
    kOrange { 0xffe8742a }, kLedOff { 0xff4a1a12 }, kLedOn { 0xffff3b1f };

juce::Font labelFont(float h, bool bold = true)
{
    return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain));
}

// Knob and dial positions, shared by resized() and paint().
const juce::Rectangle<int> kVolume { 30, 70, 90, 90 }, kTempo { 140, 70, 90, 90 }, kTone { 30, 230, 90, 90 },
    kAccent { 140, 230, 90, 90 }, kRhythm { 560, 70, 150, 150 };
constexpr float kDialStart = juce::MathConstants<float>::pi * 1.25f, kDialEnd = juce::MathConstants<float>::pi * 2.75f;
}

// SwitchRow ------------------------------------------------------------------

SwitchRow::SwitchRow(juce::RangedAudioParameter& param, juce::StringArray labels)
    : attachment(param, [this](float v) {
          const int idx = juce::roundToInt(v);
          for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState(i == idx, juce::dontSendNotification);
      })
{
    for (int i = 0; i < labels.size(); ++i) {
        auto* b = buttons.add(new juce::TextButton(labels[i]));
        b->setClickingTogglesState(false);
        b->setWantsKeyboardFocus(false);
        b->setConnectedEdges((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < labels.size() - 1 ? juce::Button::ConnectedOnRight : 0));
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture((float)i); };
        addAndMakeVisible(b);
    }
    attachment.sendInitialUpdate();
}

void SwitchRow::resized()
{
    auto r = getLocalBounds();
    const int w = r.getWidth() / juce::jmax(1, buttons.size());
    for (auto* b : buttons) b->setBounds(r.removeFromLeft(w));
}

// Look and feel ---------------------------------------------------------------

DefBoxLookAndFeel::DefBoxLookAndFeel()
{
    setColour(juce::TextButton::buttonColourId, kPanel);
    setColour(juce::TextButton::buttonOnColourId, kOrange);
    setColour(juce::TextButton::textColourOffId, kInk);
    setColour(juce::TextButton::textColourOnId, kBody);
    setColour(juce::TooltipWindow::backgroundColourId, kPanel);
    setColour(juce::TooltipWindow::textColourId, kInk);
}

void DefBoxLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&)
{
    const auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(8.0f);
    const float radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);

    g.setColour(kPanel.darker(0.6f));
    g.fillEllipse(juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c.translated(0, 2)));
    g.setColour(juce::Colour(0xff111113));
    g.fillEllipse(juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c));
    g.setColour(kDim.withAlpha(0.6f));
    g.drawEllipse(juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c), 1.2f);

    juce::Path pointer;
    pointer.addRoundedRectangle(-1.8f, -radius + 4.0f, 3.6f, radius * 0.55f, 1.5f);
    g.setColour(kOrange);
    g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(c));
}

// Editor ---------------------------------------------------------------------

DefBoxEditor::DefBoxEditor(DefBoxProcessor& p)
    : AudioProcessorEditor(p), processor(p),
      hihat(*p.apvts.getParameter("hihat"), { "OFF", "8", "16" }),
      variation(*p.apvts.getParameter("variation"), { "A", "AB", "B" }),
      mode(*p.apvts.getParameter("mode"), { "PLAY", "WRITE" }),
      sound(*p.apvts.getParameter("sound"), { "BD", "SD", "RS", "AC" })
{
    setLookAndFeel(&lnf);

    for (auto* s : { &volume, &tempo, &tone, &accent }) setupKnob(*s);
    volumeAtt = std::make_unique<SA>(p.apvts, "volume", volume);
    tempoAtt = std::make_unique<SA>(p.apvts, "tempo", tempo);
    toneAtt = std::make_unique<SA>(p.apvts, "tone", tone);
    accentAtt = std::make_unique<SA>(p.apvts, "accent", accent);

    tempo.onValueChange = [this] {
        const double ms = defbox::tempoToPeriodMs((float)tempo.getValue());
        tempo.setTooltip(juce::String::formatted("%.0f ms per step, about %.0f BPM", ms, 60000.0 / (4.0 * ms)));
    };
    tempo.onValueChange();

    setupKnob(rhythm);
    rhythm.setRotaryParameters(kDialStart, kDialEnd, true);
    rhythmAtt = std::make_unique<SA>(p.apvts, "rhythm", rhythm);

    for (auto* row : { &hihat, &variation, &mode, &sound }) addAndMakeVisible(row);

    for (auto* b : { &startButton, &stopButton }) {
        b->setWantsKeyboardFocus(false);
        addAndMakeVisible(b);
    }
    startButton.setTooltip("Space");
    stopButton.setTooltip("Enter");
    for (auto* b : { &clearButton, &resetButton }) {
        b->setWantsKeyboardFocus(false);
        addAndMakeVisible(b);
    }
    clearButton.setTooltip("Empty the selected rhythm's pattern");
    resetButton.setTooltip("Restore the selected rhythm's starter pattern");
    clearButton.onClick = [this] { confirmPatternAction(false); };
    resetButton.onClick = [this] { confirmPatternAction(true); };
    startButton.onClick = [this] { processor.requestStart(); };
    stopButton.onClick = [this] { processor.requestStop(); };

    setWantsKeyboardFocus(true);
    setSize(760, 400);
    startTimerHz(30);
}

DefBoxEditor::~DefBoxEditor() { setLookAndFeel(nullptr); }

void DefBoxEditor::setupKnob(juce::Slider& s)
{
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setWantsKeyboardFocus(false);
    addAndMakeVisible(s);
}

void DefBoxEditor::resized()
{
    volume.setBounds(kVolume);
    tempo.setBounds(kTempo);
    tone.setBounds(kTone);
    accent.setBounds(kAccent);
    rhythm.setBounds(kRhythm.reduced(28));

    const int x = 300, w = 220, h = 30;
    hihat.setBounds(x, 82, w, h);
    variation.setBounds(x, 152, w, h);
    mode.setBounds(x, 222, 150, h);
    sound.setBounds(x, 292, w, h);

    clearButton.setBounds(560, 250, 80, 26);
    resetButton.setBounds(650, 250, 80, 26);
    startButton.setBounds(560, 290, 80, 60);
    stopButton.setBounds(650, 290, 80, 60);
}

void DefBoxEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBody);
    g.setColour(kPanel);
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(10.0f), 8.0f);

    g.setColour(kInk);
    g.setFont(labelFont(22.0f));
    g.drawText("DEF BOX 55", 24, 18, 300, 28, juce::Justification::centredLeft);
    g.setColour(kOrange);
    g.fillRect(24, 48, 120, 3);

    // Section dividers.
    g.setColour(kDim.withAlpha(0.35f));
    g.drawVerticalLine(270, 60.0f, 370.0f);
    g.drawVerticalLine(540, 60.0f, 370.0f);

    auto knobLabels = [&](juce::Rectangle<int> r, const char* name, const char* lo, const char* hi) {
        g.setColour(kInk);
        g.setFont(labelFont(13.0f));
        g.drawText(name, r.getX() - 10, r.getY() - 16, r.getWidth() + 20, 16, juce::Justification::centred);
        g.setColour(kDim);
        g.setFont(labelFont(10.0f, false));
        g.drawText(lo, r.getX() - 6, r.getBottom() - 4, 40, 12, juce::Justification::centredLeft);
        g.drawText(hi, r.getRight() - 34, r.getBottom() - 4, 40, 12, juce::Justification::centredRight);
    };
    knobLabels(kVolume, "VOLUME", "OFF", "MAX");
    knobLabels(kTempo, "TEMPO", "SLOW", "FAST");
    knobLabels(kTone, "TONE", "LOW", "HIGH");
    knobLabels(kAccent, "ACCENT", "MIN", "MAX");

    // Tempo LED.
    g.setColour(ledOn ? kLedOn : kLedOff);
    g.fillEllipse(ledArea.toFloat());
    if (ledOn) {
        g.setColour(kLedOn.withAlpha(0.25f));
        g.fillEllipse(ledArea.toFloat().expanded(5.0f));
    }

    auto rowLabel = [&](const char* name, int y) {
        g.setColour(kInk);
        g.setFont(labelFont(13.0f));
        g.drawText(name, 300, y - 20, 220, 18, juce::Justification::centredLeft);
    };
    rowLabel("HI-HAT", 82);
    rowLabel("VARIATION", 152);
    rowLabel("MODE", 222);
    rowLabel("SOUND", 292);

    // Rhythm Select dial numbers and step groups.
    g.setColour(kInk);
    g.setFont(labelFont(13.0f));
    g.drawText("RHYTHM SELECT", kRhythm.getX() - 20, 30, kRhythm.getWidth() + 40, 18, juce::Justification::centred);
    const auto c = kRhythm.getCentre().toFloat();
    const float r = kRhythm.getWidth() * 0.5f - 8.0f;
    for (int i = 0; i < 8; ++i) {
        const float a = kDialStart + (kDialEnd - kDialStart) * (float)i / 7.0f;
        const auto p = c + juce::Point<float>(std::sin(a), -std::cos(a)) * r;
        g.setColour(i >= 6 ? kOrange : kInk);
        g.drawText(juce::String(i + 1), juce::Rectangle<float>(20, 16).withCentre(p), juce::Justification::centred);
    }
    g.setFont(labelFont(10.0f, false));
    g.setColour(kInk);
    g.drawText("1-6: 16 STEP", kRhythm.getX(), kRhythm.getBottom() + 4, 80, 14, juce::Justification::centredLeft);
    g.setColour(kOrange);
    g.drawText("7-8: 12 STEP", kRhythm.getRight() - 80, kRhythm.getBottom() + 4, 80, 14, juce::Justification::centredRight);

    g.setColour(kDim);
    g.drawText("SPACE = START   ENTER = STOP", 560, 356, 170, 14, juce::Justification::centred);
}

// Both actions overwrite a pattern the user may have written, so ask first.
void DefBoxEditor::confirmPatternAction(bool reset)
{
    const int rhythmNo = juce::roundToInt(processor.apvts.getRawParameterValue("rhythm")->load()) + 1;
    const int v = juce::roundToInt(processor.apvts.getRawParameterValue("variation")->load());
    const juce::String which = juce::String(rhythmNo) + (v == 0 ? "A" : v == 2 ? "B" : "A and " + juce::String(rhythmNo) + "B");
    const juce::String what = reset ? "Restore rhythm " + which + " to its starter pattern?"
                                    : "Clear rhythm " + which + "?";
    auto options = juce::MessageBoxOptions()
                       .withIconType(juce::MessageBoxIconType::QuestionIcon)
                       .withTitle(reset ? "Reset pattern" : "Clear pattern")
                       .withMessage(what + " Anything written there is lost.")
                       .withButton(reset ? "Reset" : "Clear", 1)
                       .withButton("Cancel", 0)
                       .withAssociatedComponent(this);
    juce::Component::SafePointer<DefBoxEditor> self(this);
    juce::AlertWindow::showAsync(options, [self, reset](int result) {
        if (self == nullptr || result != 1) return; // 1 = Clear / Reset, 0 = Cancel
        if (reset) self->processor.requestReset();
        else self->processor.requestClear();
    });
}

bool DefBoxEditor::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey) { processor.requestStart(); return true; }
    if (key == juce::KeyPress::returnKey) { processor.requestStop(); return true; }
    return false;
}

void DefBoxEditor::timerCallback()
{
    const bool on = processor.uiBeatLight.load();
    if (on != ledOn) {
        ledOn = on;
        repaint(ledArea.expanded(6));
    }
}
