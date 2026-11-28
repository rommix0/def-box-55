"""Check the release zip made by the `dist` target. Usage (repo root): python -P tools/check_dist.py

Prints DIST OK and exits 0, or lists what's wrong and exits 1.
"""
import os
import re
import subprocess
import sys
import zipfile

version = re.search(r"project\(DefBox55 VERSION (\d+\.\d+\.\d+)", open("CMakeLists.txt", encoding="utf-8").read()).group(1)
name = f"DefBox55-{version}-win64"
zpath = os.path.join("dist", name + ".zip")
expected = {f"{name}/{p}" for p in (
    "Def Box 55.exe",
    "Def Box 55.vst3/Contents/x86_64-win/Def Box 55.vst3",
    "Def Box 55.vst3/Contents/Resources/moduleinfo.json",
    "Def Box 55.vst3/Plugin.ico",
    "Def Box 55.vst3/desktop.ini",
    "README.md",
    "LICENSE",
    "docs/images/panel.png",
    "licenses/D-DIN-OFL.txt",
    "licenses/THIRD-PARTY.txt",
)}
# Third-party code JUCE compiles into the app and plugin (see tools/third_party_notices.py).
THIRD_PARTY = ("zlib", "HarfBuzz", "SheenBidi", "LunaSVG", "PlutoVG", "libpng", "jpeglib", "libwebp",
               "FLAC", "libogg", "libvorbis", "Opus", "opusfile", "libopusenc", "VST3 SDK")
problems = []

if not os.path.exists(zpath):
    problems.append(f"zip missing: {zpath}")
else:
    with zipfile.ZipFile(zpath) as z:
        files = {n for n in z.namelist() if not n.endswith("/")}
        for n in sorted(expected - files):
            problems.append(f"missing from zip: {n}")
        for n in sorted(files - expected):
            problems.append(f"unexpected in zip: {n}")
        built = os.path.join("build", "DefBox55_artefacts", "Release", "Standalone", "Def Box 55.exe")
        exe = f"{name}/Def Box 55.exe"
        if exe in files and open(built, "rb").read() != z.read(exe):
            problems.append("zipped exe differs from the current Release build")
        notices = f"{name}/licenses/THIRD-PARTY.txt"
        if notices in files:
            text = z.read(notices).decode("utf-8")
            for pkg in THIRD_PARTY:
                if f"== {pkg} " not in text:
                    problems.append(f"THIRD-PARTY.txt has no section for {pkg}")
        readme = f"{name}/README.md"
        if readme in files:  # every relative link in the README must work inside the zip too
            for link in re.findall(r"\]\(([^)#]+)\)", z.read(readme).decode("utf-8")):
                if not link.startswith("http") and f"{name}/{link}" not in files:
                    problems.append(f"README link broken inside the zip: {link}")
        # Both binaries must carry the C++ runtime inside (static CRT), so they run on a PC without
        # the Visual C++ Redistributable. A dynamic build imports these DLLs by name.
        for n in (exe, f"{name}/Def Box 55.vst3/Contents/x86_64-win/Def Box 55.vst3"):
            if n in files:
                data = z.read(n).lower()
                for dll in (b"vcruntime140.dll", b"vcruntime140_1.dll", b"msvcp140.dll"):
                    if dll in data:
                        problems.append(f"{n.split('/')[-1]} needs {dll.decode()} (install-dependent C++ runtime)")
if subprocess.run(["git", "check-ignore", "-q", "dist/" + name + ".zip"]).returncode != 0:
    problems.append("dist/ is not git-ignored")

for p in problems:
    print("FAIL", p)
print("DIST OK" if not problems else f"{len(problems)} PROBLEM(S)")
sys.exit(1 if problems else 0)
