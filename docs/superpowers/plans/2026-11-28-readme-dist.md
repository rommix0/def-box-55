# README, Release Zip and History Cleanup Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Remove `session_memory.json` from all history, add a README, and add a one-command release
zip in a git-ignored `dist/`.

**Architecture:**
- The history cleanup rewrites every commit with `git filter-branch --index-filter`, after a bundle backup.
- The README is plain Markdown with a screenshot under `docs/images/`.
- The zip is a CMake `add_custom_target(dist)` that copies the built Standalone and VST3 plus the
  docs into a versioned folder, then zips it with `cmake -E tar --format=zip`.
- `tools/check_dist.py` checks the result.

**Tech Stack:** git, CMake 3.22+, JUCE 9.0.6, Python 3.

**Spec:** `docs/superpowers/specs/2026-11-28-readme-dist-design.md`

## Global Constraints

- The README names the Boss DR-55 only as the inspiration, with a no-affiliation note. The panel,
  window title and product name stay as they are.
- Zip name `DefBox55-<PROJECT_VERSION>-win64.zip` (now 0.1.0), with one top-level folder of the
  same name.
- `dist/` and `session_memory.json` are git-ignored. `session_memory.json` stays on disk; the
  plugin that writes it still uses it.
- Back up the history before rewriting it: `git bundle create <scratchpad>/defbox55-before-purge.bundle --all`.

## Review Focus

- **`dist` run twice:** a stale folder or zip must not keep old files. Remove both first;
  `check_dist.py` lists the zip's entries exactly.
- **`dist` from a fresh clone (empty build):** it must build the Standalone and VST3 first, so the
  target DEPENDS on both.
- **The VST3 bundle in the zip** must keep `Contents/x86_64-win/Def Box 55.vst3`, `Plugin.ico` and
  `desktop.ini`. Zips don't carry Windows attributes, so the README's install step must say to
  copy the folder. Explorer's icon on the copied folder is cosmetic; the plugin still loads.
- **Facts in the README** must match the code: MIDI notes, parameter choices, keys, outputs. Check
  each against `src/` in Task 2.
- **After the rewrite**, `main` and the branch must still build and pass, and no object in the
  repo may still contain the file.

---

### Task 1: Remove `session_memory.json` from history

**Files:** Modify `.gitignore`.

- [ ] **Step 1: Confirm the file is in history.**
  Run: `git log --all --oneline -- session_memory.json | wc -l`. Expected: a number greater than 0.
- [ ] **Step 2: Back up, ignore and rewrite.**
  - Create the bundle (see Global Constraints).
  - Add `dist/` and `session_memory.json` to `.gitignore`.
  - Commit with `chore: ignore dist/ and session_memory.json`.
  - Run `git filter-branch -f --index-filter "git rm --cached --ignore-unmatch -q session_memory.json" -- --all`.
  - Delete `refs/original/*`.
  - Run `git reflog expire --expire=now --all && git gc --prune=now -q`.
- [ ] **Step 3: Verify.**
  - `git log --all --oneline -- session_memory.json | wc -l` gives 0.
  - `git rev-list --all --objects | grep -c session_memory` gives 0.
  - `git check-ignore session_memory.json` succeeds.
  - The file still exists on disk.
  - `git log --oneline | wc -l` equals the count before the rewrite.
- [ ] **Step 4: Build and test.** Delete the test exes, build everything, then run `engine_tests`,
  `processor_smoke` and `tools/check_icon.py`. Expected: `ALL PASS (56 tests)`, `ALL PASS`, `ICON OK`.

### Task 2: README

**Files:** Create `README.md`, `docs/images/panel.png`.

- [ ] **Step 1: Write the facts list.** List every fact the README will state:
  - each control and its positions;
  - the MIDI notes (36/37/38/42) and the accent threshold (velocity >= 100);
  - Space/Enter;
  - the SEQUENCER modes;
  - the outputs and their fallback to Main;
  - the WRITE procedure;
  - CLEAR/RESET;
  - the 12-step rhythms 7-8.

  Confirm each one in `src/PluginProcessor.cpp`, `src/PluginEditor.cpp` and `src/engine/`, and
  correct any that don't match.
