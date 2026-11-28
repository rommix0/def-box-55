#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace defbox {

double tempoToPeriodMs(float t) { return 900.0 * std::pow(45.0 / 900.0, (double)t); }

void Engine::prepare(double sr)
{
    seq.setSampleRate(sr);
    kick.prepare(sr); snare.prepare(sr); rim.prepare(sr); hat.prepare(sr);
    output.prepare(sr);
    if (hasParams) output.setParams(params.volume, params.tone, params.accent);
}

void Engine::setParams(const EngineParams& p)
{
    const bool all = !hasParams;
    if (all || p.tempo != params.tempo) seq.setStepPeriodMs(tempoToPeriodMs(p.tempo));
    if (all || p.rhythm != params.rhythm) seq.setRhythm(p.rhythm);
    if (all || p.variation != params.variation) seq.setVariation(p.variation);
    if (all || p.writeMode != params.writeMode) seq.setWriteMode(p.writeMode);
    seq.setHatMode(p.hihat);
    output.setParams(p.volume, p.tone, p.accent);
    params = p;
    hasParams = true;
}

void Engine::pressStart()
{
    if (!seq.writeMode()) { seq.start(); return; }
    seq.writePress(true, params.sound);
    if (params.sound != AC) triggerTracks(params.sound, false);
}

void Engine::pressStop()
{
    if (seq.writeMode()) seq.writePress(false, params.sound);
    else seq.stop();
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

void Engine::triggerTracks(uint8_t tracks, bool hatOn)
{
    if (tracks & BD) kick.trigger();
    if (tracks & SD) snare.trigger();
    if (tracks & RS) rim.trigger();
    if (tracks & AC) output.accentHit();
    if (hatOn) hat.trigger();
}

void Engine::process(float* out, int n, const MidiHit* hits, int nHits)
{
    StepEvent events[64];
    const int nEvents = seq.process(n, events, 64);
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
            if (hits[h].velocity >= 100) output.accentHit();
        }
        for (; e < nEvents && events[e].offset <= i; ++e) triggerTracks(events[e].tracks, events[e].hat);
        out[i] = output.process(kick.next() + snare.next() + rim.next() + hat.next());
    }
}

} // namespace defbox
