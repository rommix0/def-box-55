#pragma once
#include <cstdint>

namespace defbox {

// Building blocks -----------------------------------------------------------

// Two-pole resonator: rings at f with amplitude time constant tau when excited.
struct Resonator {
    float a1 = 0, a2 = 0, y1 = 0, y2 = 0;
    void set(double sr, double hz, double tauMs);
    float process(float x) { const float y = x + a1 * y1 - a2 * y2; y2 = y1; y1 = y; return y; }
    void reset() { y1 = y2 = 0; }
};

// RBJ biquad (high-pass or band-pass, constant 0 dB peak).
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void highpass(double sr, double hz, double q);
    void bandpass(double sr, double hz, double q);
    float process(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

// One-pole high-pass: turns the 10 ms trigger pulse into edge spikes, like a coupling capacitor.
struct OnePoleHP {
    float a = 0, xPrev = 0, y = 0;
    void set(double sr, double tauMs);
    float process(float x) { y = a * (y + x - xPrev); xPrev = x; return y; }
    void reset() { xPrev = y = 0; }
};

// Exponential decay envelope, restarted to 1 by trigger().
struct Decay {
    float k = 0, v = 0;
    void set(double sr, double tauMs);
    float process() { const float o = v; v *= k; return o; }
};

struct Noise {
    uint32_t s = 0x9E3779B9u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(int32_t)s * (1.0f / 2147483648.0f); }
};

// Shared voice plumbing: the 10 ms trigger pulse, peak calibration and the soft clip.
class VoiceBase {
protected:
    float pulse(); // 1 while the trigger pulse is high
    float finish(float raw) const;
    int pulseLen = 441, pulseLeft = 0;
    float gain = 1.0f, level = 0.5f;
};

// Voices: prepare(sr) computes every coefficient from Hz and ms; trigger() fires a hit.
// Peak output for a single hit = the spec table's Vpp x 0.38.

class Kick : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { pulseLeft = pulseLen; }
    float next() { return finish(raw()); }
    float raw();
    void reset();
private:
    OnePoleHP hp; Resonator res;
};

class Snare : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { pulseLeft = pulseLen; env.v = 1.0f; }
    float next() { return finish(raw()); }
    float raw();
    void reset();
private:
    OnePoleHP hp; Resonator tone; Biquad noiseHp; Decay env; Noise noise;
    float toneGain = 1, noiseGain = 1;
};

class Rim : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { pulseLeft = pulseLen; clickEnv.v = 1.0f; }
    float next() { return finish(raw()); }
    float raw();
    void reset();
private:
    OnePoleHP hp; Resonator res; Biquad clickHp; Decay clickEnv; Noise noise;
};

class HiHat : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { env.v = 1.0f; }
    float next() { return finish(raw()); }
    float raw();
    void reset();
private:
    Biquad bp; Decay env; Noise noise;
};

} // namespace defbox
