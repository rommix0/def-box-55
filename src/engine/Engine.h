#pragma once
#include "Output.h"
#include "Sequencer.h"
#include "Voices.h"

namespace defbox {

struct MidiHit { int offset; int note; int velocity; };

// SEQUENCER switch: own clock, the DAW's transport, or never (sound module played by MIDI).
enum class SeqMode { Int, Host, Off };
// Order of the per-voice outputs.
enum Voice { VBD, VSD, VRS, VHH };
// The DAW's transport for this block. valid = it reported a tempo, a position and a play state.
struct HostTime { bool valid; bool playing; double ppq; double bpm; bool looping; double loopStart, loopEnd; };

struct EngineParams {
    float volume = 0.8f, tone = 1.0f, accent = 0.0f, tempo = 0.5f; // 0..1
    int rhythm = 0;                                                 // 0..7
    Variation variation = Variation::A;
    HatMode hihat = HatMode::Sixteenth;
    bool writeMode = false;
    Track sound = BD;
    SeqMode seqMode = SeqMode::Host;          // without a valid host this behaves like Int
    bool own[4] = { false, false, false, false }; // OWN: the voice goes to its own output (Voice order)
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
    // own: 4 per-voice output buffers (Voice order); own or any own[i] may be nullptr, meaning that
    // output isn't enabled, so an OWN voice falls back to main. host: nullptr outside a DAW.
    void process(float* main, float* const* own, int n, const MidiHit* hits, int nHits, const HostTime* host);
    void process(float* out, int n, const MidiHit* hits, int nHits); // main only, no host
    bool hostDriven() const { return params.seqMode == SeqMode::Host && lastHostValid; }
    bool keysRunSequencer() const; // START/STOP run the sequencer (PLAY mode, INT or HOST without a host)

    Sequencer seq;

private:
    void triggerTracks(uint8_t tracks, bool hat);
    void accentHit();
    void setStageParams();
    int sequencerEvents(int n, const HostTime* host, StepEvent* events, int maxEvents);

    Kick kick; Snare snare; Rim rim; HiHat hat;
    OutputStage mainStage, ownStage[4]; // each output gets accent, Tone and Volume
    EngineParams params;
    double sampleRate = 44100.0;
    bool hasParams = false, lastHostValid = false;
};

} // namespace defbox
