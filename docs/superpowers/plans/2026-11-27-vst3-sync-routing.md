# Def Box 55 VST3: Host Sync and Multi-Out Routing Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build Def Box 55 as a VST3 as well as a standalone app. It gets:
- a SEQUENCER switch (INT / HOST / OFF) that locks the built-in sequencer to the DAW's transport;
- per-voice MAIN/OWN routing to four extra stereo outputs;
- a taller panel holding the new controls.

**Architecture:**
- **Engine:** the JUCE-free engine gains a song-position-driven sequencer path (`Sequencer::processSynced`), a SEQUENCER mode, and one output stage per voice output.
- **Processor:** reads the host's play head and hands plain values (`HostTime`) to the engine. It also declares the extra output buses and passes the enabled ones to the engine.
- **Editor:** adds the SEQUENCER row and an OUTPUTS strip, and dims controls that do nothing in the current mode.

**Tech Stack:** C++20, JUCE 9.0.6 (Standalone + VST3), CMake with the VS 2022 generator. Tests: `engine_tests` and `processor_smoke`.

**Spec:** `docs/superpowers/specs/2026-11-27-vst3-sync-routing-design.md`. It builds on `docs/superpowers/specs/2026-11-27-dr55-emulation-design.md`.

## Global Constraints

- Plugin identity is fixed: company `Def`, `PLUGIN_MANUFACTURER_CODE DefB`, `PLUGIN_CODE Db55`, `BUNDLE_ID com.defbox.defbox55`, product "Def Box 55".
- No "Boss", "Roland", "Dr. Rhythm" or "DR-55" in anything user-visible.
- `src/engine/*` includes no JUCE header. No allocation, locks or I/O on the audio thread.
- Output is sample-identical for any block size, including with sync and routing.
- **Steps per quarter note:** 4 for 16-step rhythms, 3 for 12-step rhythms (rhythm index 6 and 7). A pattern is four quarter notes.
- **Step counting:** `k = floor(ppq × stepsPerQuarter)` counts steps from song position 0. The step is `k mod patternLength`. With Variation AB, the variation is `(k div patternLength) mod 2`.
- **Mid-step start:** a step that playback starts in the middle of is not played.
- **Transport:** stop, or a song position below 0, means stopped. Changing SEQUENCER stops the sequencer and returns it to step 1.
- **WRITE mode** works in every SEQUENCER position, and the sequencer never plays in WRITE.
- **Routing:** OWN falls back to Main when that voice's output isn't enabled. Every output stage gets the same accent hits, Tone and Volume.
- **New parameters:** `seqmode` (INT, HOST, OFF; default HOST) and `out_bd`, `out_sd`, `out_rs`, `out_hh` (MAIN, OWN; default MAIN).
- **Build/test commands** (from `defbox55/`):
  - `cmake --build build --config Release --target engine_tests DefBox55_Standalone DefBox55_VST3 processor_smoke -- -m`
  - `build/Release/engine_tests.exe`
  - `build/processor_smoke_artefacts/Release/processor_smoke.exe`
  - Delete both test .exe files before every claimed pass.

## Review Focus

1. **The DAW loops a section**, so the song position jumps backwards every loop. Steps continue from the new position, with no burst or stall. Pinned in Task 1 (`test_sync_loop_jump_back`).
2. **The DAW changes tempo between blocks.** Steps still land exactly on step boundaries at the new tempo. Pinned in Task 1 (`test_sync_tempo_change`).
3. **Pre-roll: the DAW plays from a negative song position.** Silence until 0, then step 1 at exactly position 0. Pinned in Task 2 (`test_host_preroll`).
4. **The DAW enables only some extra outputs** (e.g. Main + SD). SD goes to its own output; other OWN voices fall back to Main. Pinned in Task 3 (`smoke: partial bus layout`).
5. **A voice is switched from OWN to MAIN while ringing.** Its tail is not doubled or lost for longer than one block, and output stays finite. Pinned in Task 2 (`test_routing_switch_while_ringing`).

---

### Task 1: Sequencer driven by song position

**Files:** Modify `src/engine/Sequencer.h/.cpp`. Test: `tests/engine_tests.cpp`.

**Interfaces:**
- Produces:
  ```cpp
  // Song-position mode: steps fire where ppq crosses k / stepsPerQuarter, k = 0, 1, 2...
  // Sets running; returns 0 in write mode. ppqPerSample = bpm / 60 / sampleRate.
  int processSynced(int numSamples, double ppqStart, double ppqPerSample, StepEvent* out, int maxOut);
  int stepsPerQuarter() const; // 4, or 3 for 12-step rhythms
  ```
