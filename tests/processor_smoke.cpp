// Smoke test for the JUCE processor: parameters, START/STOP requests, MIDI and saved state.
// Prints ALL PASS and exits 0, or lists failures and exits 1.
#include "../src/PluginProcessor.h"
#include "../src/PluginEditor.h"
#include <BinaryData.h>
#include <array>
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { ++failures; std::printf("FAIL: %s (%s)\n", msg, #cond); } } while (0)

static float renderPeak(DefBoxProcessor& p, int blocks, juce::MidiBuffer midi = {})
{
    juce::AudioBuffer<float> buf(2, 512);
    float peak = 0;
    for (int b = 0; b < blocks; ++b) {
        buf.clear();
        p.processBlock(buf, midi);
        midi.clear();
        peak = juce::jmax(peak, buf.getMagnitude(0, 0, 512));
        CHECK(buf.getMagnitude(1, 0, 512) == buf.getMagnitude(0, 0, 512), "right channel mirrors left");
    }
    return peak;
}

// Peak per channel over several blocks of a multi-channel buffer (all output buses together).
static std::vector<float> renderChannels(DefBoxProcessor& p, int channels, int blocks, juce::MidiBuffer midi = {})
{
    juce::AudioBuffer<float> buf(channels, 512);
    std::vector<float> peak((size_t)channels, 0.0f);
    for (int b = 0; b < blocks; ++b) {
        buf.clear();
        p.processBlock(buf, midi);
        midi.clear();
        for (int c = 0; c < channels; ++c) peak[(size_t)c] = juce::jmax(peak[(size_t)c], buf.getMagnitude(c, 0, 512));
    }
    return peak;
}

static juce::AudioProcessor::BusesLayout layoutOf(juce::AudioChannelSet main, std::array<juce::AudioChannelSet, 4> extra)
{
    juce::AudioProcessor::BusesLayout l;
    l.outputBuses.add(main);
    for (auto& e : extra) l.outputBuses.add(e);
    return l;
}

static void setChoice(DefBoxProcessor& p, const char* id, int index)
{
    auto* param = p.apvts.getParameter(id);
    param->setValueNotifyingHost(param->convertTo0to1((float)index));
}

// A DAW transport for the HOST tests: 120 BPM, position advanced by the caller.
struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 120.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm(bpm);
        info.setPpqPosition(ppq);
        info.setIsPlaying(playing);
        return info;
    }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    {
        auto logo = juce::Drawable::createFromImageData(BinaryData::defbox_logo_svg, BinaryData::defbox_logo_svgSize);
        CHECK(logo != nullptr, "embedded logo loads");
        if (logo != nullptr) {
            const auto b = logo->getDrawableBounds();
            CHECK(b.getWidth() > 7.0f * b.getHeight(), "logo is the wide DEF BOX wordmark");
        }
        auto decal = juce::Drawable::createFromImageData(BinaryData::myrtle_decal_svg, BinaryData::myrtle_decal_svgSize);
        CHECK(decal != nullptr, "embedded Myrtle decal loads");

        // The panel font is compiled in (D-DIN, OFL), so it looks the same on every OS.
        for (bool bold : { false, true }) {
            auto tf = panelTypeface(bold);
            CHECK(tf != nullptr && tf->getName() == "D-DIN", "embedded D-DIN loads");
            if (tf != nullptr)
                CHECK(tf->getStyle().containsIgnoreCase("Bold") == bold, "regular and bold faces are the right weights");
        }
        DefBoxLookAndFeel lf;
        CHECK(lf.getTypefaceForFont(juce::FontOptions(12.0f))->getName() == "D-DIN",
              "dialogs and tooltips use D-DIN too");
    }
    {
        DefBoxProcessor p;
        p.prepareToPlay(44100, 512);

        CHECK(renderPeak(p, 20) < 1e-6f, "silent before START");
        p.requestStart();
        CHECK(renderPeak(p, 40) > 0.05f, "START plays the starter pattern");
        CHECK(p.uiRunning.load(), "uiRunning set while playing");
        p.requestStop();
        renderPeak(p, 1);
        CHECK(!p.uiRunning.load() && p.uiStep.load() == -1, "STOP stops");

        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 36, (juce::uint8)110), 10);
        CHECK(renderPeak(p, 4, midi) > 0.05f, "MIDI note 36 plays the kick");

        // Write mode via parameters: SD at rhythm 2, step 1.
        p.apvts.getParameter("mode")->setValueNotifyingHost(1.0f);
        p.apvts.getParameter("rhythm")->setValueNotifyingHost(1.0f / 7.0f);
        p.apvts.getParameter("sound")->setValueNotifyingHost(1.0f / 3.0f);
        renderPeak(p, 1);
        p.requestStart();
        renderPeak(p, 1);

        juce::MemoryBlock state;
        p.getStateInformation(state);

        DefBoxProcessor q;
        q.setStateInformation(state.getData(), (int)state.getSize());
        q.prepareToPlay(44100, 512);
        CHECK(q.apvts.getRawParameterValue("rhythm")->load() == 1.0f, "rhythm restored");
        CHECK(q.apvts.getRawParameterValue("mode")->load() == 1.0f, "mode restored");
        q.apvts.getParameter("mode")->setValueNotifyingHost(0.0f);
        renderPeak(q, 1);
        q.requestStart();
        CHECK(renderPeak(q, 2) > 0.05f, "written SD step survives save/restore and plays");

        // A save from before the starter patterns existed: no "starters" marker, rhythm 4 empty.
        auto old = q.apvts.copyState();
        old.setProperty("pattern", juce::String::repeatedString("0", 512), nullptr);
        juce::MemoryBlock oldState;
        if (auto xml = old.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml, oldState);
        DefBoxProcessor r;
        r.setStateInformation(oldState.getData(), (int)oldState.getSize());
        r.prepareToPlay(44100, 512);
        r.apvts.getParameter("mode")->setValueNotifyingHost(0.0f);
        r.apvts.getParameter("rhythm")->setValueNotifyingHost(3.0f / 7.0f);
        r.apvts.getParameter("hihat")->setValueNotifyingHost(0.0f); // hi-hat off: only stored drums sound
        renderPeak(r, 1);
        r.requestStart();
        CHECK(renderPeak(r, 40) > 0.05f, "old save: empty rhythm 4 is filled with its starter");

        // A current save keeps a slot the user emptied on purpose.
        juce::MemoryBlock newState;
        r.getStateInformation(newState);
        auto tree = juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(newState.getData(), (int)newState.getSize()));
        CHECK(tree.hasProperty("starters"), "saves are marked as having starter patterns");
        tree.setProperty("pattern", juce::String::repeatedString("0", 512), nullptr);
        juce::MemoryBlock cleared;
        if (auto xml = tree.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml, cleared);
        DefBoxProcessor s2;
        s2.setStateInformation(cleared.getData(), (int)cleared.getSize());
        s2.prepareToPlay(44100, 512);
        s2.apvts.getParameter("hihat")->setValueNotifyingHost(0.0f);
        renderPeak(s2, 1);
        s2.requestStart();
        CHECK(renderPeak(s2, 40) < 1e-6f, "current save: an emptied rhythm stays empty");

        // CLEAR and RESET act on the selected rhythm, applied on the audio thread.
        DefBoxProcessor c;
        c.prepareToPlay(44100, 512);
        c.apvts.getParameter("hihat")->setValueNotifyingHost(0.0f);
        renderPeak(c, 1);
        c.requestClear();
        c.requestStart();
        CHECK(renderPeak(c, 40) < 1e-6f, "CLEAR silences the selected rhythm");
        c.requestReset();
        CHECK(renderPeak(c, 40) > 0.05f, "RESET brings its starter pattern back");
    }
    {
        // Output layouts: Main (mono or stereo) plus any of BD, SD, RS, HH as stereo outputs.
        DefBoxProcessor p;
        const auto st = juce::AudioChannelSet::stereo(), mono = juce::AudioChannelSet::mono(), off = juce::AudioChannelSet::disabled();
        CHECK(p.checkBusesLayoutSupported(layoutOf(st, { off, off, off, off })), "Main stereo alone");
        CHECK(p.checkBusesLayoutSupported(layoutOf(mono, { off, off, off, off })), "Main mono alone");
        CHECK(p.checkBusesLayoutSupported(layoutOf(st, { st, st, st, st })), "Main + all four outputs");
        CHECK(p.checkBusesLayoutSupported(layoutOf(st, { off, st, off, off })), "Main + SD only");
        CHECK(!p.checkBusesLayoutSupported(layoutOf(st, { off, mono, off, off })), "a mono extra output is rejected");

        // Routing through the processor: snare on its own output (channels 4-5), nothing on Main.
        DefBoxProcessor r;
        r.setBusesLayout(layoutOf(st, { st, st, st, st }));
        r.prepareToPlay(48000, 512);
        setChoice(r, "out_sd", 1);
        juce::MidiBuffer snare;
        snare.addEvent(juce::MidiMessage::noteOn(1, 38, (juce::uint8)90), 0);
        auto pk = renderChannels(r, 10, 8, snare);
        CHECK(pk[0] < 1e-6f && pk[1] < 1e-6f, "OWN snare is not on Main");
        CHECK(pk[4] > 0.05f && pk[5] > 0.05f, "OWN snare plays on the SD output, both channels");

        // Partial layout: only Main + SD enabled. BD set to OWN has no output, so it stays on Main.
        DefBoxProcessor q;
        q.setBusesLayout(layoutOf(st, { off, st, off, off }));
        q.prepareToPlay(48000, 512);
        setChoice(q, "out_bd", 1);
        setChoice(q, "out_sd", 1);
        juce::MidiBuffer kick;
        kick.addEvent(juce::MidiMessage::noteOn(1, 36, (juce::uint8)90), 0);
        auto kp = renderChannels(q, 4, 8, kick);
        CHECK(kp[0] > 0.05f && kp[2] < 1e-6f, "partial layout: kick falls back to Main");
        renderChannels(q, 4, 200); // let the kick ring out first
        auto sp = renderChannels(q, 4, 8, snare);
        CHECK(sp[0] < 1e-6f && sp[2] > 0.05f, "partial layout: snare on its own output");
    }
    {
        // HOST: a DAW transport starts and stops the sequencer; START does nothing meanwhile.
        DefBoxProcessor h;
        FakeHead head;
        h.setPlayHead(&head);
        h.prepareToPlay(48000, 512);
        setChoice(h, "hihat", 0);
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer none;
        float playing = 0;
        for (int b = 0; b < 20; ++b) {
            buf.clear();
            h.processBlock(buf, none);
            playing = juce::jmax(playing, buf.getMagnitude(0, 0, 512));
            head.ppq += 512 * head.bpm / 60.0 / 48000.0;
        }
        CHECK(playing > 0.05f, "HOST: plays while the DAW plays");
        CHECK(h.uiHostDriven.load() && !h.uiKeysActive.load(), "HOST: panel told the keys are inactive");
        head.playing = false;
        h.requestStart();
        float tail = 0;
        for (int b = 0; b < 200; ++b) {
            buf.clear();
            h.processBlock(buf, none);
            if (b > 150) tail = juce::jmax(tail, buf.getMagnitude(0, 0, 512));
        }
        CHECK(tail < 1e-6f, "HOST: DAW stopped, START ignored, silence");

        // OFF: START does nothing.
        DefBoxProcessor o;
        o.prepareToPlay(48000, 512);
        setChoice(o, "hihat", 0);
        setChoice(o, "seqmode", 2);
        renderPeak(o, 1);
        o.requestStart();
        CHECK(renderPeak(o, 40) < 1e-6f, "OFF: START does not run the sequencer");
        {
            // Space/Enter must reach the DAW when START/STOP do nothing (here: OFF, PLAY mode).
            std::unique_ptr<juce::AudioProcessorEditor> ed(o.createEditor());
            CHECK(!ed->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)), "OFF: Space is passed on, not swallowed");
            setChoice(o, "seqmode", 0);
            renderPeak(o, 1);
            CHECK(ed->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)), "INT: Space is START");
            setChoice(o, "seqmode", 2);
            renderPeak(o, 1);
        }

        // The new settings survive save/restore.
        setChoice(o, "seqmode", 0);
        setChoice(o, "out_rs", 1);
        juce::MemoryBlock st;
        o.getStateInformation(st);
        DefBoxProcessor back;
        back.setStateInformation(st.getData(), (int)st.getSize());
        CHECK(back.apvts.getRawParameterValue("seqmode")->load() == 0.0f, "seqmode restored");
        CHECK(back.apvts.getRawParameterValue("out_rs")->load() == 1.0f, "out_rs restored");
    }
    if (failures) { std::printf("%d FAILURE(S)\n", failures); return 1; }
    std::printf("ALL PASS\n");
    return 0;
}
