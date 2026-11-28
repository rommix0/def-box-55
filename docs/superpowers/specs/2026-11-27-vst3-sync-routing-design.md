# Def Box 55 as a VST3: host sync and multi-out routing (design)

Date: 2026-11-27. Status: draft for approval (builder check done). Builds on
`2026-11-27-dr55-emulation-design.md` (its Identity table and rules still apply).

## Intent

Make Def Box 55 usable inside a DAW, FL Studio 2024 first:
- as a drum machine locked to the song;
- as a free-running drum machine you can jam with;
- or as a plain sound module played by the DAW's own sequencer (FL's step sequencer or piano roll);
- with each drum sent to its own mixer channel when wanted.

The standalone app keeps working as it does today.

## Goals

- **Plugin format:** a VST3 build alongside the standalone app, from the same code.
- **SEQUENCER switch (INT / HOST / OFF)** on the panel:
  - **INT:** the built-in sequencer runs on its own Tempo knob and START/STOP, as now. The DAW's
    transport is ignored.
  - **HOST** (default): the DAW's play/stop and tempo drive the sequencer, locked to the song
    position. In PLAY mode, the panel's START/STOP (and Space/Enter) and the Tempo knob do nothing.
  - **OFF:** the built-in sequencer never runs, and in PLAY mode START/STOP do nothing. Def Box 55
    is a sound module played by MIDI notes (36 BD, 37 RS, 38 SD, 42 HH; velocity 100+ accents).
  - **WRITE mode works the same in all three positions:** START writes a hit and STOP a rest, as
    now. The sequencer never plays in WRITE, even when the DAW is playing in HOST.
  - MIDI notes play the voices in every position.
  - In the standalone app there is no host, so HOST behaves like INT.
- **Multi-out routing:**
  - Five stereo outputs: Main, BD, SD, RS, HH.
  - Each voice has a MAIN / OWN setting (default MAIN). OWN sends that voice only to its own
    output; MAIN keeps it in the main mix.
  - A voice on its own output keeps Accent, Tone and Volume, so moving it doesn't change its sound.

## Non-goals

- AU, CLAP or AAX formats; macOS builds.
- Time signatures other than "a pattern is four quarter notes" (see Sync rules).
- Per-voice level or pan controls (the DAW mixer does that).
- MIDI output, sending MIDI clock, or following MIDI clock in the standalone app.
- Changing any voice's sound.

## Anti-goals

- A voice silently disappearing: if its own output isn't connected, it must still be heard (see Routing rules).
- Breaking saved sessions: the plugin identity (`DefB` / `Db55` / `com.defbox.defbox55`) is fixed.
- The standalone app behaving differently from today when SEQUENCER is HOST or INT.

## Constraints

- JUCE 9.0.6 (already in use). VST3 copied after build to `C:\Program Files\Common Files\VST3`,
  which is writable on this machine without admin rights.
- The engine stays JUCE-free and real-time safe; host data reaches it as plain values.
- Output must stay identical for any block size, including with sync and routing.

## Approaches considered

- **Engine and sync: one sensible way, chosen.** Each block, the processor reads the host's
  position (tempo, playing, position in quarter notes) and passes it to the engine. The sequencer
  places steps where the position crosses a step boundary. Deriving the step from the song
  position, rather than counting ticks, survives loops and jumps in the timeline.
- **Routing in the engine, chosen.** Each OWN voice gets its own output stage (Accent, Tone,
  Volume, soft knee) writing to its own buffer; MAIN voices share the main stage.
- **Panel layout:**
  - **A (chosen by the user):** grow the window by about 50 px. SEQUENCER becomes a fifth switch
    row in the middle column, and a new OUTPUTS strip along the bottom holds the four MAIN/OWN switches.
  - **B (not chosen):** keep the size and put the routing in a pop-up behind an OUTPUTS button.

## Design

### Parameters (added to the processor's parameters)

| ID | Choices | Default |
|---|---|---|
| `seqmode` | INT, HOST, OFF | HOST |
| `out_bd`, `out_sd`, `out_rs`, `out_hh` | MAIN, OWN | MAIN |

Existing saved settings simply gain these at their defaults.

### Sync rules (SEQUENCER = HOST, inside a DAW)

- **Steps per quarter note:** 4 for 16-step rhythms (16th notes), 3 for 12-step rhythms
  (eighth-note triplets). Either way, one pattern spans four quarter notes, one bar of 4/4.
