#include "Sequencer.h"
#include <algorithm>
#include <cmath>

namespace defbox {

Sequencer::Sequencer() { loadStarterPatterns(); }

void Sequencer::setSampleRate(double sr)
{
    sampleRate = sr;
    setStepPeriodMs(periodMs);
}

void Sequencer::setStepPeriodMs(double ms)
{
    const double newPeriod = ms * 0.001 * sampleRate;
    if (isRunning) {
        // Keep the last tick where it was: the next one comes one new period after it,
        // or right away if that moment has already passed.
        nextTickAt = std::max((double)now, lastTickAt + newPeriod);
    }
    periodMs = ms;
    periodSamples = newPeriod;
}

void Sequencer::resetPosition()
{
    step = 0;
    lastFired = -1;
    varB = variation == Variation::B;
}

void Sequencer::setRhythm(int r)
{
    rhythm = std::clamp(r, 0, 7);
    resetPosition();
}

void Sequencer::setVariation(Variation v)
{
    variation = v;
    resetPosition();
}

void Sequencer::setWriteMode(bool on)
{
    isWriteMode = on;
    if (on) isRunning = false;
    resetPosition();
}

void Sequencer::start()
{
    if (isWriteMode) return;
    if (!isRunning) nextTickAt = (double)now;
    isRunning = true;
}

void Sequencer::stop()
{
    isRunning = false;
    resetPosition();
}

void Sequencer::advance()
{
    if (++step >= stepCount()) {
        step = 0;
        if (variation == Variation::AB) varB = !varB;
    }
}

bool Sequencer::writePress(bool hit, Track sound)
{
    if (!isWriteMode) return false;
    auto& cell = mem[currentAddress()];
    cell = hit ? (cell | sound) : (cell & ~sound);
    advance();
    return hit;
}

int Sequencer::process(int numSamples, StepEvent* out, int maxOut)
{
    int n = 0;
    while (isRunning) {
        const int offset = std::max(0, (int)std::ceil(nextTickAt - (double)now - 1e-9));
        if (offset >= numSamples) break;
        if (n < maxOut) {
            const bool hat = hatMode == HatMode::Sixteenth || (hatMode == HatMode::Eighth && step % 2 == 0);
            out[n++] = {offset, (uint8_t)(mem[currentAddress()] & 0x0F), hat};
        }
        lastFired = step;
        advance();
        lastTickAt = std::max(nextTickAt, (double)(now + offset));
        nextTickAt = lastTickAt + periodSamples;
    }
    now += numSamples;
    return n;
}

bool Sequencer::beatLight() const
{
    const int beat = stepCount() == 12 ? 3 : 4;
    if (isWriteMode) return step % beat == 0;
    return isRunning && lastFired >= 0 && lastFired % beat == 0;
}

void Sequencer::loadStarterPatterns()
{
    auto set = [this](int r, int v, std::initializer_list<int> steps, Track t) {
        for (int s : steps) mem[r << 5 | v << 4 | s] |= t;
    };
    set(0, 0, {0, 8}, BD);       set(0, 0, {4, 12}, SD);      set(0, 0, {0}, AC);
    set(0, 1, {0, 8, 10}, BD);   set(0, 1, {4, 12, 15}, SD);  set(0, 1, {0, 8}, AC);
    set(6, 0, {0, 6}, BD);       set(6, 0, {3, 9}, SD);       set(6, 0, {0}, AC);
}

std::string Sequencer::memToHex() const
{
    static const char* digits = "0123456789abcdef";
    std::string hex;
    hex.reserve(mem.size() * 2);
    for (uint8_t b : mem) { hex += digits[b >> 4]; hex += digits[b & 0x0F]; }
    return hex;
}

bool Sequencer::memFromHex(const std::string& hex)
{
    if (hex.size() != mem.size() * 2) return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::array<uint8_t, 256> parsed{};
    for (size_t i = 0; i < parsed.size(); ++i) {
        const int hi = nibble(hex[2 * i]), lo = nibble(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        parsed[i] = (uint8_t)((hi << 4 | lo) & 0x0F); // 4-bit RAM: only the low nibble exists
    }
    mem = parsed;
    return true;
}

} // namespace defbox
