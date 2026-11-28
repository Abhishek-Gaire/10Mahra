#!/usr/bin/env python3
"""Procedural sound pack for 10 Mahra. Pure numpy/scipy synthesis, deterministic.
Usage: python3 gen_sounds_full.py [outdir]   (needs numpy, scipy; ffmpeg optional for .ogg)"""
import os, sys, subprocess, shutil
import numpy as np
from scipy.signal import butter, sosfilt, lfilter, fftconvolve
from scipy.io import wavfile

SR = 44100
OUT = sys.argv[1] if len(sys.argv) > 1 else "sound_pack"
rng = np.random.default_rng(10)

# ---------- helpers ----------
def T(d): return np.arange(int(d * SR)) / SR
def canvas(d): return np.zeros(int(d * SR))
def place(buf, x, at):
    i = int(at * SR)
    if i >= len(buf): return
    e = min(len(buf), i + len(x)); buf[i:e] += x[:e - i]
def bp(x, lo, hi): return sosfilt(butter(2, [lo, hi], btype="band", fs=SR, output="sos"), x)
def lp(x, fc): return sosfilt(butter(2, fc, btype="low", fs=SR, output="sos"), x)
def env(n, att=0.002, tau=0.05):
    t = np.arange(n) / SR
    return np.minimum(1, t / att) * np.exp(-t / tau)
def sine(f, d, ph=0): return np.sin(2 * np.pi * f * T(d) + ph)
def noise(d): return rng.standard_normal(int(d * SR))

def bell(f, d, tau=0.35, amp=1.0):
    x = np.zeros(int(d * SR)); n = len(x)
    for r, a, k in [(1, 1, 1), (2.0, .45, .6), (2.76, .3, .4), (5.4, .12, .25)]:
        x += a * np.sin(2 * np.pi * f * r * T(d)) * env(n, 0.001, tau * k)
    return amp * x

def pluck(f, d, g=0.996):
    N = int(round(SR / f)); n = int(d * SR); x = np.zeros(n)
    ex = lp(rng.uniform(-1, 1, max(N, 64)), 3200)[:N]; x[:N] = ex - ex.mean()
    a = np.zeros(N + 2); a[0] = 1; a[N] = -g / 2; a[N + 1] = -g / 2
    y = lfilter([1], a, x)
    return y * np.minimum(1, np.arange(n) / SR / 0.004) / (np.abs(y).max() + 1e-9)

def brass(f, d, amp=1.0):
    n = int(d * SR); t = T(d); x = np.zeros(n)
    for k in range(1, 11): x += np.sin(2 * np.pi * f * k * t) / k
    e = np.minimum(1, t / 0.02) * np.minimum(1, (d - t) / 0.08).clip(0, 1) * (0.75 + 0.25 * np.exp(-t / 0.3))
    return amp * lp(x, 2600) * e

def swoosh(d, amp=1.0):
    n = int(d * SR); t = np.arange(n) / SR; x = np.zeros(n); w = noise(d)
    for (lo, hi), c in [((500, 1200), .25), ((1200, 3000), .5), ((3000, 7000), .75)]:
        x += bp(w, lo, hi) * np.exp(-((t / d - c) ** 2) / 0.02)
    return amp * x * np.minimum(1, (d - t) / 0.05)

def finish(x, peak=0.8):
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    n = len(x); f = min(n, int(.008 * SR)); x[-f:] *= np.linspace(1, 0, f)
    f = min(n, int(.0015 * SR)); x[:f] *= np.linspace(0, 1, f)
    return x

# ---------- sound designs ----------
def card_deal(v):   # light flick
    x = canvas(.12); b = bp(noise(.12), 1800 + 300 * v, 6500) * env(len(x), .002, .022)
    place(x, b, 0); place(x, sine(320 + 40 * v, .05) * env(int(.05 * SR), .001, .012) * .25, 0); return x
def card_play(v):   # card slapped on the felt
    d = .22; x = canvas(d); n = int(.12 * SR); t = np.arange(n) / SR
    f = 230 * np.exp(-t * 9) + 95 + 8 * v
    place(x, np.sin(2 * np.pi * np.cumsum(f) / SR) * env(n, .001, .045), 0)
    place(x, bp(noise(.04), 1500, 5200) * env(int(.04 * SR), .0005, .008) * .8, 0); return x
def shuffle():
    x = canvas(.8)
    for i in range(16):
        at = .03 * i + rng.uniform(0, .015); d = .05
        place(x, bp(noise(d), 1500, 7000) * env(int(d * SR), .004, .014) * rng.uniform(.4, 1), at)
    return x
