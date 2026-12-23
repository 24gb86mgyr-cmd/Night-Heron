#!/usr/bin/env python3
"""Generate src/PanelFont.h from Quicksand (SIL OFL 1.1, assets/OFL-Quicksand.txt) and, for the Terminal,
M PLUS 1 Code (SIL OFL 1.1, assets/OFL-MPLUS1Code.txt).

Usage: python3 tools/generate-panel-font.py "Quicksand[wght].ttf" "MPLUS1Code[wght].ttf" [preview.png]
Needs Pillow and fontTools. The header is committed, so building the firmware needs neither.

Source used: github.com/google/fonts, ofl/quicksand/Quicksand[wght].ttf at weight 300 and
ofl/mplus1code/MPLUS1Code[wght].ttf at weight 600.

The letters are bent from one tube, like a neon sign: the light weight gives the path, squeezed to the width
of the panel's columns, and one round pen draws every stroke of it equally thick. Each glyph is then nudged
by a fraction of a pixel to where its stems are crispest. Letters keep their own widths, so a line of text has
the rhythm of a sign; digits share one width, so a live value does not shift. No glyph is wider than its
cell, so whatever fitted in 23 columns still fits.

Each glyph is a cell of 4-bit coverage, high nibble first, rows packed without padding, plus its width.
The Terminal keeps a fixed-width console face, one cell per character.
Zero is slashed and l has a foot: 0 O, 1 l I must stay apart in addresses and keys.
"""
import sys
from pathlib import Path
from fontTools.pens.boundsPen import BoundsPen
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FACES = [  # name, cell width, cell height, baseline row, capital height, tube, room between letters
    ("Body", 10, 21, 16, 15, 2.15, 1.7),
    ("Title", 13, 25, 19, 18, 2.6, 2.2),
    ("Hero", 15, 30, 23, 22, 3.1, 2.4),
]
# Index = char - 32 for 32-126, then 95 = degree sign (char 127), 96-99 = arrows (chars 1-4).
CHARS = [chr(c) for c in range(32, 127)] + ["\u00b0", "LEFT", "RIGHT", "UP", "DOWN"]
K = 12        # drawn at 12x, then reduced
EM = 700
root = Path(__file__).resolve().parents[1]
font = instantiateVariableFont(TTFont(sys.argv[1]), {"wght": 300})
path = "/tmp/quicksand-300.ttf"
font.save(path)
font = TTFont(path)
draw_font = ImageFont.truetype(path, EM)
upm, cmap, glyphs = font["head"].unitsPerEm, font.getBestCmap(), font.getGlyphSet()


def bounds(ch):
    pen = BoundsPen(glyphs)
    glyphs[cmap[ord(ch)]].draw(pen)
    return [v / upm for v in pen.bounds] if pen.bounds else None


CAP = bounds("H")[3]
THIN = bounds("l")[2] - bounds("l")[0]                       # the light weight's own stroke


def arrow(name, w, h, base, caps):
    im = Image.new("L", (w * 16, h * 16), 0)               # solid triangles, centred on the capitals
    cx, cy, long, short = w / 2, base - caps / 2, w * 0.46, w * 0.40
    pts = {"LEFT": [(cx - short, cy), (cx + short, cy - long), (cx + short, cy + long)],
           "RIGHT": [(cx + short, cy), (cx - short, cy - long), (cx - short, cy + long)],
           "UP": [(cx, cy - short), (cx - long, cy + short), (cx + long, cy + short)],
           "DOWN": [(cx, cy + short), (cx - long, cy - short), (cx + long, cy - short)]}[name]
    ImageDraw.Draw(im).polygon([(x * 16, y * 16) for x, y in pts], fill=255)
    return [round(15 * v / 255) for v in im.resize((w, h), Image.BOX).tobytes()], w


