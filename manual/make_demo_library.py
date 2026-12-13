"""Makes a small synthetic sample library for the picture of the indexed sample library in the manual (no real packs, so no personal file names in the picture).

    python make_demo_library.py <folder>
    M-Track3r.exe --manual-shots manual\\img --lib-root <folder>

Three "packs" in three styles with kicks, snares, hats, claps, bass one-shots, drum loops and melodic loops, with keys and tempos in the file names
(as real packs have them). Plain Python, no extra modules; the result is about 10 MB of 16-bit mono WAV at 44.1 kHz.
"""
import math, os, random, struct, sys, wave

SR = 44100

def write(path, samples):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    peak = max(1e-9, max(abs(s) for s in samples))
    g = 0.85 / peak
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(b''.join(struct.pack('<h', int(max(-1.0, min(1.0, s * g)) * 32767)) for s in samples))

def hz(midi): return 440.0 * 2 ** ((midi - 69) / 12.0)

def kick(rnd, f0=120.0, f1=48.0, dec=0.32, secs=0.5):
    n = int(secs * SR); out = []; ph = 0.0
    for i in range(n):
        t = i / SR
        f = f1 + (f0 - f1) * math.exp(-t * 28.0)
        ph += 2 * math.pi * f / SR
        out.append(math.sin(ph) * math.exp(-t / dec) + (rnd.random() - 0.5) * 0.15 * math.exp(-t * 90.0))
    return out

def noise_hp(rnd, n):
    prev = 0.0; out = []
    for _ in range(n):
        w = rnd.random() - 0.5; out.append(w - prev); prev = w
    return out

def snare(rnd, tone=190.0, dec=0.14, secs=0.35):
    n = int(secs * SR); nz = noise_hp(rnd, n)
    return [nz[i] * 0.8 * math.exp(-i / SR / dec) + math.sin(2 * math.pi * tone * i / SR) * 0.5 * math.exp(-i / SR / 0.07) for i in range(n)]

def hat(rnd, dec=0.035, secs=0.2):
    n = int(secs * SR); nz = noise_hp(rnd, n)
    return [nz[i] * math.exp(-i / SR / dec) for i in range(n)]

def clap(rnd, secs=0.35):
    n = int(secs * SR); nz = noise_hp(rnd, n); out = [0.0] * n
    for k, t0 in enumerate((0.0, 0.012, 0.026, 0.04)):
        a = int(t0 * SR)
        for i in range(a, n):
            out[i] += nz[i] * math.exp(-(i - a) / SR / (0.012 if k < 3 else 0.11)) * 0.5
    return out

def tone(midi, secs, saw=True, dec=0.5, att=0.004):
    n = int(secs * SR); f = hz(midi); out = []
    for i in range(n):
        t = i / SR; ph = (f * t) % 1.0
        s = (2 * ph - 1) * 0.6 + math.sin(2 * math.pi * f * t) * 0.6 if saw else math.sin(2 * math.pi * f * t)
        out.append(s * min(1.0, t / att) * math.exp(-t / dec))
    return out

def mix(dst, src, at, gain=1.0):
    for i, s in enumerate(src):
        j = at + i
        if j >= len(dst): break
        dst[j] += s * gain

def drum_loop(rnd, bpm, swing=0.0, busy=1.0):
    beat = 60.0 / bpm; n = int(8 * beat * SR); out = [0.0] * n
    k, s, h, c = kick(rnd), snare(rnd), hat(rnd), clap(rnd)
    for bar in range(2):
        for step in range(16):
            t = (bar * 16 + step) * beat / 4 + (beat / 8 * swing if step % 2 else 0.0)
            at = int(t * SR)
            if step in (0, 8) or (step == 10 and bar == 1) or (step == 6 and busy > 1.0): mix(out, k, at, 1.0)
            if step in (4, 12): mix(out, s, at, 0.8); mix(out, c, at, 0.35)
            if step % 2 == 0 or busy > 1.0: mix(out, h, at, 0.35 if step % 4 else 0.5)
    return out

