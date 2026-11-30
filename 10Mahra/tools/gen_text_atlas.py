#!/usr/bin/env python3
"""Generate #28/#38's pre-rendered text atlas for the raylib client.

Devanagari needs shaping (conjuncts, matras) that raylib's stb_truetype does
not do. This tool shapes every UI string once with Pillow's RAQM engine
(HarfBuzz) and bakes the results into a PNG sprite sheet plus a C++ lookup
table. The game then only draws textured quads — no shaping at runtime, no
font file needed at runtime, and nothing to download at build time.

Run from anywhere (defaults write next to this script's ../client_rl):

  python3 tools/gen_text_atlas.py --font /path/to/bilingual.ttf

The font must cover both Latin and Devanagari (e.g. FreeSans.otf). The
generated files are committed, so ordinary builds do not run this tool.
"""
import argparse
import os
import re
import sys

try:
    from PIL import Image, ImageDraw, ImageFont, features
except ImportError:
    sys.exit("Pillow is required: pip install pillow")
if not features.check("raqm"):
    sys.exit("Pillow must be built with raqm/HarfBuzz for Devanagari shaping")

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
CLIENT = os.path.join(ROOT, "client_rl")

# Fixed UI strings (values from both language tables in i18n.cpp).
EXTRA = [
    # Dynamic pieces used by the scoreboard and modals.
    "Round", "Tens", "Match", "Dealer:", "first to", "R", "T",
    ":", "-", "(", ")", "!", "?", "%", "/", "+", ".", ",",
    "J/Q/K/A", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10",
    "T0", "T1", "South", "West", "North", "East", "House",
    "Clockwise", "Anti-clockwise", "None", "Slow", "Normal", "Fast",
    "Easy", "Hard", "English", "नेपाली", "ONLINE", "OFFLINE",
    "10 MAHRA", "A Nepali trick-taking game", "TRUMP", "YOUR TURN",
    "?:", "You", "Hari", "Sita", "Ram",
]


def collect_strings(names_path):
    path = os.path.join(CLIENT, "i18n.cpp")
    text = open(path, encoding="utf-8").read()
    values = []
    for m in re.finditer(r'\{\s*"[^"]+"\s*,\s*"((?:[^"\\]|\\.)*)"\s*\}', text):
        values.append(m.group(1).replace('\\"', '"').replace("\\\\", "\\"))
    values += EXTRA
    # Player-name candidates (from client_rl/names.txt), so names typed or
    # suggested in the UI are rendered with the same shaped glyphs.
    with open(names_path, encoding="utf-8") as names_file:
        for line in names_file:
            name = line.split("#", 1)[0].strip()
            if name:
                values.append(name)
    # Single ASCII characters cover every remaining dynamic fragment.
    values += [chr(c) for c in range(32, 127)]
    # #9: a wrapped Devanagari line is a concatenation of whole words, but the
    # line itself is not a baked UI string. Bake each word too, so the runtime
    # longest-match can shape word by word instead of falling back to unshaped
    # single codepoints (conjuncts never cross a space).
    expanded = []
    for s in values:
        expanded.append(s)
        if any(ord(c) > 127 for c in s):
            expanded.extend(s.split())
    values = expanded
    seen, out = set(), []
    for s in values:
        if s and s not in seen:
            seen.add(s)
            out.append(s)
    # The Home footer draws its Devanagari half ("नेपाली तास") through the atlas
    # on its own, while the Latin half uses the crisp stb font. Bake that run
    # and its words so the conjuncts stay shaped at small sizes.
    footer = "v1.0.0 \u00a0|\u00a0 © 2026 \u00a0|\u00a0 नेपाली तास"
    for s in [footer, "नेपाली तास"] + footer.split():
        if s and s not in seen:
            seen.add(s)
            out.append(s)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--font", default="/usr/share/fonts/gnu-free/FreeSans.otf",
                    help="TTF/OTF covering both Latin and Devanagari")
    ap.add_argument("--size", type=int, default=48, help="render size in pixels")
    ap.add_argument("--width", type=int, default=2048, help="atlas width")
    ap.add_argument("--names", default=os.path.join(CLIENT, "names.txt"),
                    help="one player name per line ('#' starts a comment)")
    ap.add_argument("--out-png", default=os.path.join(CLIENT, "assets", "text_atlas.png"))
    ap.add_argument("--out-header", default=os.path.join(CLIENT, "text_atlas_data.hpp"))
    args = ap.parse_args()

    font = ImageFont.truetype(args.font, args.size)
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    strings = collect_strings(args.names)

    pad = 3
    placed = []
    x = y = row_h = 0
    sheet_w = args.width
    for s in strings:
        box = probe.textbbox((0, 0), s, font=font)
        w, h = box[2] - box[0], box[3] - box[1]
        cw, ch = w + 2 * pad, h + 2 * pad
        # A long UI string can be wider than the nominal sheet. Grow the sheet
        # instead of placing an oversized sprite at x=0: the GPU sampler wraps
        # source coordinates past the texture edge and repeats the line (#9).
        sheet_w = max(sheet_w, cw)
        if x + cw > sheet_w:
            x, y = 0, y + row_h
            row_h = 0
        placed.append((s, x, y, cw, ch, -box[0] + pad, -box[1] + pad))
        x += cw
        row_h = max(row_h, ch)

    sheet = Image.new("RGBA", (sheet_w, max(1, y + row_h)), (0, 0, 0, 0))
    draw = ImageDraw.Draw(sheet)
    for s, px, py, cw, ch, ox, oy in placed:
        draw.text((px + ox, py + oy), s, font=font, fill=(255, 255, 255, 255),
                  layout_engine=ImageFont.Layout.RAQM)

    os.makedirs(os.path.dirname(args.out_png), exist_ok=True)
    sheet.save(args.out_png)
    with open(args.out_header, "w", encoding="utf-8") as out:
        out.write("// GENERATED by tools/gen_text_atlas.py — do not edit.\n")
        out.write("// Shaped with Pillow/RAQM (HarfBuzz); raylib only draws quads.\n")
        out.write("#pragma once\n\n#include \"text_atlas.hpp\"\n\n")
        out.write(f"inline constexpr int kTextAtlasBaseSize = {args.size};\n\n")
        out.write("inline const nepali::rl::SpriteMap& textAtlasSprites() {\n")
        out.write("    static const nepali::rl::SpriteMap sprites = {\n")
        for s, px, py, cw, ch, _, _ in placed:
            escaped = s.replace("\\", "\\\\").replace('"', '\\"')
            out.write(f'        {{"{escaped}", {{{px},{py},{cw},{ch}}}}},\n')
        out.write("    };\n    return sprites;\n}\n")

    print(f"{len(placed)} strings -> {args.out_png} "
          f"({sheet.width}x{sheet.height}) and {args.out_header}")


if __name__ == "__main__":
    main()
