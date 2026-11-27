#!/usr/bin/env python3
"""Generate #8's four procedural UI sounds (no downloads, stdlib only).

Run from anywhere; writes next to ../client_rl/assets/sounds. The WAVs are
committed, so ordinary builds need no Python. Re-run after changing a recipe.
"""
import math
import os
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, "client_rl", "assets", "sounds")
RATE = 22050


def tone(freq, t):
    return math.sin(2.0 * math.pi * freq * t)


def envelope(t, duration, attack=0.005, decay=6.0):
    if t < attack:
        return t / attack
    return math.exp(-decay * (t - attack) / max(duration - attack, 0.001))


def render(duration, fn):
    count = int(duration * RATE)
    frames = bytearray()
    for i in range(count):
        t = i / RATE
        value = max(-1.0, min(1.0, fn(t, duration)))
        frames.extend(struct.pack("<h", int(value * 26000)))
    return bytes(frames)


def write(name, duration, fn):
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name)
    with wave.open(path, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(RATE)
        wav.writeframes(render(duration, fn))
    print(f"{name}  {os.path.getsize(path)} bytes")


# Card hitting the felt: a short low thump with a dry click on top.
write("card_play.wav", 0.09,
      lambda t, d: (0.55 * tone(180, t) + 0.20 * tone(760, t)) *
                   envelope(t, d, 0.002, 16.0))

# Trick won by your team: a bright two-note ding.
write("trick_win.wav", 0.22,
      lambda t, d: (0.45 * tone(660 if t < d / 2 else 880, t) +
                    0.12 * tone(1320, t)) * envelope(t, d, 0.004, 7.0))

# A ten captured: quick upward sparkle.
def ten(t, d):
    note = 880 + 220 * min(3, int(t / (d / 3)))
    return (0.36 * tone(note, t) + 0.10 * tone(note * 2, t)) * envelope(t, d, 0.003, 5.0)


write("ten_captured.wav", 0.30, ten)

# Round won: a little four-note fanfare.
def fanfare(t, d):
    notes = [523.25, 659.25, 783.99, 1046.50]
    note = notes[min(3, int(t / (d / 4)))]
    return (0.34 * tone(note, t) + 0.10 * tone(note * 1.5, t)) * envelope(t, d, 0.006, 3.2)


write("round_win.wav", 0.62, fanfare)
