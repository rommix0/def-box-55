# Linux Build Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build Def Box 55 (Standalone + VST3) on Linux in WSL Ubuntu 24.04 and package it as
`dist/DefBox55-<version>-linux-x64.tar.gz`.

**Architecture:**
- Same CMake project with a few Linux-only settings.
- The `dist` target picks the platform suffix and the archive format.
- `tools/check_dist.py` checks the archive of the platform it runs on.

**Tech Stack:** WSL 2 Ubuntu 24.04 (cmake 3.28, g++ 13), JUCE 9.0.6, Xvfb, ImageMagick, Python 3.

**Spec:** `docs/superpowers/specs/2026-11-28-linux-build-design.md`

## Global Constraints

- Build in WSL: `wsl -d Ubuntu`, source `/mnt/c/Users/abart/Desktop/analogs_to_emulate/defbox55`,
  build tree `~/defbox55-build`. No sudo; install no packages.
- Linux-only settings: `JUCE_USE_XINPUT=0`, and link with `-static-libstdc++ -static-libgcc`.
- Archive names: `DefBox55-<version>-win64.zip` and `DefBox55-<version>-linux-x64.tar.gz`.
- The Windows build and its zip must stay exactly as they are (`DIST OK` on Windows).

## Review Focus

- **CRLF files from the Windows checkout** (scripts, CMake) read inside Linux must still work.
  Task 1 builds from that tree.
- **Spaces in names** (`Def Box 55`, `Def Box 55.vst3`) in the Linux tar commands and paths. Task 2
  checks the exact entries.
- **A Linux user without `~/.vst3`:** the README tells them to create it.
- **The standalone under a display server:** Task 3 runs it under Xvfb and takes a screenshot.
- **Running `dist` twice on Linux:** stale files must be removed, the same as on Windows. Task 2
  runs it twice.

---

### Task 1: The Linux build compiles and its tests pass

**Files:** Modify `CMakeLists.txt`.

- [ ] **Step 1: Configure and build as things stand.**
  Run in WSL:
  `cmake -S <src> -B ~/defbox55-build -DCMAKE_BUILD_TYPE=Release && cmake --build ~/defbox55-build --target engine_tests DefBox55_Standalone DefBox55_VST3 processor_smoke -j12`.
  Expected: it fails. The missing `X11/extensions/XInput2.h` is the likely cause; record the real one.
- [ ] **Step 2: Add the Linux settings.** Inside `if(CMAKE_SYSTEM_NAME STREQUAL "Linux")`:
  - `target_compile_definitions(DefBox55 PUBLIC JUCE_USE_XINPUT=0)`, and the same for
    `processor_smoke`.
  - Fix whatever else Step 1 showed. Each fix gets a ruling.
- [ ] **Step 3: Build and test on Linux.**
  Run: the build above, then `~/defbox55-build/engine_tests` and
  `xvfb-run -a ~/defbox55-build/processor_smoke_artefacts/Release/processor_smoke`.
  Expected: `ALL PASS (56 tests)` and `ALL PASS`.
- [ ] **Step 4: Windows unchanged.** Run the Windows build, both tests and `check_icon.py`.
  Expected: all pass.
- [ ] **Step 5: Commit** `feat: Linux build (Ubuntu 24.04)`.

### Task 2: Platform-aware `dist` and check

**Files:** Modify `CMakeLists.txt` and `tools/check_dist.py`.

**Interfaces:**
- Produces: `python3 tools/check_dist.py` on Linux (or `python -P` on Windows) checks
  `dist/DefBox55-<v>-<suffix>.<zip|tar.gz>`, where the suffix comes from `sys.platform`.

- [ ] **Step 1: Make `check_dist.py` platform-aware.**
  - `linux` gives suffix `linux-x64`, a `.tar.gz` read with `tarfile`, and these expected files:
    - `Def Box 55`
    - `Def Box 55.vst3/Contents/x86_64-linux/Def Box 55.so`
    - `Def Box 55.vst3/Contents/Resources/moduleinfo.json`
    - `README.md`, `LICENSE`, `docs/images/panel.png`
    - `licenses/D-DIN-OFL.txt`, `licenses/THIRD-PARTY.txt`
  - Windows keeps its current list.
  - On Linux, the zipped binaries are compared with `~/defbox55-build/DefBox55_artefacts/Release/...`
    (path from `DEFBOX_BUILD`, default `build`). The runtime check is: no `libstdc++.so.6` in either
    binary.
  - The notices and README-link checks are shared.
- [ ] **Step 2: Run it on Linux.** Expected: exit 1, `archive missing`.
- [ ] **Step 3: Make `dist` platform-aware in `CMakeLists.txt`.**
  - The suffix is `linux-x64` when `CMAKE_SYSTEM_NAME` is Linux, otherwise `win64`.
  - The archive is `tar czf <name>.tar.gz` on Linux and `tar cf <name>.zip --format=zip` otherwise.
  - The Release guard stays.
  - It removes both the folder and the archive first.
- [ ] **Step 4: Run `dist` on Linux twice, then the check.**
  Expected: the check fails only on `libstdc++.so.6`. That is the RED for the next step.
- [ ] **Step 5: Link the C++ runtime statically on Linux.**
  `target_link_options(<each of DefBox55_Standalone DefBox55_VST3> PRIVATE -static-libstdc++ -static-libgcc)`.
  Rebuild, run `dist` and the check. Expected: `DIST OK`.
- [ ] **Step 6: Windows unchanged.** Run `dist` and `check_dist.py` on Windows. Expected: `DIST OK`.
- [ ] **Step 7: Commit** `feat: Linux tarball from the dist target`.

### Task 3: Screenshot, README and CLAUDE.md

**Files:** Modify `README.md` and `../CLAUDE.md`.

- [ ] **Step 1: Screenshot the Linux app.**
  Run `xvfb-run -a -s "-screen 0 1280x800x24" bash -c '"<app>" & sleep 4; import -window root /tmp/linux_panel.png; kill %1'`.
  Copy the result to `build/renders/linux_panel.png` (git-ignored). Expected: the full panel in
  D-DIN, with the icon, the logo and the decal drawn.
- [ ] **Step 2: Update the README.**
  - Install section: Linux with `~/.vst3` (create it if missing), the app runs from anywhere, and
    it needs glibc 2.39+ (Ubuntu 24.04+, Fedora 40+, Debian 13), ALSA or JACK, and an X11 or
    XWayland desktop.
  - Building from source: Linux commands, and the apt package list from JUCE's Linux Dependencies,
    minus curl, webkit and GL, which we disable or don't use.
  - Release zip: say Linux makes a `.tar.gz`.
  - Tests: `xvfb-run` for the smoke test on Linux.
  - State plainly that audio output and loading in a real Linux DAW haven't been tested.
- [ ] **Step 3: Update `CLAUDE.md`.** Add the WSL build and dist commands, and the glibc limit.
- [ ] **Step 4: Check the links.** The repo README link check and `check_dist.py` (on both
  platforms, after rebuilding `dist`). Expected: no missing links, `DIST OK` twice.
- [ ] **Step 5: Commit** `docs: Linux in the README`.