def face(w, h, base, caps, tube, room):
    sy = (caps - tube) / (CAP - THIN)                         # panel pixels per em: the pen adds the rest of the height
    widest = max(bounds(c)[2] - bounds(c)[0] - THIN for c in "ABCDEFGHJKLNOPRSTUVXYZ0123456789")
    sx = min(sy, (w - room - tube) / widest)
    out = {}

    def path_of(ch, squeeze):                                 # the bare path at 12x, its left edge at x = 0
        b = bounds(ch)
        big = Image.new("L", (EM * 2, EM * 2), 0)
        ImageDraw.Draw(big).text((EM // 2, EM * 3 // 2), ch, font=draw_font, fill=255, anchor="ls")
        px, py = sx * squeeze, sy
        width = (b[2] - b[0] - THIN) * px
        tw = int((width + 6) * K)
        oy = base - tube / 2                                  # the pen's centre runs half a tube above the baseline
        im = big.transform((tw, h * K), Image.AFFINE,
                           (EM / px / K, 0, EM // 2 + (b[0] + THIN / 2) * EM - 3 * EM / px,
                            0, EM / py / K, EM * 3 // 2 - THIN / 2 * EM - oy * EM / py), Image.BICUBIC)
        return im, width

    def pen(im, size):                                        # a round pen: distance from the path, cut at the radius
        im = im.point(lambda v: 255 if v > 70 else 0)
        r = max(1, round((size * K - THIN * (sx + sy) / 2 * K) / 2))
        for step in range(r):                                 # alternating square and diamond steps stay close to a circle
            im = im.filter(ImageFilter.MaxFilter(3)) if step % 5 < 2 else plus(im)
        return im

    def plus(im):
        from PIL import ImageChops
        o = im
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            o = ImageChops.lighter(o, im.transform(im.size, Image.AFFINE, (1, 0, -dx, 0, 1, -dy)))  # no wrapping round
        return o

    for ch in CHARS:
        if len(ch) > 1:
            out[ch] = arrow(ch, w, h, base, caps)
            continue
        if ch == " ":
            out[ch] = ([0] * (w * h), round(w * 0.55))
            continue
        b = bounds(ch)
        natural = (b[2] - b[0] - THIN) * sx + tube
        squeeze = min(1, (w - room * (0.55 if ch in "MWmw@%&" else 1) - tube) / max(0.01, natural - tube))
        im, width = path_of(ch, squeeze)
        d = ImageDraw.Draw(im)
        x0, top, bottom = 3 * K, (base - caps + tube / 2) * K, (base - tube / 2) * K
        if ch == "0":                                         # a slash inside the ring
            d.line((x0 + width * K * .30, bottom - (bottom - top) * .27, x0 + width * K * .70, top + (bottom - top) * .27), fill=255, width=2)
        if ch == "l":                                         # a foot
            foot = caps * .15 * K
            im = Image.new("L", (int((foot / K + 6) * K), h * K), 0)
            d = ImageDraw.Draw(im)
            d.line((x0, top, x0, bottom - foot * .8), fill=255, width=2)
            d.arc((x0, bottom - foot * 1.6, x0 + foot * 1.6, bottom), 90, 180, fill=255, width=2)
            width = foot * .8 / K
        inked = pen(im, tube)
        body = width + tube
        adv = w if ch in "MWmw@" else min(w, max(4, round(body + room)))
        if ch.isdigit():
            adv = min(w, round((max(bounds(c)[2] - bounds(c)[0] for c in "0123456789") - THIN) * sx + tube + room))
        best = None
        spare = adv - body
        for q in range(-5, 6):                                # nudge: the most pixels fully on or fully off
            left = spare / 2 + q / 12
            if left < 0 or left + body > w + .01:
                continue
            cell = inked.transform((w * K, h * K), Image.AFFINE, (1, 0, (3 - tube / 2 - left) * K, 0, 1, 0), Image.BILINEAR).resize((w, h), Image.BOX)
            score = sum(v * v for v in cell.tobytes())
            if best is None or score > best[0]:
                best = (score, cell)
        out[ch] = ([min(15, round(15 * (v / 255) ** 0.85)) for v in best[1].tobytes()], adv)
    return out


def console(w, h, base, caps):                                # one fixed cell per character, as on a Linux console
    mono = instantiateVariableFont(TTFont(sys.argv[2]), {"wght": 600})
    mono.save("/tmp/mplus1code-600.ttf")
    big_font = ImageFont.truetype("/tmp/mplus1code-600.ttf", 1000)
    u = mono["head"].unitsPerEm
    px, py = w / (mono["hmtx"][mono.getBestCmap()[ord("A")]][0] / u * 1000), caps / (mono["OS/2"].sCapHeight / u * 1000)
    made = {}
    for ch in CHARS:
        if len(ch) > 1:
            made[ch] = arrow(ch, w, h, base, caps)
            continue
        im = Image.new("L", (round(w / px), round(h / py)), 0)
        ImageDraw.Draw(im).text((0, round(base / py)), ch, font=big_font, fill=255, anchor="ls")
        made[ch] = ([min(15, round(15 * (v / 255) ** 0.8)) for v in im.resize((w, h), Image.BOX).tobytes()], w)
    return made


out = [
    "#pragma once",
    "// Generated by tools/generate-panel-font.py. Do not edit.",
    "// Drawn from Quicksand, Copyright 2011 The Quicksand Project Authors, SIL Open Font License 1.1",
    "// (assets/OFL-Quicksand.txt); Term from M PLUS 1 Code, Copyright 2021 The M+ FONTS Project Authors, the same",
    "// license (assets/OFL-MPLUS1Code.txt). 4-bit coverage, high nibble first; index = char - 32 for 32-127",
    "// (127 is the degree sign), 96-99 for chars 1-4 (left, right, up, down). adv is each glyph's own width.",
    "#include <stdint.h>",
    "#ifndef PROGMEM",
    "#define PROGMEM",
    "#endif",
    "namespace NH { namespace Type {",
    "struct Face { uint8_t w, h, base, cap; const uint8_t* bits; const uint8_t* adv; };",
]
made = {}
for name, w, h, base, caps, tube, room in FACES + [("Term", 10, 19, 15, 15, 0, 0)]:
    made[name] = cells = face(w, h, base, caps, tube, room) if tube else console(w, h, base, caps)
    size = (w * h + 1) // 2
    out.append(f"static const uint8_t {name}Bits[{len(CHARS)}*{size}] PROGMEM = {{")
    for ch in CHARS:
        px = cells[ch][0] + [0]
        data = [(px[i] << 4) | px[i + 1] for i in range(0, w * h, 2)]
        label = {" ": "space", "\\": "backslash", "\u00b0": "degree"}.get(ch, ch)
        out.append(" " + ",".join(str(v) for v in data) + f", // {label}")
    out.append("};")
    out.append(f"static const uint8_t {name}Adv[{len(CHARS)}] PROGMEM = {{" + ",".join(str(cells[ch][1]) for ch in CHARS) + "};")
    out.append(f"constexpr Face {name}{{{w},{h},{base},{caps},{name}Bits,{name}Adv}};")
out.append("}}")
(root / "src" / "PanelFont.h").write_text("\n".join(out) + "\n")
print("wrote src/PanelFont.h")
if len(sys.argv) > 3:
    lines = [("Title", "ESP32-C5 BRIDGE", (75, 255, 155)), ("Title", "ZIGBEE/THREAD", (245, 86, 235)), ("Body", "NIGHT HERON  04/10", (75, 255, 155)),
             ("Body", "Battery (est.) 3921 mV", (237, 246, 252)), ("Body", "Copy that. Tide gate is open", (255, 191, 80)), ("Body", "0O 1lI 5S 8B 2Z 6b 9g rn m WM", (91, 210, 255)),
             ("Body", "abcdefghijklmnopqrstuvwxyz", (237, 246, 252)), ("Body", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", (237, 246, 252)), ("Body", "!\"#$%&'()*+,-./:;<=>?@[]^_{|}~", (237, 246, 252)), ("Hero", "-93 dBm 76%", (75, 255, 155))]
    im = Image.new("RGB", (270, 300)); y = 2
    for name, s, color in lines:
        w, h = [f for f in FACES if f[0] == name][0][1:3]
        x = 4; m = Image.new("L", im.size, 0)
        for ch in s:
            px, adv = made[name][ch]
            for j in range(h):
                for i in range(w):
                    if px[j * w + i] and x + i < im.width and y + j < im.height: m.putpixel((x + i, y + j), max(m.getpixel((x + i, y + j)), px[j * w + i] * 17))
            x += adv
        halo = m.filter(ImageFilter.GaussianBlur(1.8)).point(lambda v: int(v * .45))
        for layer in (halo, m): im = Image.composite(Image.new("RGB", im.size, color), im, layer)
        y += h + 2
    im.resize((im.width * 4, im.height * 4), Image.NEAREST).save(sys.argv[3])
