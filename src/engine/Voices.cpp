#include "Voices.h"
#include <algorithm>
#include <cmath>

namespace defbox {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kPulseMs = 10.0;

// Spec-table levels (Vpp x 0.38): BD 1.3, SD 1.2, RS 0.9, HH 1.2.
constexpr float kLevelBD = 0.50f, kLevelSD = 0.46f, kLevelRS = 0.35f, kLevelHH = 0.46f;

// Constants fitted to the reference recordings (1/3-octave spectrum, -20/-40 dB decay and
// spectral centroid), with each pitch held to the recording. See tools/compare.py.
namespace kick {
constexpr double hz = 61.09, tauMs = 7.742, edgeMs = 1.0, clickMs = 0.05, thumpHz = 10.91;
constexpr float drive = 2.129f, clickMix = 0.04656f, thumpMix = 0.05696f;
}
namespace snare {
constexpr double hz = 317.4, toneTauMs = 7.724, bodyHz = 333.8, bodyTauMs = 8.094, edgeMs = 1.0, hpHz = 231.1,
                 hpQ = 0.1323, lpHz = 15470.0, noiseTauMs = 54.16, noiseAttackMs = 6.138, crackHz = 344.3,
                 crackQ = 0.9852, thumpHz = 323.3, thumpCapMs = 35.44;
// Fitted against the recording's spectrum, its loudness over time, its first 15 ms band by band,
// and the balance of its two hits (the second, from the end of the trigger pulse, sits 0.9 dB
// under the first). toneMix > 1 gives the noise a negative weight (opposite polarity to the
// tone), which is what the fit chose. fallEdge: how hard the end of the pulse re-strikes the tone.
// Negative thump: the coupled pulse swings the output down on the rising edge, then back up.
constexpr float toneMix = 1.305f, bodyMix = 0.02329f, crackMix = 0.05256f, fallEdge = 0.7272f, gate = 0.1591f,
                thumpMix = -0.4792f, drive = 0.5089f;
}
namespace rim {
// Refit with the recording's first 6 ms: the strike is softened (edgeLpHz) and the click fades in
// (clickAttackMs), so the rim takes ~1 ms to peak like the original instead of a 0.27 ms spike.
constexpr double hz = 1387.0, tauMs = 5.206, edgeMs = 0.2, edgeLpHz = 6757.0, bodyHz = 79.3, bodyTauMs = 4.519,
                 clickHpHz = 239.7, clickTauMs = 1.517, clickAttackMs = 1.179, thumpHz = 1.951;
constexpr float bodyMix = 0.1327f, clickMix = 1.953f, thumpMix = 0.008693f, drive = 0.7f;
// Chosen by ear in pattern 3, where the rim read as too loud and bright: 3 dB under the service
// manual's level, with a gentle roll-off above 6 kHz.
constexpr double darkenHz = 6000.0;
constexpr float levelTrimDb = -3.0f;
}
namespace hat {
// Version C, chosen by ear: VCA charges over the 10 ms pulse (peak ~7.4 ms, recording 7.9).
constexpr double hz = 8720.8, q = 1.5867, tauMs = 22.690, attackMs = 2.6215, thumpHz = 34.78;
constexpr float gate = 0.064220f, thumpMix = 0.0805f, drive = 0.7f;
}

int pulseSamples(double sr) { return (int)std::lround(kPulseMs * 0.001 * sr); }
}

// Three offline passes over one hit: normalise each part, then the core mix, then the output.
template <class V> void calibrate(V& v, double sr)
{
    const int n = (int)(0.4 * sr);
    v.partGain = { 1, 1, 1, 1, 1 };
    v.coreGain = v.outGain = 1.0f;
    v.driveNorm = std::tanh(v.drive);

    VoiceBase::Parts peak {};
    v.reset(); v.trigger();
    for (int i = 0; i < n; ++i) {
        const auto p = v.parts();
        for (int k = 0; k < VoiceBase::kMaxParts; ++k) peak[k] = std::max(peak[k], std::fabs(p[k]));
    }
    for (int k = 0; k < VoiceBase::kMaxParts; ++k) v.partGain[k] = peak[k] > 0 ? 1.0f / peak[k] : 0.0f;

    float corePeak = 1e-9f;
    v.reset(); v.trigger();
    for (int i = 0; i < n; ++i) corePeak = std::max(corePeak, std::fabs(v.core(v.parts())));
    v.coreGain = 1.0f / corePeak;

    float outPeak = 1e-9f;
    v.reset(); v.trigger();
    for (int i = 0; i < n; ++i) outPeak = std::max(outPeak, std::fabs(v.next()));
    v.outGain = v.level / outPeak;
    v.reset();
}

// Building blocks ------------------------------------------------------------

