"""Python mirror of the Def Box 55 voice models, used to fit their constants to the reference WAVs.

Usage (from the repo root):  python -P tools/voicefit.py <voice> [polarity]
  voice: kick | snare | snare3 | snare5 | rim | rim2 | hat  (snare5 and rim2 are the shipped models)
Prints the fitted parameters; port them by hand into src/engine/Voices.cpp and re-run
engine_tests + compare.py. Each model mirrors the C++ exactly (same xorshift noise, filters and
normalisation), so a fit transfers sample for sample. The VOICES start values are the last fits.
Needs numpy and scipy. Reference WAVs default to ../DR-55/samples_ref (set DEFBOX_REF to override).
Slow: differential evolution, roughly 1-6 minutes per voice.
"""
import sys
import numpy as np
from scipy.signal import lfilter
from scipy.optimize import minimize

import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare as C  # noqa: E402

SR = 44100
N = SR // 2
REF = os.environ.get("DEFBOX_REF", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "DR-55", "samples_ref"))
def xorshift_noise(n):
    out = np.empty(n); st = 0x9E3779B9
    for i in range(n):
        st ^= (st << 13) & 0xFFFFFFFF; st ^= st >> 17; st ^= (st << 5) & 0xFFFFFFFF
        v = st - (1 << 32) if st & 0x80000000 else st
        out[i] = np.float32(v) * np.float32(1.0 / 2147483648.0)
    return out
NOISE = xorshift_noise(N)
t = np.arange(N) / SR


def resonator(x, hz, tau_ms):
    r = np.exp(-1 / (tau_ms * 1e-3 * SR))
    return lfilter([1], [1, -2 * r * np.cos(2 * np.pi * hz / SR), r * r], x)


def biquad(x, kind, hz, q):
    w = 2 * np.pi * min(hz, 0.45 * SR) / SR
    c, al = np.cos(w), np.sin(w) / (2 * q)
    a0 = 1 + al
    if kind == "hp":
        b = [(1 + c) / 2 / a0, -(1 + c) / a0, (1 + c) / 2 / a0]
    elif kind == "lp":
        b = [(1 - c) / 2 / a0, (1 - c) / a0, (1 - c) / 2 / a0]
    else:
        b = [al / a0, 0, -al / a0]
    return lfilter(b, [1, -2 * c / a0, (1 - al) / a0], x)


def onepole_hp(x, tau_ms):
    rc = tau_ms * 1e-3
    a = rc / (rc + 1 / SR)
    return lfilter([a, -a], [1, -a], x)


def onepole_lp(x, hz):
    k = 1 - np.exp(-2 * np.pi * hz / SR)
    return lfilter([k], [1, -(1 - k)], x)


def gated_env(tau_ms, gate):
    e = np.exp(-t / (tau_ms * 1e-3))
    return np.maximum(0.0, (e - gate) / (1 - gate))


PULSE = (np.arange(N) < int(0.010 * SR)).astype(float)


def norm(x):
    return x / (np.max(np.abs(x)) + 1e-12)


def soft(x, drive):
    x = norm(x)
    return np.tanh(drive * x) / np.tanh(drive)


def thump(mix, hz):
    return mix * norm(onepole_lp(PULSE, hz))


def kick(p):
    f, tau, drive, click, th, thHz = p
    ring = resonator(onepole_hp(PULSE, 1.0), f, tau)
    return soft(norm(ring) + click * norm(onepole_hp(PULSE, 0.05)), drive) + thump(th, thHz)


def snare(p):
    f, ttau, tmix, hp, lp, ntau, gate, th, thHz = p
    tone = norm(resonator(np.maximum(0, onepole_hp(PULSE, 1.0)), f, ttau))
    noise = norm(biquad(biquad(biquad(NOISE, "hp", hp, 0.707), "hp", hp, 0.707), "lp", lp, 0.707) * gated_env(ntau, gate))
    return soft(tmix * tone + (1 - tmix) * noise, 0.7) + thump(th, thHz)


def snare2(p):
    f, ttau, tmix, hp, hpq, lp, ntau, gate, th, thHz, bf, btau, bmix = p
    edge = np.maximum(0, onepole_hp(PULSE, 1.0))
    tone = norm(resonator(edge, f, ttau)) + bmix * norm(resonator(edge, bf, btau))
    nz = biquad(biquad(biquad(NOISE, "hp", hp, hpq), "hp", hp, hpq), "lp", lp, 0.707)
    noise = norm(nz * gated_env(ntau, gate))
    return soft(tmix * norm(tone) + (1 - tmix) * noise, 0.7) + thump(th, thHz)


