# DR-55 emulation: standalone app, VST3-ready (design)

Date: 2026-11-27. Status: approved 2026-11-27.

## Identity (fixed; never change after first release)

| Field | Value |
|-------|-------|
| Product name | Def Box 55 |
| Company (vendor shown in DAWs) | rommix0 (was "Def"; safe to change, the plugin ID comes from the codes below) |
| JUCE `PLUGIN_MANUFACTURER_CODE` | `DefB` |
| JUCE `PLUGIN_CODE` | `Db55` |
| Bundle ID | `com.defbox.defbox55` |
| CMake target | `DefBox55` |

The DR-110 will follow as **Def Box 110**, with the same company and manufacturer code
and its own plugin code.

## Intent

Recreate the Boss DR-55 (1980) analog drum machine in software: a standalone Windows
app that behaves like the original unit (its four voices, its pattern memory, its
write/play workflow, its knobs and switches) and can also be triggered from MIDI.
The same code base must later build as a VST3 without a rewrite. This is the first of
two machines; the DR-110 follows and will reuse the voice-modelling approach.

## Goals

- Four voices (BD, SD, RS, HH) plus Accent, matched to the reference recordings in
  `DR-55/samples_ref/` and to the service manual's specification table.
- The original sequencer behaviour: 8 rhythms x variation A/B, 16-step (or 12-step)
  patterns, tracks BD / SD / RS / AC, hi-hat generated from the step clock, step
  writing with START/STOP, chaining A then B (variation AB).
- Original controls: Volume, Tempo, Tone, Accent, Hi-Hat switch, Variation switch,
  Mode switch, Sound switch, Rhythm Select, START, STOP, tempo LED.
- MIDI note input triggers the voices directly, in parallel with the sequencer.
- Patterns persist between sessions, like the battery-backed RAM.
- One JUCE CMake project. Standalone now; adding `VST3` to the formats list later
  is the only change needed for the plugin.
- AGPLv3 licence for the project (JUCE used under its AGPL option).

## Non-goals (for this phase)

- VST3 build, host tempo sync, MIDI clock in/out, MIDI start/stop.
- The DBS / CSQ trigger outputs and the footswitch jack.
- Circuit-level (SPICE / wave-digital-filter) voice models. Each voice is isolated so
  one can be upgraded later without touching the rest.
- Pattern export/import, multiple banks, or anything the original couldn't do.
- macOS / Linux builds (nothing should prevent them, but they are not tested).

## Anti-goals

- Using the names "Boss", "Roland", "Dr. Rhythm" or "DR-55" in the product, or
  copying the original panel artwork. Internal folder names may say DR-55; the
  product name, window title and panel may not. The panel follows the original's
  layout and control set, with original artwork.
- Turning it into a modern grid sequencer. Programming works the way the original's
  does.
- Using the reference recordings as playback samples. They are tuning targets only.

## Constraints

- Windows 10; Visual Studio 2022 Build Tools, CMake and Ninja are installed. JUCE is
  fetched by CMake (FetchContent, pinned tag) and not committed.
- Reference audio: one hit per voice (`DR55KICK`, `DR55SNAR`, `DR55RIM`, `DR55HAT`),
  44.1 kHz mono 16-bit, normalised to full scale and recorded at unknown knob settings.
  Level relationships between voices therefore come from the service manual, not the
  recordings. Accent and Tone behaviour comes from the schematic only.
- Real-time safe audio thread: no allocation, locks or file I/O in `processBlock`.

## Source material (what the original does)

From the DR-55 service manual (schematic dated 1980-02-21) in `DR-55/`:

**Sequencer**
- Pattern memory: a 256 x 4-bit RAM. Address = rhythm (3 bits, 1-8) + variation
  (1 bit, A/B) + step (4 bits). The 4 data bits are the tracks: DI/DO1 = AC (accent),
  2 = RS, 3 = SD, 4 = BD.
- Step clock: a 4011 oscillator, step period 45 ms (fast) to 900 ms (slow) set by
  Tempo, with a ~10 ms high pulse. Memory is read while the clock is high; a set bit
  fires that voice with a ~10 ms trigger pulse.
- Counter: a dual binary counter (MC14520). Q1-Q4 = step. Q5 drives the variation
  bit only when Variation = AB, so AB plays A then B alternately. Variation = A or B
  holds that bit fixed.
- 12-step rhythms: a diode gate resets the counter at count 12 for some
  Rhythm Select positions. The panel marks a "12 STEP" group and a "16 STEP" group.
  Positions 7 and 8 are 12-step and 1-6 are 16-step: read from the schematic, and
  **confirmed** by a photo of the unit's panel (2026-11-27), whose dial brackets them that way.
