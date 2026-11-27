#!/usr/bin/env python3
"""Slice a 13x4 standard deck sheet into individual card PNG assets.

Source: a 1536x680 sheet with suits Spades, Hearts, Clubs, Diamonds as rows
and ranks 2,3,...,10,J,Q,K,A as columns. White gutters between cards are
detected, then each card is cropped to one uniform size (centred in its cell).
Output goes to client_rl/assets/cards/ so the desktop client and the Android
APK both find it.

Usage: python3 tools/slice_deck.py path/to/deck_sheet.jpg
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw

SUITS = ["S", "H", "C", "D"]  # row order of the sheet
RANKS = ["2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A"]
OUT = Path(__file__).resolve().parent.parent / "client_rl" / "assets" / "cards"


def near_white(pixel):
    return sum(pixel) > 735


def whitespace_runs(values, size, threshold):
    runs = []
    for i in values:
        if runs and i == runs[-1][1] + 1:
            runs[-1][1] = i
        else:
            runs.append([i, i])
    return [(a, b) for a, b in runs]


def spans(size, threshold, vertical):
    img_w, img_h = size
    length = img_h if vertical else img_w
    across = img_w if vertical else img_h
    values = []
    for i in range(length):
        px = ((x, i) for x in range(across)) if vertical else ((i, y) for y in range(across))
        count = sum(near_white(img.getpixel(p)) for p in px)
        if count / across > threshold:
            values.append(i)
    runs = whitespace_runs(values, length, threshold)
    if len(runs) != (5 if vertical else 14):
        sys.exit(f"expected {5 if vertical else 14} whitespace runs, found {len(runs)}")
    internal = runs[1:-1]  # gutters between cards
    starts = [runs[0][1] + 1] + [g[1] + 1 for g in internal]
    ends = [g[0] - 1 for g in internal] + [runs[-1][0] - 1]
    return list(zip(starts, ends))


def main():
    global img
    if len(sys.argv) != 2:
        sys.exit("usage: slice_deck.py <deck-sheet.jpg>")
    src = Path(sys.argv[1])
    if not src.is_file():
        sys.exit(f"no such file: {src}")
    img = Image.open(src).convert("RGB")
    print(f"sheet: {src} ({img.width}x{img.height})")

    xs = spans(img.size, 0.7, vertical=False)
    ys = spans(img.size, 0.6, vertical=True)
    cw = min(b - a + 1 for a, b in xs)
    ch = min(b - a + 1 for a, b in ys)
    print(f"uniform cell: {cw}x{ch}")

    OUT.mkdir(parents=True, exist_ok=True)
    for r, suit in enumerate(SUITS):
        a, b = ys[r]
        cy = (a + b) / 2.0
        for c, rank in enumerate(RANKS):
            a, b = xs[c]
            cx = (a + b) / 2.0
            box = (round(cx - cw / 2), round(cy - ch / 2),
                   round(cx + cw / 2), round(cy + ch / 2))
            img.crop(box).save(OUT / f"{suit}_{rank}.png", optimize=True)

    make_back(OUT / "back.png", cw, ch)
    print(f"wrote {len(SUITS) * len(RANKS)} cards + back.png to {OUT}")


def make_back(path, w, h):
    img_back = Image.new("RGB", (w, h), (124, 30, 48))
    d = ImageDraw.Draw(img_back)
    d.rounded_rectangle((2, 2, w - 3, h - 3), radius=10,
                        outline=(214, 168, 67), width=3)
    d.rounded_rectangle((8, 8, w - 9, h - 9), radius=7,
                        outline=(214, 168, 67), width=1)
    for y in range(16, h - 12, 14):
        for x in range(14, w - 10, 14):
            if (x // 14 + y // 14) % 2:
                d.ellipse((x - 2, y - 2, x + 2, y + 2), fill=(214, 168, 67))
    img_back.save(path)


if __name__ == "__main__":
    main()