- `currentStep()`, `variationB()`, `beatLight()` and `running()` reflect the last fired step, as in play mode.

**Algorithm.** For each integer `k` with `k / spq` in `[ppqStart, ppqStart + numSamples*pps)`:
- The offset is `ceil((k/spq - ppqStart)/pps - 1e-9)`, clamped to `[0, n)`.
- The step is `k mod L`, and `varB = (variation == AB) ? (k / L) % 2 : (variation == B)`.
- Fire `{offset, mem[address] & 0x0F, hat}`, with the hat rule as now.
- Afterwards, `step = (k+1) mod L` and `lastFired = k mod L`.

- [ ] **Step 1: Write failing tests.** All use sr 48000 and 120 BPM, so `pps = 2/48000`; a 16th is 6000 samples and a triplet 8000.
  - `test_sync_16th_boundaries`: rhythm 0A from ppq 0, 48000 samples in 512-sample blocks. Events at 0, 6000, …, 42000 (8 events, exact). Event 0 tracks `BD|AC`; event 4 `SD`.
  - `test_sync_triplets_12step`: rhythm 6. Events every 8000 samples; event 0 `BD|AC`, event 6 `BD`.
  - `test_sync_mid_step_start`: start at ppq 1.1. The first event is at the sample where ppq = 1.25 (`round(0.15/pps)` = 3600), with tracks of step 5 of 0A (none), then step 6.
  - `test_sync_ab_by_pattern`: Variation AB. k = 16 plays 0B step 0 (`BD|AC`); k = 26 plays 0B step 10 (`BD`); k = 32 is back to A.
  - `test_sync_loop_jump_back`: run ppq 0 to 2, then restart at ppq 1.0. The next event is at offset 0 with step 4 (`SD`). No two events closer than 6000 samples within either run.
  - `test_sync_tempo_change`: 120 BPM for 9000 samples (events at 0 and 6000), then 240 BPM (pps doubled) from the reported ppq. The next event falls on ppq 0.5, at 1500 samples into the second run.
  - `test_sync_write_mode_silent`: in write mode, `processSynced` returns 0 for any input.
  - `test_sync_block_invariance`: the same run with block sizes 1, 64 and 1023, each block's `ppqStart = sampleIndex * pps`, gives identical absolute event times and tracks.
- [ ] **Step 2:** Delete the test exe, build, run `engine_tests.exe test_sync`. Expected: compile error or FAIL.
- [ ] **Step 3:** Implement `processSynced` and `stepsPerQuarter`.
- [ ] **Step 4:** Run `engine_tests.exe`. Expected: `ALL PASS` (all earlier tests included).
- [ ] **Step 5:** Commit `feat(engine): sequencer driven by song position`.

---

### Task 2: Engine modes and per-voice outputs

**Files:** Modify `src/engine/Engine.h/.cpp`. Test: `tests/engine_tests.cpp`.

**Interfaces:**
- Consumes: `Sequencer::processSynced`, `stepsPerQuarter` (Task 1); `OutputStage` (unchanged).
- Produces:
  ```cpp
  enum class SeqMode { Int, Host, Off };
  enum Voice { VBD, VSD, VRS, VHH };           // order of own outputs
  struct HostTime { bool valid; bool playing; double ppq; double bpm; };
  // EngineParams gains: SeqMode seqMode = SeqMode::Host; bool own[4] = {false, false, false, false};
  // own[i] may be nullptr (output not enabled) -> that voice falls back to main.
  void process(float* main, float* const* own, int n, const MidiHit* hits, int nHits, const HostTime* host);
  void process(float* out, int n, const MidiHit* hits, int nHits); // unchanged: own = nullptr, host = nullptr
  bool hostDriven() const;  // seqMode == Host and the last host was valid
  ```

**Behaviour:**
- **Off:** no sequencer events. In PLAY mode, `pressStart`/`pressStop` are ignored; WRITE works.
- **Host:** host valid means `bpm > 0`. If valid and not in WRITE:
  - playing with `ppq >= 0`: use `processSynced(n, ppq, bpm/60/sr, …)`;
  - otherwise, if the sequencer is running: `seq.stop()`.
  - In PLAY mode, `pressStart`/`pressStop` are ignored.