- START sets the run flip-flop; STOP clears it and resets the counter to step 1.
- Hi-hat is not stored: the Hi-Hat switch picks OFF, "8" (every other step, from
  counter Q1) or "16" (every step, from the clock). It plays only while running.
- Write mode (Mode = WRITE): the clock is off. Each press of START writes a hit
  for the track chosen by the Sound switch (BD / SD / RS / AC) at the current step
  and advances one step. Each press of STOP writes a rest and advances. The other
  three tracks at that step are rewritten unchanged.
- Tempo LED: driven from the counter, flashes on the beat.

**Voices** (spec table measured at Volume and Tone max, Accent min):

| Voice | Level (Vpp, avg) | Pitch | Decay (min / avg / max) |
|-------|------------------|-------|-------------------------|
| BD | 1.3 | period 14-18 ms (avg 16 ms), about 55-71 Hz | n/a |
| RS | 0.9 | period 0.65-0.85 ms, about 1.2-1.5 kHz (avg 1330 Hz) | 5 / 7 / 10 ms |
| SD | 0.4 tone, 1.2 noise | period 2.7-3.5 ms, about 286-370 Hz (avg 320 Hz) | 55 / 75 / 100 ms |
| HH | 1.2 | LC ring about 8.4 kHz (measured from the recording) | 35 / 50 / 70 ms |

- BD (Q1/Q2), SD tone (Q10), RS (Q6): transistor RC networks biased just below
  oscillation; each trigger pulse makes them ring and decay.
- SD noise: transistor junction noise (Q8/Q9), filtered (Q11) and gated.
- HH (Q7/Q12): a 45 mH coil resonating with 0.0068 uF, driven by noise, with a
  short envelope.
- Accent (Q3, a 2SK30A JFET): while the AC bit is high, raises the level of the
  whole voice mix. The Accent knob sets how much.
- Output stage (Q4): Tone (VR1, a high-cut control from dull to bright) and Volume.

Measured from the recordings, the tonal peaks agree with the spec table:
- BD: 60 Hz.
- SD: 319 Hz tone, under noise with a spectral centroid of about 8.8 kHz.
- RS: 1358 Hz tone, under broadband energy with a centroid of about 4 kHz.
- HH: about 8.4 kHz.

**Decay metric:** the last time the absolute signal is above -20 dB of its peak,
measured from onset. On the recordings this gives:

| Voice | Measured decay | Spec range |
|-------|----------------|------------|
| BD | 38 ms | none given |
| SD | 60 ms | 55-100 ms |
| RS | 7 ms | 5-10 ms |
| HH | 50 ms | 35-70 ms |

So the spec and the recordings agree. **The recordings are the tuning target;
the spec ranges are the pass/fail bounds.**

## Approaches considered

1. **JUCE (C++), chosen.** One CMake target produces Standalone now and VST3 later
   (`FORMATS Standalone VST3`). Standalone comes with audio-device and MIDI-input
   settings. Mature GUI toolkit for a hardware-style panel. Builds with the
   installed MSVC tools. Licence: AGPLv3, chosen by the user.
2. **Rust + nih-plug.** Also standalone + VST3 + CLAP from one codebase, but its GUI
   options and standalone wrapper are less mature, and VST3 builds must be GPLv3.
   Not chosen.
3. **iPlug2, or a hand-rolled app wrapped later.** More manual Windows setup, or
   rebuilding what JUCE already gives. Dropped.

Voice modelling: **behavioural models** (an excited resonator per voice plus noise
and envelopes, with values derived from the schematic), tuned against the
recordings. Circuit-level models are a later upgrade per voice, not part of this
phase.

## Design

### Layout

```
defbox55/   (own git repo)
  CMakeLists.txt          JUCE via FetchContent, juce_add_plugin(FORMATS Standalone)
  LICENSE                 AGPLv3
  src/
    Voices.h/.cpp         Kick, Snare, Rim, HiHat, Accent+Tone+Volume output stage
    Sequencer.h/.cpp      pattern RAM, counter, clock, write mode
    PluginProcessor.*     owns voices + sequencer, parameters, MIDI, state
    PluginEditor.*        the panel
  tools/
    render_check.cpp      offline render of each voice, asserts against spec table
```

### Engine

- `Sequencer` is pure logic with no JUCE GUI dependency. Its state is the 256 x 4-bit
  memory (`uint8_t mem[256]`, low nibble used), a step counter, a variation flip and a
  run flag. `advance(samples)` runs a sample-accurate step clock and returns trigger
  events (voice mask + accent) with sample offsets inside the block.
- Panel switches map one-to-one onto the original's: Rhythm (1-8), Variation (A / AB / B),
  Mode (PLAY / WRITE), Sound (BD / SD / RS / AC), Hi-Hat (OFF / 8 / 16).
- Tempo knob: step period 45-900 ms on an exponential curve, with the value shown
  as an approximate BPM (16th notes) alongside.
