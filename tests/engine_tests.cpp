// Def Box 55 engine tests. Plain C++: prints ALL PASS and exits 0, or lists failures and exits 1.
// Usage: engine_tests [name-filter]
#include <algorithm>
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

int main(int argc, char** argv)
{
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
