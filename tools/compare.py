"""Compare rendered Def Box 55 hits with the reference recordings.

Usage: python -P tools/compare.py <renders_dir> <reference_dir>
Renders come from engine_tests (build/renders/*.wav); references are DR55*.WAV.
"""
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

PAIRS = {  # render name -> (reference file, tonal band Hz)
    "kick": ("DR55KICK.WAV", (30, 120)),
    "snare": ("DR55SNAR.WAV", (200, 500)),
    "rim": ("DR55RIM.WAV", (800, 2500)),
    "hat": ("DR55HAT.WAV", (5000, 12000)),
}


def load(path):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)
    x /= np.max(np.abs(x)) or 1.0
    onset = int(np.argmax(np.abs(x) > 0.05))
    return sr, x[onset:]


def decay_ms(x, sr, db):
    above = np.nonzero(np.abs(x) > 10 ** (db / 20))[0]
    return 1000.0 * above[-1] / sr if len(above) else 0.0


def spectrum(x, sr):
    n = 1 << 16
    mag = np.abs(np.fft.rfft(x * np.hanning(len(x)), n))
    return np.fft.rfftfreq(n, 1 / sr), mag


def third_octave_db(freqs, mag):
    centres = 1000.0 * 2.0 ** (np.arange(-14, 13) / 3.0)  # ~62 Hz .. 16 kHz
    centres = centres[(centres >= 50) & (centres <= 16000)]
    levels = []
    for c in centres:
        band = (freqs >= c / 2 ** (1 / 6)) & (freqs < c * 2 ** (1 / 6))
        levels.append(10 * np.log10(np.sum(mag[band] ** 2) + 1e-20))
    levels = np.array(levels)
    return levels - levels.max()


def measure(path, band):
    sr, x = load(path)
    freqs, mag = spectrum(x, sr)
    in_band = (freqs >= band[0]) & (freqs <= band[1])
    return {
        "peak": freqs[in_band][np.argmax(mag[in_band])],
        "centroid": float(np.sum(freqs * mag) / np.sum(mag)),
        "d20": decay_ms(x, sr, -20),
        "d40": decay_ms(x, sr, -40),
        "bands": third_octave_db(freqs, mag),
    }


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    renders, refs = Path(sys.argv[1]), Path(sys.argv[2])
    print(f"{'voice':6} {'peak Hz':>15} {'centroid Hz':>15} {'-20dB ms':>13} {'-40dB ms':>13} {'band dist dB':>12}")
    print(f"{'':6} {'ours / ref':>15} {'ours / ref':>15} {'ours / ref':>13} {'ours / ref':>13}")
    for name, (ref_name, band) in PAIRS.items():
        ours, ref = measure(renders / f"{name}.wav", band), measure(refs / ref_name, band)
        dist = float(np.sqrt(np.mean((np.maximum(ours["bands"], -60) - np.maximum(ref["bands"], -60)) ** 2)))
        print(f"{name:6} {ours['peak']:7.0f}/{ref['peak']:<7.0f} {ours['centroid']:7.0f}/{ref['centroid']:<7.0f} "
              f"{ours['d20']:6.1f}/{ref['d20']:<6.1f} {ours['d40']:6.1f}/{ref['d40']:<6.1f} {dist:12.1f}")


if __name__ == "__main__":
    main()
