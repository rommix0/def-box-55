// Def Box 55 engine tests. Plain C++: prints ALL PASS and exits 0, or lists failures and exits 1.
// Usage: engine_tests [name-filter]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace {
struct TestCase { const char* name; void (*fn)(); };
std::vector<TestCase>& registry() { static std::vector<TestCase> r; return r; }
int g_failures = 0;
const char* g_current = "";
struct Registrar { Registrar(const char* n, void (*f)()) { registry().push_back({n, f}); } };
}

#define TEST(name) \
    static void name(); \
    static Registrar reg_##name(#name, name); \
    static void name()

#define CHECK(cond, msg) \
    do { if (!(cond)) { ++g_failures; std::printf("FAIL %s:%d [%s] %s: %s\n", __FILE__, __LINE__, g_current, #cond, std::string(msg).c_str()); } } while (0)

#define CHECK_NEAR(a, b, tol, msg) \
    do { double a_ = (a), b_ = (b); if (!(std::fabs(a_ - b_) <= (tol))) { ++g_failures; \
        std::printf("FAIL %s:%d [%s] %s=%g vs %s=%g (tol %g): %s\n", __FILE__, __LINE__, g_current, #a, a_, #b, b_, (double)(tol), std::string(msg).c_str()); } } while (0)

TEST(harness_runs) { CHECK(true, ""); }

// ---------------------------------------------------------------- Sequencer
#include "Sequencer.h"
using namespace defbox;

namespace {
struct AbsEvent { long long at; StepEvent ev; };

// Run the sequencer for n samples in blocks, returning events with absolute sample times.
std::vector<AbsEvent> runSeq(Sequencer& s, long long& clock, int n, int block = 512)
{
    std::vector<AbsEvent> out;
    StepEvent buf[64];
    for (int done = 0; done < n;) {
        int len = std::min(block, n - done);
        int k = s.process(len, buf, 64);
        for (int i = 0; i < k; ++i) out.push_back({clock + buf[i].offset, buf[i]});
        clock += len;
        done += len;
    }
    return out;
}

Sequencer makeSeq(double sr, double periodMs)
{
    Sequencer s;
    s.setSampleRate(sr);
    s.setStepPeriodMs(periodMs);
    return s;
}
}

TEST(test_play_fires_from_step0)
{
    auto s = makeSeq(44100, 100);
    s.setRhythm(0);
    s.start();
    long long clk = 0;
    auto ev = runSeq(s, clk, 44100);
    CHECK(ev.size() == 10, "10 steps in one second at 100 ms");
    for (size_t i = 0; i < ev.size(); ++i) CHECK(ev[i].at == (long long)i * 4410, "step " + std::to_string(i));
    if (ev.size() > 4) {
        CHECK(ev[0].ev.tracks == (BD | AC), "step 0 = BD + accent");
        CHECK(ev[4].ev.tracks == SD, "step 4 = SD");
    }
}

TEST(test_wrap_16_and_12)
{
    auto s = makeSeq(1000, 10);
    s.setRhythm(0);
    s.start();
    long long clk = 0;
    auto ev = runSeq(s, clk, 200);
    CHECK(ev.size() >= 17, "enough events");
    if (ev.size() >= 17) CHECK(ev[16].ev.tracks == ev[0].ev.tracks && ev[12].ev.tracks == SD, "16-step wrap");

    s.setRhythm(6);
    CHECK(s.stepCount() == 12, "rhythm 7 is 12-step");
    auto ev2 = runSeq(s, clk, 200);
    CHECK(ev2.size() >= 13, "enough events");
    if (ev2.size() >= 13) {
        CHECK(ev2[0].ev.tracks == (BD | AC), "12-step starts with BD+AC");
        CHECK(ev2[6].ev.tracks == BD, "12-step step 6 = BD");
        CHECK(ev2[12].ev.tracks == (BD | AC), "12-step wraps after 12");
    }
}

TEST(test_ab_alternates)
{
    auto s = makeSeq(1000, 10);
    s.setRhythm(0);
    s.setVariation(Variation::AB);
    s.start();
    long long clk = 0;
    auto ev = runSeq(s, clk, 400);
    CHECK(ev.size() >= 33, "enough events");
    if (ev.size() >= 33) {
        CHECK(ev[10].ev.tracks == 0, "A step 10 empty");
        CHECK(ev[26].ev.tracks == BD, "B step 10 = BD");
        CHECK(ev[31].ev.tracks == SD, "B step 15 = SD");
        CHECK(ev[32].ev.tracks == (BD | AC), "back to A");
    }
}

TEST(test_hat_modes)
{
    for (auto mode : {HatMode::Sixteenth, HatMode::Eighth, HatMode::Off}) {
        auto s = makeSeq(1000, 10);
        s.setHatMode(mode);
        s.start();
        long long clk = 0;
        auto ev = runSeq(s, clk, 160);
        CHECK(ev.size() == 16, "16 events");
        for (size_t i = 0; i < ev.size(); ++i) {
            bool want = mode == HatMode::Sixteenth || (mode == HatMode::Eighth && i % 2 == 0);
            CHECK(ev[i].ev.hat == want, "hat at step " + std::to_string(i));
        }
    }
}

TEST(test_stop_resets)
{
    auto s = makeSeq(1000, 10);
    s.start();
    long long clk = 0;
    runSeq(s, clk, 45);
    CHECK(s.currentStep() == 5, "5 steps played");
    s.stop();
    CHECK(!s.running(), "stopped");
    CHECK(runSeq(s, clk, 50).empty(), "silent while stopped");
    s.start();
    StepEvent buf[8];
    int k = s.process(5, buf, 8);
    CHECK(k == 1 && buf[0].offset == 0 && buf[0].tracks == (BD | AC), "restart at step 0, offset 0");
}

TEST(test_write_mode)
{
    Sequencer s;
    s.mem.fill(0);
    s.setWriteMode(true);
    s.setRhythm(2);
    CHECK(s.writePress(true, BD), "START returns hit");
    CHECK(!s.writePress(false, BD), "STOP returns no hit");
    s.writePress(true, BD);
    CHECK(s.mem[2 << 5 | 0] & BD, "step 0 BD");
    CHECK(!(s.mem[2 << 5 | 1] & BD), "step 1 rest");
    CHECK(s.mem[2 << 5 | 2] & BD, "step 2 BD");
    CHECK(s.currentStep() == 3, "advanced 3");
    s.setRhythm(2);
    s.writePress(true, SD);
    CHECK(s.mem[2 << 5 | 0] == (BD | SD), "writing SD keeps BD");
    StepEvent buf[8];
    CHECK(s.process(100000, buf, 8) == 0, "no clock in write mode");
}

TEST(test_write_ab_crosses_into_b)
{
    Sequencer s;
    s.mem.fill(0);
    s.setWriteMode(true);
    s.setRhythm(1);
    s.setVariation(Variation::AB);
    for (int i = 0; i < 16; ++i) s.writePress(false, BD);
    CHECK(s.variationB(), "crossed into B");
    s.writePress(true, BD);
    CHECK(s.mem[1 << 5 | 1 << 4 | 0] == BD, "17th press writes B step 0");
}

TEST(test_tempo_change_mid_step)
{
    auto s = makeSeq(1000, 1000);
    s.start();
    long long clk = 0;
    auto a = runSeq(s, clk, 300);
    CHECK(a.size() == 1 && a[0].at == 0, "one tick at 0");
    s.setStepPeriodMs(200);
    auto b = runSeq(s, clk, 1000);
    CHECK(b.size() >= 3, "ticks after change");
    if (b.size() >= 3) {
        CHECK(b[0].at == 300, "overdue tick fires now");
        CHECK(b[1].at == 500, "then new period");
        CHECK(b[2].at == 700, "then new period");
    }
    for (size_t i = 1; i < b.size(); ++i) CHECK(b[i].at - b[i - 1].at >= 200, "no burst");
}

TEST(test_rhythm_switch_resets)
{
    auto s = makeSeq(1000, 100);
    s.setRhythm(0);
    s.start();
    long long clk = 0;
    runSeq(s, clk, 1350);
    CHECK(s.currentStep() == 14, "at step 14");
    s.setRhythm(7);
    CHECK(s.currentStep() == 0, "reset to step 0");
    CHECK(s.running(), "still running");
    for (int i = 0; i < 30; ++i) {
        runSeq(s, clk, 100);
        CHECK(s.currentStep() < 12, "12-step rhythm stays in range");
    }
}

// ---------------------------------------------------------------- Song-position sync
namespace {
constexpr double kSyncSr = 48000.0;
double ppqPerSample(double bpm) { return bpm / 60.0 / kSyncSr; }

// Runs processSynced from ppq0 for n samples in blocks, the way a host reports position:
// each block's start = ppq0 + samplesSoFar * pps. Event times are samples from the start of the run.
std::vector<AbsEvent> runSynced(Sequencer& s, double ppq0, double bpm, int n, int block = 512)
{
    std::vector<AbsEvent> out;
    StepEvent buf[64];
    const double pps = ppqPerSample(bpm);
    for (int done = 0; done < n;) {
        const int len = std::min(block, n - done);
        const int k = s.processSynced(len, ppq0 + done * pps, pps, buf, 64);
        for (int i = 0; i < k; ++i) out.push_back({(long long)done + buf[i].offset, buf[i]});
        done += len;
    }
    return out;
}

Sequencer syncSeq(int rhythm, Variation v = Variation::A)
{
    Sequencer s;
    s.setSampleRate(kSyncSr);
    s.setRhythm(rhythm);
    s.setVariation(v);
    return s;
}
}

TEST(test_sync_16th_boundaries)
{
    auto s = syncSeq(0);
    auto ev = runSynced(s, 0.0, 120, 48000);
    CHECK(ev.size() == 8, "8 sixteenths in one second at 120 BPM, got " + std::to_string(ev.size()));
    for (size_t i = 0; i < ev.size(); ++i) CHECK(ev[i].at == (long long)i * 6000, "16th " + std::to_string(i));
    if (ev.size() > 4) {
        CHECK(ev[0].ev.tracks == (BD | AC), "step 1 = BD + accent");
        CHECK(ev[4].ev.tracks == SD, "step 5 = SD");
    }
    CHECK(s.running(), "running while synced");
}

TEST(test_sync_triplets_12step)
{
    auto s = syncSeq(6);
    CHECK(s.stepsPerQuarter() == 3, "12-step rhythms are triplets");
    auto ev = runSynced(s, 0.0, 120, 56000);
    CHECK(ev.size() == 7, "7 triplet steps in 56000 samples");
    for (size_t i = 0; i < ev.size(); ++i) CHECK(ev[i].at == (long long)i * 8000, "triplet " + std::to_string(i));
    if (ev.size() > 6) {
        CHECK(ev[0].ev.tracks == (BD | AC), "step 1 = BD + accent");
        CHECK(ev[6].ev.tracks == BD, "step 7 = BD");
    }
}

TEST(test_sync_mid_step_start)
{
    auto s = syncSeq(0);
    auto ev = runSynced(s, 1.1, 120, 12000);
    CHECK(ev.size() == 2, "two steps after a mid-step start");
    if (ev.size() == 2) {
        CHECK(ev[0].at == 3600, "first step waits for ppq 1.25, got " + std::to_string(ev[0].at));
        CHECK(ev[0].ev.tracks == 0, "that is step 6 of 1A (empty)");
        CHECK(ev[1].at == 9600, "next step one 16th later");
    }
}

TEST(test_sync_ab_by_pattern)
{
    auto s = syncSeq(0, Variation::AB);
    auto ev = runSynced(s, 0.0, 120, 6000 * 33);
    CHECK(ev.size() >= 33, "enough steps");
    if (ev.size() >= 33) {
        CHECK(ev[16].ev.tracks == (BD | AC), "k=16 plays 1B step 1");
        CHECK(ev[26].ev.tracks == BD, "k=26 plays 1B step 11");
        CHECK(ev[10].ev.tracks == 0, "k=10 plays 1A step 11 (empty)");
        CHECK(ev[32].ev.tracks == (BD | AC), "k=32 is back on A");
    }
}

TEST(test_sync_loop_jump_back)
{
    auto s = syncSeq(0);
    auto first = runSynced(s, 0.0, 120, 48000);        // ppq 0 .. 2
    auto second = runSynced(s, 1.0, 120, 24000);       // the DAW loops back to ppq 1
    CHECK(!second.empty() && second[0].at == 0, "step fires at the loop point");
    if (!second.empty()) CHECK(second[0].ev.tracks == SD, "loop point is step 5 (SD)");
    for (auto* run : { &first, &second })
        for (size_t i = 1; i < run->size(); ++i) CHECK((*run)[i].at - (*run)[i - 1].at >= 6000, "no burst");
}

TEST(test_sync_tempo_change)
{
    auto s = syncSeq(0);
    auto a = runSynced(s, 0.0, 120, 9000);
    CHECK(a.size() == 2 && a[1].at == 6000, "two steps at 120 BPM");
    const double ppqNow = 9000 * ppqPerSample(120); // 0.375
    auto b = runSynced(s, ppqNow, 240, 6000);
    CHECK(!b.empty() && b[0].at == 1500, "next step on ppq 0.5 at the new tempo, got " + std::to_string(b.empty() ? -1 : b[0].at));
    for (size_t i = 1; i < b.size(); ++i) CHECK(b[i].at - b[i - 1].at == 3000, "16ths at 240 BPM");
}

TEST(test_sync_write_mode_silent)
{
    auto s = syncSeq(0);
    s.setWriteMode(true);
    CHECK(runSynced(s, 0.0, 120, 48000).empty(), "write mode never plays");
}

TEST(test_sync_block_invariance)
{
    std::vector<std::vector<AbsEvent>> runs;
    for (int block : { 1, 64, 1023 }) {
        auto s = syncSeq(0, Variation::AB);
        runs.push_back(runSynced(s, 0.37, 133, 200000, block));
    }
    for (size_t r = 1; r < runs.size(); ++r) {
        CHECK(runs[r].size() == runs[0].size(), "same number of steps for every block size");
        for (size_t i = 0; i < std::min(runs[r].size(), runs[0].size()); ++i)
            CHECK(runs[r][i].at == runs[0][i].at && runs[r][i].ev.tracks == runs[0][i].ev.tracks, "same step times");
    }
}

// Hosts don't always report a position that advanced by exactly n x ppqPerSample. Each step must
// still fire exactly once: no doubles, no drops.
namespace {
// Count of step boundaries k / 4 in [0, ppqEnd).
long long boundariesBefore(double ppqEnd) { return (long long)std::ceil(ppqEnd * 4.0 - 1e-9); }
}

TEST(test_sync_jitter_no_double_or_drop)
{
    auto s = syncSeq(0);
    const double pps = ppqPerSample(120);
    StepEvent buf[64];
    long long fired = 0, lastAt = -100000, minGap = 1LL << 40, sample = 0;
    uint32_t r = 1;
    for (int b = 0; b < 2800; ++b) { // ~30 s in 512-sample blocks
        r = r * 1664525u + 1013904223u;
        const double jitter = ((double)(r >> 8) / 16777216.0 - 0.5) * 1.0 * pps; // +-0.5 sample
        const int k = s.processSynced(512, std::max(0.0, sample * pps + jitter), pps, buf, 64);
        for (int i = 0; i < k; ++i) {
            const long long at = sample + buf[i].offset;
            minGap = std::min(minGap, at - lastAt);
            lastAt = at;
        }
        fired += k;
        sample += 512;
    }
    CHECK(fired == boundariesBefore(sample * pps), "every step once: " + std::to_string(fired) + " vs " + std::to_string(boundariesBefore(sample * pps)));
    CHECK(minGap > 5000, "no double trigger, closest steps " + std::to_string(minGap) + " samples apart");
}

TEST(test_sync_tempo_jump_midblock)
{
    // The real tempo flips between 90 and 180 BPM halfway through every block; the host reports
    // the exact position at each block start but only the tempo it had there.
    auto s = syncSeq(0);
    StepEvent buf[64];
    double ppq = 0.0, toldEnd = 0.0; // toldEnd: where the plugin was told the last block ends
    long long fired = 0, lastAt = -100000, minGap = 1LL << 40, sample = 0;
    for (int b = 0; b < 2000; ++b) {
        const double bpmStart = (b % 2) ? 180.0 : 90.0, bpmMid = (b % 2) ? 90.0 : 180.0;
        const int k = s.processSynced(512, ppq, ppqPerSample(bpmStart), buf, 64);
        for (int i = 0; i < k; ++i) {
            const long long at = sample + buf[i].offset;
            minGap = std::min(minGap, at - lastAt);
            lastAt = at;
        }
        fired += k;
        toldEnd = ppq + 512 * ppqPerSample(bpmStart);
        ppq += 256 * ppqPerSample(bpmStart) + 256 * ppqPerSample(bpmMid);
        sample += 512;
    }
    // Every step up to the last position the plugin was told about, each exactly once.
    CHECK(fired == boundariesBefore(toldEnd), "every step once: " + std::to_string(fired) + " vs " + std::to_string(boundariesBefore(toldEnd)));
    CHECK(minGap > 1500, "no double trigger, closest steps " + std::to_string(minGap) + " samples apart");
}

TEST(test_sync_stuck_position)
{
    // Playing, but the host's position never moves off a step boundary.
    auto s = syncSeq(0);
    StepEvent buf[64];
    int fired = 0;
    for (int b = 0; b < 100; ++b) fired += s.processSynced(512, 0.25, ppqPerSample(120), buf, 64);
    CHECK(fired == 1, "the step fires once, not every block: " + std::to_string(fired));
}

TEST(test_sync_loop_wrap_inside_block)
{
    // A 2-beat loop [0, 2) at 120 BPM / 48 kHz is 48000 samples; 700-sample blocks put the wrap
    // inside a block. The host reports the wrapped position at each block start.
    auto s = syncSeq(0);
    const double pps = ppqPerSample(120);
    StepEvent buf[64];
    std::vector<AbsEvent> ev;
    for (long long sample = 0; sample < 48000 * 3; sample += 700) {
        const double ppq = std::fmod(sample * pps, 2.0);
        const int k = s.processSynced(700, ppq, pps, buf, 64, 0.0, 2.0);
        for (int i = 0; i < k; ++i)
            if (sample + buf[i].offset < 48000 * 3) ev.push_back({sample + buf[i].offset, buf[i]}); // the last block runs into pass 4
    }
    CHECK(ev.size() == 24, "8 steps per pass, 3 passes: " + std::to_string(ev.size()));
    for (size_t i = 0; i < ev.size(); ++i) {
        CHECK(std::llabs(ev[i].at - (long long)i * 6000) <= 1, "step " + std::to_string(i) + " on time");
        if (i % 8 == 0) CHECK(ev[i].ev.tracks == (BD | AC), "loop downbeat plays step 1, pass " + std::to_string(i / 8));
    }
}

// ---------------------------------------------------------------- Voices
#include "Voices.h"
#include <filesystem>
#include <fstream>

namespace {
std::filesystem::path g_buildDir = "build"; // set from argv[0] in main

template <class V>
std::vector<float> renderHit(V& v, double sr, int n)
{
    v.prepare(sr);
    v.trigger();
    std::vector<float> out(n);
    for (auto& x : out) x = v.next();
    return out;
}

float peakAbs(const std::vector<float>& x)
{
    float p = 0;
    for (float s : x) p = std::max(p, std::fabs(s));
    return p;
}

int onsetIndex(const std::vector<float>& x)
{
    const float thr = 0.05f * peakAbs(x);
    for (size_t i = 0; i < x.size(); ++i) if (std::fabs(x[i]) > thr) return (int)i;
    return 0;
}

// Onset (first sample above 5% of peak) to the last sample above 10% of peak (-20 dB).
double decayMs(const std::vector<float>& x, double sr)
{
    const float thr = 0.1f * peakAbs(x);
    int last = 0;
    for (size_t i = 0; i < x.size(); ++i) if (std::fabs(x[i]) > thr) last = (int)i;
    return (last - onsetIndex(x)) * 1000.0 / sr;
}

// Strongest frequency in [lo, hi]: naive Hann-windowed DFT from onset, 1 Hz steps (10 Hz above 2 kHz).
double peakHz(const std::vector<float>& x, double sr, double lo, double hi)
{
    const int start = onsetIndex(x);
    const float thr = 0.001f * peakAbs(x);
    int end = start;
    for (size_t i = start; i < x.size(); ++i) if (std::fabs(x[i]) > thr) end = (int)i + 1;
    const int n = std::max(1, end - start);
    std::vector<double> w(n);
    for (int i = 0; i < n; ++i) w[i] = x[start + i] * (0.5 - 0.5 * std::cos(2 * 3.141592653589793 * i / n));
    double best = lo, bestMag = -1;
    for (double f = lo; f <= hi; f += (f < 2000 ? 1.0 : 10.0)) {
        const double dw = 2 * 3.141592653589793 * f / sr;
        double re = 0, im = 0, c = 1, s = 0;
        const double cd = std::cos(dw), sd = std::sin(dw);
        for (int i = 0; i < n; ++i) {
            re += w[i] * c; im -= w[i] * s;
            const double c2 = c * cd - s * sd; s = s * cd + c * sd; c = c2;
        }
        const double mag = re * re + im * im;
        if (mag > bestMag) { bestMag = mag; best = f; }
    }
    return best;
}

void writeWav16(const std::filesystem::path& path, const std::vector<float>& x, int sr)
{
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t bytes = (uint32_t)x.size() * 2;
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8);
    u32(16); u16(1); u16(1); u32(sr); u32(sr * 2); u16(2); u16(16);
    f.write("data", 4); u32(bytes);
    for (float s : x) u16((uint16_t)(int16_t)std::lround(std::clamp(s, -1.0f, 1.0f) * 32767.0f));
}

template <class V>
void checkVoiceSpec(const char* name, double sr, double fLo, double fHi, double bandLo, double bandHi, double dLo, double dHi)
{
    V v;
    auto x = renderHit(v, sr, (int)(0.5 * sr));
    const double f = peakHz(x, sr, bandLo, bandHi), d = decayMs(x, sr);
    std::printf("     %s @%g: peak %.0f Hz, decay %.1f ms, level %.2f\n", name, sr, f, d, peakAbs(x));
    CHECK(f >= fLo && f <= fHi, std::string(name) + " pitch");
    CHECK(d >= dLo && d <= dHi, std::string(name) + " decay");
}

// Decay of the smoothed loudness: onset to the last point where a 5 ms RMS envelope is above
// -20 dB of its own maximum. Unlike decayMs it does not hinge on where single noise spikes land,
// so it can compare noisy voices across sample rates.
double envDecayMs(const std::vector<float>& x, double sr)
{
    const int n = std::max(1, (int)(0.005 * sr));
    std::vector<double> e(x.size());
    double acc = 0, peak = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        acc += (double)x[i] * x[i];
        if (i >= (size_t)n) acc -= (double)x[i - n] * x[i - n];
        e[i] = std::sqrt(std::max(0.0, acc) / n);
        peak = std::max(peak, e[i]);
    }
    int last = 0;
    for (size_t i = 0; i < e.size(); ++i) if (e[i] > 0.1 * peak) last = (int)i;
    return (last - onsetIndex(x)) * 1000.0 / sr;
}

// Noise voices: same pitch, and the same smoothed decay as at 44.1 kHz (within 10%).
template <class V>
void checkNoiseVoiceAtRate(const char* name, double sr, double fLo, double fHi, double bandLo, double bandHi)
{
    V ref, v;
    const double d0 = envDecayMs(renderHit(ref, 44100, 22050), 44100);
    auto x = renderHit(v, sr, (int)(0.5 * sr));
    const double f = peakHz(x, sr, bandLo, bandHi), d = envDecayMs(x, sr);
    std::printf("     %s @%g: peak %.0f Hz, smoothed decay %.1f ms (44.1 kHz: %.1f)\n", name, sr, f, d, d0);
    CHECK(f >= fLo && f <= fHi, std::string(name) + " pitch");
    CHECK(std::fabs(d - d0) <= 0.1 * d0, std::string(name) + " decay matches 44.1 kHz");
}

void checkAllSpecs(double sr)
{
    checkVoiceSpec<Kick>("kick", sr, 55, 71, 30, 120, 25, 55);
    checkNoiseVoiceAtRate<Snare>("snare", sr, 286, 370, 200, 500);
    checkVoiceSpec<Rim>("rim", sr, 1200, 1500, 800, 2500, 5, 10);
    checkNoiseVoiceAtRate<HiHat>("hat", sr, 7500, 9500, 5000, 12000);
}

template <class V>
void checkRetrigger(const char* name)
{
    V v;
    v.prepare(44100);
    bool ok = true;
    for (int i = 0; i < 44100; ++i) {
        if (i % 10 == 0) v.trigger();
        const float y = v.next();
        if (!std::isfinite(y) || std::fabs(y) >= 2.0f) { ok = false; break; }
    }
    CHECK(ok, std::string(name) + " stays finite and below 2.0 under retrigger");
}
}

TEST(test_kick_spec) { checkVoiceSpec<Kick>("kick", 44100, 55, 71, 30, 120, 25, 55); }
TEST(test_snare_spec) { checkVoiceSpec<Snare>("snare", 44100, 286, 370, 200, 500, 55, 100); }
TEST(test_rim_spec) { checkVoiceSpec<Rim>("rim", 44100, 1200, 1500, 800, 2500, 5, 10); }
TEST(test_hat_spec) { checkVoiceSpec<HiHat>("hat", 44100, 7500, 9500, 5000, 12000, 35, 70); }
TEST(test_voices_96k) { checkAllSpecs(96000); checkAllSpecs(48000); }

TEST(test_retrigger_bounded)
{
    checkRetrigger<Kick>("kick");
    checkRetrigger<Snare>("snare");
    checkRetrigger<Rim>("rim");
    checkRetrigger<HiHat>("hat");
}

// The recording's rim takes about 1 ms from onset to its peak; a much faster spike sounds
// harsh and louder than it should in a pattern. The old rim spiked in 0.27 ms. The darkened rim
// chosen by ear peaks at about 0.68 ms, so the floor is 0.6 ms.
TEST(test_rim_attack_not_too_sharp)
{
    Rim v;
    auto x = renderHit(v, 44100, 4410);
    int peakAt = 0;
    for (size_t i = 0; i < x.size(); ++i) if (std::fabs(x[i]) > std::fabs(x[peakAt])) peakAt = (int)i;
    const double ms = (peakAt - onsetIndex(x)) / 44.1;
    std::printf("     rim onset to peak: %.2f ms (recording 1.02)\n", ms);
    CHECK(ms >= 0.6 && ms <= 1.5, "rim reaches its peak in 0.6-1.5 ms");
}

// The recording's hat swells for about 4 ms and peaks near 8 ms: its VCA charges while the 10 ms
// trigger pulse is high and only decays after it. The old hat started at full level (peak 2 ms).
TEST(test_hat_attack_swells)
{
    for (double sr : { 44100.0, 96000.0 }) {
        HiHat v;
        auto x = renderHit(v, sr, (int)(0.05 * sr));
        const int on = onsetIndex(x), w = (int)(0.002 * sr);
        auto rms = [&](int k) { double s = 0; for (int i = 0; i < w; ++i) s += x[on + k * w + i] * x[on + k * w + i]; return std::sqrt(s / w); };
        double best = 0; for (int k = 0; k < 10; ++k) best = std::max(best, rms(k));
        int peakAt = on;
        for (int i = on; i < on + (int)(0.03 * sr); ++i) if (std::fabs(x[i]) > std::fabs(x[peakAt])) peakAt = i;
        const double ms = (peakAt - on) * 1000.0 / sr, firstDb = 20 * std::log10(rms(0) / best);
        std::printf("     hat @%.0f: onset to peak %.1f ms (recording 7.9), first 2 ms %.1f dB under the loudest\n", sr, ms, firstDb);
        CHECK(ms >= 4.0 && ms <= 12.0, "hat peaks 4-12 ms after onset");
        CHECK(firstDb <= -3.0, "hat's first 2 ms are at least 3 dB under its loudest 2 ms");
    }
}

template <class V> double peakToPeak()
{
    V v;
    auto x = renderHit(v, 44100, 22050);
    float lo = 0, hi = 0;
    for (float s : x) { lo = std::min(lo, s); hi = std::max(hi, s); }
    return hi - lo;
}

// Service manual levels (Vpp at the output, Volume and Tone max): BD 1.3, SD 1.2, RS 0.9, HH 1.2.
// The rim sits 3 dB under the manual's level, chosen by ear in pattern 3 (it read as too loud).
TEST(test_levels_match_spec)
{
    const double bd = peakToPeak<Kick>(), sd = peakToPeak<Snare>(), rs = peakToPeak<Rim>(), hh = peakToPeak<HiHat>();
    std::printf("     peak-to-peak vs kick: snare %.2f (spec %.2f)  rim %.2f (spec %.2f)  hat %.2f (spec %.2f)\n",
                sd / bd, 1.2 / 1.3, rs / bd, 0.9 / 1.3, hh / bd, 1.2 / 1.3);
    CHECK_NEAR(sd / bd, 1.2 / 1.3, 0.1 * 1.2 / 1.3, "snare level");
    const double rimTarget = 0.9 / 1.3 * std::pow(10.0, -3.0 / 20.0);
    CHECK_NEAR(rs / bd, rimTarget, 0.1 * rimTarget, "rim level (3 dB under the manual)");
    CHECK_NEAR(hh / bd, 1.2 / 1.3, 0.1 * 1.2 / 1.3, "hat level");
}

TEST(test_render_wavs)
{
    const auto dir = g_buildDir / "renders";
    std::filesystem::create_directories(dir);
    const int sr = 44100, n = sr / 2;
    // Saved at full scale like the reference recordings: at a voice's real level (0.35-0.5) the
    // 16-bit noise floor intrudes on the quietest bands and skews compare.py.
    auto full = [](std::vector<float> x) { const float k = 0.999f / peakAbs(x); for (auto& s : x) s *= k; return x; };
    { Kick v;  writeWav16(dir / "kick.wav", full(renderHit(v, sr, n)), sr); }
    { Snare v; writeWav16(dir / "snare.wav", full(renderHit(v, sr, n)), sr); }
    { Rim v;   writeWav16(dir / "rim.wav", full(renderHit(v, sr, n)), sr); }
    { HiHat v; writeWav16(dir / "hat.wav", full(renderHit(v, sr, n)), sr); }
    CHECK(std::filesystem::exists(dir / "hat.wav"), "renders written");
}

// ---------------------------------------------------------------- Engine
#include "Engine.h"

namespace {
std::vector<float> renderEngine(Engine& e, int n, std::vector<MidiHit> hits = {}, int block = 512)
{
    std::vector<float> out(n);
    std::vector<MidiHit> local;
    for (int pos = 0; pos < n;) {
        const int len = std::min(block, n - pos);
        local.clear();
        for (auto h : hits) if (h.offset >= pos && h.offset < pos + len) local.push_back({h.offset - pos, h.note, h.velocity});
        e.process(out.data() + pos, len, local.data(), (int)local.size());
        pos += len;
    }
    return out;
}

double rms(const std::vector<float>& x)
{
    double s = 0;
    for (float v : x) s += (double)v * v;
    return std::sqrt(s / std::max<size_t>(1, x.size()));
}

Engine makeEngine(EngineParams p = {})
{
    Engine e;
    e.prepare(44100);
    e.setParams(p);
    return e;
}
}

TEST(test_tempo_map)
{
    CHECK_NEAR(tempoToPeriodMs(0.0f), 900.0, 0.01, "slowest");
    CHECK_NEAR(tempoToPeriodMs(1.0f), 45.0, 0.01, "fastest");
}

TEST(test_accent_gain)
{
    EngineParams p; p.volume = 1; p.tone = 1;
    p.accent = 1;
    auto e1 = makeEngine(p);
    const float accented = peakAbs(renderEngine(e1, 4410, {{0, 36, 127}}));
    p.accent = 0;
    auto e0 = makeEngine(p);
    const float flat = peakAbs(renderEngine(e0, 4410, {{0, 36, 127}}));
    auto e2 = makeEngine(p);
    const float soft = peakAbs(renderEngine(e2, 4410, {{0, 36, 64}}));
    CHECK(accented / flat >= 1.8f && accented / flat <= 2.2f, "accent max is about +6 dB, got " + std::to_string(accented / flat));
    CHECK_NEAR(soft, flat, 0.01 * flat, "accent knob at min: velocity makes no difference");
}

TEST(test_midi_offset)
{
    auto e = makeEngine();
    auto x = renderEngine(e, 512, {{100, 36, 90}});
    float before = 0;
    for (int i = 0; i < 100; ++i) before = std::max(before, std::fabs(x[i]));
    float after = 0;
    for (int i = 100; i < 512; ++i) after = std::max(after, std::fabs(x[i]));
    CHECK(before < 1e-6f, "silent before the note");
    CHECK(after > 1e-3f, "sound after the note");
}

TEST(test_tone_cuts_hat)
{
    EngineParams p; p.tone = 1;
    auto bright = makeEngine(p);
    p.tone = 0;
    auto dull = makeEngine(p);
    const double rb = rms(renderEngine(bright, 4410, {{0, 42, 90}}));
    const double rd = rms(renderEngine(dull, 4410, {{0, 42, 90}}));
    CHECK(rd < 0.5 * rb, "tone at LOW cuts the hat");
}

TEST(test_write_then_play)
{
    EngineParams p; p.writeMode = true; p.sound = SD;
    auto e = makeEngine(p);
    e.seq.mem.fill(0);
    e.pressStart();
    auto audition = renderEngine(e, 4410);
    CHECK(peakAbs(audition) > 1e-3f, "START in write mode plays the sound");
    CHECK(e.seq.mem[0] & SD, "SD written at rhythm 1A step 1");
    p.writeMode = false;
    e.setParams(p);
    e.pressStart();
    auto played = renderEngine(e, (int)(tempoToPeriodMs(p.tempo) * 44.1));
    CHECK(peakAbs(played) > 1e-3f, "plays the written step");
}

TEST(test_block_size_invariance)
{
    EngineParams p; p.rhythm = 0; p.variation = Variation::AB; p.hihat = HatMode::Sixteenth; p.tempo = 0.8f; p.accent = 0.7f;
    const std::vector<MidiHit> hits = {{1000, 36, 127}, {30000, 42, 50}, {44100, 38, 110}, {70000, 37, 90}};
    std::vector<std::vector<float>> runs;
    for (int block : {1, 64, 1023}) {
        auto e = makeEngine(p);
        e.pressStart();
        runs.push_back(renderEngine(e, 88200, hits, block));
    }
    for (size_t r = 1; r < runs.size(); ++r) {
        float maxDiff = 0;
        for (size_t i = 0; i < runs[0].size(); ++i) maxDiff = std::max(maxDiff, std::fabs(runs[0][i] - runs[r][i]));
        CHECK(maxDiff < 1e-7f, "block size changes output by " + std::to_string(maxDiff));
    }
    CHECK(peakAbs(runs[0]) > 0.1f, "pattern actually played");
}

// ---------------------------------------------------------------- SEQUENCER modes and outputs
namespace {
struct Routed { std::vector<float> main; std::vector<float> own[4]; };

// Renders with per-voice output buffers (hasOwn[i] false = that output not enabled -> nullptr)
// and, when host is given, a host transport that advances with the audio.
struct HostRun { bool valid = true, playing = true; double ppq0 = 0.0, bpm = 120.0; };
Routed renderRouted(Engine& e, int n, std::vector<MidiHit> hits = {}, const HostRun* host = nullptr,
                    std::array<bool, 4> hasOwn = { true, true, true, true }, int block = 512, double sr = 48000.0)
{
    Routed r;
    r.main.assign(n, 0.0f);
    for (int i = 0; i < 4; ++i) r.own[i].assign(n, 0.0f);
    std::vector<MidiHit> local;
    for (int pos = 0; pos < n;) {
        const int len = std::min(block, n - pos);
        local.clear();
        for (auto h : hits) if (h.offset >= pos && h.offset < pos + len) local.push_back({h.offset - pos, h.note, h.velocity});
        float* own[4];
        for (int i = 0; i < 4; ++i) own[i] = hasOwn[i] ? r.own[i].data() + pos : nullptr;
        HostTime ht {};
        if (host) ht = { host->valid, host->playing, host->ppq0 + pos * host->bpm / 60.0 / sr, host->bpm };
        e.process(r.main.data() + pos, own, len, local.data(), (int)local.size(), host ? &ht : nullptr);
        pos += len;
    }
    return r;
}

Engine routedEngine(EngineParams p, double sr = 48000.0)
{
    Engine e;
    e.prepare(sr);
    e.setParams(p);
    return e;
}

float peakRange(const std::vector<float>& x, size_t a, size_t b)
{
    float pk = 0;
    for (size_t i = a; i < std::min(b, x.size()); ++i) pk = std::max(pk, std::fabs(x[i]));
    return pk;
}
}

TEST(test_routing_own_voice_leaves_main)
{
    EngineParams p; p.own[VSD] = true;
    auto e = routedEngine(p);
    auto r = renderRouted(e, 4800, {{0, 38, 90}});
    CHECK(peakAbs(r.main) < 1e-6f, "snare on its own output is not on main");
    CHECK(peakAbs(r.own[VSD]) > 0.05f, "snare plays on its own output");
    auto e2 = routedEngine(p);
    auto k = renderRouted(e2, 4800, {{0, 36, 90}});
    CHECK(peakAbs(k.main) > 0.05f && peakAbs(k.own[VBD]) < 1e-6f, "kick stays on main");
}

TEST(test_routing_falls_back_without_output)
{
    EngineParams p; p.own[VSD] = true;
    auto e = routedEngine(p);
    auto r = renderRouted(e, 4800, {{0, 38, 90}}, nullptr, { true, false, true, true });
    CHECK(peakAbs(r.main) > 0.05f, "snare falls back to main when its output isn't enabled");
}

TEST(test_routing_accent_on_own)
{
    EngineParams p; p.own[VSD] = true; p.accent = 1.0f; p.volume = 1.0f;
    auto hard = routedEngine(p);
    auto soft = routedEngine(p);
    const float a = peakAbs(renderRouted(hard, 4800, {{0, 38, 127}}).own[VSD]);
    const float b = peakAbs(renderRouted(soft, 4800, {{0, 38, 64}}).own[VSD]);
    CHECK(a / b >= 1.8f && a / b <= 2.2f, "accent boosts the snare on its own output, ratio " + std::to_string(a / b));
}

TEST(test_routing_switch_while_ringing)
{
    EngineParams p; p.own[VSD] = true;
    auto e = routedEngine(p);
    auto first = renderRouted(e, 100, {{0, 38, 127}}, nullptr, { true, true, true, true }, 100);
    p.own[VSD] = false;
    e.setParams(p);
    auto rest = renderRouted(e, 4800, {}, nullptr, { true, true, true, true }, 512);
    bool finite = true;
    for (float v : rest.main) finite = finite && std::isfinite(v);
    CHECK(finite && peakAbs(rest.main) <= 1.0f, "main stays finite and in range after the switch");
    CHECK(peakRange(rest.own[VSD], 512, rest.own[VSD].size()) < 1e-6f, "own output silent from the next block");
    CHECK(peakAbs(first.own[VSD]) > 0.05f, "snare was on its own output before the switch");
}

TEST(test_seqmode_off_ignores_start_midi_plays)
{
    EngineParams p; p.seqMode = SeqMode::Off; p.hihat = HatMode::Off;
    auto e = routedEngine(p);
    e.pressStart();
    CHECK(peakAbs(renderRouted(e, 48000).main) < 1e-6f, "OFF: START does not run the sequencer");
    CHECK(peakAbs(renderRouted(e, 4800, {{0, 36, 90}}).main) > 0.05f, "OFF: MIDI still plays");
}

TEST(test_host_follows_transport)
{
    EngineParams p; p.hihat = HatMode::Off; // seqMode defaults to HOST
    auto e = routedEngine(p);
    HostRun play;
    auto r = renderRouted(e, 4800, {}, &play);
    CHECK(peakRange(r.main, 0, 200) > 1e-3f, "kick on step 1 at song position 0");
    CHECK(e.seq.running() && e.hostDriven(), "running, driven by the host");
    HostRun stopped; stopped.playing = false; stopped.ppq0 = 0.2;
    auto s = renderRouted(e, 48000, {}, &stopped);
    CHECK(!e.seq.running(), "transport stop stops the sequencer");
    CHECK(peakRange(s.main, 40000, 48000) < 1e-6f, "silent after the tails");
}

TEST(test_host_ignores_start_in_play)
{
    EngineParams p; p.hihat = HatMode::Off;
    auto e = routedEngine(p);
    HostRun stopped; stopped.playing = false;
    renderRouted(e, 512, {}, &stopped);
    e.pressStart();
    CHECK(peakAbs(renderRouted(e, 48000, {}, &stopped).main) < 1e-6f, "START does nothing in HOST");
}

TEST(test_host_write_mode_still_writes)
{
    EngineParams p; p.writeMode = true; p.sound = SD;
    auto e = routedEngine(p);
    e.seq.mem.fill(0);
    HostRun play;
    renderRouted(e, 512, {}, &play);
    e.pressStart();
    CHECK(e.seq.mem[0] & SD, "START writes in WRITE mode under HOST");
    renderRouted(e, 48000, {}, &play);
    CHECK(!e.seq.running(), "a playing DAW does not start the sequencer in WRITE");
}

TEST(test_host_preroll)
{
    EngineParams p; p.hihat = HatMode::Off;
    auto e = routedEngine(p);
    HostRun pre; pre.ppq0 = -0.5;
    auto r = renderRouted(e, 24000, {}, &pre);
    CHECK(peakRange(r.main, 0, 12000) < 1e-6f, "silent during pre-roll");
    CHECK(peakRange(r.main, 12000, 12300) > 1e-3f, "kick exactly at song position 0");
}

TEST(test_host_without_bpm_falls_back_to_int)
{
    EngineParams p; p.hihat = HatMode::Off;
    auto e = routedEngine(p);
    HostRun none; none.valid = false;
    renderRouted(e, 512, {}, &none);
    e.pressStart();
    auto r = renderRouted(e, 4800, {}, &none);
    CHECK(e.seq.running() && !e.hostDriven(), "runs on its own clock");
    CHECK(peakAbs(r.main) > 0.05f, "and plays");
}

TEST(test_seqmode_change_stops)
{
    EngineParams p; p.seqMode = SeqMode::Int;
    auto e = routedEngine(p);
    e.pressStart();
    renderRouted(e, 30000);
    CHECK(e.seq.running(), "INT running");
    p.seqMode = SeqMode::Host;
    e.setParams(p);
    CHECK(!e.seq.running() && e.seq.currentStep() == 0, "switching SEQUENCER stops and rewinds");
}

TEST(test_block_size_invariance_sync_routing)
{
    EngineParams p; p.rhythm = 2; p.own[VRS] = true; p.accent = 0.6f;
    const std::vector<MidiHit> hits = {{700, 38, 120}, {33000, 42, 80}, {61000, 37, 110}};
    std::vector<Routed> runs;
    for (int block : { 1, 64, 1023 }) {
        auto e = routedEngine(p);
        HostRun play;
        runs.push_back(renderRouted(e, 96000, hits, &play, { true, true, true, true }, block));
    }
    for (size_t r = 1; r < runs.size(); ++r) {
        float dm = 0, dr = 0;
        for (size_t i = 0; i < runs[0].main.size(); ++i) {
            dm = std::max(dm, std::fabs(runs[0].main[i] - runs[r].main[i]));
            dr = std::max(dr, std::fabs(runs[0].own[VRS][i] - runs[r].own[VRS][i]));
        }
        CHECK(dm < 1e-7f && dr < 1e-7f, "block size changes output (main " + std::to_string(dm) + ", RS " + std::to_string(dr) + ")");
    }
    CHECK(peakAbs(runs[0].own[VRS]) > 0.05f && peakAbs(runs[0].main) > 0.05f, "both outputs played");
}

TEST(test_output_headroom)
{
    // Worst case: every track on every step, hat on every step, Volume and Accent at max.
    EngineParams p; p.volume = 1; p.accent = 1; p.tempo = 1; p.hihat = HatMode::Sixteenth;
    auto e = makeEngine(p);
    for (int s = 0; s < 16; ++s) e.seq.mem[s] = BD | SD | RS | AC;
    e.pressStart();
    CHECK(peakAbs(renderEngine(e, 88200)) <= 1.0f, "output never exceeds full scale");

    // A single unaccented kick keeps its spec level (below the limiter's knee).
    p.accent = 0;
    auto k = makeEngine(p);
    CHECK_NEAR(peakAbs(renderEngine(k, 4410, {{0, 36, 90}})), 0.50, 0.01, "single kick level unchanged");
}

TEST(test_beat_light)
{
    auto s = makeSeq(1000, 10);
    CHECK(!s.beatLight(), "dark when stopped");
    s.start();
    StepEvent buf[8];
    s.process(5, buf, 8); // step 0 fires at 0
    CHECK(s.beatLight(), "lit while the downbeat sounds");
    s.process(10, buf, 8); // step 1 fires at 10
    CHECK(!s.beatLight(), "dark on step 1");
    s.process(30, buf, 8); // steps 2, 3, 4 fire at 20, 30, 40
    CHECK(s.beatLight(), "lit on step 4");

    s.setRhythm(6); // 12-step: beats every 3 steps
    s.process(40, buf, 8); // steps 0..3
    CHECK(s.beatLight(), "12-step: lit on step 3");

    s.setWriteMode(true);
    CHECK(s.beatLight(), "write mode: lit when the step to write is on the beat");
    s.writePress(false, BD);
    CHECK(!s.beatLight(), "write mode: dark off the beat");
}

TEST(test_every_rhythm_has_a_pattern)
{
    Sequencer s;
    for (int r = 0; r < 8; ++r) {
        const int steps = r >= 6 ? 12 : 16;
        for (int v = 0; v < 2; ++v) {
            bool drums = false, outOfRange = false;
            for (int st = 0; st < 16; ++st) {
                const uint8_t cell = s.mem[r << 5 | v << 4 | st];
                if (st < steps && (cell & (BD | SD | RS))) drums = true;
                if (st >= steps && cell) outOfRange = true;
            }
            const std::string slot = std::to_string(r + 1) + (v ? "B" : "A");
            CHECK(drums, "rhythm " + slot + " plays drums, not just the hi-hat");
            CHECK(!outOfRange, "rhythm " + slot + " has nothing past its last step");
        }
    }
}

TEST(test_fill_empty_slots_keeps_user_patterns)
{
    Sequencer fresh;
    Sequencer s;
    s.mem.fill(0);
    s.mem[2 << 5 | 0 << 4 | 5] = RS; // the user's own rhythm 3A: one rim shot
    s.fillEmptySlotsWithStarters();
    CHECK(s.mem[2 << 5 | 5] == RS, "user's pattern kept");
    int userCells = 0;
    for (int st = 0; st < 16; ++st) userCells += s.mem[2 << 5 | st] != 0;
    CHECK(userCells == 1, "nothing added to the user's pattern");
    for (int st = 0; st < 16; ++st)
        CHECK(s.mem[3 << 5 | st] == fresh.mem[3 << 5 | st], "empty rhythm 4A gets its starter");
}

TEST(test_clear_and_reset_selected_pattern)
{
    Sequencer fresh;
    EngineParams p; p.rhythm = 2; p.variation = Variation::A;
    auto e = makeEngine(p);
    auto slotEmpty = [&](int r, int v) {
        for (int st = 0; st < 16; ++st) if (e.seq.mem[r << 5 | v << 4 | st]) return false;
        return true;
    };
    auto slotIsStarter = [&](int r, int v) {
        for (int st = 0; st < 16; ++st) if (e.seq.mem[r << 5 | v << 4 | st] != fresh.mem[r << 5 | v << 4 | st]) return false;
        return true;
    };

    e.clearPattern();
    CHECK(slotEmpty(2, 0), "CLEAR empties rhythm 3A");
    CHECK(slotIsStarter(2, 1), "rhythm 3B untouched");
    CHECK(slotIsStarter(3, 0), "other rhythms untouched");

    e.resetPattern();
    CHECK(slotIsStarter(2, 0), "RESET restores rhythm 3A's starter");

    p.variation = Variation::AB;
    e.setParams(p);
    e.clearPattern();
    CHECK(slotEmpty(2, 0) && slotEmpty(2, 1), "CLEAR with AB empties A and B");
    e.resetPattern();
    CHECK(slotIsStarter(2, 0) && slotIsStarter(2, 1), "RESET with AB restores A and B");

    p.variation = Variation::B;
    e.setParams(p);
    e.seq.mem[2 << 5 | 0] = 0;  // the user edits 3A...
    e.resetPattern();           // ...then resets 3B
    CHECK(e.seq.mem[2 << 5 | 0] == 0, "RESET on B leaves A as the user left it");
}

TEST(test_mem_hex_roundtrip)
{
    Sequencer a;
    uint32_t r = 12345;
    for (auto& m : a.mem) { r = r * 1664525u + 1013904223u; m = (uint8_t)((r >> 24) & 0x0F); }
    const std::string hex = a.memToHex();
    CHECK(hex.size() == 512, "512 hex characters");
    Sequencer b;
    CHECK(b.memFromHex(hex), "valid hex loads");
    CHECK(a.mem == b.mem, "memory round-trips");
    const auto before = b.mem;
    CHECK(!b.memFromHex("zz"), "bad hex rejected");
    CHECK(!b.memFromHex(std::string(512, 'g')), "bad digits rejected");
    CHECK(b.mem == before, "memory unchanged after bad input");
}

int main(int argc, char** argv)
{
    // engine_tests.exe lives in build/<Config>/; renders go to build/renders.
    g_buildDir = std::filesystem::absolute(argv[0]).parent_path().parent_path();
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int ran = 0;
    for (auto& t : registry()) {
        if (filter && !std::strstr(t.name, filter)) continue;
        g_current = t.name;
        int before = g_failures;
        t.fn();
        ++ran;
        std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", t.name);
    }
    if (g_failures) { std::printf("%d FAILURE(S) in %d test(s)\n", g_failures, ran); return 1; }
    std::printf("ALL PASS (%d tests)\n", ran);
    return 0;
}
