"""Renders the samples of the "Ferrofluid" neurofunk demo (assets/neuro/*.wav). All sound is synthesised here; no third-party audio.

Recipes: layered drums, five resampled neuro basses (one render per note), sub, pad chords, riser, impact and glitch effects.
Run:  python tools/render_neuro_samples.py [outdir]      (needs numpy only; about two minutes)
Everything is rendered at 96 kHz and brought down to 48 kHz. Noise is seeded, so a run repeats exactly.
"""
import os
import sys
import wave
import numpy as np

SR = 96000          # render rate
OUT_SR = 48000      # sample rate of the files
TAU = 2 * np.pi
rng = np.random.default_rng(174)


# ----------------------------------------------------------------------------------------------------------------- basics
def secs(s):
    return np.arange(int(round(s * SR))) / SR


def db(x):
    return 10.0 ** (x / 20.0)


def noise(n):
    return rng.uniform(-1.0, 1.0, n)


def peak(x):
    return float(np.max(np.abs(x))) + 1e-12


def norm(x, level_db=-6.0):
    return x * (db(level_db) / peak(x))


def sat(x, drive_db):
    g = db(drive_db)
    return np.tanh(g * x) / np.tanh(g)


def nodc(x):
    return filt(x, 'hp', 20.0, 0.7071)


def expenv(t, tau, attack=0.0003):
    return (1.0 - np.exp(-t / max(attack, 1e-6))) * np.exp(-t / tau)


def fade(x, ms_in=0.0, ms_out=5.0):
    x = x.copy()
    ni, no = int(ms_in * SR / 1000), int(ms_out * SR / 1000)
    if ni > 1:
        x[..., :ni] *= np.linspace(0, 1, ni)
    if no > 1:
        x[..., -no:] *= np.linspace(1, 0, no) ** 1.5
    return x


def logcurve(t, ms, values):
    return np.exp(np.interp(t * 1000.0, ms, np.log(values)))


