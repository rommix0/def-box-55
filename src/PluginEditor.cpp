#include "PluginEditor.h"
#include <BinaryData.h>

namespace {
const juce::Colour kBody { 0xff1b1b1d }, kPanel { 0xff26262a }, kInk { 0xffe9e4d8 }, kDim { 0xff8f8a80 },
    kOrange { 0xffe8742a }, kRed { 0xffe23b2b }, kLedOff { 0xff4a1a12 }, kLedOn { 0xffff3b1f };

// Labels are D-DIN Bold, small print D-DIN Regular: DIN lettering, as on equipment panels.
juce::Font labelFont(float h, bool bold = true)
{
    return juce::Font(juce::FontOptions(panelTypeface(bold)).withHeight(h));
}

// Knob and dial positions, shared by resized() and paint().
const juce::Rectangle<int> kVolume { 30, 70, 90, 90 }, kTempo { 140, 70, 90, 90 }, kTone { 30, 230, 90, 90 },
    kAccent { 140, 230, 90, 90 };
// Middle column switch rows (labels sit 20 px above) and the OUTPUTS strip.
constexpr int kRowY[5] = { 76, 136, 196, 256, 316 };
constexpr int kStripX = 290, kStripY = 410;
const juce::Point<float> kDialCentre { 664.0f, 142.0f };
constexpr float kDialKnob = 84.0f, kDialNumbers = 58.0f, kDialBrackets = 72.0f;
// As on the original: 1 at five o'clock, running clockwise round the bottom to 8 at one o'clock.
constexpr float kDialStart = juce::MathConstants<float>::pi * 5.0f / 6.0f, kDialEnd = juce::MathConstants<float>::pi * 13.0f / 6.0f;

float dialAngle(float i) { return kDialStart + (kDialEnd - kDialStart) * i / 7.0f; }
juce::Point<float> onDial(float angle, float radius) { return kDialCentre + juce::Point<float>(std::sin(angle), -std::cos(angle)) * radius; }
}

// SwitchRow ------------------------------------------------------------------

SwitchRow::SwitchRow(juce::RangedAudioParameter& param, juce::StringArray labels, juce::Colour selected)
    : attachment(param, [this](float v) {
          const int idx = juce::roundToInt(v);
          for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState(i == idx, juce::dontSendNotification);
      })
{
    for (int i = 0; i < labels.size(); ++i) {
        auto* b = buttons.add(new juce::TextButton(labels[i]));
        b->setClickingTogglesState(false);
        b->setWantsKeyboardFocus(false);
        b->setColour(juce::TextButton::buttonOnColourId, selected);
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

void DefBoxLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& slider)
{
    const bool isDial = slider.getName() == "rhythm";
    const auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(isDial ? 2.0f : 13.0f);
    const float radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);

    if (!isDial) { // scale ticks round the knob
        g.setColour(kDim);
        for (int i = 0; i <= 10; ++i) {
            const float a = start + (end - start) * (float)i / 10.0f;
            const juce::Point<float> dir(std::sin(a), -std::cos(a));
            g.drawLine(juce::Line<float>(c + dir * (radius + 3.0f), c + dir * (radius + (i % 5 == 0 ? 9.0f : 6.5f))), 1.4f);
        }
    }

    g.setColour(kPanel.darker(0.6f));
    g.fillEllipse(juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c.translated(0, 2)));
    g.setColour(juce::Colour(0xff111113));
    g.fillEllipse(juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c));
    g.setColour(kDim.withAlpha(0.6f));
    g.drawEllipse(juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c), 1.2f);

    juce::Path pointer;
    pointer.addRoundedRectangle(-1.8f, -radius + 4.0f, 3.6f, radius * 0.55f, 1.5f);
    g.setColour(kRed);
    g.fillPath(pointer, juce::AffineTransform::rotation(angle).translated(c));
}

juce::Typeface::Ptr panelTypeface(bool bold)
{
    static const auto regular = juce::Typeface::createSystemTypefaceFor(BinaryData::DDIN_ttf, BinaryData::DDIN_ttfSize);
    static const auto heavy = juce::Typeface::createSystemTypefaceFor(BinaryData::DDINBold_ttf, BinaryData::DDINBold_ttfSize);
    return bold ? heavy : regular;
}

juce::Typeface::Ptr DefBoxLookAndFeel::getTypefaceForFont(const juce::Font& f)
{
    return panelTypeface(f.isBold() || f.getTypefaceStyle().containsIgnoreCase("Bold"));
}

juce::Font DefBoxLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    return labelFont(juce::jmin(17.0f, (float)buttonHeight * 0.55f));
}