- **Host with `host == nullptr` or invalid, and Int:** today's `seq.process` path. START/STOP work.
- **Changing `seqMode`** in `setParams` calls `seq.stop()`.
- **Output stages:** `OutputStage mainStage, ownStage[4]`. All get `setParams` and `accentHit`. Each sample:
  - Voice `i` goes to `ownStage[i]` when `params.own[i] && own && own[i]`, otherwise into the main sum.
  - Own buffers are written every sample, with 0 when nothing is routed, so a disabled-then-enabled output starts clean.

- [ ] **Step 1: Write failing tests:**
  - `test_routing_own_voice_leaves_main`: `own[VSD] = true` with a buffer for SD. A MIDI 38 hit gives main peak < 1e-6 and SD buffer peak > 0.05. A MIDI 36 hit goes to main only.
  - `test_routing_falls_back_without_output`: `own[VSD] = true` but `own[VSD]` buffer pointer nullptr. The SD hit is on main.
  - `test_routing_accent_on_own`: accent = 1. The SD peak on its own output with velocity 127 is 1.8–2.2× its peak with velocity 64.
  - `test_routing_switch_while_ringing`: hit SD on its own output, then 100 samples later set `own[VSD] = false`. Output stays finite, the main peak after the switch ≤ 1, and the SD buffer is silent (< 1e-6) from the next block on.
  - `test_seqmode_off_ignores_start_midi_plays`: Off, `pressStart`, render 1 s: no sequencer sound with hat OFF (`< 1e-6`). A MIDI 36 hit in Off plays.
  - `test_host_follows_transport`: Host, `HostTime{true, true, 0, 120}` per block (ppq advanced by `n*pps`). The kick sounds at sample 0. Then `playing = false`: `seq.running() == false`, and silence after the tails.
  - `test_host_ignores_start_in_play`: Host with a valid stopped host. `pressStart` gives no sequencer sound.
  - `test_host_write_mode_still_writes`: Host, writeMode, sound SD. `pressStart` writes `mem[0] & SD`, and a playing host produces no sequencer events.
  - `test_host_preroll`: Host playing from ppq −0.5 at 120 BPM. Silence (hat OFF, rhythm 0A) until the sample where ppq = 0 (12000 at 48 kHz), and the kick starts there.
  - `test_host_without_bpm_falls_back_to_int`: Host with `HostTime{false, …}`. `pressStart` runs the sequencer on the Tempo knob, as in Int.
  - `test_seqmode_change_stops`: Int running, set Host. `seq.running() == false` and `currentStep() == 0`.
  - `test_block_size_invariance_sync_routing`: Host playing from ppq 0, `own[VRS] = true` with a buffer, MIDI hits at fixed samples. Block sizes 1, 64 and 1023 give identical main and RS buffers (max diff < 1e-7).
- [ ] **Step 2:** Delete the test exe, build, run `engine_tests.exe test_`. Expected: compile error or FAIL.
- [ ] **Step 3:** Implement as above.
- [ ] **Step 4:** Run `engine_tests.exe`. Expected: `ALL PASS`.
- [ ] **Step 5:** Commit `feat(engine): SEQUENCER modes, host time and per-voice outputs`.

---

### Task 3: Processor, buses, parameters and the VST3 target

**Files:** Modify `CMakeLists.txt`, `src/PluginProcessor.h/.cpp`. Test: `tests/processor_smoke.cpp`.

**Interfaces:**
- Consumes: `Engine::process(main, own, n, hits, nHits, host)`, `HostTime`, `SeqMode`, `EngineParams::own`, `Engine::hostDriven()` (Task 2).
- Produces for the editor:
  - parameter IDs `seqmode`, `out_bd`, `out_sd`, `out_rs`, `out_hh`;
  - `std::atomic<bool> uiHostDriven` and `std::atomic<bool> uiKeysActive`. `uiKeysActive` is false in PLAY mode when seqmode is Off or the engine is host-driven.

**Steps:**
- [ ] **Step 1: Write failing smoke checks** in `processor_smoke.cpp`:
  - **Bus layouts:** `checkBusesLayoutSupported` accepts Main stereo alone, Main mono alone, Main + all four stereo outputs, and Main + SD only. It rejects any extra output that is mono.
  - **Routing through the processor:** enable all buses, set `out_sd` OWN, send MIDI 38 in a 10-channel buffer. Main channels are silent; SD's two channels sound.
  - **Partial bus layout:** with only Main + SD enabled, `out_bd` and `out_sd` both OWN. Kick on Main, snare on SD.
  - **HOST with a fake play head:** a small `AudioPlayHead` subclass returns bpm 120, `isPlaying`, and ppq advanced per block. Rhythm 0A with hat OFF sounds; set playing false and it goes silent.
  - **OFF:** `requestStart()` gives no sequencer sound.
  - **Save/restore:** the new parameters survive it.