def melody_loop(bpm, root, minor, pattern, saw=True):
    beat = 60.0 / bpm; n = int(8 * beat * SR); out = [0.0] * n
    third = 3 if minor else 4
    chord = [0, third, 7, 12]
    for i in range(32):   # 8th notes over two bars
        deg = pattern[i % len(pattern)]
        note = root + 12 + chord[deg % 4] + (12 if deg >= 4 else 0)
        mix(out, tone(note, beat / 2 * 1.5, saw, 0.25), int(i * beat / 2 * SR), 0.7)
    return out

def bass_loop(bpm, root, pattern):
    beat = 60.0 / bpm; n = int(8 * beat * SR); out = [0.0] * n
    for i in range(16):
        st = pattern[i % len(pattern)]
        if st is None: continue
        mix(out, tone(root - 12 + st, beat * 0.45, True, 0.3), int(i * beat / 2 * SR), 1.0)
    return out

def pad(root, minor, secs=6.0):
    n = int(secs * SR); out = [0.0] * n
    for iv in (0, 3 if minor else 4, 7, 10):
        t = tone(root + iv, secs, False, 99.0, 1.2)
        for i in range(n): out[i] += t[i] * 0.4 * min(1.0, (n - i) / (0.8 * SR))
    return out

NOTE = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']

def main(root):
    rnd = random.Random(7)
    packs = [('Neon Nights Vol 1', 'House', 124, 9, True, 0.0), ('Dusty Tape', 'Lo-fi', 85, 2, True, 0.55), ('Warehouse Floor', 'Techno', 132, 4, True, 0.0)]
    for pack, style, bpm, rk, minor, swing in packs:
        base = os.path.join(root, pack, style)
        key = NOTE[rk] + ('m' if minor else '')
        for i in range(1, 5):
            write(os.path.join(base, 'Kicks', 'Kick_%02d.wav' % i), kick(rnd, 100 + rnd.random() * 60, 42 + rnd.random() * 14, 0.2 + rnd.random() * 0.25))
        for i in range(1, 4):
            write(os.path.join(base, 'Snares', 'Snare_%02d.wav' % i), snare(rnd, 170 + rnd.random() * 60, 0.1 + rnd.random() * 0.12))
        for i in range(1, 4):
            write(os.path.join(base, 'Hats', 'Hat_%02d.wav' % i), hat(rnd, 0.025 + rnd.random() * 0.04))
        write(os.path.join(base, 'Hats', 'Open_Hat_01.wav'), hat(rnd, 0.2, 0.6))
        write(os.path.join(base, 'Claps', 'Clap_01.wav'), clap(rnd))
        for i, n in enumerate((rk, rk + 5)):
            write(os.path.join(base, 'Bass', 'Bass_%s_%02d.wav' % (NOTE[n % 12], i + 1)), tone(36 + n % 12, 0.9, True, 0.5))
        for i in range(1, 4):
            write(os.path.join(base, 'Loops', 'Drum_Loop_%dbpm_%02d.wav' % (bpm, i)), drum_loop(rnd, bpm, swing, 1.0 if i < 3 else 1.5))
        write(os.path.join(base, 'Loops', 'Keys_Loop_%s_%dbpm_01.wav' % (key, bpm)), melody_loop(bpm, 48 + rk, minor, [0, 1, 2, 3, 2, 1, 4, 2], False))
        write(os.path.join(base, 'Loops', 'Synth_Loop_%s_%dbpm_02.wav' % (key, bpm)), melody_loop(bpm, 48 + rk, minor, [0, 2, 4, 2, 1, 3, 5, 3], True))
        write(os.path.join(base, 'Loops', 'Bass_Loop_%s_%dbpm_01.wav' % (key, bpm)), bass_loop(bpm, 48 + rk, [0, None, 0, 0, 7, None, 3, None, 0, None, 0, 0, 10, None, 7, None]))
        write(os.path.join(base, 'Textures', 'Pad_%s_01.wav' % key), pad(48 + rk, minor))

if __name__ == '__main__':
    main(sys.argv[1])
    print('done')