def ui_click():
    d = .07; return (sine(1400, d) + .4 * sine(2800, d)) * env(int(d * SR), .001, .014)
def ui_back():
    d = .08; return (sine(850, d) + .3 * sine(1700, d)) * env(int(d * SR), .001, .018)
def ui_toggle():
    x = canvas(.16); place(x, ui_click() * .8, 0); place(x, sine(1900, .07) * env(int(.07 * SR), .001, .014), .06); return x
def toast():
    d = .14; n = int(d * SR); t = np.arange(n) / SR; f = 600 + 350 * (1 - np.exp(-t * 40))
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * env(n, .003, .05)
def error():
    x = canvas(.34)
    for at in (0, .15):
        d = .13; t = T(d); sq = np.sign(np.sin(2 * np.pi * 130 * t)) + .5 * np.sign(np.sin(2 * np.pi * 195 * t))
        place(x, lp(sq, 900) * env(len(t), .004, .07), at)
    return x
def your_turn():
    x = canvas(.7); place(x, bell(659, .5, .22), 0); place(x, bell(880, .6, .3), .14); return x
def trump_picked():
    x = canvas(1.3)
    place(x, bp(noise(.3), 2500, 9000) * np.linspace(0, 1, int(.3 * SR)) ** 2 * .35, 0)
    place(x, bell(784, 1.2, .55), .12); place(x, bell(1175, 1.1, .45, .8), .2); place(x, bell(1568, 1.0, .4, .5), .28); return x
def trick_win():
    x = canvas(.95); place(x, swoosh(.3, .8), 0)
    place(x, bell(880, .8, .35), .18); place(x, bell(1319, .8, .3, .8), .26); return x
def trick_lost():
    x = canvas(.6); place(x, swoosh(.25, .35), 0); place(x, bell(330, .5, .22, .7), .12)
    place(x, sine(110, .3) * env(int(.3 * SR), .003, .08) * .6, .12); return x
def ten_captured():
    x = canvas(1.2)
    for i, f in enumerate([1047, 1319, 1568, 2093]): place(x, bell(f, .9, .3, 1 - .1 * i), .07 * i)
    place(x, bp(noise(.5), 5000, 10000) * env(int(.5 * SR), .002, .12) * .15, .12); return x
def round_win():
    x = canvas(1.9)
    for i, f in enumerate([261.6, 329.6, 392, 523.3]): place(x, brass(f, .22, .7), .11 * i)
    for f in (261.6, 329.6, 392, 523.3): place(x, brass(f, 1.2, .5), .5)
    place(x, bell(1047, 1.2, .5, .4), .5); return x
def round_lose():
    x = canvas(1.7)
    for i, (f, g) in enumerate([(440, .9), (349.2, .8), (293.7, .7)]): place(x, pluck(f, .9, .993) * g * .5, .28 * i)
    place(x, brass(110, 1.2, .25) * np.minimum(1, T(1.2) / .3), .3); return x
def match_win():
    x = canvas(3.4)
    for i, f in enumerate([392, 523.3, 659.3, 784]): place(x, brass(f, .18, .7), .14 * i)
    place(x, brass(784, .5, .8), .6)
    for f in (261.6, 329.6, 392, 523.3, 659.3): place(x, brass(f, 2.0, .45), 1.15)
    for i, f in enumerate([1047, 1319, 1568, 2093, 2637]): place(x, bell(f, 1.4, .5, .5), 1.2 + .09 * i)
    place(x, swoosh(.5, .4), 1.0); return x
def match_lose():
    x = canvas(3.0)
    for i, f in enumerate([440, 392, 349.2, 293.7, 220]): place(x, pluck(f, 1.2, .995) * .5, .38 * i)
    place(x, brass(110, 1.6, .22) * np.minimum(1, T(1.6) / .4), 1.0); return x