- Each voice is a small class with `trigger()` and `process(float*, n)`.
  Voices are summed, then go through the accent VCA, the Tone high-cut and Volume.
  Relative voice levels follow the spec-table Vpp ratios.
- Accent is a VCA on the summed mix, as in the original, where Q3 sits across the
  mix resistor network. Voices know nothing about accent.
  - An accent event (an AC step, or an accented MIDI note) opens the boost
    instantly. The boost then falls back over about 100 ms, so the attacks of hits
    on that step are boosted and their tails mostly are not.
  - The Accent knob scales the boost from 0 dB at min to +6 dB at max.
  - The boost affects anything sounding at that moment. That includes other voices
    when an accented MIDI note arrives, which matches the hardware.
  - The 100 ms fall and the +6 dB ceiling are starting values, to be tuned by ear.

### MIDI

Note-on triggers a voice immediately, whether or not the sequencer is running:

| Note | Voice |
|------|-------|
| 36 (C1) | BD |
| 38 (D1) | SD |
| 37 (C#1) | RS |
| 42 (F#1) | HH |

Velocity 100 or above counts as an accented hit. Lower velocities play at normal
level. MIDI does not write into the pattern memory.

### Persistence

Pattern memory and all control positions are saved through the processor's
`getStateInformation` / `setStateInformation`. The standalone wrapper saves this on
exit and restores it on launch, which stands in for the battery-backed RAM. The
plugin will get the same behaviour from the host later.

### Panel

Same control set and grouping as the original, drawn with original artwork. The
product has its own name.

```
+--------------------------------------------------------------------+
| DEF BOX 55                                  RHYTHM SELECT          |
|  VOLUME   TEMPO  (o)LED   HI-HAT [OFF|8|16]     (1..8 dial)        |
|                           VARIATION [A|AB|B]   16 STEP / 12 STEP   |
|  TONE     ACCENT          MODE [PLAY|WRITE]                        |
|                           SOUND [BD|SD|RS|AC]   [START]  [STOP]    |
+--------------------------------------------------------------------+
```

The keyboard gets shortcuts: Space = START, Enter = STOP.

### Verification

- `render_check` renders each voice offline at 44.1 kHz with the knobs at the
  spec-table settings (Volume and Tone max, Accent min). It asserts the following,
  using the -20 dB decay metric above, and exits non-zero on failure:
  - BD: tonal peak 55-71 Hz; decay 25-55 ms (the recording's 38 ms, ±~40%).
  - SD: tonal peak 286-370 Hz; decay 55-100 ms.
  - RS: tonal peak 1.2-1.5 kHz; decay 5-10 ms.
  - HH: spectral peak 7.5-9.5 kHz; decay 35-70 ms.

  It also writes each hit to a WAV file for comparison.
- Sample-rate check (48 and 96 kHz), changed 2026-11-27:
  - Kick and rim are held to the same spec ranges as at 44.1 kHz.
  - Snare and hat are noise-driven, so their -20 dB "last sample" depends on where single
    noise spikes land. At other rates they are instead checked for the same pitch range, and
    for a smoothed decay within 10% of the 44.1 kHz value. The smoothed decay is the last point
    where a 5 ms RMS envelope is above -20 dB of its maximum.
  - The service-manual decay range for snare and hat is still asserted at 44.1 kHz.
- A Python script (`tools/compare.py`, given the reference folder as an argument)
  reports spectrum and envelope differences between the rendered hits and the
  reference WAVs, for tuning by ear and by eye.
- Sequencer logic gets a few assert-based checks inside `render_check`:
  - write mode writes and advances correctly;
  - AB alternates the variation;
  - 12-step rhythms wrap at 12;
  - STOP resets to step 1;
  - the hi-hat plays on every step at "16" and every other step at "8".

## Calls made by the designer (open to correction)

- Code lives in its own git repo, `analogs_to_emulate/defbox55/` (user decision 2026-11-27);
  docs live in its `docs/superpowers/`. Reference material stays outside the repo.
- The service manuals, schematic images and reference WAVs are `.gitignore`d. Their
  copyright status is unknown, and the repo may be published under AGPL.
- The plugin identifiers are fixed in the Identity table above. Changing them later
  would break saved sessions.
- 12-step rhythms are positions 7 and 8 (confirmed from a photo of the unit).
- In write mode, pressing START also plays the selected voice, so the user hears
  what they write.
- Entering write mode, or changing rhythm or variation, resets the step to 1.
- Every rhythm and variation starts with a starter pattern (changed 2026-11-27, by user request: empty
  slots played only the hi-hat). 1 Rock, 2 Disco, 3 Funk, 4 Ballad, 5 Bossa nova, 6 Reggae,
  7 Shuffle and 8 Slow blues (7 and 8 are 12-step); B is a busier take on A. Saves from before this change get
  their empty slots filled on load. Saves made since are marked and keep a slot the user emptied.
- MIDI note map and the velocity-100 accent threshold as above.
- Rim level and brightness set by ear (2026-11-27): in pattern 3 the rim read as too loud and
  bright at the manual's level, so it sits 3 dB under it (peak-to-peak 0.49 of the kick instead of
  0.69), with a gentle roll-off above 6 kHz. The user picked this from three versions heard in the
  pattern. Its attack still takes about 0.7 ms to peak, not the old 0.27 ms spike.
- Panel refreshed from a photo of the unit (2026-11-27), keeping our own name and artwork:
  - Hi-hat positions read OFF / 8 / 12,16, as on the unit (the third means every step).
  - START and STOP keys show a note and a rest, which is what they write in WRITE mode.
  - Rhythm dial runs as on the unit, 1 at five o'clock round to 8 at one o'clock, with orange
    brackets marking the 16-step (1-6) and 12-step (7-8) groups.
  - Knobs have tick scales and red pointers; a line separates Volume/Tempo from Tone/Accent.
  - MODE is the one control printed in orange, as on the unit.
  - Logo: the user's DEF BOX wordmark (assets/defbox_logo.svg), compiled into the program as
    binary data and recoloured from its near-black fill to the panel's off-white, with 8 px of
    clear space below it before the orange rule (panel top border slimmed to 4 px to fit). Beside it, the model number "55" in bold slanted
    orange, the logo's height, with the logo's four speed-stripes cut through it at the same heights
    (chosen from four styles).
  - Credits, bottom left: the Myrtle mascot decal (assets/myrtle_decal.svg, embedded, drawn as
    line art in the panel's white on a transparent background), "(c) 2026 Anthony C. Bartman", a clickable link to
    https://github.com/rommix0/def-box-55 and "AGPLv3 - provided without warranty". This is the
    AGPL's "Appropriate Legal Notices" for an interactive program: copyright, no warranty, the
    licence, and where the source is. The repo is private for now, so the link only works for its
    owner until it is made public.
  - Font: D-DIN (Datto, SIL OFL 1.1), compiled into the program so every OS shows the same panel.
    Bold for labels, Regular for small print. It replaced Bahnschrift (Windows-only), chosen by the
    user over Barlow on 2026-11-27 for its closer DIN look. Font files: `assets/fonts/`; licence: `licenses/D-DIN-OFL.txt`.
  - App icon: the panel as a face (orange brow, two knob eyes, red LED mouth), chosen by the user on
    2026-11-27. `assets/icon.svg` makes 48/256 px, the bolder `assets/icon_small.svg` 16/32 px.
    See `2026-11-27-app-icon-design.md`; `tools/check_icon.py` checks the build.
- CLEAR and RESET buttons (added 2026-11-27 by user request; the original had neither):
  - CLEAR empties the rhythm selected on the dial; RESET restores its starter pattern.
  - Both act on the selected variation, or on A and B when Variation is AB.
  - Each asks for confirmation first, and is applied on the audio thread like START/STOP.

## Left to the builder

- Exact filter topologies and coefficients for each voice, within the verification
  ranges above.
- Panel artwork and dimensions.
- JUCE version (latest stable tag at build time, pinned).

## The VST3 build (built 2026-11-27)

Built; see `2026-11-27-vst3-sync-routing-design.md` for the design as built. The notes below were
the starting point.

- **Sync to host.** Tempo follows the host's BPM, and START/STOP follow the host transport, with
  steps locked to the host's bar position. 16-step rhythms are 16th notes; the 12-step rhythms
  (7 and 8) are triplets over one bar. The standalone app keeps its own Tempo knob and buttons,
  since there is no host to follow.
- **Multi-out routing.** Each sound (BD, SD, RS, HH) can be sent to its own output bus, so the
  host can put each on a separate mixer channel. The main stereo mix stays as it is for anyone
  not using the extra outputs.
  - Open question: whether the accent boost, Tone and Volume apply to the separate outputs too,
    or only to the main mix.

Hi-hat attack (fixed 2026-11-27, chosen by ear from A/B/C): the old hat peaked 2 ms after
onset, the recording's near 8 ms. The recording swells for about 4 ms and holds until about
14 ms, so the Q12 VCA now charges (2.6 ms time constant) while the 10 ms trigger pulse is high,
and decays only after it. The user picked version C, refitted with the attack: 8.72 kHz (+4%,
brighter, centroid 9.2 kHz vs the recording's 10.2), Q 1.59, decay 22.7 ms, gate 0.064. Peak at
7.4 ms; -20/-40 dB 51.1/66.9 ms vs 49.9/68.1. Version B kept the old pitch and tone.
