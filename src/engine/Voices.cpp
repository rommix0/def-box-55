#include "Voices.h"
#include <algorithm>
#include <cmath>

namespace defbox {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr float kDrive = 0.7f; // soft clip: near-linear for one hit, saturates when hits pile up
const float kDriveNorm = std::tanh(kDrive);

// Spec-table levels (Vpp x 0.38): BD 1.3, SD 1.2, RS 0.9, HH 1.2.
constexpr float kLevelBD = 0.50f, kLevelSD = 0.46f, kLevelRS = 0.35f, kLevelHH = 0.46f;

// Starting values, tuned against the reference recordings (see tools/compare.py).
constexpr double kPulseMs = 10.0;
constexpr double kKickHz = 60.0, kKickTauMs = 16.5, kKickEdgeMs = 1.0;
constexpr double kSnareHz = 320.0, kSnareToneTauMs = 15.0, kSnareEdgeMs = 1.0;
constexpr double kSnareNoiseHpHz = 3000.0, kSnareNoiseTauMs = 26.0;
constexpr float kSnareToneMix = 0.25f; // tone peak sits at a third of the noise peak
constexpr double kRimHz = 1330.0, kRimTauMs = 3.0, kRimEdgeMs = 0.2;
constexpr double kRimClickHpHz = 2000.0, kRimClickTauMs = 0.4;
constexpr float kRimClickMix = 0.3f;
constexpr double kHatHz = 8400.0, kHatQ = 3.0, kHatTauMs = 21.7;

// Render one hit through raw() to find its peak, then return the voice to silence.
template <class V> float measurePeak(V& v, double sr)
{
    v.reset();
    v.trigger();
    float peak = 1e-9f;
    for (int i = 0, n = (int)(0.3 * sr); i < n; ++i) peak = std::max(peak, std::fabs(v.raw()));
    v.reset();
    return peak;
}

int pulseSamples(double sr) { return (int)std::lround(kPulseMs * 0.001 * sr); }
}

// Building blocks ------------------------------------------------------------

void Resonator::set(double sr, double hz, double tauMs)
{
    const double r = std::exp(-1.0 / (tauMs * 0.001 * sr));
    a1 = (float)(2.0 * r * std::cos(2.0 * kPi * hz / sr));
    a2 = (float)(r * r);
}

void Biquad::highpass(double sr, double hz, double q)
{
    const double w = 2.0 * kPi * hz / sr, c = std::cos(w), al = std::sin(w) / (2.0 * q), a0 = 1.0 + al;
    b0 = (float)((1.0 + c) / 2.0 / a0); b1 = (float)(-(1.0 + c) / a0); b2 = b0;
    a1 = (float)(-2.0 * c / a0); a2 = (float)((1.0 - al) / a0);
}

void Biquad::bandpass(double sr, double hz, double q)
{
    const double w = 2.0 * kPi * hz / sr, c = std::cos(w), al = std::sin(w) / (2.0 * q), a0 = 1.0 + al;
    b0 = (float)(al / a0); b1 = 0; b2 = -b0;
    a1 = (float)(-2.0 * c / a0); a2 = (float)((1.0 - al) / a0);
}

void OnePoleHP::set(double sr, double tauMs)
{
    const double rc = tauMs * 0.001, dt = 1.0 / sr;
    a = (float)(rc / (rc + dt));
}

void Decay::set(double sr, double tauMs) { k = (float)std::exp(-1.0 / (tauMs * 0.001 * sr)); }

float VoiceBase::pulse()
{
    if (pulseLeft <= 0) return 0.0f;
    --pulseLeft;
    return 1.0f;
}

float VoiceBase::finish(float raw) const { return level * std::tanh(kDrive * gain * raw) / kDriveNorm; }

// Kick: the trigger pulse's edges ring a 60 Hz network (Q1/Q2). -------------
void Kick::prepare(double sr)
{
    pulseLen = pulseSamples(sr);
    level = kLevelBD;
    hp.set(sr, kKickEdgeMs);
    res.set(sr, kKickHz, kKickTauMs);
    gain = 1.0f / measurePeak(*this, sr);
}
float Kick::raw() { return res.process(hp.process(pulse())); }
void Kick::reset() { pulseLeft = 0; hp.reset(); res.reset(); }

// Snare: a 320 Hz ringing tone (Q10) under high-passed noise (Q8/Q9 -> Q11). --
void Snare::prepare(double sr)
{
    pulseLen = pulseSamples(sr);
    level = kLevelSD;
    hp.set(sr, kSnareEdgeMs);
    tone.set(sr, kSnareHz, kSnareToneTauMs);
    noiseHp.highpass(sr, kSnareNoiseHpHz, 0.707);
    env.set(sr, kSnareNoiseTauMs);
    toneGain = 1.0f; noiseGain = 0.0f;
    const float tonePeak = measurePeak(*this, sr);
    toneGain = 0.0f; noiseGain = 1.0f;
    const float noisePeak = measurePeak(*this, sr);
    toneGain = kSnareToneMix / tonePeak;
    noiseGain = (1.0f - kSnareToneMix) / noisePeak;
    gain = 1.0f / measurePeak(*this, sr);
}
float Snare::raw()
{
    const float t = tone.process(std::max(0.0f, hp.process(pulse()))); // D3 passes only the rising edge
    const float n = noiseHp.process(noise.next()) * env.process();
    return toneGain * t + noiseGain * n;
}
void Snare::reset() { pulseLeft = 0; env.v = 0; hp.reset(); tone.reset(); noiseHp.reset(); noise = Noise{}; }

// Rim: a fast-decaying 1330 Hz ring (Q6) plus a short bright click. ----------
void Rim::prepare(double sr)
{
    pulseLen = pulseSamples(sr);
    level = kLevelRS;
    hp.set(sr, kRimEdgeMs);
    res.set(sr, kRimHz, kRimTauMs);
    clickHp.highpass(sr, kRimClickHpHz, 0.707);
    clickEnv.set(sr, kRimClickTauMs);
    gain = 1.0f / measurePeak(*this, sr);
}
float Rim::raw()
{
    const float ring = res.process(std::max(0.0f, hp.process(pulse()))); // D4 passes only the rising edge
    const float click = clickHp.process(noise.next()) * clickEnv.process();
    return ring * 0.05f + kRimClickMix * click;
}
void Rim::reset() { pulseLeft = 0; clickEnv.v = 0; hp.reset(); res.reset(); clickHp.reset(); noise = Noise{}; }

// Hi-hat: noise rings the 45 mH / 0.0068 uF tank (Q7) at about 8.4 kHz. -------
void HiHat::prepare(double sr)
{
    level = kLevelHH;
    bp.bandpass(sr, std::min(kHatHz, 0.45 * sr), kHatQ);
    env.set(sr, kHatTauMs);
    gain = 1.0f / measurePeak(*this, sr);
}
float HiHat::raw() { return bp.process(noise.next()) * env.process(); }
void HiHat::reset() { env.v = 0; bp.reset(); noise = Noise{}; }

} // namespace defbox
