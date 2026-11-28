#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace defbox {

double tempoToPeriodMs(float t) { return 900.0 * std::pow(45.0 / 900.0, (double)t); }

void Engine::prepare(double sr)
{
    sampleRate = sr;
    seq.setSampleRate(sr);
    kick.prepare(sr); snare.prepare(sr); rim.prepare(sr); hat.prepare(sr);
    mainStage.prepare(sr);
    for (auto& s : ownStage) s.prepare(sr);
    if (hasParams) setStageParams();
}

void Engine::setStageParams()
{
    mainStage.setParams(params.volume, params.tone, params.accent);
    for (auto& s : ownStage) s.setParams(params.volume, params.tone, params.accent);
}

void Engine::setParams(const EngineParams& p)
{
    const bool all = !hasParams;
    if (all || p.tempo != params.tempo) seq.setStepPeriodMs(tempoToPeriodMs(p.tempo));
    if (all || p.rhythm != params.rhythm) seq.setRhythm(p.rhythm);
    if (all || p.variation != params.variation) seq.setVariation(p.variation);
    if (all || p.writeMode != params.writeMode) seq.setWriteMode(p.writeMode);
    if (!all && p.seqMode != params.seqMode) seq.stop(); // no hand-over between clocks
    seq.setHatMode(p.hihat);
    params = p;
    hasParams = true;
    setStageParams();
}

bool Engine::keysRunSequencer() const { return params.seqMode != SeqMode::Off && !hostDriven(); }

void Engine::pressStart()
{
    if (!seq.writeMode()) {
        if (keysRunSequencer()) seq.start();
        return;
    }
    seq.writePress(true, params.sound);
    if (params.sound != AC) triggerTracks(params.sound, false);
}

void Engine::pressStop()
{
    if (seq.writeMode()) seq.writePress(false, params.sound);
    else if (keysRunSequencer()) seq.stop();
}

void Engine::clearPattern()
{
    if (params.variation != Variation::B) seq.clearSlot(params.rhythm, 0);
    if (params.variation != Variation::A) seq.clearSlot(params.rhythm, 1);
}

void Engine::resetPattern()
{
    if (params.variation != Variation::B) seq.resetSlot(params.rhythm, 0);
    if (params.variation != Variation::A) seq.resetSlot(params.rhythm, 1);
}

void Engine::accentHit()
{
    mainStage.accentHit();
    for (auto& s : ownStage) s.accentHit();
}

void Engine::triggerTracks(uint8_t tracks, bool hatOn)
{
    if (tracks & BD) kick.trigger();
    if (tracks & SD) snare.trigger();
    if (tracks & RS) rim.trigger();
    if (tracks & AC) accentHit();
    if (hatOn) hat.trigger();
}

int Engine::sequencerEvents(int n, const HostTime* host, StepEvent* events, int maxEvents)
{
    lastHostValid = host != nullptr && host->valid && host->bpm > 0.0;
    if (params.seqMode == SeqMode::Off) return 0;
    if (!hostDriven()) return seq.process(n, events, maxEvents);

    // HOST: the DAW's transport and song position drive the steps. Pre-roll (position < 0) and
    // WRITE mode count as stopped.
    const double pps = host->bpm / 60.0 / sampleRate;
    if (!seq.writeMode() && host->playing && host->ppq + n * pps > 0.0)
        return host->looping ? seq.processSynced(n, host->ppq, pps, events, maxEvents, host->loopStart, host->loopEnd)
                             : seq.processSynced(n, host->ppq, pps, events, maxEvents);
    if (seq.running()) seq.stop();
    return 0;
}

void Engine::process(float* out, int n, const MidiHit* hits, int nHits) { process(out, nullptr, n, hits, nHits, nullptr); }

void Engine::process(float* main, float* const* own, int n, const MidiHit* hits, int nHits, const HostTime* host)
{
    StepEvent events[64];
    const int nEvents = sequencerEvents(n, host, events, 64);
    bool toOwn[4];
    for (int v = 0; v < 4; ++v) toOwn[v] = params.own[v] && own != nullptr && own[v] != nullptr;

    int h = 0, e = 0;
    for (int i = 0; i < n; ++i) {
        for (; h < nHits && std::max(0, hits[h].offset) <= i; ++h) {
            switch (hits[h].note) {
                case 36: kick.trigger(); break;
                case 38: snare.trigger(); break;
                case 37: rim.trigger(); break;
                case 42: hat.trigger(); break;
                default: continue; // other notes do nothing, not even accent
            }
            if (hits[h].velocity >= 100) accentHit();
        }
        for (; e < nEvents && events[e].offset <= i; ++e) triggerTracks(events[e].tracks, events[e].hat);

        const float voice[4] = { kick.next(), snare.next(), rim.next(), hat.next() };
        float mainSum = 0.0f;
        for (int v = 0; v < 4; ++v) {
            // Every own stage runs every sample so its accent and filter state stay in time;
            // an enabled output carries silence while its voice is on main.
            const float y = ownStage[v].process(toOwn[v] ? voice[v] : 0.0f);
            if (own != nullptr && own[v] != nullptr) own[v][i] = toOwn[v] ? y : 0.0f;
            if (!toOwn[v]) mainSum += voice[v];
        }
        main[i] = mainStage.process(mainSum);
    }
}

} // namespace defbox
