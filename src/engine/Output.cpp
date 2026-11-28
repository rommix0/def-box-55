#include "Output.h"
#include <cmath>

namespace defbox {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kAccentTauMs = 100.0, kAccentMaxDb = 6.0;
constexpr double kToneLowHz = 1500.0, kToneHighHz = 20000.0;
}

void OutputStage::prepare(double sr)
{
    sampleRate = sr;
    boostDecay = (float)std::exp(-1.0 / (kAccentTauMs * 0.001 * sr));
    boost = lp = 0;
    lastTone = -1;
}

void OutputStage::setParams(float volume01, float tone01, float accent01)
{
    volumeGain = volume01 * volume01;
    accentMax = (float)(std::pow(10.0, kAccentMaxDb * accent01 / 20.0) - 1.0);
    if (tone01 != lastTone) {
        lastTone = tone01;
        const double hz = std::fmin(kToneLowHz * std::pow(kToneHighHz / kToneLowHz, tone01), 0.45 * sampleRate);
        toneCoef = (float)(1.0 - std::exp(-2.0 * kPi * hz / sampleRate));
    }
}

} // namespace defbox
