#pragma once

namespace defbox {

// Output section: accent VCA on the voice mix (Q3), Tone high-cut and Volume (Q4 stage).
struct OutputStage {
    void prepare(double sr);
    void setParams(float volume01, float tone01, float accent01);
    void accentHit() { boost = 1.0f; } // opens instantly, falls back with tau = 100 ms
    float process(float x)
    {
        const float g = 1.0f + boost * accentMax;
        boost *= boostDecay;
        lp += toneCoef * (x * g - lp);
        return lp * volumeGain;
    }

private:
    double sampleRate = 44100.0;
    float boost = 0, boostDecay = 0, accentMax = 0; // accentMax = linear boost - 1 at boost = 1
    float lp = 0, toneCoef = 1, volumeGain = 0.64f;
    float lastTone = -1;
};

} // namespace defbox
