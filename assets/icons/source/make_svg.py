from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools.pens.svgPathPen import SVGPathPen
CREAM, RED = "#FBF7EE", "#C8102E"
font = instantiateVariableFont(TTFont("nd.ttf"), {"wght": 800, "wdth": 100})
cmap, gs, hmtx = font.getBestCmap(), font.getGlyphSet(), font["hmtx"]

def text_path(s, track=0):
    x, parts = 0, []
    for ch in s:
        g = cmap[ord(ch)]; pen = SVGPathPen(gs); gs[g].draw(pen)
        parts.append(f'<path transform="translate({x} 0)" d="{pen.getCommands()}"/>')
        x += hmtx[g][0] + track
    return "".join(parts), x - track

def placed(s, cx, baseline, width, track=0):
    p, w = text_path(s, track); k = width / w
    return f'<g transform="translate({cx - width/2:.1f} {baseline}) scale({k:.4f} {-k:.4f})">{p}</g>'

HEART = "M0 46 C-66 -2 -58 -50 -28 -50 C-12 -50 0 -39 0 -27 C0 -39 12 -50 28 -50 C58 -50 66 -2 0 46Z"
SPADE = "M0 -52 C-66 -4 -58 40 -28 40 C-12 40 0 30 0 20 C0 38 -8 52 -24 62 L24 62 C8 52 0 38 0 20 C0 30 12 40 28 40 C58 40 66 -4 0 -52Z"
DIAMOND = "M0 -62 C14 -34 36 -14 52 0 C36 14 14 34 0 62 C-14 34 -36 14 -52 0 C-36 -14 -14 -34 0 -62Z"
CLUB = ("M0 -52 a26 26 0 1 1 0 52 a26 26 0 1 1 0 -52Z "
        "M-30 -4 a26 26 0 1 1 0 52 a26 26 0 1 1 0 -52Z "
        "M30 -4 a26 26 0 1 1 0 52 a26 26 0 1 1 0 -52Z "
        "M0 10 C0 40 -8 52 -22 62 L22 62 C8 52 0 40 0 10Z")


BLACK = "#1B1B1F"
def digits(color, cx=512, cy=500, width=340):
    sw = 44
    k = width / (431 + (sw-28))
    return (f'<g transform="translate({cx} {cy}) scale({k:.4f}) translate(-280 -237)" fill="none" stroke="{color}" stroke-width="{sw}">'
            '<ellipse cx="140" cy="171" rx="62" ry="58"/>'
            '<line x1="203" y1="126" x2="203" y2="375" stroke-linecap="butt"/>'
            '<ellipse cx="408" cy="243" rx="74" ry="78"/></g>')

def content(red, black, text, mono=False):
    dx, dy = 175, 175
    suits = [(512-dx, 512-dy, SPADE, black), (512+dx, 512-dy, HEART, red),
             (512-dx, 512+dy+10, DIAMOND, red), (512+dx, 512+dy+10, CLUB, black)]
    s = "".join(f'<g transform="translate({x} {y}) scale(.9)" fill="{c}"><path d="{d}"/></g>' for x, y, d, c in suits)
    return (s + digits(text) + f'<g fill="{text}">{placed("Mahra", 512, 690, 200, track=50)}</g>')

DISC = '<circle cx="512" cy="512" r="335" fill="%s"/>'
def art():
    return DISC % CREAM + content(RED, BLACK, RED)

def bg():
    return f'''<defs><radialGradient id="g" cx="50%" cy="35%" r="85%">
<stop offset="0" stop-color="#E0243F"/><stop offset=".6" stop-color="{RED}"/><stop offset="1" stop-color="#7D0A1C"/></radialGradient></defs>
<rect width="1024" height="1024" fill="url(#g)"/>'''


def svg(b): return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">{b}</svg>'
A = art()
open("icon_full.svg","w").write(svg(bg()+A))
open("icon_fg.svg","w").write(svg(A))
open("icon_bg.svg","w").write(svg(bg()))
open("icon_round_rect.svg","w").write(svg(f'<clipPath id="c"><rect width="1024" height="1024" rx="224"/></clipPath><g clip-path="url(#c)">{bg()}{A}</g>'))
open("icon_circle.svg","w").write(svg(f'<clipPath id="c"><circle cx="512" cy="512" r="512"/></clipPath><g clip-path="url(#c)">{bg()}{A}</g>'))

# monochrome (Android themed icon): disc with the artwork knocked out
import cairosvg, io, numpy as np
from PIL import Image
def alpha(b):
    im = Image.open(io.BytesIO(cairosvg.svg2png(bytestring=svg(b).encode()))).convert("RGBA")
    return np.asarray(im)[..., 3].astype(float) / 255
a = alpha(DISC % "#000") * (1 - alpha(content("#000", "#000", "#000")))
out = np.zeros((1024, 1024, 4), np.uint8); out[..., 3] = (a * 255).astype(np.uint8)
Image.fromarray(out).save("mono_1024.png")