void KeyButton::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced(1.5f);
    g.setColour(juce::Colour(0xff121214));
    g.fillRoundedRectangle(r.translated(0, 2), 5.0f);
    const auto face = r.withTrimmedBottom(down ? 0.0f : 2.0f);
    g.setColour(down ? kPanel.brighter(0.25f) : highlighted ? kPanel.brighter(0.12f) : kPanel.brighter(0.05f));
    g.fillRoundedRectangle(face, 5.0f);
    g.setColour(kDim.withAlpha(0.7f));
    g.drawRoundedRectangle(face, 5.0f, 1.2f);

    // Glyph drawn in a 20 x 30 box, scaled to the key.
    juce::Path p;
    if (!isRest) { // eighth note
        p.addEllipse(0.0f, 21.0f, 11.0f, 8.0f);
        p.addRectangle(9.4f, 2.0f, 1.8f, 23.5f);
        p.startNewSubPath(11.0f, 2.0f);
        p.cubicTo(13.0f, 7.0f, 19.0f, 8.0f, 17.0f, 17.0f);
        p.cubicTo(16.5f, 11.0f, 13.0f, 9.5f, 11.0f, 9.0f);
        p.closeSubPath();
    } else { // eighth rest
        p.addEllipse(2.0f, 6.0f, 6.5f, 6.5f);
        p.startNewSubPath(5.0f, 11.5f);
        p.quadraticTo(10.0f, 13.5f, 16.0f, 7.0f);
        p.lineTo(17.5f, 8.0f);
        p.lineTo(9.5f, 29.0f);
        p.lineTo(7.8f, 28.4f);
        p.lineTo(14.0f, 11.5f);
        p.quadraticTo(9.5f, 14.8f, 5.0f, 11.5f);
        p.closeSubPath();
    }
    const auto box = face.reduced(face.getWidth() * 0.3f, face.getHeight() * 0.18f);
    g.setColour(kOrange);
    g.fillPath(p, p.getTransformToScaleToFit(box, true));
}

// Editor ---------------------------------------------------------------------

DefBoxEditor::DefBoxEditor(DefBoxProcessor& p)
    : AudioProcessorEditor(p), processor(p),
      hihat(*p.apvts.getParameter("hihat"), { "OFF", "8", "12,16" }, kInk),
      variation(*p.apvts.getParameter("variation"), { "A", "AB", "B" }, kInk),
      mode(*p.apvts.getParameter("mode"), { "PLAY", "WRITE" }, kOrange), // orange, as the original marks MODE
      sound(*p.apvts.getParameter("sound"), { "BD", "SD", "RS", "AC" }, kInk),
      seqmode(*p.apvts.getParameter("seqmode"), { "INT", "HOST", "OFF" }, kInk),
      outBd(*p.apvts.getParameter("out_bd"), { "MAIN", "OWN" }, kInk),
      outSd(*p.apvts.getParameter("out_sd"), { "MAIN", "OWN" }, kInk),
      outRs(*p.apvts.getParameter("out_rs"), { "MAIN", "OWN" }, kInk),
      outHh(*p.apvts.getParameter("out_hh"), { "MAIN", "OWN" }, kInk)
{
    setLookAndFeel(&lnf);

    logo = juce::Drawable::createFromImageData(BinaryData::defbox_logo_svg, BinaryData::defbox_logo_svgSize);
    if (logo != nullptr) logo->replaceColour(juce::Colour(0xff1a1a1a), kInk); // drawn near-black in the file

    // Myrtle decal: the line art in the panel's white on a transparent background. The SVG is large
    // and detailed, so it is drawn once here (at 3x for sharp HiDPI) and the image reused in paint().
    if (auto art = juce::Drawable::createFromImageData(BinaryData::myrtle_decal_svg, BinaryData::myrtle_decal_svgSize)) {
        art->replaceColour(juce::Colours::black, kInk); // drawn black in the file
        constexpr int px = 120;
        decal = juce::Image(juce::Image::ARGB, px, px, true);
        juce::Graphics dg(decal);
        art->drawWithin(dg, juce::Rectangle<float>((float)px, (float)px), juce::RectanglePlacement::centred, 1.0f);
    }

    // Credits and the AGPL notices (copyright, licence, no warranty, where the source is).
    sourceLink.setFont(labelFont(10.5f, false), false, juce::Justification::centredLeft);
    sourceLink.setColour(juce::HyperlinkButton::textColourId, kOrange);
    sourceLink.setTooltip("Source code (opens in your browser)");
    sourceLink.setWantsKeyboardFocus(false);
    addAndMakeVisible(sourceLink);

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
    rhythm.setName("rhythm");
    rhythm.setRotaryParameters(kDialStart, kDialEnd, true);
    rhythmAtt = std::make_unique<SA>(p.apvts, "rhythm", rhythm);

    for (auto* row : { &hihat, &variation, &mode, &sound, &seqmode, &outBd, &outSd, &outRs, &outHh }) addAndMakeVisible(row);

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
    setSize(760, 450);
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
    rhythm.setBounds(juce::Rectangle<float>(kDialKnob, kDialKnob).withCentre(kDialCentre).toNearestInt());

    const int x = 300, w = 220, h = 30;
    hihat.setBounds(x, kRowY[0], w, h);
    variation.setBounds(x, kRowY[1], w, h);
    mode.setBounds(x, kRowY[2], 150, h);
    sound.setBounds(x, kRowY[3], w, h);
    seqmode.setBounds(x, kRowY[4], w, h);

    // OUTPUTS strip along the bottom, right of the credits.
    int gx = kStripX + 64;
    for (auto* row : { &outBd, &outSd, &outRs, &outHh }) {
        row->setBounds(gx + 22, kStripY, 66, 22);
        gx += 98;
    }

    sourceLink.setBounds(72, 410, 190, 13);
    clearButton.setBounds(560, 266, 80, 24);
    resetButton.setBounds(650, 266, 80, 24);
    startButton.setBounds(560, 316, 80, 62);
    stopButton.setBounds(650, 316, 80, 62);
}

void DefBoxEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBody);
    g.setColour(kPanel);
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(10.0f).withTop(4.0f), 8.0f); // slim top border: room for the logo

    // Logo, the model number beside it, then the orange rule with clear space under the logo.
    const juce::Rectangle<float> logoArea { 24.0f, 9.0f, 196.0f, 24.0f };
    if (logo != nullptr)
        logo->drawWithin(g, logoArea, juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yTop, 1.0f);
    // Model number: bold, slanted, orange, the same height as the logo, with the logo's speed-stripes
    // cut through it at the same heights (measured from the SVG: 4 gaps, 3.7% of the height each).
    if (logo != nullptr) {
        const auto ink = logo->getDrawableBounds().transformedBy(
            juce::RectanglePlacement(juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yTop)
                .getTransformToFit(logo->getDrawableBounds(), logoArea));
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText(labelFont(100.0f), "55", 0.0f, 0.0f);
        juce::Path num;
        glyphs.createPath(num);
        const auto nb = num.getBounds();
        const float h = ink.getHeight(), slant = 0.24f;
        num.applyTransform(juce::AffineTransform::translation(-nb.getX(), -nb.getY())
                               .scaled(h / nb.getHeight())
                               .followedBy(juce::AffineTransform::shear(-slant, 0.0f))
                               .translated(ink.getRight() + 10.0f + slant * h, ink.getY()));
        g.setColour(kOrange);
        g.fillPath(num);
        g.setColour(kPanel);
        const auto nr = num.getBounds().expanded(2.0f, 0.0f);
        for (float f : { 0.709f, 0.777f, 0.849f, 0.925f })
            g.fillRect(juce::Rectangle<float>(nr.getX(), ink.getY() + f * h, nr.getWidth(), 0.037f * h));
    }
    g.setColour(kOrange);
    g.fillRect(24.0f, logoArea.getBottom() + 8.0f, 244.0f, 2.0f); // 8 px of padding below the logo

    // Section dividers.
    g.setColour(kDim.withAlpha(0.35f));
    g.drawVerticalLine(270, 60.0f, 436.0f);
    g.drawVerticalLine(540, 60.0f, 392.0f);
    g.drawHorizontalLine(398, (float)kStripX - 10.0f, 740.0f); // above the OUTPUTS strip
    g.drawHorizontalLine(196, 24.0f, 258.0f); // between Volume/Tempo and Tone/Accent, as on the original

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
        g.setColour(juce::String(name) == "MODE" ? kOrange : kInk);
        g.setFont(labelFont(13.0f));
        g.drawText(name, 300, y - 20, 220, 18, juce::Justification::centredLeft);
    };
    rowLabel("HI-HAT", kRowY[0]);
    rowLabel("VARIATION", kRowY[1]);
    rowLabel("MODE", kRowY[2]);
    rowLabel("SOUND", kRowY[3]);
    rowLabel("SEQUENCER", kRowY[4]);

    // OUTPUTS strip: the label, then each voice's name beside its MAIN/OWN switch.
    g.setColour(kInk);
    g.setFont(labelFont(12.0f));
    g.drawText("OUTPUTS", kStripX, kStripY, 60, 22, juce::Justification::centredLeft);
    int gx = kStripX + 64;
    for (const char* name : { "BD", "SD", "RS", "HH" }) {
        g.drawText(name, gx, kStripY, 20, 22, juce::Justification::centredLeft);
        gx += 98;
    }

    // Rhythm Select: numbers round the dial, and orange brackets marking the 16- and 12-step groups.
    g.setColour(kInk);
    g.setFont(labelFont(13.0f));
    g.drawText("RHYTHM SELECT", 560, 22, 180, 18, juce::Justification::centred);
    g.setFont(labelFont(14.0f));
    for (int i = 0; i < 8; ++i)
        g.drawText(juce::String(i + 1), juce::Rectangle<float>(20, 16).withCentre(onDial(dialAngle((float)i), kDialNumbers)),
                   juce::Justification::centred);

    auto bracket = [&](int first, int last, const char* label, float labelAngle, float labelRadius) {
        const float half = (kDialEnd - kDialStart) / 14.0f * 0.8f;
        const float a0 = dialAngle((float)first) - half, a1 = dialAngle((float)last) + half;
        juce::Path arc;
        arc.addCentredArc(kDialCentre.x, kDialCentre.y, kDialBrackets, kDialBrackets, 0.0f, a0, a1, true);
        for (float a : { a0, a1 }) { // end hooks
            arc.startNewSubPath(onDial(a, kDialBrackets));
            arc.lineTo(onDial(a, kDialBrackets - 5.0f));
        }
        g.setColour(kOrange);
        g.strokePath(arc, juce::PathStrokeType(1.6f));
        const auto box = juce::Rectangle<float>(58, 16).withCentre(onDial(labelAngle, labelRadius));
        g.drawRoundedRectangle(box, 2.0f, 1.2f);
        g.setFont(labelFont(10.5f));
        g.drawText(label, box, juce::Justification::centred);
    };
    bracket(0, 5, "16 STEP", dialAngle(4.3f), kDialBrackets + 34.0f);
    bracket(6, 7, "12 STEP", dialAngle(6.5f), kDialBrackets + 16.0f);

    // Credits, bottom left: Myrtle decal, copyright, source link (a component), licence.
    if (decal.isValid())
        g.drawImage(decal, juce::Rectangle<float>(24.0f, 392.0f, 42.0f, 42.0f), juce::RectanglePlacement::centred);
    g.setColour(kInk);
    g.setFont(labelFont(10.5f));
    g.drawText(juce::String::fromUTF8("\xc2\xa9 2026 Anthony C. Bartman"), 72, 396, 200, 13, juce::Justification::centredLeft);
    g.setColour(kDim);
    g.setFont(labelFont(10.0f, false));
    g.drawText(juce::String::fromUTF8("AGPLv3 \xc2\xb7 provided without warranty"), 72, 424, 200, 12, juce::Justification::centredLeft);

    // Key labels above START / STOP, and the keyboard shortcuts below.
    g.setColour(kInk);
    g.setFont(labelFont(12.0f));
    g.drawText("START", 560, 296, 80, 16, juce::Justification::centred);
    g.drawText("STOP", 650, 296, 80, 16, juce::Justification::centred);
    g.setColour(kDim);
    g.setFont(labelFont(10.0f, false));
    g.drawText("SPACE = START   ENTER = STOP", 560, 380, 170, 14, juce::Justification::centred);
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
    if (!processor.uiKeysActive.load()) return false; // inactive here: let the DAW have Space/Enter
    if (key == juce::KeyPress::spaceKey) { processor.requestStart(); return true; }
    if (key == juce::KeyPress::returnKey) { processor.requestStop(); return true; }
    return false;
}

void DefBoxEditor::timerCallback()
{
    // Controls that do nothing in the current SEQUENCER position are dimmed, not hidden.
    const bool tempoActive = !processor.uiHostDriven.load(), keysActive = processor.uiKeysActive.load();
    if (tempo.isEnabled() != tempoActive) {
        tempo.setEnabled(tempoActive);
        tempo.setAlpha(tempoActive ? 1.0f : 0.4f);
    }
    for (auto* key : { &startButton, &stopButton })
        if (key->isEnabled() != keysActive) {
            key->setEnabled(keysActive);
            key->setAlpha(keysActive ? 1.0f : 0.4f);
        }

    const bool on = processor.uiBeatLight.load();
    if (on != ledOn) {
        ledOn = on;
        repaint(ledArea.expanded(6));
    }
}
