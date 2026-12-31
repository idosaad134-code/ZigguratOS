"""The system's sounds, all made here with a few lines of maths: plucked strings (the lyre of Ur) and square waves."""
import math
import os
import random
import struct
import sys
import wave

RATE = 44100
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
rnd = random.Random(4)
NOTE = {n: 440 * 2 ** ((i - 9) / 12) for i, n in enumerate('C C# D D# E F F# G G# A A# B'.split())}


def hz(n):
    return NOTE[n[:-1]] * 2 ** (int(n[-1]) - 4)


def pluck(f, dur, amp=0.5, damp=0.996):
    """A string: a burst of noise that keeps going round and gets softer (Karplus and Strong's trick)."""
    n = int(RATE / f)
    ring = [rnd.uniform(-1, 1) for _ in range(n)]
    for _ in range(2):
        ring = [(ring[i] + ring[i - 1]) / 2 for i in range(n)]
    o = []
    for i in range(int(RATE * dur)):
        v = ring[i % n]
        ring[i % n] = damp * 0.5 * (v + ring[(i + 1) % n])
        o.append(v * amp * min(1, i / 60))
    return o


def beep(f, dur, amp=0.2, f2=None):
    n, o, ph = int(RATE * dur), [], 0.0
    for i in range(n):
        ph += (f + ((f2 or f) - f) * i / n) / RATE
        o.append((1 if ph % 1 < 0.5 else -1) * amp * min(1, i / 100) * (1 - i / n) ** 0.7)
    return o


def drum(dur, amp=0.5, f=90):
    return [amp * math.sin(2 * math.pi * f * (1 - 0.4 * i / RATE / dur) * i / RATE) * math.exp(-9 * i / RATE / dur) for i in range(int(RATE * dur))]


def noise(dur, amp=0.3):
    v, o = 0.0, []
    for i in range(int(RATE * dur)):
        v += (rnd.uniform(-1, 1) - v) * 0.35
        o.append(v * amp * (1 - i / (RATE * dur)) ** 2)
    return o


def mix(parts, tail=0.0):
    n = int(max(t * RATE + len(p) for t, p in parts) + tail * RATE)
    o = [0.0] * n
    for t, p in parts:
        k = int(t * RATE)
        for i, v in enumerate(p):
            o[k + i] += v
    return o


def save(name, s, echo=0.0):
    if echo:
        d = int(0.17 * RATE)
        s = s + [0.0] * d * 3
        for i in range(d, len(s)):
            s[i] += s[i - d] * echo
    top = max(1.0, max(abs(v) for v in s) / 0.9)
    with wave.open(os.path.join(out, name + '.wav'), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b''.join(struct.pack('<h', int(v / top * 32000)) for v in s))


def song(notes, step, dur, **k):
    return [(i * step, pluck(hz(n), dur, **k)) for i, n in enumerate(notes) if n != '-']


# the mode is the one of the oldest written song that we know, the hymn to Nikkal
save('start', mix([(0, drum(0.7)), (0, pluck(hz('E2'), 2.4, 0.5))] + song(['E4', 'B4', 'A4', 'E5', 'G5', 'F#5', 'B5'], 0.13, 1.7, amp=0.34) + [(0.95, pluck(hz('E3'), 2.0, 0.4)), (0.95, pluck(hz('B3'), 2.0, 0.3))]), 0.3)
save('stop', mix(song(['B5', 'F#5', 'G5', 'E5', 'A4', 'E4'], 0.12, 1.2, amp=0.34) + [(0.75, pluck(hz('E2'), 1.6, 0.5)), (0.75, drum(0.6, 0.4))]), 0.25)
save('note', mix([(0, pluck(hz('B5'), 0.7, 0.4)), (0.09, pluck(hz('E6'), 0.8, 0.4))]), 0.2)
save('error', mix([(0, beep(196, 0.16, 0.22)), (0.17, beep(147, 0.3, 0.22))]))
save('usb', mix([(0, beep(523, 0.07, 0.15)), (0.08, beep(784, 0.12, 0.15))]))
save('unusb', mix([(0, beep(784, 0.07, 0.15)), (0.08, beep(523, 0.12, 0.15))]))
save('camera', mix([(0, noise(0.05, 0.9)), (0.09, noise(0.09, 0.8))]))
save('trash', mix([(0, noise(0.12, 0.7)), (0.1, noise(0.16, 0.5)), (0.05, beep(300, 0.12, 0.08, 120))]))
save('alarm', mix([(t + k * 0.12, beep(f, 0.1, 0.22)) for t in (0, 0.6, 1.2) for k, f in enumerate((880, 1175, 880))]))
save('test', mix(song(['E4', 'B4', 'E5', 'G5', 'E5', 'B5'], 0.12, 1.0, amp=0.4) + [(0, beep(330, 0.1, 0.1)), (0.6, beep(659, 0.2, 0.1))]), 0.25)