# ---------- background music (seamless loop) ----------
def music():
    BPM = 72; beat = 60 / BPM; bars = 8; L = bars * 4 * beat; n = int(L * SR)
    buf = canvas(L + 7); r = np.random.default_rng(3)
    for b in range(bars):
        t0 = b * 4 * beat
        for off, f in [(0, 164.8), (1, 220), (2, 220), (3, 110)]:
            place(buf, pluck(f, 4.2, .9987) * .32, t0 + off * beat * (1 if off < 3 else 1) + (0.02 if off else 0))
    scale = [220, 261.6, 293.7, 329.6, 392, 440, 523.3, 587.3]
    idx = 3; slot = beat / 2
    for s in range(bars * 8):
        if r.random() < 0.55 or s % 8 == 0:
            idx = int(np.clip(idx + r.choice([-2, -1, -1, 0, 1, 1, 2]), 0, len(scale) - 1))
            place(buf, pluck(scale[idx], 2.4, .995) * r.uniform(.45, .7), s * slot)
    echo = np.zeros(len(buf)); d = int(.375 * SR); a = np.zeros(d + 1); a[0] = 1; a[d] = -.32
    buf = lfilter([1], a, buf)
    ir = rng.standard_normal(int(1.4 * SR)) * np.exp(-np.arange(int(1.4 * SR)) / (.35 * SR)); ir = lp(ir, 5000)
    wet = fftconvolve(buf, ir)[:len(buf) + len(ir)] * .02
    full = np.concatenate([buf, np.zeros(len(wet) - len(buf))]) + wet
    m = np.zeros(n)
    for i in range(0, len(full), n): seg = full[i:i + n]; m[:len(seg)] += seg
    m -= m.mean(); return m / np.max(np.abs(m)) * .55

# ---------- write ----------
def wav(path, x, sr=SR):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    wavfile.write(path, sr, (np.clip(x, -1, 1) * 32767).astype(np.int16))

SFX = {  # name: (generator, description)
 "card_deal_1": (lambda: card_deal(0), "One card dealt (variation 1/3) - play per card in deal_part"),
 "card_deal_2": (lambda: card_deal(1), "One card dealt (variation 2/3)"),
 "card_deal_3": (lambda: card_deal(2), "One card dealt (variation 3/3)"),
 "card_play_1": (lambda: card_play(0), "Card played onto the table (1/3) - card_played"),
 "card_play_2": (lambda: card_play(1), "Card played (2/3)"),
 "card_play_3": (lambda: card_play(2), "Card played (3/3)"),
 "shuffle": (shuffle, "Shuffle - start of round / redeal"),
 "trump_picked": (trump_picked, "Trump suit announced - trump_picked"),
 "your_turn": (your_turn, "Soft ping - play_start when it is your seat"),
 "trick_win": (trick_win, "Your team wins the trick - trick_complete"),
 "trick_lost": (trick_lost, "Opponents win the trick - trick_complete"),
 "ten_captured": (ten_captured, "A ten was captured - tens counter increases"),
 "round_win": (round_win, "Your team wins the round - round_over"),
 "round_lose": (round_lose, "Your team loses the round - round_over"),
 "match_win": (match_win, "Match won - match_over"),
 "match_lose": (match_lose, "Match lost - match_over"),
 "error": (error, "Illegal card / out-of-turn - error event"),
 "ui_click": (ui_click, "Button / card-select click"),
 "ui_back": (ui_back, "Back / close / cancel"),
 "ui_toggle": (ui_toggle, "Checkbox / slider toggle"),
 "toast": (toast, "Toast / notification pop"),
}
if __name__ == "__main__":
    shutil.rmtree(OUT, ignore_errors=True)
    PEAK = {"error": .5, "toast": .45, "ui_click": .5, "ui_back": .5, "ui_toggle": .5, "your_turn": .6, "card_deal": .7}
    for name, (g, _) in SFX.items():
        pk = PEAK.get(name, PEAK.get(name.rsplit("_", 1)[0], .8))
        wav(f"{OUT}/sfx/{name}.wav", finish(g(), pk))
    m = music(); wav(f"{OUT}/music/bgm_loop.wav", m)
    if shutil.which("ffmpeg"):
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", f"{OUT}/music/bgm_loop.wav",
                        "-c:a", "libvorbis", "-q:a", "4", f"{OUT}/music/bgm_loop.ogg"])
    items = "".join(f"<tr><td><code>{n}</code></td><td>{d}</td><td><audio controls preload='none' src='sfx/{n}.wav'></audio></td></tr>" for n, (_, d) in SFX.items())
    open(f"{OUT}/audition.html", "w").write(
        "<!doctype html><meta charset=utf-8><title>10 Mahra sounds</title><style>body{font:15px system-ui;margin:2rem auto;max-width:860px}"
        "td{padding:.35rem .6rem;border-bottom:1px solid #ddd}</style><h1>10 Mahra - sound pack</h1><h3>Music</h3>"
        "<audio controls loop src='music/bgm_loop.wav'></audio><h3>Effects</h3><table>" + items + "</table>")