- **Step count from the song start:** `k = floor(ppq × stepsPerQuarter)`. The playing step is
  `k mod patternLength`. With Variation AB, the variation is `(k div patternLength) mod 2`
  (A then B, alternating every pattern). Song position 0 is step 1 of A.
- **When steps fire:** whenever a step boundary falls inside the audio block, the step fires at
  that sample. When playback starts or jumps mid-step, that step is not played; the next one is.
- **Transport stop:** the sequencer stops, as if STOP was pressed.
- **Changing the SEQUENCER position** (INT, HOST, OFF) stops the sequencer and returns it to step 1.
  In INT, START then runs it on the Tempo knob. In HOST it waits for the DAW to play. Nothing hands
  over mid-pattern between the host's clock and its own.
- **Pre-roll:** a song position below 0 counts as stopped.
- **Hi-hat, accent and the tempo LED** work as in INT.
- **No usable position:** if the host doesn't report a tempo, a play state or a position (and in
  the standalone app), HOST falls back to INT behaviour.

### Routing rules

- The plugin declares Main (stereo, or mono as now; always on) plus four stereo outputs, BD, SD, RS
  and HH. These start disabled, and the DAW can enable any of them, alone or together.
- A voice set to OWN plays only on its own output, **if the DAW has enabled that output**.
  Otherwise it falls back to Main. So in the standalone app, or in a DAW that hasn't enabled the
  output, nothing goes missing.
- **Known limit:** a plugin can see whether an output is *enabled*, not whether the DAW has routed
  it anywhere. If a DAW enables every output (FL Studio may), a voice set to OWN plays on an
  output that may not be routed to a mixer track yet. The OWN switch on the panel shows that choice.
  The manual check in FL Studio confirms which way FL behaves.
- Every output stage gets the same accent hits, Tone and Volume.

### Panel (layout A)

- **Window:** 760 × 450 (was 400).
- **Middle column:** five switch rows (HI-HAT, VARIATION, MODE, SOUND, SEQUENCER), evenly spaced
  in the same column.
- **Inactive controls:** in HOST, the Tempo knob is dimmed. In PLAY mode with HOST or OFF,
  START/STOP are dimmed; in WRITE they stay lit because they write. They are shown inactive, not
  hidden. In the standalone app, HOST acts like INT, so nothing is dimmed there.
- **OUTPUTS strip:** a new strip along the bottom: an "OUTPUTS" label, then BD, SD, RS and HH,
  each with a small [MAIN|OWN] switch.
- **Credits:** they stay in the bottom-left corner. Everything else keeps its look.

### Build

- `FORMATS Standalone VST3`, `COPY_PLUGIN_AFTER_BUILD TRUE`, VST3 category Instrument / Drum.
- The VST3 lands in `build/DefBox55_artefacts/Release/VST3/Def Box 55.vst3` and is copied to the
  system VST3 folder.

### Verification

- **Engine tests:**
  - Sync: steps fire exactly on 16th and triplet boundaries at a given tempo, including across
    blocks; jumping the position starts at the right step; AB alternates by pattern; transport
    stop stops; HOST with no position falls back to INT.
  - Block-size invariance with sync and routing.
  - Routing: an OWN voice is absent from Main and present on its own output; accent applies on
    own outputs; OWN with no output connected falls back to Main.
  - SEQUENCER OFF ignores START; MIDI still plays in every mode.
- **Processor smoke test:**
  - The supported bus layouts (Main only; Main + four outputs).
  - HOST driven by a fake play head, so the transport starts and stops the sequencer.
  - OFF ignores START.
  - The new parameters survive save/restore.
- **Manual check in FL Studio (by the user):** load the plugin; play/stop follows the transport
  in HOST; INT runs free; OFF plays only from FL's sequencer; each OWN voice can be routed to its
  own mixer track.

## Calls made by the designer (open to correction)

- SEQUENCER defaults to HOST.
- A pattern is always four quarter notes, whatever the DAW's time signature.
- A step that playback starts in the middle of isn't played.
- OWN falls back to Main when its output isn't enabled.
- In HOST and OFF, inactive controls are dimmed, not hidden.
- WRITE mode still works in every SEQUENCER position, and WRITE wins over a playing DAW.
- Changing SEQUENCER position stops the sequencer; there is no mid-pattern hand-over.
- The four extra outputs start disabled; OWN falls back to Main for any output the DAW hasn't
  enabled. Any combination of outputs is accepted, and a mono main output stays supported.

## Left to the builder

- Exact strip and row spacing within the 760 × 450 window.
- How the fake play head is built in the smoke test.