# ----------------------------------------------------------------------------------------------------------- static filters
def coeffs(kind, f, q=0.7071, gain=0.0):
    w = TAU * min(f, SR * 0.45) / SR
    c, s = np.cos(w), np.sin(w)
    al = s / (2 * q)
    A = 10 ** (gain / 40.0)
    if kind == 'lp':
        b = [(1 - c) / 2, 1 - c, (1 - c) / 2]; a = [1 + al, -2 * c, 1 - al]
    elif kind == 'hp':
        b = [(1 + c) / 2, -(1 + c), (1 + c) / 2]; a = [1 + al, -2 * c, 1 - al]
    elif kind == 'bp':
        b = [al, 0, -al]; a = [1 + al, -2 * c, 1 - al]
    elif kind == 'notch':
        b = [1, -2 * c, 1]; a = [1 + al, -2 * c, 1 - al]
    elif kind == 'peak':
        b = [1 + al * A, -2 * c, 1 - al * A]; a = [1 + al / A, -2 * c, 1 - al / A]
    elif kind == 'hs':
        sq = 2 * np.sqrt(A) * al
        b = [A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq)]
        a = [(A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq]
    elif kind == 'ap':
        b = [1 - al, -2 * c, 1 + al]; a = [1 + al, -2 * c, 1 - al]
    else:
        raise ValueError(kind)
    return b, a


def apply_response(x, sections):
    """sections: list of (b, a); applied through the frequency domain (the exact response of the biquads)."""
    n = x.shape[-1]
    m = 1 << int(np.ceil(np.log2(n + SR // 2)))
    z = np.exp(-1j * TAU * np.arange(m // 2 + 1) / m)
    h = np.ones(m // 2 + 1, complex)
    for b, a in sections:
        h *= (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)
    return np.fft.irfft(np.fft.rfft(x, m) * h, m)[..., :n]


def filt(x, kind, f, q=0.7071, gain=0.0):
    return apply_response(x, [coeffs(kind, f, q, gain)])


def hp4(x, f):
    return apply_response(x, [coeffs('hp', f, 0.5412), coeffs('hp', f, 1.3066)])


def lp4(x, f):
    return apply_response(x, [coeffs('lp', f, 0.5412), coeffs('lp', f, 1.3066)])


def eq(x, *bands):
    """bands: (kind, freq, q, gain)"""
    return apply_response(x, [coeffs(*b) for b in bands])


def split(x, *edges):
    """Zero-phase Linkwitz-Riley shaped bands that add up to the input."""
    n = x.shape[-1]
    m = 1 << int(np.ceil(np.log2(n + SR // 4)))
    f = np.fft.rfftfreq(m, 1 / SR)
    X = np.fft.rfft(x, m)
    out, rest = [], np.ones_like(f)
    for fc in edges:
        low = 1.0 / (1.0 + (f / fc) ** 4)
        out.append(np.fft.irfft(X * rest * low, m)[..., :n])
        rest = rest * (1.0 - low)
    out.append(np.fft.irfft(X * rest, m)[..., :n])
    return out


# --------------------------------------------------------------------------------------------------------- moving filters
def svf(x, cutoff, q, mode):
    """State variable filter with a cutoff per sample. mode: lp, bp (unity peak), hp, notch."""
    n = len(x)
    cut = np.broadcast_to(np.asarray(cutoff, float), (n,))
    g = np.tan(np.pi * np.minimum(cut, SR * 0.45) / SR)
    k = 1.0 / q
    a1 = 1.0 / (1.0 + g * (g + k))
    a2 = g * a1
    a3 = g * a2
    xs, A1, A2, A3 = x.tolist(), a1.tolist(), a2.tolist(), a3.tolist()
    v1o, v2o = [0.0] * n, [0.0] * n
    s1 = s2 = 0.0
    for i in range(n):
        v3 = xs[i] - s2
        v1 = A1[i] * s1 + A2[i] * v3
        v2 = s2 + A2[i] * s1 + A3[i] * v3
        s1 = 2 * v1 - s1
        s2 = 2 * v2 - s2
        v1o[i], v2o[i] = v1, v2
    bp, lp = np.array(v1o), np.array(v2o)
    if mode == 'lp':
        return lp
    if mode == 'bp':
        return bp * k
    if mode == 'notch':
        return x - k * bp
    return x - k * bp - lp


def phaser(x, centre, stages, feedback, wet):
    n = len(x)
    t = np.tan(np.pi * np.minimum(centre, SR * 0.45) / SR)
    c = ((t - 1.0) / (t + 1.0)).tolist()
    xs = x.tolist()
    out = [0.0] * n
    xm, ym = [0.0] * stages, [0.0] * stages
    last = 0.0
    for i in range(n):
        v = xs[i] + feedback * last
        a = c[i]
        for s in range(stages):
            y = a * v + xm[s] - a * ym[s]
            xm[s], ym[s] = v, y
            v = y
        last = v
        out[i] = xs[i] * (1 - wet) + v * wet
    return np.array(out)


def comb(x, delay_ms, feedback, lp=6500.0):
    n = len(x)
    d = (np.asarray(delay_ms) * SR / 1000.0).tolist()
    xs = x.tolist()
    y = [0.0] * n
    k = 1.0 - np.exp(-TAU * lp / SR)
    z = 0.0
    for i in range(n):
        p = i - d[i]
        v = 0.0
        if p >= 0:
            j = int(p)
            f = p - j
            v = y[j] * (1 - f) + y[min(j + 1, i - 1) if i > 0 else 0] * f
        z += k * (v - z)
        y[i] = xs[i] + feedback * z
    return np.array(y)


def compress(x, threshold_db, ratio, attack_ms, release_ms):
    mono = np.abs(x) if x.ndim == 1 else np.max(np.abs(x), axis=0)
    ac = np.exp(-1.0 / (attack_ms * SR / 1000.0))
    rc = np.exp(-1.0 / (release_ms * SR / 1000.0))
    e = 0.0
    env = [0.0] * len(mono)
    for i, v in enumerate(mono.tolist()):
        c = ac if v > e else rc
        e = c * e + (1 - c) * v
        env[i] = e
    level = 20 * np.log10(np.array(env) + 1e-9)
    over = np.maximum(level - threshold_db, 0.0)
    return x * db(-over * (1 - 1 / ratio))


# -------------------------------------------------------------------------------------------------------------- sources
def phase_of(f, n=None, start=0.0):
    """Phase (radians) of an oscillator whose frequency may move."""
    f = np.broadcast_to(np.asarray(f, float), (n,)) if n else np.asarray(f, float)
    return TAU * (np.cumsum(f) / SR + start) - TAU * f[0] / SR


def saw(f, n, start=0.0):
    """Band-limited saw: polyBLEP at the render rate."""
    f = np.broadcast_to(np.asarray(f, float), (n,))
    dt = f / SR
    p = (np.cumsum(dt) - dt[0] + start) % 1.0
    y = 2 * p - 1
    m = p < dt
    u = p[m] / dt[m]
    y[m] -= u + u - u * u - 1
    m = p > 1 - dt
    u = (p[m] - 1) / dt[m]
    y[m] -= u * u + u + u + 1
    return y


def square(f, n, start=0.0, width=0.5):
    return 0.5 * (saw(f, n, start) - saw(f, n, start + width))


def triangle(f, n, start=0.0):
    p = phase_of(f, n, start)
    return 2 / np.pi * np.arcsin(np.sin(p))


def fm(fc, fmod, index, n):
    return np.sin(phase_of(fc, n) + index * np.sin(phase_of(fmod, n)))


# ------------------------------------------------------------------------------------------------------- stereo and output
def st(x):
    return np.vstack([x, x])


def width(x, w):
    m = (x[0] + x[1]) / 2
    s = (x[0] - x[1]) / 2 * w
    return np.vstack([m + s, m - s])


def reverb(x, rt60, predelay_ms, hp, lp, wet, early=(), tail=0.0):
    """Convolution with a made-up room: decaying noise, a few early reflections."""
    n = int(rt60 * SR)
    t = np.arange(n) / SR
    out_len = x.shape[-1] + int(tail * SR)
    dry = np.zeros((2, out_len))
    xx = x if x.ndim == 2 else st(x)
    dry[:, :xx.shape[1]] = xx
    res = []
    pre = int(predelay_ms * SR / 1000)
    for c in range(2):
        ir = noise(n) * np.exp(-6.9 * t / rt60)
        ir = np.concatenate([np.zeros(pre), ir])
        for k, e in enumerate(early):
            j = int(e * SR / 1000) + c * 37
            ir[j] += 6.0 * (0.8 ** k)
        ir = lp4(hp4(ir, hp), lp)
        ir /= np.sqrt(np.sum(ir ** 2)) + 1e-9
        m = 1 << int(np.ceil(np.log2(out_len + len(ir))))
        res.append(np.fft.irfft(np.fft.rfft(dry[c], m) * np.fft.rfft(ir, m), m)[:out_len])
    return dry * (1 - wet) + np.vstack(res) * wet


def decimate(x):
    """96 kHz -> 48 kHz with an ideal low-pass."""
    n = x.shape[-1]
    m = n + (n % 2) + 4096
    X = np.fft.rfft(x, m)
    f = np.fft.rfftfreq(m, 1 / SR)
    X *= np.clip((23500 - f) / 1500.0, 0, 1)
    half = np.fft.irfft(X[..., :m // 4 + 1], m // 2) * 0.5
    return half[..., :n // 2]


def soft_limit(x, ceiling_db=-0.5):
    c = db(ceiling_db)
    knee = 0.75 * c
    a = np.abs(x)
    over = a > knee
    y = x.copy()
    y[over] = np.sign(x[over]) * (knee + (c - knee) * np.tanh((a[over] - knee) / (c - knee)))
    return y


def to_peak(x, level_db):
    return x * (db(level_db) / peak(x))


def to_rms(x, level_db, start_ms, length_ms):
    a, b = int(start_ms * SR / 1000), int((start_ms + length_ms) * SR / 1000)
    for _ in range(3):
        r = np.sqrt(np.mean(x[..., a:b] ** 2)) + 1e-12
        x = soft_limit(x * db(level_db) / r)
    return x


files = {}


def save(name, x):
    y = decimate(x)
    if y.ndim == 1:
        y = y[None, :]
    y = np.clip(y, -1, 1)
    dither = (rng.random(y.shape) - rng.random(y.shape)) / 32768.0
    pcm = (np.clip(y + dither, -1, 1) * 32767).astype('<i2')
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(y.shape[0])
        w.setsampwidth(2)
        w.setframerate(OUT_SR)
        w.writeframes(pcm.T.tobytes())
    files[name] = y


# ================================================================================================================= drums
def kick(var=0, ghost=False):
    t = secs(0.18)
    n = len(t)
    tune = 1.0 + 0.004 * (var % 4 - 1.5) if var else 1.0
    f = (49 + 105 * np.exp(-t / 0.009) + 60 * np.exp(-t / 0.0015)) * tune
    p = phase_of(f)
    a = (1 - np.exp(-t / 0.0004)) * np.exp(-t / (0.020 if ghost else 0.032))
    body = (0.9 * np.sin(p) + 0.1 * np.sin(2 * p)) * a
    body = hp4(body, 27)
    body = sat(body, 4)
    body = eq(body, ('peak', 57, 0.9, 2), ('peak', 190, 1.4, -3))
    ref = peak(body)
    fp = 110 * (310 / 110) ** (1 - np.minimum(t / 0.024, 1)) * tune
    punch = np.sin(phase_of(fp)) * expenv(t, 0.011, 0.0002)
    punch = lp4(hp4(sat(punch, 8), 90), 450)
    punch = to_peak(punch, 0) * ref * db(-10)
    click = (0.7 * noise(n) + 0.3 * np.sin(TAU * 2800 * t)) * expenv(t, 0.0028, 0.0001)
    click = lp4(hp4(click, 1800), 6500)
    click = to_peak(click, 0) * ref * db(-16)
    thump = np.sin(phase_of(np.full(n, 120.0 * tune))) * expenv(t, 0.018, 0.0005) * ref * db(-8)
    x = body * (db(-3) if ghost else 1) + punch + thump + click
    x = eq(x, ('peak', 320, 1.3, -2), ('peak', 2800, 0.8, 2))
    x = sat(to_peak(x, 0), 3)
    x = soft_limit(to_peak(x, 1.8), -0.2)
    return to_peak(fade(x, 0, 12), -2.0)


def snare(var=0, ghost=False):
    t = secs(0.22)
    n = len(t)
    short = 0.55 if ghost else 1.0
    body = np.zeros(n)
    for f1, f0, tau, lv in ((190, 280, 0.037, 0), (335, 420, 0.021, -9), (510, 620, 0.012, -15)):
        f = f1 + (f0 - f1) * np.exp(-t / 0.004)
        body += np.sin(phase_of(f * (1 + 0.003 * var))) * expenv(t, tau * short) * db(lv)
    body = sat(to_peak(body, 0), 5)
    if ghost:
        body *= db(-5)
    cn = noise(n)
    cenv = np.where(t < 0.007, 1 - np.exp(-t / 0.00015), np.exp(-(t - 0.007) / (0.017 * short)))
    crack = filt(cn, 'bp', 950, 0.8) * db(-5) + filt(cn, 'bp', 2600, 0.9) + filt(cn, 'bp', 5700, 1.0) * db(-4)
    crack = sat(to_peak(crack * cenv, 0), 7) * (1 - 0.25 * (0.5 + 0.5 * np.sin(TAU * 170 * t)))
    modes = np.zeros(n)
    local = np.random.default_rng(1205 + var)
    for k, f in enumerate((356, 443, 587, 702, 877, 1093, 1318, 1699, 2111, 2683, 3347, 4177)):
        tau = local.uniform(0.008, 0.035) * short
        modes += np.sin(TAU * f * (1 + local.uniform(-0.006, 0.006)) * t + local.uniform(0, TAU)) * expenv(t, tau, 0.0004) * db(-0.6 * k)
    common = noise(n)
    wires = []
    for c in range(2):
        src = 0.8 * common + 0.2 * noise(n)
        w = np.zeros(n)
        for f, q, lv in ((820, 2.0, -7), (1470, 3.2, -4), (2380, 2.5, 0), (4120, 2.0, -2), (6800, 1.5, -5)):
            w += filt(src, 'bp', f, q) * db(lv)
        wires.append(hp4(w * expenv(t, 0.045 * short, 0.0015), 650))
    wires = np.vstack(wires)
    wires = to_peak(wires, 0)
    side = hp4((wires[0] - wires[1]) / 2, 700)
    mid = (wires[0] + wires[1]) / 2
    wires = np.vstack([mid + side, mid - side])
    stick = (0.4 * np.sin(TAU * 1900 * t) * np.exp(-t / 0.0012) + 0.6 * hp4(noise(n), 3000) * np.exp(-t / 0.0025))
    stick = to_peak(stick, 0)
    mono = to_peak(body, 0) + to_peak(crack, 0) * db(-2) + stick * db(-12) + to_peak(modes, 0) * db(-8)
    dry = mono.copy()
    for ms, lv in ((2.3, -16), (5.7, -19), (9.1, -23)):
        k = int(ms * SR / 1000)
        mono[k:] += dry[:-k] * db(lv)
    x = st(mono) + wires * db(-5)
    x = hp4(x, 180 if ghost else 100)
    x = eq(x, ('peak', 195, 1.2, 2.5), ('peak', 500, 1.4, -3), ('peak', 2400, 0.9, 2), ('hs', 5000, 0.7071, 2.0), ('lp', 12500, 0.7071, 0))
    x = to_peak(x, -3)
    x = compress(x, -15, 3.0, 12, 45)
    x = sat(to_peak(x, 0), 7)                    # dense: the neuro snare is nearly a block
    x = soft_limit(to_peak(x, 3.0), -0.2)
    return to_peak(fade(x, 0, 15), -1.0)


def osc_bank(n, cents=0.0):
    k = 2 ** (cents / 1200)
    return sum(square(f * k, n, rng.random()) for f in (421, 613, 839, 1171, 1543, 2281)) / 3.0


def hat(tau, cents):
    t = secs(0.065)
    n = len(t)
    src = 0.35 * osc_bank(n, cents) + 0.65 * noise(n)
    src = 0.7 * src + 0.3 * src * np.sin(TAU * 3170 * t)
    x = hp4(src, 5600)
    x = x + filt(x, 'bp', 9200, 0.7) * db(-6)
    x = sat(to_peak(x, 0), 2)
    x = filt(x, 'lp', 16000) * expenv(t, tau, 0.00025)
    return to_peak(fade(x, 0, 5), -10)


def open_hat():
    t = secs(0.34)
    n = len(t)
    out = []
    bank = osc_bank(n)
    metal = fm(3100, 4170, 2.1, n)
    for c in range(2):
        x = 0.5 * noise(n) + 0.35 * bank + 0.15 * metal
        x = hp4(x, 4700)
        x = eq(x, ('peak', 8800, 0.8, 2), ('lp', 16000, 0.7071, 0))
        x = sat(to_peak(x, 0), 3)
        out.append(x)
    x = width(np.vstack(out), 0.9)
    x *= (1 - np.exp(-t / 0.0005)) * (0.65 * np.exp(-t / 0.035) + 0.35 * np.exp(-t / 0.095))
    return to_peak(fade(x, 0, 20), -8)


def ride():
    t = secs(0.65)
    n = len(t)
    out = []
    for c in range(2):
        x = np.zeros(n)
        for f, lv, tau in ((2130, 0, .21), (2871, -2, .16), (3617, -3, .19), (4879, -5, .13), (5933, -4, .11),
                           (7289, -6, .085), (8911, -8, .065), (11431, -12, .045)):
            x += np.sin(TAU * f * (1 + 0.0015 * (c - 0.5)) * t + rng.random() * TAU) * np.exp(-t / tau) * db(lv)
        x = x / 3 + noise(n) * db(-12) * np.exp(-t / 0.07)
        x *= 1 - np.exp(-t / 0.0007)
        x = hp4(x, 1900)
        x = filt(x, 'peak', 3800, 1.6, -3)
        out.append(sat(to_peak(x, 0), 1.5))
    return to_peak(fade(width(np.vstack(out), 1.2), 0, 60), -13)


def shaker():
    t = secs(0.11)
    n = len(t)
    env = np.zeros(n)
    for start, dur, lv in ((0, 18, -4), (12, 30, 0), (36, 45, -6)):
        a, m = int(start * SR / 1000), int(dur * SR / 1000)
        env[a:a + m] += np.hanning(m) * db(lv)
    x = lp4(hp4(noise(n), 4200), 12000) * env * (1 - 0.15 * (0.5 + 0.5 * np.sin(TAU * 73 * t)))
    return to_peak(x, -13)


# =============================================================================================================== basses
BASS_LEN = 0.85                       # the time the recipes' movement curves are written for
LENGTHS = {'s': 0.19, 'l': 0.56}      # a render for short notes (1-2 steps) and one for long notes (3-6 steps)
BASS_NOTES = {'F': 41, 'G': 43, 'Ab': 44, 'Bb': 46, 'C': 48, 'Db': 49, 'Eb': 51}   # the octave above the sub


def hz(note):
    return 440.0 * 2 ** ((note - 69) / 12.0)


def bands(x_l, lowmid_drive, mid_fn, high_fn):
    """Split at 110 / 350 / 2500 Hz: nothing below 110 (the sub owns it), mono low-mid, the other two as the bass wants."""
    _, lm, mid, high = split(x_l, 110, 350, 2500)
    lm = sat(norm(lm, -6), lowmid_drive) * (peak(lm) / db(-6)) * 2.0 ** 0
    lm = compress(lm, -14, 2.0, 8, 50)
    return st(lm) + mid_fn(mid) + high_fn(high)


def keep(y, like):
    """Back to the level `like` had (saturation must not change the balance of a band)."""
    return y * (np.sqrt(np.mean(like ** 2)) / (np.sqrt(np.mean(y ** 2)) + 1e-12))


def envelope(x, attack_ms, release_ms):
    mono = np.max(np.abs(x), axis=0) if x.ndim == 2 else np.abs(x)
    ac, rc = np.exp(-1.0 / (attack_ms * SR / 1000.0)), np.exp(-1.0 / (release_ms * SR / 1000.0))
    e = 0.0
    out = [0.0] * len(mono)
    for i, v in enumerate(mono.tolist()):
        c = ac if v > e else rc
        e = c * e + (1 - c) * v
        out[i] = e
    return np.array(out)


def ott(x, amount, tilt=(0.0, 0.0, 0.0)):
    """Multiband squash: every band is pulled up and down towards its own level, so quiet harmonics come forward (the neuro "grit")."""
    out = np.zeros_like(x)
    for k, band in enumerate(split(x, 600, 3000)):
        env = envelope(band, 2.0, 45.0) + 1e-6
        target = np.sqrt(np.mean(x ** 2)) * db((-1.0, -5.0, -10.0)[k] + tilt[k])
        gain = np.clip((target / env) ** 0.65, db(-18), db(4))
        out += band * gain
    return (1 - amount) * x + amount * keep(out, x) * 1.0


def grit(x, level_db, drive_db=18):
    """A hot copy of the middle, only its top kept, mixed underneath: presence that moves with the sound."""
    mid = split(x, 700, 5000)[1]
    hot = sat(norm(mid, -3), drive_db)
    hot = lp4(hp4(hot, 1800), 7500)
    return x + hot * (np.sqrt(np.mean(x ** 2)) / (np.sqrt(np.mean(hot ** 2)) + 1e-12)) * db(level_db)


def finish(y, amount, grit_db, wide):
    """The last stage every bass goes through: grit, multiband squash, stereo above 900 Hz, nothing below 100 Hz."""
    y = np.vstack([grit(y[0], grit_db), grit(y[1], grit_db)])
    y = ott(y, amount)
    low, high = split(y, 900)
    l = filt(filt(high[0], 'ap', 1400, 0.9), 'ap', 4200, 1.1)
    r = filt(filt(high[1], 'ap', 2300, 0.9), 'ap', 6500, 1.1)
    mono_low = (low[0] + low[1]) / 2
    y = st(mono_low) + width(np.vstack([l, r]), wide)
    y = eq(y, ('peak', 145, 0.9, 2.5), ('peak', 1600, 0.8, 3.0), ('hs', 3200, 0.7071, 10.0))          # presence: the movement has to cut through the drums
    return hp4(y, 100)


def widen(x, w, f1=3100, f2=4900):
    l = filt(x, 'ap', f1, 0.8)
    r = filt(x, 'ap', f2, 0.8)
    return width(np.vstack([l, r]), w)


def bass_reese(note, length):
    t = secs(length)
    n = len(t)
    k = length / BASS_LEN          # the movement is squeezed into the note
    f = hz(note)
    x = (saw(f * 2 ** (-17 / 1200), n, 0.0) * db(-3) + saw(f, n, 0.33) * db(-5) + saw(f * 2 ** (17 / 1200), n, 0.67) * db(-3))
    idx = np.interp(t / k, [0, 0.42, 0.85], [0.8, 2.2, 0.6])
    x = x + fm(f, 2 * f, idx, n) * db(-9)
    x = norm(x)
    x = sat(lp4(x, 4200), 9)
    x = norm(filt(x, 'notch', 380, 2.3))
    ms = [v * k for v in (0, 85, 172, 345, 517, 689, 850)]
    lpc = logcurve(t, ms, [450, 1250, 2300, 740, 1900, 580, 350])
    nc = logcurve(t, ms, [320, 650, 1100, 410, 780, 260, 200])
    x = svf(x, lpc, 1.7, 'lp')
    x = svf(x, nc, 3.5, 'notch')
    centre = np.exp(np.log(670) + np.log(1800 / 250) / 2 * np.sin(TAU * 2.9 * t - np.pi / 2))
    x = norm(phaser(x, centre, 4, 0.24, 0.35))

    def mid(m):
        d = norm(m)
        y = 0.75 * sat(d, 11) + 0.25 * d
        y = compress(y, -12, 3.0, 5, 48)
        return st(keep(y, m))

    def high(h):
        return widen(keep(sat(norm(h), 3), h), 1.25)

    y = bands(x, 5, mid, high)
    y = eq(y, ('peak', 245, 0.9, 2), ('peak', 510, 1.7, -3), ('peak', 1550, 0.8, 2), ('lp', 9800, 0.7071, 0))
    y = finish(y, 0.25, -15, 1.2)
    return to_rms(fade(y, 2, 10), -11.0, 20, 1000 * length - 40)


def bass_growl(note, length):
    t = secs(length)
    n = len(t)
    k = length / BASS_LEN          # the movement is squeezed into the note
    f = hz(note)
    ms = [v * k for v in (0, 35, 120, 230, 420, 620, 850)]
    ia = np.interp(t * 1000, ms, [0.7, 5.2, 3.6, 6.4, 2.2, 4.8, 0.8])
    ib = np.interp(t * 1000, ms, [0.5, 2.8, 1.9, 4.1, 1.4, 2.9, 0.5])
    x = 0.65 * fm(f, 2 * f, ia, n) + 0.35 * fm(2 * f, 3 * f, ib, n)
    x = lp4(hp4(hp4(x, 75), 180), 5000)
    x = norm(x, -1)
    x = np.tanh(3.2 * x + 0.12) - np.tanh(0.12)
    x = norm(nodc(x))
    ms = [v * k for v in (0, 86, 172, 345, 517, 850)]
    y = (svf(x, logcurve(t, ms, [290, 620, 430, 780, 350, 250]), 2.1, 'bp')
         + svf(x, logcurve(t, ms, [740, 1350, 950, 1800, 820, 650]), 3.4, 'bp') * db(-2)
         + svf(x, logcurve(t, ms, [1700, 3100, 2300, 3800, 1900, 1400]), 2.0, 'bp') * db(-6))
    x = 0.7 * norm(y) + 0.3 * x
    x = norm(x * (1 - 0.18 * (0.5 + 0.5 * np.sin(TAU * 23 * t))))

    def mid(m):
        d = 0.75 * sat(norm(m), 12) + 0.25 * norm(m) * 0.8
        clip = np.clip(norm(d, 0) * 1.25, -0.78, 0.78) * peak(d)
        return st(keep(0.65 * d + 0.35 * clip, m))

    def high(h):
        return widen(keep(sat(norm(h), 2), h), 1.2)

    y = bands(x, 4, mid, high)
    y = eq(y, ('peak', 210, 1.1, 2), ('peak', 720, 1.8, -3), ('peak', 1600, 1.0, 3), ('peak', 4200, 2.0, -2), ('lp', 10000, 0.7071, 0))
    y = finish(y, 0.25, -15, 1.2)
    return to_rms(fade(y, 2, 10), -10.0, 20, 1000 * length - 40)


def bass_vowel(note, length):
    t = secs(length)
    n = len(t)
    k = length / BASS_LEN          # the movement is squeezed into the note
    f = hz(note)
    pw = 0.5 + 0.18 * np.sin(TAU * 2.9 * t)
    pulse = 0.5 * (saw(f, n) - saw(f, n, pw))
    idx = np.interp(t / k, [0, 0.42, 0.85], [1.2, 3.5, 1.0])
    x = saw(f, n) + pulse * 2 * db(-5) + fm(f, 3 * f, idx, n) * db(-8)
    x = lp4(norm(x), 6500)
    x = norm(hp4(sat(x, 8), 90))
    V = {'OO': (300, 870, 2240), 'AH': (750, 1180, 2650), 'EE': (290, 2290, 3010), 'OH': (430, 820, 2500)}
    seq = ['OO', 'AH', 'EE', 'AH', 'OH', 'EE', 'OO']
    ms = [v * k for v in (0, 86, 172, 345, 517, 689, 850)]
    curves = [logcurve(t, ms, [V[v][k] for v in seq]) for k in range(3)]

    def formants(src, qk):
        y = sum(svf(src, curves[k], q * qk, 'bp') * db(g) for k, (q, g) in enumerate(((4.0, 0), (6.0, -2), (7.0, -7))))
        return norm(y)

    y = formants(x, 1.0) + x * db(-9)
    y = svf(y, 1025 + 450 * np.sin(TAU * 2.9 * t), 2.0, 'notch')
    y = norm(hp4(sat(norm(y), 10), 95))
    y = norm(0.65 * y + 0.35 * formants(y, 0.6))

    def mid(m):
        d = compress(sat(norm(m), 6), -12, 3.0, 5, 50)
        return st(keep(d, m))

    def high(h):
        return widen(keep(sat(norm(h), 2), h), 1.3)

    y = bands(y, 4, mid, high)
    y = eq(y, ('peak', 260, 1.0, 2), ('peak', 950, 2.0, -2), ('peak', 2200, 1.0, 2), ('lp', 9200, 0.7071, 0))
    y = finish(y, 0.25, -15, 1.25)
    return to_rms(fade(y, 2, 10), -11.5, 20, 1000 * length - 40)


def bass_comb(note, length):
    t = secs(length)
    n = len(t)
    k = length / BASS_LEN          # the movement is squeezed into the note
    f = hz(note)
    idx = np.interp(t * 1000 / k, [0, 45, 172, 345, 689, 850], [1.1, 6.5, 4.2, 7.0, 2.5, 0.8])
    x = fm(f, f * 3.15, idx, n) + saw(f, n) * db(-6) + noise(n) * db(-23)
    x = norm(lp4(hp4(x, 150), 7500))
    x = norm(sat(x, 8))
    ms = [v * k for v in (0, 86, 172, 345, 517, 850)]
    a = comb(x, logcurve(t, ms, [3.2, 2.1, 1.35, 4.5, 2.6, 5.3]), 0.86, 9000)
    b = comb(x, logcurve(t, ms, [5.1, 3.8, 2.4, 6.2, 4.2, 7.1]), -0.78, 9000)
    y = 0.3 * x + 0.42 * norm(a) + 0.28 * norm(b)
    y = svf(norm(y), logcurve(t, [0, 300 * k, 850 * k], [1200, 6500, 900]), 1.8, 'lp')
    y = norm(sat(norm(y), 9))

    def mid(m):
        d = 0.8 * m + 0.2 * m * np.sin(TAU * 173 * t) * 1.4
        return st(keep(sat(norm(d), 6), m))

    def high(h):
        dl = np.concatenate([np.zeros(int(0.0007 * SR)), h])[:n]
        dr = np.concatenate([np.zeros(int(0.0011 * SR)), h])[:n]
        l, r = 0.7 * h + 0.3 * dl, 0.7 * h + 0.3 * dr
        s = hp4((l - r) / 2, 2500) * 1.35
        mm = (l + r) / 2
        return keep(np.vstack([mm + s, mm - s]), st(h))

    y = bands(y, 3, mid, high)
    y = eq(y, ('peak', 450, 1.5, -3), ('peak', 1100, 0.8, 2), ('peak', 3400, 2.5, -4), ('lp', 10500, 0.7071, 0))
    y = finish(y, 0.25, -15, 1.25)
    return to_rms(fade(y, 2, 10), -12.0, 20, 1000 * length - 40)


def bass_screech(note, length):
    t = secs(min(length, 0.36))
    n = len(t)
    f = hz(note)
    bend = 2 ** (7 * np.exp(-t / 0.009) / 12)
    ia = np.interp(t, [0, 0.18, 0.4], [7.2, 3.0, 3.0])
    ib = np.interp(t, [0, 0.15, 0.4], [4.4, 1.2, 1.2])
    x = 0.6 * fm(2 * f * bend, 5 * f * bend, ia, n) + 0.4 * fm(3 * f * bend, 7 * f * bend, ib, n) + saw(f, n) * db(-8)
    x = hp4(norm(x), 140)
    x = sat(norm(x), 12)
    x = norm(np.clip(x * 1.15, -0.85, 0.85))
    ms = [0, 20, 65, 130, 220, 350]
    band = svf(x, logcurve(t, ms, [850, 2600, 4200, 1900, 950, 480]), 2.2, 'bp')
    x = 0.65 * norm(band) + 0.35 * x
    x = svf(x, logcurve(t, ms, [2100, 8200, 9500, 4700, 1700, 800]), 1.2, 'lp')
    centre = np.exp(np.log(1840) + np.log(4200 / 800) / 2 * np.sin(TAU * 5.8 * t))
    x = norm(sat(norm(phaser(x, centre, 6, 0.28, 0.30)), 7))

    def mid(m):
        return st(keep(sat(norm(m), 8), m))

    def high(h):
        return widen(h * db(-4), 1.4)

    y = bands(x, 3, mid, high)
    env = (1 - np.exp(-t / 0.0005)) * np.where(t < 0.035, 1.0, np.exp(-(t - 0.035) / 0.095))
    y = y * env
    y = eq(y, ('peak', 280, 1.1, 2), ('peak', 2100, 0.9, 2), ('peak', 4800, 2.0, -4), ('lp', 11000, 0.7071, 0))
    y = finish(y, 0.25, -15, 1.35)
    return to_rms(fade(y, 0, 20), -12.0, 5, 150)


def sub():
    t = secs(2.0)
    p = TAU * hz(29) * t
    x = np.sin(p) + 0.25 * np.sin(2 * p) + 0.126 * np.sin(3 * p)
    x = sat(norm(x, -3), 1.5)
    x = lp4(x, 170)
    x = filt(x, 'peak', 43.65, 1.1, 1.5)
    x *= (1 - np.exp(-t / 0.0012)) * (0.92 + 0.08 * np.exp(-t / 0.07))
    x = fade(x, 0, 60)
    return to_rms(x, -7.5, 100, 800)


# ====================================================================================================== atmosphere and FX
BAR = 4 * 60 / 174.0
SIXTEENTH = BAR / 16


def pad_chord(k, notes):
    dur = 2 * BAR + 0.65
    t = secs(dur)
    n = len(t)
    out = np.zeros((2, n))
    for i, note in enumerate(notes):
        f = hz(note)
        for c, cents in enumerate((-8, 0, 8)):
            drift = 2 ** ((cents + 4 * np.sin(TAU * 0.17 * t + i + c)) / 1200)
            v = triangle(f * drift, n, rng.random()) + fm(f * drift, 2 * f * drift, 0.35, n) * db(-12)
            v *= 1 - 0.12 * (0.5 + 0.5 * np.sin(TAU * 0.23 * t + i * 1.7 + c))
            pan = (-0.7, 0.0, 0.7)[c] * (1 if i % 2 == 0 else -1)
            out[0] += v * np.cos((pan + 1) * np.pi / 4)
            out[1] += v * np.sin((pan + 1) * np.pi / 4)
    out = norm(out)
    # grains of itself, some an octave away
    g = np.zeros_like(out)
    size = int(0.14 * SR)
    win = np.hanning(size)
    for s in range(int(dur * 18)):
        at = int(s * SR / 18)
        src = int(np.clip(at + rng.uniform(-0.22, 0.22) * SR, 0, n - size * 2 - 1))
        rate = rng.choice([1.0, 2.0, 0.5], p=[0.6, 0.3, 0.1])
        idx = src + (np.arange(size) * rate).astype(int)
        m = min(size, n - at)
        if m > 0:
            g[:, at:at + m] += out[:, idx[:m]] * win[:m]
    out = 0.8 * out + 0.2 * norm(g)
    out = hp4(out, 180)
    sweep = 700 * (3400 / 700) ** ((k + t / (2 * BAR)).clip(0, 4) / 4)
    out = np.vstack([svf(out[c], sweep, 0.8, 'lp') for c in range(2)])
    env = np.minimum(t / 0.45, 1.0) * np.clip((dur - t) / 0.65, 0, 1)
    out = norm(out * env)
    out = reverb(out, 3.8, 28, 350, 6500, 0.32, early=(23, 41, 67, 94), tail=1.2)
    return to_peak(fade(width(out, 1.45), 0, 300), -11)


def riser():
    dur = 8 * BAR
    t = secs(dur)
    n = len(t)
    u = t / dur
    a = []
    for c in range(2):
        x = noise(n)
        x = svf(x, 180 * (4800 / 180) ** u, 0.7, 'hp')
        a.append(svf(x, 2200 * (16000 / 2200) ** u, 0.7, 'lp'))
    a = np.vstack(a)
    f = hz(53) * 2 ** (2 * u)
    det = 5 + 30 * u
    saws = [saw(f * 2 ** (d * det / 1200), n, rng.random()) for d in (-1, 0, 1)]
    b = np.vstack([saws[0] + saws[1], saws[2] + saws[1]])
    metal = fm(f, f * 3.7, 0.4 + 5.1 * u, n)
    x = norm(a) + norm(b) * db(-3) + st(metal) * db(-12) * 0.5
    centre = 400 * (8500 / 400) ** u
    q = 0.8 + 2.2 * float(0.5)
    x = np.vstack([0.6 * svf(x[c], centre, q, 'bp') + 0.4 * x[c] for c in range(2)])
    x = norm(x)
    drive = db(2 + 6 * u)
    x = np.tanh(x * drive * 1.5) / np.tanh(drive * 1.5)
    rate = np.select([t < 4 * BAR, t < 6 * BAR, t < 7 * BAR], [2.9, 5.8, 11.6], 23.2)
    am = 1 - 0.8 * u * (0.5 + 0.5 * np.sin(phase_of(rate)))
    x *= am * db(-23 + 23 * u)
    x[:, -int(0.043 * SR):] = 0
    x = reverb(x, 2.4, 10, 300, 8000, 0.2)
    x[:, -int(0.043 * SR):] *= np.linspace(1, 0, int(0.043 * SR))
    return to_peak(width(x, 1.3), -7)


def impact():
    t = secs(2.5)
    n = len(t)
    f = 41 + (95 - 41) * np.exp(-t / 0.05)
    boom = filt(np.sin(phase_of(f)) * expenv(t, 0.21, 0.001), 'lp', 100)
    nz = []
    cut = 1100 + (11000 - 1100) * np.exp(-t / 0.3)
    for c in range(2):
        nz.append(svf(hp4(noise(n), 350), cut, 0.7, 'lp') * expenv(t, 0.3, 0.001))
    nz = np.vstack(nz)
    metal = fm(hz(53), hz(53) * 2.73, 0.4 + 4.6 * np.exp(-t / 0.2), n)
    metal = sat(norm(metal * np.exp(-t / 0.45)), 7)
    x = st(norm(boom, 0)) * db(-4) + norm(nz, 0) * db(-5) + st(norm(metal, 0)) * db(-6)
    x = reverb(norm(x), 2.8, 15, 300, 7000, 0.38)
    boom_dry = st(norm(boom, 0)) * db(-5)
    return to_peak(fade(x + boom_dry, 0, 500), -8)


def reverse_metal():
    t = secs(1.6)
    n = len(t)
    metal = fm(hz(53), hz(53) * 2.73, 5.0 * np.exp(-t / 0.3) + 0.4, n) * np.exp(-t / 0.35)
    x = norm(sat(norm(metal), 5) + hp4(noise(n), 3000) * np.exp(-t / 0.15) * 0.4)
    x = reverb(x, 2.0, 5, 300, 7000, 0.5)
    return to_peak(fade(x[:, ::-1], 400, 4), -12)


def reverse_snare(sn):
    x = reverb(sn, 1.6, 0, 400, 7000, 0.55, tail=1.0)
    return to_peak(fade(x[:, ::-1], 200, 3), -13)


def crush(x, bits, rate):
    n = x.shape[-1]
    hold = np.maximum(1, (SR / rate).astype(int))
    y = x.copy()
    i = 0
    while i < n:
        h = int(hold[i])
        steps = 2.0 ** (bits[i] - 1)
        y[..., i:i + h] = np.round(x[..., i:i + 1] * steps) / steps
        i += h
    return y


def varispeed(x, speed):
    pos = np.cumsum(speed) - speed[0]
    pos = np.clip(pos, 0, x.shape[-1] - 1)
    return np.vstack([np.interp(pos, np.arange(x.shape[-1]), x[c]) for c in range(x.shape[0])])


def glitch_shredder(growl):
    seg = int(2 * SIXTEENTH * SR)
    src = growl[:, int(0.12 * SR):]
    q = seg // 4
    frags = [src[:, i * q:(i + 1) * q] for i in range(4)]
    out = []
    xf = int(0.001 * SR)
    for k, (fr, semi, rev) in enumerate(zip((0, 2, 1, 3), (0, 7, -12, 12), (False, True, False, True))):
        f = frags[fr]
        if rev:
            f = f[:, ::-1]
        r = 2 ** (semi / 12)
        pos = (np.arange(q) * r) % (q - 1)
        f = np.vstack([np.interp(pos, np.arange(q), f[c]) for c in range(2)])
        out.append(fade(f, 1, 1))
    x = np.concatenate(out, axis=1)
    x = np.concatenate([x, x[:, ::-1]], axis=1)          # four 32nds, then back again: one beat
    n = x.shape[1]
    u = np.linspace(0, 1, n)
    x = crush(norm(x), np.round(12 - 7 * u), 24000 - 20000 * u)
    x = lp4(hp4(x, 240), 8500)
    return to_peak(fade(sat(norm(x), 4), 0, 3), -9)


def glitch_machinegun(reese):
    step = SIXTEENTH / 2
    n = int(8 * step * SR)
    out = np.zeros((2, n))
    for i, (dur, semi, lv, start) in enumerate(zip((38, 34, 30, 26, 22, 18, 14, 10), (0, 0, 3, -5, 7, 12, -12, 19),
                                                   (0, -2, -1, -3, -4, -5, -6, -8), (85, 130, 220, 310, 170, 400, 55, 500))):
        m = int(dur * SR / 1000)
        pos = start * SR / 1000 + np.arange(m) * 2 ** (semi / 12)
        pos = np.clip(pos, 0, reese.shape[1] - 1)
        g = np.vstack([np.interp(pos, np.arange(reese.shape[1]), reese[c]) for c in range(2)])
        g *= np.hanning(m) ** 0.35 * db(lv)
        g[i % 2] *= 0.6
        at = int(i * step * SR)
        out[:, at:at + m] += g[:, :max(0, min(m, n - at))]
    centre = 900 * (4800 / 900) ** np.linspace(0, 1, n)
    out = np.vstack([0.7 * svf(out[c], centre, 1.6, 'bp') + 0.3 * out[c] for c in range(2)])
    return to_peak(fade(out, 0, 3), -10)


def glitch_collapse(kk, sn, growl):
    n = int(0.7 * SR)
    src = np.zeros((2, n))
    src[:, :len(kk)] += st(kk)
    a = int(2 * SIXTEENTH * SR)
    src[:, a:a + sn.shape[1]] += sn
    src[:, :growl.shape[1]][:, :n] += growl[:, :n] * 0.8
    src = norm(src)
    m = int(4 * SIXTEENTH * SR)
    t = np.arange(m) / SR
    speed = np.interp(t * 1000, [0, 86, 172, 258, 345], [1.0, 0.82, 0.44, 0.15, 0.02])
    x = varispeed(src, speed)
    cut = 12000 * (350 / 12000) ** np.linspace(0, 1, m)
    x = np.vstack([svf(x[c], cut, 0.8, 'lp') for c in range(2)])
    x = hp4(x, 150)
    x = crush(norm(x), np.round(16 - 9 * t / t[-1]), np.full(m, 48000.0))
    drive = db(3 + 6 * t / t[-1])
    x = np.tanh(x * drive) / np.tanh(drive)
    return to_peak(fade(x, 0, 40), -8)


# ================================================================================================================== main
if __name__ == '__main__':
    OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'neuro')
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.endswith('.wav'):
            os.remove(os.path.join(OUT, f))
    only = sys.argv[2:] and set(sys.argv[2:]) or None

    kk = kick()
    save('kick', kk)
    for v in range(1, 4):
        save(f'kick{v}', kick(v))
    save('kick_ghost', kick(0, True))
    sn = snare()
    save('snare', sn)
    for v in range(1, 4):
        save(f'snare{v}', snare(v))
    save('snare_ghost', snare(0, True))
    for i, (tau, cents) in enumerate(((0.009, 0), (0.007, 14), (0.012, -11), (0.015, 6))):
        save(f'hat{i}', hat(tau, cents))
    save('openhat', open_hat())
    save('ride', ride())
    save('shaker', shaker())
    print('drums done', flush=True)

    renders = {}
    for name, fn in (('reese', bass_reese), ('growl', bass_growl), ('vowel', bass_vowel), ('comb', bass_comb), ('screech', bass_screech)):
        for key, note in BASS_NOTES.items():
            for tag, length in LENGTHS.items():
                if name == 'screech' and tag == 'l':
                    continue
                y = fn(note, length)
                renders[(name, key, tag)] = y
                save(f'{name}{tag}_{key}', y)
        print(name, 'done', flush=True)
    save('sub', sub())

    for k, chord in enumerate(([53, 56, 60, 63, 67], [49, 53, 56, 60, 65], [51, 58, 63, 65, 70], [48, 55, 58, 61, 64])):
        save(f'pad{k}', pad_chord(k, chord))
    print('pad done', flush=True)
    save('riser', riser())
    save('impact', impact())
    save('revmetal', reverse_metal())
    save('revsnare', reverse_snare(sn))
    save('glitch_shred', glitch_shredder(renders[('growl', 'F', 'l')]))
    save('glitch_gun', glitch_machinegun(renders[('reese', 'F', 'l')]))
    save('glitch_tape', glitch_collapse(kk, sn, renders[('growl', 'F', 'l')]))
    total = sum(os.path.getsize(os.path.join(OUT, f)) for f in os.listdir(OUT) if f.endswith('.wav'))
    print('files', len(files), 'bytes', total)
