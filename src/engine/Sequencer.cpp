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
    syncContinuous = false;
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

int Sequencer::processSynced(int numSamples, double ppqStart, double ppqPerSample, StepEvent* out, int maxOut,
                             double loopStart, double loopEnd)
{
    if (isWriteMode || ppqPerSample <= 0.0) return 0;
    isRunning = true;
    if (loopEnd > loopStart && ppqStart < loopEnd && ppqStart + numSamples * ppqPerSample > loopEnd) {
        // The loop wraps inside this block: play up to the wrap, then on from the loop start.
        const int wrapAt = std::clamp((int)std::ceil((loopEnd - ppqStart) / ppqPerSample - 1e-6), 0, numSamples);
        const int n = syncSegment(wrapAt, ppqStart, ppqPerSample, out, maxOut);
        syncContinuous = false; // the wrap is a jump
        const int m = syncSegment(numSamples - wrapAt, loopStart, ppqPerSample, out + n, maxOut - n);
        for (int i = n; i < n + m; ++i) out[i].offset += wrapAt;
        return n + m;
    }
    return syncSegment(numSamples, ppqStart, ppqPerSample, out, maxOut);
}

int Sequencer::syncSegment(int numSamples, double ppqStart, double ppqPerSample, StepEvent* out, int maxOut)
{
    const int spq = stepsPerQuarter(), len = stepCount();
    const bool continuing = syncContinuous && std::fabs(ppqStart - expectedPpq) < 0.5 / spq;
    long long k = continuing ? nextK : std::max(0LL, (long long)std::floor(ppqStart * spq));
    int n = 0;
    for (;; ++k) {
        // A step's sample is ceil(its fractional position - tolerance), so a step on a block edge
        // lands in exactly one block whatever the block size.
        int offset = (int)std::ceil(((double)k / spq - ppqStart) / ppqPerSample - 1e-6);
        if (offset < 0) {
            if (!continuing) continue; // started mid-step: that step is not played
            offset = 0;                // continuing: a step the host's position skipped plays now
        }
        if (offset >= numSamples) break;
        step = (int)(k % len);
        varB = variation == Variation::AB ? (k / len) % 2 == 1 : variation == Variation::B;
        if (n < maxOut) {
            const bool hat = hatMode == HatMode::Sixteenth || (hatMode == HatMode::Eighth && step % 2 == 0);
            out[n++] = {offset, (uint8_t)(mem[currentAddress()] & 0x0F), hat};
        }
        lastFired = step;
        step = (step + 1) % len;
    }
    nextK = k;
    expectedPpq = ppqStart + numSamples * ppqPerSample;
    syncContinuous = true;
    return n;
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

namespace {
// One style per rhythm; B is a busier take on A. Rhythms 7 and 8 are 12-step (triplet feel).
std::array<uint8_t, 256> starterPatterns()
{
    std::array<uint8_t, 256> m {};
    auto set = [&m](int r, int v, std::initializer_list<int> steps, Track t) {
        for (int s : steps) m[r << 5 | v << 4 | s] |= t;
    };
    // 1 Rock
    set(0, 0, {0, 8}, BD);                       set(0, 0, {4, 12}, SD);          set(0, 0, {0}, AC);
    set(0, 1, {0, 8, 10}, BD);                   set(0, 1, {4, 12, 15}, SD);      set(0, 1, {0, 8}, AC);
    // 2 Disco
    set(1, 0, {0, 4, 8, 12}, BD);                set(1, 0, {4, 12}, SD);          set(1, 0, {4, 12}, AC);
    set(1, 1, {0, 4, 8, 12}, BD);                set(1, 1, {4, 12, 14, 15}, SD);  set(1, 1, {10}, RS);
    set(1, 1, {4, 12}, AC);
    // 3 Funk
    set(2, 0, {0, 3, 10}, BD);                   set(2, 0, {4, 12}, SD);          set(2, 0, {7}, RS);
    set(2, 0, {4, 12}, AC);
    set(2, 1, {0, 3, 6, 10, 11}, BD);            set(2, 1, {4, 9, 12, 15}, SD);   set(2, 1, {4, 12}, AC);
    // 4 Ballad (half time, cross-stick)
    set(3, 0, {0, 10}, BD);                      set(3, 0, {8}, RS);              set(3, 0, {0}, AC);
    set(3, 1, {0, 6, 10}, BD);                   set(3, 1, {8}, SD);              set(3, 1, {14}, RS);
    set(3, 1, {8}, AC);
    // 5 Bossa nova (clave on the rim)
    set(4, 0, {0, 3, 4, 7, 8, 11, 12, 15}, BD);  set(4, 0, {0, 3, 6, 10, 13}, RS); set(4, 0, {0, 8}, AC);
    set(4, 1, {0, 3, 4, 7, 8, 11, 12, 15}, BD);  set(4, 1, {2, 5, 8, 12, 14}, RS); set(4, 1, {0, 8}, AC);
    // 6 Reggae (one drop)
    set(5, 0, {8}, BD);                          set(5, 0, {8}, RS);              set(5, 0, {8}, AC);
    set(5, 1, {8, 14}, BD);                      set(5, 1, {8}, SD);              set(5, 1, {4, 12}, RS);
    set(5, 1, {8}, AC);
    // 7 Shuffle (12 steps)
    set(6, 0, {0, 6}, BD);                       set(6, 0, {3, 9}, SD);           set(6, 0, {0}, AC);
    set(6, 1, {0, 5, 6}, BD);                    set(6, 1, {3, 9, 11}, SD);       set(6, 1, {0, 6}, AC);
    // 8 Slow blues (12 steps)
    set(7, 0, {0, 7}, BD);                       set(7, 0, {3, 9}, SD);           set(7, 0, {11}, RS);
    set(7, 0, {0}, AC);
    set(7, 1, {0, 2, 7}, BD);                    set(7, 1, {3, 9, 10, 11}, SD);   set(7, 1, {0, 9}, AC);
    return m;
}
}

void Sequencer::loadStarterPatterns() { mem = starterPatterns(); }

void Sequencer::fillEmptySlotsWithStarters()
{
    const auto starters = starterPatterns();
    for (int slot = 0; slot < 16; ++slot) {
        const int base = slot << 4;
        bool empty = true;
        for (int st = 0; st < 16; ++st) empty = empty && mem[base + st] == 0;
        if (empty)
            for (int st = 0; st < 16; ++st) mem[base + st] = starters[base + st];
    }
}

void Sequencer::clearSlot(int r, int v)
{
    const int base = std::clamp(r, 0, 7) << 5 | (v ? 1 << 4 : 0);
    for (int st = 0; st < 16; ++st) mem[base + st] = 0;
}

void Sequencer::resetSlot(int r, int v)
{
    const auto starters = starterPatterns();
    const int base = std::clamp(r, 0, 7) << 5 | (v ? 1 << 4 : 0);
    for (int st = 0; st < 16; ++st) mem[base + st] = starters[base + st];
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
