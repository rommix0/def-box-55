# README, release zip, and removing session_memory.json (short design)

Approved by the user on 2026-11-28.

## Intent

The repo should say what Def Box 55 is and how to use and build it. There should be one command
that produces a zip ready to hand out. A stray plugin log file (`session_memory.json`) that was
committed by accident should be gone, including from history, before the repo is ever made public.

## Decisions

- **README (`README.md`, repo root):**
  - Opening: what Def Box 55 is, **naming the Boss DR-55 as the inspiration**. This is an exception
    the user made to the naming rule; the panel, window title and product name still never name it.
  - A fresh panel screenshot, `docs/images/panel.png`.
  - Controls guide: the knobs, the switches, writing patterns, START/STOP/CLEAR/RESET, and the keys.
  - DAW use: SEQUENCER INT/HOST/OFF, the MIDI note map, the five outputs with MAIN/OWN.
  - Installing from the zip; building from source; running the tests.
  - Credits and licences: the copyright holder, AGPLv3, JUCE under AGPLv3, D-DIN under the SIL OFL
    1.1, and a note that Def Box 55 has no connection to Roland/Boss.
- **Release zip:** a CMake target `dist`.
  `cmake --build build --config Release --target dist` builds the Standalone and VST3, then
  writes `dist/DefBox55-<version>-win64/` and `dist/DefBox55-<version>-win64.zip`. The version
  comes from `project(... VERSION)`, currently 0.1.0. The folder holds `Def Box 55.exe`,
  `Def Box 55.vst3/`, `README.md`, `LICENSE` and `licenses/D-DIN-OFL.txt`.
- **`.gitignore`:** add `dist/` and `session_memory.json`.
- **`session_memory.json`:** remove it from every commit, rewriting history. That is acceptable
  because there's no remote yet. Keep a backup bundle of the old history outside the repo first.
- **CLAUDE.md:** record the README exception to the naming rule, the `dist` command, and the history
  rewrite.

## Approaches

- **CMake target (chosen):** it needs no extra tools, sits next to the build that makes the files,
  and would also work for a later Mac build.
- **PowerShell script:** Windows-only.
- **Python script:** it adds another place where build paths are written down.

## Out of scope

- Code signing.
- An installer.
- A Mac build.
- Publishing the repo or a release.
