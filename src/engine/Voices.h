#pragma once
#include <array>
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

// RBJ biquad (high-pass, low-pass, or band-pass with 0 dB peak).
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void highpass(double sr, double hz, double q);
    void lowpass(double sr, double hz, double q);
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

struct OnePoleLP {
    float k = 1, y = 0;
    void set(double sr, double hz);
    float process(float x) { y += k * (x - y); return y; }
    void reset() { y = 0; }
};

// Exponential decay restarted to 1 by a hit. With gate > 0 it closes early, like a
// VCA transistor reaching cutoff: out = max(0, (e - gate) / (1 - gate)).
struct Decay {
    float k = 0, v = 0, gate = 0;
    void set(double sr, double tauMs, float gateLevel = 0.0f);
    float out() const { return gate > 0.0f ? (v > gate ? (v - gate) / (1.0f - gate) : 0.0f) : v; }
    float process()
    {
        const float o = out();
        v *= k;
        return o;
    }
};

struct Noise {
    uint32_t s = 0x9E3779B9u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(int32_t)s * (1.0f / 2147483648.0f); }
};

// Shared voice plumbing.
// A voice is made of parts. Part 0 is always the "thump": the 10 ms trigger pulse leaking
// into the output, low-passed. The other parts are mixed into a core signal, soft-clipped,
// then the thump is added. prepare() renders one hit offline to set every gain, so each part
// is normalised and a single hit peaks at the spec-table level at any sample rate.
class VoiceBase {
public:
    static constexpr int kMaxParts = 5;
    using Parts = std::array<float, kMaxParts>;

protected:
    float pulse(); // 1 while the trigger pulse is high
    float finish(float core, float thumpRaw) const;
    template <class V> friend void calibrate(V&, double);

    Parts partGain { 1, 1, 1, 1, 1 };
    float coreGain = 1, outGain = 1, drive = 0.7f, driveNorm = 0.604f, thumpMix = 0, level = 0.5f;
    int pulseLen = 441, pulseLeft = 0;
    OnePoleLP thump;
};

// Voices: prepare(sr) computes every coefficient from Hz and ms; trigger() fires a hit.

class Kick : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { pulseLeft = pulseLen; }
    float next() { const auto p = parts(); return finish(core(p), p[0]); }
    Parts parts();
    float core(const Parts& p) const;
    void reset();
private:
    OnePoleHP edge, click; Resonator res;
};

class Snare : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { pulseLeft = pulseLen; env.v = 1.0f; noiseAttack.v = 1.0f; }
    float next() { const auto p = parts(); return finish(core(p), p[0]); }
    Parts parts();
    float core(const Parts& p) const;
    void reset();
private:
    OnePoleHP edge, thumpCap; Resonator tone, body; Biquad crack, hp1, hp2, lp; Decay env, noiseAttack; Noise noise;
    float toneSumGain = 1.0f; // normalises tone + body before mixing with the noise
};

class Rim : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { pulseLeft = pulseLen; clickEnv.v = 1.0f; clickAttack.v = 1.0f; }
    float next() { const auto p = parts(); return darken.process(finish(core(p), p[0])); }
    Parts parts();
    float core(const Parts& p) const;
    void reset();
private:
    OnePoleHP edge; OnePoleLP edgeLp; Resonator ring, body; Biquad clickHp, darken; Decay clickEnv, clickAttack; Noise noise;
};

class HiHat : public VoiceBase {
public:
    void prepare(double sr);
    void trigger() { pulseLeft = pulseLen; } // the VCA charges from wherever it is
    float next() { const auto p = parts(); return finish(core(p), p[0]); }
    Parts parts();
    float core(const Parts& p) const;
    void reset();
private:
    Biquad bp1, bp2; Decay env; Noise noise;
    float chargeK = 0; // per-sample charge factor while the trigger pulse is high
};

} // namespace defbox