- [ ] **Step 2: Screenshot.** Use PrintWindow on the Standalone (with `SetProcessDPIAware` first)
  and crop to the client area. Save it as `docs/images/panel.png`.
- [ ] **Step 3: Write `README.md`.** Sections, in order:
  1. Title and a one-paragraph intro: "inspired by the Boss DR-55 Dr. Rhythm (1979)", modelled
     from its schematics and recordings.
  2. The screenshot.
  3. Features.
  4. Using it: panel controls, writing a pattern, keys.
  5. In a DAW: SEQUENCER modes, MIDI map, outputs.
  6. Install: from the zip. Copy the `.vst3` folder to `C:\Program Files\Common Files\VST3`; the
     app runs from anywhere.
  7. Building from source: the commands, and the `dist` command from Task 3.
  8. Tests.
  9. Credits and licences, ending with: "Not affiliated with or endorsed by Roland Corporation.
     Boss and DR-55 are trademarks of Roland Corporation."
- [ ] **Step 4: Check the links.** Every relative link and image path in `README.md` must exist.
  Run: a one-line Python check over the `](...)` links. Expected: no missing paths.
- [ ] **Step 5: Commit.** `docs: README with panel screenshot`.

### Task 3: Release zip

**Files:** Create `tools/check_dist.py`. Modify `CMakeLists.txt`.

**Interfaces:**
- Produces: the `dist` target. `python -P tools/check_dist.py` exits 0 and prints `DIST OK`.

- [ ] **Step 1: Write `tools/check_dist.py`.** It reads the version from `CMakeLists.txt`
  (`project(DefBox55 VERSION x.y.z`) and checks:
  - `dist/DefBox55-<v>-win64.zip` exists;
  - the zip's file entries, ignoring directory entries, are exactly these, all under
    `DefBox55-<v>-win64/`:
    - `Def Box 55.exe`
    - `Def Box 55.vst3/Contents/x86_64-win/Def Box 55.vst3`
    - `Def Box 55.vst3/Plugin.ico`
    - `Def Box 55.vst3/desktop.ini`
    - `Def Box 55.vst3/Contents/Resources/moduleinfo.json`
    - `README.md`
    - `LICENSE`
    - `licenses/D-DIN-OFL.txt`
  - the zipped exe has the same bytes as `build/DefBox55_artefacts/Release/Standalone/Def Box 55.exe`;
  - `git check-ignore -q dist` succeeds.
- [ ] **Step 2: Run it.** Expected: exit 1, `zip missing`.
- [ ] **Step 3: Add the `dist` target to `CMakeLists.txt`.**
  `add_custom_target(dist ...)` plus `add_dependencies(dist DefBox55_Standalone DefBox55_VST3)`.
  The commands, in order:
  1. Remove `dist/<name>` and `dist/<name>.zip`.
  2. Make `dist/<name>/licenses`.
  3. Copy `$<TARGET_FILE:DefBox55_Standalone>`.
  4. Copy the VST3 bundle from `$<TARGET_PROPERTY:DefBox55_VST3,JUCE_PLUGIN_ARTEFACT_FILE>`.
  5. Copy `README.md` and `LICENSE`.
  6. Copy `assets/fonts/OFL-D-DIN.txt` to `licenses/D-DIN-OFL.txt`.
  7. Run `cmake -E tar cf <name>.zip --format=zip <name>` with `WORKING_DIRECTORY dist`.

  `<name>` is `DefBox55-${PROJECT_VERSION}-win64`. Use VERBATIM.
- [ ] **Step 4: Build `dist` twice and check.**
  Run: `cmake -S . -B build && cmake --build build --config Release --target dist`, twice, then
  `python -P tools/check_dist.py`. Expected: `DIST OK`, and `git status --short` shows nothing
  under `dist/`.
- [ ] **Step 5: Full suite.** Run `engine_tests`, `processor_smoke`, `check_icon.py` and `check_dist.py`.
  Expected: all pass.
- [ ] **Step 6: Docs and commit.**
  - Add the `dist` command to `CLAUDE.md`'s build section.
  - Note there the README exception to the naming rule and that `session_memory.json` was purged
    from history.
  - Commit with `feat: dist target makes the release zip`.
