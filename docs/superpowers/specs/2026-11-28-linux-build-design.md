# Linux build and tarball (short design)

The user chose approach A on 2026-11-28.

## Intent

Ship Def Box 55 on Linux as well as Windows: the standalone app and the VST3, packed as a
`.tar.gz` next to the Windows zip, built from this Windows PC.

## Approaches

- **A, build in WSL's Ubuntu 24.04 (chosen).**
  - It's ready now and has Xvfb, so the GUI can be tested and screenshotted headless.
  - It runs on glibc 2.39+ systems: Ubuntu 24.04+, Fedora 40+ and Debian 13. It does not run on
    Ubuntu 22.04, Mint 21 or Debian 12.
- **B, build on Ubuntu 22.04 and test on 24.04.**
  - It would reach more distros.
  - It needs packages installed in the user's MirageBuild2204 environment, or a fresh 22.04 that
    the user sets up.
  - It can be done later by building the same tree in an older distro.
- **Docker:** not installed.

## Decisions

- **Where to build:**
  - Run `wsl -d Ubuntu`. Point CMake at the Windows checkout (`/mnt/c/.../defbox55`) and keep the
    build tree in the WSL home (`~/defbox55-build`), which is faster and leaves `build/` to Windows.
  - JUCE is fetched separately there.
  - `dist` writes to the repo's `dist/` folder, so the tarball shows up on Windows.
- **CMake, on Linux only:**
  - `JUCE_USE_XINPUT=0`. It only adds multitouch, and its header isn't installed.
  - Link with `-static-libstdc++ -static-libgcc`. This stops the plugin from clashing with DAWs that
    bundle an older libstdc++.
  - `COPY_PLUGIN_AFTER_BUILD` copies to `~/.vst3`, which needs no admin rights. In WSL that is
    WSL's own home, so it does no harm.
- **`dist` on every platform:**
  - The name is `DefBox55-<version>-<win64|linux-x64>`.
  - Windows makes a `.zip`; Linux makes a `.tar.gz`.
  - The Linux contents are `Def Box 55` (the app) and `Def Box 55.vst3/` (the bundle with
    `Contents/x86_64-linux/Def Box 55.so` and `moduleinfo.json`), plus `README.md`, `LICENSE`,
    `licenses/` and `docs/images/panel.png`.
- **`check_dist.py`:** checks the archive for the platform it runs on.
  - It reads a zip or a tar.gz.
  - It checks the exact entries and the README links.
  - It checks for the C++ runtime: Windows binaries must not import `vcruntime140`/`msvcp140`, and
    Linux binaries must not need `libstdc++.so.6`.
- **Tests on Linux:**
  - `engine_tests`.
  - `processor_smoke` under `xvfb-run`.
  - `check_dist.py`.
  - A screenshot of the Linux standalone under Xvfb (ImageMagick `import`), so the panel can be
    looked at.

  `check_icon.py` stays Windows-only, because Linux has no `.ico`.
- **README:** Linux install (copy the `.vst3` to `~/.vst3`; the app runs from anywhere; needs
  glibc 2.39+), Linux build-from-source with the apt package list, and the `dist` command.
- **CLAUDE.md:** the WSL build commands.

## Out of scope

- A build for older distros (approach B).
- Desktop menu entries and icons on Linux.
- LV2 and CLAP formats.
- Testing audio output or a real Linux DAW. That's not possible from here, and the README and the
  final report say so.