POL = 1.0


def snare3(p):
    f, ttau, tmix, hp, hpq, lp, ntau, gate, th, thLp, thTau, bf, btau, bmix = p
    edge = np.maximum(0, onepole_hp(PULSE, 1.0))
    tone = norm(resonator(edge, f, ttau)) + bmix * norm(resonator(edge, bf, btau))
    nz = biquad(biquad(biquad(NOISE, "hp", hp, hpq), "hp", hp, hpq), "lp", lp, 0.707)
    noise = norm(nz * gated_env(ntau, gate))
    # Trigger pulse through a coupling capacitor: kick on the rising edge, swing back on the falling edge.
    th_sig = POL * th * norm(onepole_hp(onepole_lp(PULSE, thLp), thTau))
    return soft(tmix * norm(tone) + (1 - tmix) * noise, 0.7) + th_sig


def snare5(p):
    (f, ttau, tmix, hp, hpq, lp, ntau, gate, th, thLp, thTau, bf, btau, bmix,
     fall, natk, crackHz, crackQ, crackMix, drive) = p
    e = onepole_hp(PULSE, 1.0)
    edge = np.maximum(0, e) - fall * np.minimum(0, e)  # falling edge rings too, scaled
    tone = norm(resonator(edge, f, ttau)) + bmix * norm(resonator(edge, bf, btau))
    crack = norm(biquad(np.maximum(0, e), "bp", crackHz, crackQ))
    nz = biquad(biquad(biquad(NOISE, "hp", hp, hpq), "hp", hp, hpq), "lp", lp, 0.707)
    attack = 1 - np.exp(-t / (natk * 1e-3))
    noise = norm(nz * gated_env(ntau, gate) * attack)
    th_sig = -th * norm(onepole_hp(onepole_lp(PULSE, thLp), thTau))
    core = tmix * norm(tone) + crackMix * crack + (1 - tmix) * noise
    return soft(core, drive) + th_sig


def rim2(p):
    f, tau, cmix, ctau, chp, th, thHz, bf, btau, bmix, catk, edgeLp = p
    edge = onepole_lp(np.maximum(0, onepole_hp(PULSE, 0.2)), edgeLp)  # softened strike
    ring = norm(resonator(edge, f, tau)) + bmix * norm(resonator(edge, bf, btau))
    click = norm(biquad(NOISE, "hp", chp, 0.707) * np.exp(-t / (ctau * 1e-3)) * (1 - np.exp(-t / (catk * 1e-3))))
    return soft(ring + cmix * click, 0.7) + thump(th, thHz)


def rim_attack(x):
    """Loudness every 0.5 ms for 6 ms from onset, and onset-to-peak time (ms)."""
    x = np.round(np.clip(norm(x), -1, 1) * 32767) / 32767
    a = np.abs(x); on = int(np.argmax(a > 0.05))
    env = [max(-60.0, 20 * np.log10(np.sqrt(np.mean(x[on + i * 22:on + i * 22 + 22] ** 2)) + 1e-9)) for i in range(12)]
    return np.array(env), (int(np.argmax(a)) - on) / 44.1


def rim(p):
    f, tau, cmix, ctau, chp, th, thHz, bf, btau, bmix = p
    edge = np.maximum(0, onepole_hp(PULSE, 0.2))
    ring = norm(resonator(edge, f, tau)) + bmix * norm(resonator(edge, bf, btau))
    click = norm(biquad(NOISE, "hp", chp, 0.707) * np.exp(-t / (ctau * 1e-3)))
    return soft(ring + cmix * click, 0.7) + thump(th, thHz)


def charged_env(atk_ms, tau_ms, gate):
    """VCA that charges while the 10 ms trigger pulse is high, then decays (the hat's Q12)."""
    n = int(0.010 * SR)
    e = np.empty(N)
    e[:n] = 1 - np.exp(-t[:n] / (atk_ms * 1e-3))
    e[n:] = e[n - 1] * np.exp(-(t[n:] - t[n - 1]) / (tau_ms * 1e-3))
    return np.maximum(0.0, (e - gate) / (1 - gate))


