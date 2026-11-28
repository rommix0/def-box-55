// Smoke test for the JUCE processor: parameters, START/STOP requests, MIDI and saved state.
// Prints ALL PASS and exits 0, or lists failures and exits 1.
#include "../src/PluginProcessor.h"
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
    }
    if (failures) { std::printf("%d FAILURE(S)\n", failures); return 1; }
    std::printf("ALL PASS\n");
    return 0;
}
