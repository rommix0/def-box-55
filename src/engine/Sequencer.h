#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace defbox {

enum Track : uint8_t { AC = 1, RS = 2, SD = 4, BD = 8 }; // memory data bits DI1..DI4
enum class Variation { A, AB, B };
enum class HatMode { Off, Eighth, Sixteenth };

struct StepEvent { int offset; uint8_t tracks; bool hat; };

// DR-55 sequencer: 256 x 4-bit pattern RAM, step counter, step clock and write mode.
// Address = rhythm<<5 | variationB<<4 | step.
class Sequencer {
public:
    Sequencer();

    void setSampleRate(double sr);
    void setStepPeriodMs(double ms);     // 45..900
    void setRhythm(int r);               // 0..7; resets step and variation
    void setVariation(Variation v);      // resets step and variation
    void setHatMode(HatMode h) { hatMode = h; }
    void setWriteMode(bool on);          // on: stops the clock, step = 0

    void start();                        // play mode: first step fires at offset 0
    void stop();                         // stops and resets to step 0, variation A

    // Write mode: START (hit=true) sets the selected track's bit, STOP clears it;
    // both then advance one step. Returns hit (false outside write mode).
    bool writePress(bool hit, Track sound);

    // Play mode: advance the clock by numSamples, writing fired steps to out.
    int process(int numSamples, StepEvent* out, int maxOut);

    // Song-position mode (host sync): steps fire where ppq crosses k / stepsPerQuarter(), counting
    // k from song position 0. Step = k mod stepCount(); with AB the variation is (k div stepCount()) mod 2.
    // A step that playback starts in the middle of is not played. Sets running; returns 0 in write mode.
    // ppqPerSample = bpm / 60 / sampleRate. While playback continues (position within half a step of
    // where the last block ended) it carries on from the next unplayed step, so a host whose position
    // or tempo drifts within a block never doubles or drops a step. loopEnd > loopStart: the DAW is
    // looping, and a block that crosses loopEnd continues from loopStart at that sample.
    int processSynced(int numSamples, double ppqStart, double ppqPerSample, StepEvent* out, int maxOut,
                      double loopStart = 0.0, double loopEnd = 0.0);

    int stepCount() const { return rhythm >= 6 ? 12 : 16; } // panel positions 7 and 8 are 12-step
    int stepsPerQuarter() const { return rhythm >= 6 ? 3 : 4; } // 16ths, or eighth-note triplets
    int currentStep() const { return step; }
    // Tempo LED: lit on beat steps (every 4th, or 3rd in 12-step rhythms). Playing: the step that
    // last sounded. Write mode: the step about to be written.
    bool beatLight() const;
    bool variationB() const { return varB; }
    bool running() const { return isRunning; }
    bool writeMode() const { return isWriteMode; }
    int currentAddress() const { return rhythm << 5 | (varB ? 1 << 4 : 0) | step; }

    void loadStarterPatterns();                 // memory = the starter patterns
    void fillEmptySlotsWithStarters();          // only rhythm/variation slots with no steps set
    void clearSlot(int rhythm, int variationB); // empty one rhythm/variation
    void resetSlot(int rhythm, int variationB); // restore one rhythm/variation's starter pattern
    std::string memToHex() const;               // 512 hex characters
    bool memFromHex(const std::string& hex);    // false (memory untouched) on bad input

    std::array<uint8_t, 256> mem{};

private:
    void resetPosition();
    void advance();

    int syncSegment(int numSamples, double ppqStart, double ppqPerSample, StepEvent* out, int maxOut);

    long long nextK = 0;          // song-position mode: the next step not yet played
    double expectedPpq = 0.0;     // where the last block ended
    bool syncContinuous = false;  // false after a stop, a reset or a jump: re-derive from position
    double sampleRate = 44100.0;
    double periodSamples = 4410.0;
    long long now = 0;                    // samples processed so far
    double nextTickAt = 0.0, lastTickAt = 0.0; // absolute sample times, so block size never matters
    int rhythm = 0, step = 0, lastFired = -1;
    bool varB = false, isRunning = false, isWriteMode = false;
    Variation variation = Variation::A;
    HatMode hatMode = HatMode::Sixteenth;
    double periodMs = 100.0;
};

} // namespace defbox
