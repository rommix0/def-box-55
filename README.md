![](docs/images/panel.png)

# Def Box 55
<a href="https://newvsts.com/plugins/rommix0-def-box-55/"><img src="https://newvsts.com/badge/rommix0-def-box-55.svg" width="240" height="64" alt="Listed on NewVSTs"></a>

An analog-style rhythm machine for Windows and Linux, as a standalone app and a VST3 instrument. It is inspired by the **Boss DR-55 Dr. Rhythm** (1979). The four voices are circuit-based models built from the original's service-manual schematics, then tuned against recordings of a real unit and by ear.

The sequencer behaves like the original's: four tracks, eight rhythms, A/B variations and step writing. It adds MIDI, DAW sync and separate outputs.

## Features

- **Four voices:** bass drum, snare, rim shot and hi-hat, plus accent. The models follow the original circuits: resonant drums, filtered noise, the trigger "thump", and a hi-hat whose VCA swells over the trigger pulse.
- **The original sequencer:** 8 rhythms × variations A and B. Rhythms 1–6 are 16 steps and rhythms 7–8 are 12 steps. Patterns are written step by step with START (hit) and STOP (rest),
  just like the original. Every slot comes with a starter pattern: 1 Rock, 2 Disco, 3 Funk, 4 Ballad, 5 Bossa nova, 6 Reggae, 7 Shuffle, 8 Slow blues.
- **MIDI:** play any voice from a keyboard or a DAW's piano roll, with velocity accents.
- **DAW sync:** the sequencer can follow the host's tempo, transport and loops, or be switched off so Def Box 55 is just a sound module.
- **Separate outputs:** each voice can go to its own output for its own mixer track.

## Using it

### Controls

