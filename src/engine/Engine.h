#pragma once
#include "Output.h"
#include "Sequencer.h"
#include "Voices.h"

namespace defbox {

struct MidiHit { int offset; int note; int velocity; };

struct EngineParams {
    float volume = 0.8f, tone = 1.0f, accent = 0.0f, tempo = 0.5f; // 0..1
    int rhythm = 0;                                                 // 0..7
    Variation variation = Variation::A;
    HatMode hihat = HatMode::Sixteenth;
    bool writeMode = false;
    Track sound = BD;
};

// Tempo knob 0..1 -> step period, 900 ms (slow) to 45 ms (fast), exponential.
double tempoToPeriodMs(float t);

// The whole machine: sequencer -> voices -> accent / tone / volume. No JUCE, no allocation.
class Engine {
public:
    void prepare(double sr);
    void setParams(const EngineParams& p); // applies only what changed
    void pressStart();                     // play: start; write: write a hit and audition it
    void pressStop();                      // play: stop; write: write a rest
    void clearPattern();                   // the selected rhythm's pattern (A and B when Variation is AB)
    void resetPattern();                   // same, back to its starter pattern
    // MIDI hits must be sorted by offset (as JUCE's MidiBuffer is).
    void process(float* out, int n, const MidiHit* hits, int nHits);

    Sequencer seq;

private:
    void triggerTracks(uint8_t tracks, bool hat);

    Kick kick; Snare snare; Rim rim; HiHat hat;
    OutputStage output;
    EngineParams params;
    bool hasParams = false;
};

} // namespace defbox
