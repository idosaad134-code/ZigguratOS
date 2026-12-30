"""A short square-wave tune for the "Play a test sound" button."""
import struct
import sys
import wave

RATE = 48000
notes = [(523.25, .11), (659.25, .11), (783.99, .11), (1046.5, .22), (783.99, .11), (1046.5, .34)]
out, phase = [], 0.0
for freq, dur in notes:
    n = int(RATE * dur)
    for i in range(n):
        phase = (phase + freq / RATE) % 1
        env = min(1, i / 200) * max(0, 1 - i / n) ** 0.7
        v = (1 if phase < 0.5 else -1) * 0.22 * env
        out.append(int(v * 32767))
with wave.open(sys.argv[1], 'wb') as w:
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(b''.join(struct.pack('<hh', v, v) for v in out))