| Control       | What it does                                                                                                                                                                                                                |
| ------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| VOLUME        | Output level.                                                                                                                                                                                                               |
| TEMPO         | Step rate, from 900 ms per step (slow) to 45 ms (fast). The tooltip shows the approximate BPM. Dimmed when the DAW sets the tempo.                                                                                          |
| TONE          | High-cut on the output.                                                                                                                                                                                                     |
| ACCENT        | How much accented steps are boosted, from 0 dB to +6 dB.                                                                                                                                                                    |
| RHYTHM SELECT | Rhythm 1–8. 1–6 have 16 steps, 7–8 have 12.                                                                                                                                                                                 |
| HI-HAT        | OFF, 8 (every other step) or 12,16 (every step). The hi-hat isn't stored in the pattern; it follows this switch while the sequencer runs.                                                                                   |
| VARIATION     | Play variation A, B, or AB (A then B, alternating).                                                                                                                                                                         |
| MODE          | PLAY runs patterns. WRITE edits them.                                                                                                                                                                                       |
| SOUND         | The track to write in WRITE mode: BD, SD, RS or AC (accent).                                                                                                                                                                |
| SEQUENCER     | INT, HOST or OFF. See [In a DAW](#in-a-daw).                                                                                                                                                                                |
| START / STOP  | Start and stop the sequencer, or in WRITE mode write a hit or a rest. Keys: **Space** = START, **Enter** = STOP. In PLAY they're dimmed and do nothing when the DAW drives the sequencer (HOST) or it's switched off (OFF). |
| CLEAR / RESET | After a confirmation, empty the selected rhythm's pattern, or restore its starter pattern. With VARIATION on AB this affects both A and B.                                                                                  |
| OUTPUTS       | Per voice: MAIN (the main mix) or OWN (its own output).                                                                                                                                                                     |

### Writing a pattern

1. Pick the rhythm and the variation (A or B) to edit.
2. Set MODE to WRITE. The sequencer stops and goes back to step 1.
3. Pick a track with SOUND.
4. Press START to write a hit on that track at the current step, or STOP to write a rest. Either way the step moves on by one. START also plays the sound (except for AC), so you hear what you write. The other tracks at that step are left as they were.
5. Go round again with another SOUND to add more tracks. Set MODE back to PLAY to hear the result.

Patterns are saved with the DAW project. The standalone app keeps them between sessions.

## In a DAW

### SEQUENCER switch

| Mode               | Behaviour                                                                                                                                                                                                                                                       |
| ------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **INT**            | Runs on its own TEMPO knob. START/STOP (or Space/Enter) start and stop it.                                                                                                                                                                                      |
| **HOST** (default) | Follows the DAW. It plays when the transport plays, on the DAW's tempo, and lines up with the song position: 16th notes for rhythms 1–6, triplets for the 12-step rhythms 7–8. Loops are followed. In the standalone app there's no DAW, so HOST runs like INT. |
| **OFF**            | The built-in sequencer never runs. Def Box 55 only plays MIDI notes, for example from your DAW's own step sequencer.                                                                                                                                            |

WRITE mode works in all three.

### MIDI notes

| Note number | Name (middle C = C3, most DAWs) | Name in FL Studio (middle C = C5) | Voice     |
| ----------- | ------------------------------- | --------------------------------- | --------- |
| 36          | C1                              | C3                                | Bass drum |
| 37          | C#1                             | C#3                               | Rim shot  |
| 38          | D1                              | D3                                | Snare     |
| 42          | F#1                             | F#3                               | Hi-hat    |

These are the General MIDI drum notes, so a standard drum map lines up. A velocity of 100 or more
also triggers the accent. Other notes are ignored.

### Outputs

Def Box 55 has a stereo main output plus four extra stereo outputs: BD, SD, RS and HH. Set a voice to OWN and it leaves the main mix and plays on its own output, still shaped by ACCENT, TONE and VOLUME. Enable the extra outputs in your DAW and route each one to a mixer track. If the DAW hasn't enabled an output, a voice set to OWN stays on the main mix, so nothing goes silent.

## Install

### Windows

From `DefBox55-<version>-win64.zip`:

- **VST3:** copy the whole `Def Box 55.vst3` folder to `C:\Program Files\Common Files\VST3`, then
  rescan plugins in your DAW.
- **Standalone:** `Def Box 55.exe` runs from anywhere. Pick the audio and MIDI devices under
  Options.

### Linux

From `DefBox55-<version>-linux-x64.tar.gz`:

```
tar xzf DefBox55-<version>-linux-x64.tar.gz
mkdir -p ~/.vst3
cp -r "DefBox55-<version>-linux-x64/Def Box 55.vst3" ~/.vst3/
```

- **VST3:** the copy above puts it in `~/.vst3`, where Linux DAWs look. Then rescan plugins.
- **Standalone:** `Def Box 55` runs from anywhere. Pick the audio (ALSA or JACK) and MIDI devices under Options.
- **Requirements:**
  - a 64-bit x86 system with glibc 2.38 or newer: Ubuntu 23.10/24.04 or later, Fedora 39 or later,
    Debian 13;
  - an X11 or XWayland desktop;
  - fontconfig, FreeType and ALSA, which desktop systems already have. The C++ runtime is built in.
- **Not yet tested:** the Linux build has only been tested on a virtual screen. Sound output and loading in a Linux DAW haven't been tested yet.

## Building from source

JUCE 9.0.6 is downloaded automatically on the first configure.

### Windows

You need Windows 10 or later, Visual Studio 2022 (or its Build Tools), CMake 3.22+ and git.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target DefBox55_Standalone DefBox55_VST3
```

- The standalone app ends up in `build/DefBox55_artefacts/Release/Standalone/`.
- The VST3 is also copied to `C:\Program Files\Common Files\VST3`. That needs write access to the folder, usually admin. Without it, add `-DDEFBOX_COPY_VST3=OFF` to the first command. The VST3 then stays in `build/DefBox55_artefacts/Release/VST3/`.

To make a release zip, run:

```
cmake --build build --config Release --target dist
```

It builds both, then writes `dist/DefBox55-<version>-win64/` and its `.zip`.

### Linux

Ubuntu 24.04 (also works in WSL 2). You need g++, CMake 3.22+, git and JUCE's Linux development packages:

```
sudo apt install build-essential cmake git libasound2-dev libjack-jackd2-dev \
    libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev \
    libxext-dev libxinerama-dev libxrandr-dev libxrender-dev
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux --target DefBox55_Standalone DefBox55_VST3 -j
cmake --build build-linux --target dist -j
```

- The VST3 is copied to `~/.vst3` after each build. Add `-DDEFBOX_COPY_VST3=OFF` to the first
  `cmake` command to skip that.
- `dist` writes `dist/DefBox55-<version>-linux-x64/` and its `.tar.gz`.
- Release binaries built on an older distro would also run on older systems: glibc is backwards compatible but not forwards.

## Tests

Windows:

```
cmake --build build --config Release --target engine_tests processor_smoke
build/Release/engine_tests.exe
build/processor_smoke_artefacts/Release/processor_smoke.exe
python -P tools/check_icon.py
python -P tools/check_dist.py
```

Linux (`xvfb-run` gives the smoke test a virtual screen):

```
cmake --build build-linux --target engine_tests processor_smoke -j
build-linux/engine_tests
xvfb-run -a build-linux/processor_smoke_artefacts/Release/processor_smoke
DEFBOX_BUILD=build-linux python3 tools/check_dist.py
```

- `engine_tests` covers the sequencer, voice levels, pitches and decays against the service manual's specs, and host sync.
- `processor_smoke` runs the real plugin with a fake DAW transport.
- `check_icon.py` (Windows only) needs Pillow.
- `check_dist.py` checks the archive the `dist` target made for the platform it runs on.
- The `dist` target only runs as a Release build.
- `tools/compare.py` and `tools/voicefit.py` compare and fit the voice models against reference recordings. Those recordings aren't included.

## Credits and licences

- © 2026 Anthony C. Bartman. Def Box 55 is free software under the **GNU Affero General Public License v3** (see [LICENSE](LICENSE)). It is provided without warranty. Source:
  https://github.com/rommix0/def-box-55
- Built with [JUCE](https://juce.com), used under its AGPLv3 licence.
- Panel font: **D-DIN** by Datto, under the SIL Open Font License 1.1
  ([licenses/D-DIN-OFL.txt](licenses/D-DIN-OFL.txt)).
- JUCE compiles in third-party code, including zlib, HarfBuzz, SheenBidi, LunaSVG, PlutoVG, libpng, the IJG JPEG library, libwebp, FLAC, Ogg Vorbis, Opus and the VST3 SDK. Their licences and notices are in [licenses/THIRD-PARTY.txt](licenses/THIRD-PARTY.txt), which `tools/third_party_notices.py` regenerates when the JUCE version changes.

Def Box 55 is an independent project. It is not affiliated with or endorsed by Roland Corporation. Boss and DR-55 are trademarks of Roland Corporation.