void Resonator::set(double sr, double hz, double tauMs)
{
    const double r = std::exp(-1.0 / (tauMs * 0.001 * sr));
    a1 = (float)(2.0 * r * std::cos(2.0 * kPi * std::min(hz, 0.45 * sr) / sr));
    a2 = (float)(r * r);
}

namespace {
struct Rbj { double c, al, a0; };
Rbj rbj(double sr, double hz, double q)
{
    const double w = 2.0 * kPi * std::min(hz, 0.45 * sr) / sr;
    const double al = std::sin(w) / (2.0 * q);
    return { std::cos(w), al, 1.0 + al };
}
}

void Biquad::highpass(double sr, double hz, double q)
{
    const auto [c, al, a0] = rbj(sr, hz, q);
    b0 = (float)((1.0 + c) / 2.0 / a0); b1 = (float)(-(1.0 + c) / a0); b2 = b0;
    a1 = (float)(-2.0 * c / a0); a2 = (float)((1.0 - al) / a0);
}

void Biquad::lowpass(double sr, double hz, double q)
{
    const auto [c, al, a0] = rbj(sr, hz, q);
    b0 = (float)((1.0 - c) / 2.0 / a0); b1 = (float)((1.0 - c) / a0); b2 = b0;
    a1 = (float)(-2.0 * c / a0); a2 = (float)((1.0 - al) / a0);
}

void Biquad::bandpass(double sr, double hz, double q)
{
    const auto [c, al, a0] = rbj(sr, hz, q);
    b0 = (float)(al / a0); b1 = 0; b2 = -b0;
    a1 = (float)(-2.0 * c / a0); a2 = (float)((1.0 - al) / a0);
}

void OnePoleHP::set(double sr, double tauMs)
{
    const double rc = tauMs * 0.001, dt = 1.0 / sr;
    a = (float)(rc / (rc + dt));
}

void OnePoleLP::set(double sr, double hz) { k = (float)(1.0 - std::exp(-2.0 * kPi * hz / sr)); }

void Decay::set(double sr, double tauMs, float gateLevel)
{
    k = (float)std::exp(-1.0 / (tauMs * 0.001 * sr));
    gate = gateLevel;
}

float VoiceBase::pulse()
{
    if (pulseLeft <= 0) return 0.0f;
    --pulseLeft;
    return 1.0f;
}

float VoiceBase::finish(float core, float thumpRaw) const
{
    return outGain * (std::tanh(drive * coreGain * core) / driveNorm + thumpMix * partGain[0] * thumpRaw);
}

// Kick: the trigger pulse's edges ring a 60 Hz network (Q1/Q2), driven into soft saturation. ---
void Kick::prepare(double sr)
{
    pulseLen = pulseSamples(sr);
    level = kLevelBD; drive = kick::drive; thumpMix = kick::thumpMix;
    edge.set(sr, kick::edgeMs);
    click.set(sr, kick::clickMs);
    res.set(sr, kick::hz, kick::tauMs);
    thump.set(sr, kick::thumpHz);
    calibrate(*this, sr);
}
VoiceBase::Parts Kick::parts()
{
    const float p = pulse();
    return { thump.process(p), res.process(edge.process(p)), click.process(p), 0.0f };
}
float Kick::core(const Parts& p) const { return partGain[1] * p[1] + kick::clickMix * partGain[2] * p[2]; }
void Kick::reset() { pulseLeft = 0; edge.reset(); click.reset(); res.reset(); thump.reset(); }

