// Smoke test for the JUCE processor: parameters, START/STOP requests, MIDI and saved state.
// Prints ALL PASS and exits 0, or lists failures and exits 1.
#include "../src/PluginProcessor.h"
#include <BinaryData.h>
#include <cstdio>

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
    if (failures) { std::printf("%d FAILURE(S)\n", failures); return 1; }
    std::printf("ALL PASS\n");
    return 0;
}