- [ ] **Step 2:** Run. Expected: FAIL (unknown parameters or layout rejected).
- [ ] **Step 3: Implement.**
  - CMake: `FORMATS Standalone VST3`, `COPY_PLUGIN_AFTER_BUILD TRUE`, `VST3_CATEGORIES Instrument Drum`.
  - Buses: `.withOutput("Main", stereo, true)` then `"BD"`, `"SD"`, `"RS"`, `"HH"` as `withOutput(name, stereo, false)`.
  - `isBusesLayoutSupported`: main mono or stereo; each other bus disabled or stereo.
  - `processBlock`:
    - Build `HostTime` from `getPlayHead()->getPosition()`. Valid needs bpm, ppq and the play state all present.
    - Get `getBusBuffer(buffer, false, i)` for buses 1–4. Pass channel 0 when enabled with 2 channels, else nullptr; copy channel 0 to channel 1 for each.
    - Clear the buffer first.
- [ ] **Step 4:** Delete the test exes, build all targets, run both tests. Expected: `ALL PASS` both, and `build/DefBox55_artefacts/Release/VST3/Def Box 55.vst3` exists and was copied to `C:\Program Files\Common Files\VST3`.
- [ ] **Step 5:** Commit `feat: VST3 target, host play head, extra outputs and new parameters`.

---

### Task 4: Panel: SEQUENCER row, OUTPUTS strip and dimming

**Files:** Modify `src/PluginEditor.h/.cpp`.

**Interfaces:**
- Consumes: parameter IDs and `uiHostDriven` / `uiKeysActive` (Task 3).

**Layout (760 × 450):**
- **Middle column (x 300, width 220):** rows HI-HAT, VARIATION, MODE, SOUND, SEQUENCER at y 76, 136, 196, 256, 316 (labels 20 px above). SEQUENCER is `[INT|HOST|OFF]` with neutral selection.
- **Credits:** move down 50 px, so the decal is at y 392 and the text lines at 396, 410 and 424.
- **OUTPUTS strip:** x 300–740, y 392–436. An "OUTPUTS" label, then four groups, "BD [MAIN|OWN]" … "HH [MAIN|OWN]", each switch 76 × 22, using `SwitchRow` with neutral selection.
- **Right column:** keys and CLEAR/RESET shift down 40 px.
- **Dimming:**
  - The timer sets `tempo.setEnabled(!uiHostDriven)` and `startButton/stopButton.setEnabled(uiKeysActive)`.
  - Space/Enter go through the same requests (the engine ignores them when inactive).
  - Disabled controls draw at 40% alpha: JUCE does this for sliders via `setAlpha`, so set the alpha alongside enabled.

- [ ] **Step 1:** Build `DefBox55_Standalone`. Expected: builds without warnings.
- [ ] **Step 2:** Take a screenshot (PrintWindow after `SetProcessDPIAware`). Expected:
  - no overlaps;
  - SEQUENCER row and OUTPUTS strip visible;
  - in the standalone app (no host), nothing dimmed with SEQUENCER on HOST.
- [ ] **Step 3:** Run both test exes after deleting them. Expected: `ALL PASS`.
- [ ] **Step 4:** Commit `feat: SEQUENCER switch and OUTPUTS strip on the panel`.

---

### Task 5: Docs and hand-off for the FL Studio check

**Files:** Modify `docs/superpowers/specs/2026-11-27-dr55-emulation-design.md` (its "Next: the VST3 build" section) and `../CLAUDE.md` ("Open items" and "Build and test").

- [ ] **Step 1:**
  - Mark the VST3 build done in both files, and point to the VST3 spec.
  - Add the VST3 target and copy location to the build section.
  - Record any FL Studio findings (whether FL enables all outputs) once the user reports them.
- [ ] **Step 2:** Commit `docs: VST3 build notes`.
- [ ] **Step 3:** Hand the user the manual check from the spec's Verification section:
  - load the plugin in FL Studio;
  - HOST follows play/stop;
  - INT runs free;
  - OFF plays only from FL's sequencer;
  - each OWN voice reaches its own mixer track.