// Snare: a 317 Hz ring (Q10) re-struck by both edges of the trigger pulse, a short 344 Hz crack,
// and high-passed noise (Q8/Q9 -> Q11) that fades in over ~4 ms and decays with a gate, plus the
// AC-coupled trigger-pulse thump. ------------------------------------------------------------
void Snare::prepare(double sr)
{
    pulseLen = pulseSamples(sr);
    level = kLevelSD; drive = snare::drive; thumpMix = snare::thumpMix;
    edge.set(sr, snare::edgeMs);
    tone.set(sr, snare::hz, snare::toneTauMs);
    body.set(sr, snare::bodyHz, snare::bodyTauMs);
    crack.bandpass(sr, snare::crackHz, snare::crackQ);
    hp1.highpass(sr, snare::hpHz, snare::hpQ);
    hp2.highpass(sr, snare::hpHz, snare::hpQ);
    lp.lowpass(sr, snare::lpHz, 0.707);
    env.set(sr, snare::noiseTauMs, snare::gate);
    noiseAttack.set(sr, snare::noiseAttackMs);
    thump.set(sr, snare::thumpHz);
    thumpCap.set(sr, snare::thumpCapMs);

    // Part gains first, then the tone + body sum, then recalibrate the mix with it.
    toneSumGain = 1.0f;
    calibrate(*this, sr);
    float peak = 1e-9f;
    reset(); trigger();
    for (int i = 0, n = (int)(0.4 * sr); i < n; ++i) {
        const auto p = parts();
        peak = std::max(peak, std::fabs(partGain[1] * p[1] + snare::bodyMix * partGain[2] * p[2]));
    }
    toneSumGain = 1.0f / peak;
    calibrate(*this, sr);
}
VoiceBase::Parts Snare::parts()
{
    const float p = pulse();
    const float e = edge.process(p);
    const float strike = std::max(0.0f, e) - snare::fallEdge * std::min(0.0f, e);
    const float n = lp.process(hp2.process(hp1.process(noise.next()))) * env.process() * (1.0f - noiseAttack.process());
    return { thumpCap.process(thump.process(p)), tone.process(strike), body.process(strike), n,
             crack.process(std::max(0.0f, e)) };
}
float Snare::core(const Parts& p) const
{
    const float t = toneSumGain * (partGain[1] * p[1] + snare::bodyMix * partGain[2] * p[2]);
    return snare::toneMix * t + snare::crackMix * partGain[4] * p[4] + (1.0f - snare::toneMix) * partGain[3] * p[3];
}
void Snare::reset()
{
    pulseLeft = 0; env.v = 0; noiseAttack.v = 0; noise = Noise {};
    edge.reset(); tone.reset(); body.reset(); crack.reset(); hp1.reset(); hp2.reset(); lp.reset();
    thump.reset(); thumpCap.reset();
}

// Rim: a fast 1387 Hz ring (Q6) with a low 79 Hz body, plus a short noise click that fades in. --------
void Rim::prepare(double sr)
{
    pulseLen = pulseSamples(sr);
    level = kLevelRS * std::pow(10.0f, rim::levelTrimDb / 20.0f); drive = rim::drive; thumpMix = rim::thumpMix;
    darken.lowpass(sr, rim::darkenHz, 0.707);
    edge.set(sr, rim::edgeMs);
    edgeLp.set(sr, rim::edgeLpHz);
    ring.set(sr, rim::hz, rim::tauMs);
    body.set(sr, rim::bodyHz, rim::bodyTauMs);
    clickHp.highpass(sr, rim::clickHpHz, 0.707);
    clickEnv.set(sr, rim::clickTauMs);
    clickAttack.set(sr, rim::clickAttackMs);
    thump.set(sr, rim::thumpHz);
    calibrate(*this, sr);
}
VoiceBase::Parts Rim::parts()
{
    const float p = pulse();
    const float e = edgeLp.process(std::max(0.0f, edge.process(p))); // D4 passes only the rising edge
    const float c = clickHp.process(noise.next()) * clickEnv.process() * (1.0f - clickAttack.process());
    return { thump.process(p), ring.process(e), body.process(e), c };
}
float Rim::core(const Parts& p) const
{
    return partGain[1] * p[1] + rim::bodyMix * partGain[2] * p[2] + rim::clickMix * partGain[3] * p[3];
}
void Rim::reset()
{
    pulseLeft = 0; clickEnv.v = 0; clickAttack.v = 0; noise = Noise {};
    edge.reset(); edgeLp.reset(); ring.reset(); body.reset(); clickHp.reset(); darken.reset(); thump.reset();
}

// Hi-hat: noise rings the 45 mH / 0.0068 uF tank (Q7) near 8.7 kHz. The Q12 VCA charges while
// the trigger pulse is high, then decays and gates off. -----
void HiHat::prepare(double sr)
{
    pulseLen = pulseSamples(sr);
    level = kLevelHH; drive = hat::drive; thumpMix = hat::thumpMix;
    bp1.bandpass(sr, hat::hz, hat::q);
    bp2.bandpass(sr, hat::hz, hat::q);
    env.set(sr, hat::tauMs, hat::gate);
    chargeK = (float)std::exp(-1.0 / (hat::attackMs * 0.001 * sr));
    thump.set(sr, hat::thumpHz);
    calibrate(*this, sr);
}
VoiceBase::Parts HiHat::parts()
{
    const float p = pulse();
    const float e = env.out();
    env.v = pulseLeft > 0 ? 1.0f - chargeK * (1.0f - env.v) : env.v * env.k; // charge, then decay
    return { thump.process(p), bp2.process(bp1.process(noise.next())) * e, 0.0f, 0.0f };
}
float HiHat::core(const Parts& p) const { return partGain[1] * p[1]; }
void HiHat::reset() { pulseLeft = 0; env.v = 0; noise = Noise {}; bp1.reset(); bp2.reset(); thump.reset(); }

} // namespace defbox