def hat(p):
    f, q, tau, gate, atk, th, thHz = p
    x = biquad(biquad(NOISE, "bp", f, q), "bp", f, q)
    return soft(x * charged_env(atk, tau, gate), 0.7) + thump(th, thHz)


VOICES = {
    "kick": (kick, [60.5, 16.5, 0.7, 0.05, 0.05, 40]),
    "snare": (snare, [319, 19, 0.5, 1500, 12000, 38, 0.05, 0.2, 200]),
    "snare2": (snare2, [319, 38, 0.2, 2000, 0.707, 15000, 36, 0.04, 0.3, 300, 180, 10, 0.5]),
    "snare3": (snare3, [322, 24, 0.55, 484, 0.25, 13570, 125, 0.4, 0.6, 150, 15, 222, 20, 0.4]),
    "snare5": (snare5, [318.6, 6.755, 1.423, 444.3, 0.234, 1.408e+04, 97, 0.3639, 0.3478, 190.3, 20.82, 340, 21.78, 0.04913, 1.628, 4.07, 865.7, 1.358, 0.08268, 0.2328]),
    "rim2": (rim2, [1350, 3.224, 1.158, 1.634, 339.9, 0.016, 5.252, 353, 4.073, 0.04463, 0.5, 3000]),
    "rim": (rim, [1358, 2.3, 0.6, 1.6, 480, 0.07, 22, 315, 8, 0.1]),
    "hat": (hat, [8720.8, 1.5867, 22.690, 0.064220, 2.6215, 0.0805, 34.78]),  # shipped (version C)
}


def measure_arr(x, band):
    x = np.round(np.clip(norm(x), -1, 1) * 32767) / 32767  # same 16-bit path as the WAV renders
    onset = int(np.argmax(np.abs(x) > 0.05))
    x = x[onset:]
    freqs, mag = C.spectrum(x, SR)
    in_band = (freqs >= band[0]) & (freqs <= band[1])
    return {"peak": freqs[in_band][np.argmax(mag[in_band])],
            "centroid": float(np.sum(freqs * mag) / np.sum(mag)),
            "d20": C.decay_ms(x, SR, -20), "d40": C.decay_ms(x, SR, -40),
            "bands": C.third_octave_db(freqs, mag)}


from scipy.signal import butter, sosfilt
TBANDS = [butter(4, 150, "low", fs=SR, output="sos"), butter(4, [150, 400], "band", fs=SR, output="sos"),
          butter(4, [400, 1000], "band", fs=SR, output="sos"), butter(4, [1000, 4000], "band", fs=SR, output="sos"),
          butter(4, 4000, "high", fs=SR, output="sos")]
TWIN = [(0, 5), (5, 10), (10, 20), (20, 40), (40, 80)]


HP20 = butter(2, 20, "high", fs=SR, output="sos")
HP2K = butter(4, 2000, "high", fs=SR, output="sos")


def band_env(x):
    x = np.round(np.clip(norm(x), -1, 1) * 32767) / 32767
    o = int(np.argmax(np.abs(x) > 0.05)); x = sosfilt(HP20, x[max(0, o - 20):])
    out = []
    for y in (x, sosfilt(HP2K, x)):
        n = int(0.005 * SR)
        out += [max(-60.0, 20 * np.log10(np.sqrt(np.mean(y[i:i + n] ** 2)) + 1e-9)) for i in range(0, int(0.15 * SR), n)]
    for sos in TBANDS:
        y = sosfilt(sos, x)
        out += [max(-60.0, 20 * np.log10(np.sqrt(np.mean(y[int(a * 44.1):int(b * 44.1)] ** 2)) + 1e-9)) for a, b in TWIN]
    return np.array(out)


ABANDS = [None, butter(4, 150, "low", fs=SR, output="sos"), butter(4, [150, 500], "band", fs=SR, output="sos"),
          butter(4, [500, 2000], "band", fs=SR, output="sos"), butter(4, [2000, 6000], "band", fs=SR, output="sos"),
          butter(4, 6000, "high", fs=SR, output="sos")]


def attack_env(x):
    x = np.round(np.clip(norm(x), -1, 1) * 32767) / 32767
    o = int(np.argmax(np.abs(x) > 0.05)); x = x[max(0, o - 44):]
    out = []
    for sos in ABANDS:
        y = x if sos is None else sosfilt(sos, x)
        out += [max(-60.0, 20 * np.log10(np.sqrt(np.mean(y[i:i + 44] ** 2)) + 1e-9)) for i in range(0, 44 * 16, 44)]
    a = np.abs(x[:44 * 12])
    return np.array(out), a.max() / np.sqrt(np.mean(x[44:44 * 11] ** 2))


