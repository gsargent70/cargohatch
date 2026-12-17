#!/usr/bin/env python3
"""Makes CargoHatch's own job sounds (LOOK-05): soft bell notes, written
from scratch here, so they are ours to ship. Run from the repo's root:
python3 tools/make-sounds.py"""
import math
import struct
import wave

RATE = 22050


def bell(freq, start, length, samples, loud):
    # A struck bell: the note, two quieter overtones, and a fast fade.
    for i in range(int(length * RATE)):
        t = i / RATE
        fade = math.exp(-t * 6.0) * min(1.0, t / 0.004)
        v = (math.sin(2 * math.pi * freq * t)
             + 0.35 * math.sin(2 * math.pi * freq * 2.0 * t) * math.exp(-t * 4)
             + 0.12 * math.sin(2 * math.pi * freq * 3.01 * t) * math.exp(-t * 8))
        samples[int(start * RATE) + i] += v * fade * loud


def write(name, notes, length):
    samples = [0.0] * int(length * RATE)
    for freq, start in notes:
        bell(freq, start, length - start, samples, 0.32)
    peak = max(abs(s) for s in samples)
    with wave.open(name, 'wb') as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b''.join(struct.pack('<h', int(s / peak * 0.7 * 32767)) for s in samples))


# Done: two notes going up (E5, A5). A problem: two going down (A4, D#4).
write('src/sounds/done.wav', [(659.25, 0.0), (880.0, 0.12)], 0.9)
write('src/sounds/problem.wav', [(440.0, 0.0), (311.13, 0.16)], 0.9)