def hit_balance(x):
    """Second hit (8-15 ms) relative to the first (0-7 ms), in dB."""
    x = norm(x); o = int(np.argmax(np.abs(x) > 0.05)); a = np.abs(x[o:])
    return 20 * np.log10(a[int(0.008 * SR):int(0.015 * SR)].max() / a[:int(0.007 * SR)].max())


def load_ref_wave(name):
    from scipy.io import wavfile
    _, x = wavfile.read(os.path.join(REF, C.PAIRS[name][0]))
    return x.astype(float)


def loss(name, x):
    key = name.rstrip('23456')
    ref_file, band = C.PAIRS[key]
    ref = REFS[key]
    m = measure_arr(x, band)
    dist = np.sqrt(np.mean((np.maximum(m["bands"], -60) - np.maximum(ref["bands"], -60)) ** 2))
    dec = abs(m["d20"] - ref["d20"]) / ref["d20"] + 0.5 * abs(m["d40"] - ref["d40"]) / ref["d40"]
    cen = abs(m["centroid"] - ref["centroid"]) / ref["centroid"]
    pk = abs(m["peak"] - ref["peak"]) / ref["peak"]
    spec = 0.0
    if name == "rim2":
        env, tpk = rim_attack(x)
        spec += 1.5 * np.sqrt(np.mean((env - REF_RIM_ENV) ** 2)) + 6.0 * abs(tpk - REF_RIM_TPK)
        spec += 4.0 * max(0.0, 5.5 - m["d20"]) + 4.0 * max(0.0, m["d20"] - 9.5)  # spec 5-10 ms
    if name == "snare5":
        spec += 3.0 * abs(hit_balance(x) - REF_HITS)
        ae, crest = attack_env(x)
        spec += 2.0 * np.sqrt(np.mean((ae - REF_ATK) ** 2)) + 3.0 * abs(crest - REF_CREST)
        spec += 1.5 * np.sqrt(np.mean((band_env(x) - REF_ENV) ** 2))
    if name == "snare3":
        spec += 2.0 * np.sqrt(np.mean((band_env(x) - REF_ENV) ** 2))
    if key == "snare":
        spec += 2.0 * max(0.0, 58.0 - m["d20"]) + 2.0 * max(0.0, m["d20"] - 95.0)
    return dist + 10 * dec + 10 * cen + 40 * pk + spec, dist, m


REF_ENV = None
REFS = {n: C.measure(os.path.join(REF, r), b) for n, (r, b) in C.PAIRS.items()}

REF_ENV = band_env(load_ref_wave("snare"))
REF_ATK, REF_CREST = attack_env(load_ref_wave("snare"))
REF_HITS = hit_balance(load_ref_wave("snare"))
REF_RIM_ENV, REF_RIM_TPK = rim_attack(load_ref_wave("rim"))

if __name__ == "__main__":
    if len(sys.argv) > 2:
        POL = float(sys.argv[2])
        sys.argv = sys.argv[:2]
    for name in sys.argv[1:] or VOICES:
        fn, p0 = VOICES[name]
        p0 = np.array(p0, float)

        def obj(z):
            p = p0 * np.exp(z)  # positive, scale-free search
            try:
                return loss(name, fn(p))[0]
            except Exception:
                return 1e9

        from scipy.optimize import differential_evolution
        best = differential_evolution(obj, [(-0.04, 0.04)] + [(-1.5, 1.5)] * (len(p0) - 1), maxiter=100, popsize=8, seed=0,
                                      tol=1e-4, polish=False, x0=np.zeros(len(p0)))
        p = p0 * np.exp(best.x)
        total, dist, m = loss(name, fn(p))
        r = REFS[name.rstrip('23456')]
        print(f"{name}: dist {dist:.1f} dB | centroid {m['centroid']:.0f}/{r['centroid']:.0f} | "
              f"d20 {m['d20']:.1f}/{r['d20']:.1f} | d40 {m['d40']:.1f}/{r['d40']:.1f} | peak {m['peak']:.0f}")
        print("   params:", ", ".join(f"{v:.4g}" for v in p))
