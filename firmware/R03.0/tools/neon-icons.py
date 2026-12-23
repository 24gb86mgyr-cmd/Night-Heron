#!/usr/bin/env python3
"""Draws the neon signs that the original twelve (CarouselArt.h) do not cover, in the same style:
a white-hot core, a colored tube and a soft halo on black. Writes src/NeonIcons.h.
Needs cairocffi and Pillow.   python3 tools/neon-icons.py [--preview FILE]"""
import math, sys
from pathlib import Path
import cairocffi as cairo
from PIL import Image, ImageChops, ImageFilter

W, H, S = 128, 72, 4          # drawn at 4x, then reduced
PINK, VIOLET, CYAN, GREEN = (255, 50, 225), (160, 60, 255), (0, 190, 255), (20, 235, 120)

def layer(draw, width):
    surface = cairo.ImageSurface(cairo.FORMAT_A8, W * S, H * S)
    c = cairo.Context(surface); c.scale(S, S)
    c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_width(width)
    draw(c); c.stroke(); surface.flush()
    big = Image.frombytes('L', (surface.get_stride(), H * S), bytes(surface.get_data())).crop((0, 0, W * S, H * S))
    return big.resize((W, H), Image.LANCZOS)

def tint(mask, color, gain=1.0):
    return Image.merge('RGB', [mask.point(lambda v, k=k: min(255, int(v * gain * k / 255))) for k in color])

def sign(parts):
    out = Image.new('RGB', (W, H))
    for color, draw in parts:
        tube = layer(draw, 2.6); core = layer(draw, 1.7)
        for radius, gain in ((6, .42), (2.2, .62)):
            out = ImageChops.add(out, tint(tube.filter(ImageFilter.GaussianBlur(radius)), color, gain))
        out = Image.composite(Image.new('RGB', (W, H), color), out, tube)
        out = Image.composite(Image.new('RGB', (W, H), tuple(int(255 - (255 - k) * .1) for k in color)), out, core)
    # The halo ends before the edge, as in the original art.
    px = out.load()
    for y in range(H):
        for x in range(W):
            fade = max(0., min(1., min(x, W - 1 - x) / 14, (y - 2) / 5, (H - 3 - y) / 5))
            px[x, y] = tuple(int(v * fade) if max(px[x, y]) < 90 else v for v in px[x, y])
    return out

def ring(c, x, y, r): c.new_sub_path(); c.arc(x, y, r, 0, 2 * math.pi)

def mesh():
    cx, cy, R, r = 64, 36, 25, 5
    node = [(cx + 1.12 * R * math.sin(k * math.pi / 3), cy - R * math.cos(k * math.pi / 3)) for k in range(6)]
    def cut(c, a, b, ra, rb):
        d = math.dist(a, b); ux, uy = (b[0] - a[0]) / d, (b[1] - a[1]) / d
        c.move_to(a[0] + ux * ra, a[1] + uy * ra); c.line_to(b[0] - ux * rb, b[1] - uy * rb)
    def links(c):
        for k in range(6):
            cut(c, node[k], node[(k + 1) % 6], r + 2, r + 2); cut(c, (cx, cy), node[k], 9, r + 2)
    def nodes(c):
        for x, y in node: ring(c, x, y, r)
    return [(VIOLET, links), (PINK, nodes), (PINK, lambda c: ring(c, cx, cy, 6.5))]

def talk():
    def bubble(c):
        x, y, w, h, q = 26, 9, 60, 40, 8
        c.move_to(x + q, y); c.line_to(x + w - q, y); c.arc(x + w - q, y + q, q, -math.pi / 2, 0)
        c.line_to(x + w, y + h - q); c.arc(x + w - q, y + h - q, q, 0, math.pi / 2)
        c.line_to(x + 30, y + h); c.line_to(x + 17, y + h + 13); c.line_to(x + 17, y + h)
        c.line_to(x + q, y + h); c.arc(x + q, y + h - q, q, math.pi / 2, math.pi)
        c.line_to(x, y + q); c.arc(x + q, y + q, q, math.pi, 1.5 * math.pi)
    def text(c):
        for y, a, b in ((21, 38, 74), (29, 38, 74), (37, 38, 60)): c.move_to(a, y); c.line_to(b, y)
    def waves(c):
        for r in (9, 16): c.new_sub_path(); c.arc(86, 29, r + 3, -.75, .75)
    return [(CYAN, bubble), (GREEN, text), (VIOLET, waves)]

signs = [('zigbee_thread', sign(mesh())), ('meshcore', sign(talk()))]
root = Path(__file__).resolve().parents[1]
rows = ['#pragma once', '#include <stdint.h>', '#include "CarouselArt.h"',
        '// Written by tools/neon-icons.py: signs for the cards that the original twelve do not cover. RGB565, flash-resident.',
        'namespace NHCarousel {', f'constexpr unsigned ICONS={len(signs)};',
        'static const uint16_t icons[ICONS][WIDTH*HEIGHT] PROGMEM = {']
for name, image in signs:
    rows.append(f' {{ // {name}')
    data = [((r & 248) << 8) | ((g & 252) << 3) | (b >> 3) for r, g, b in (image.getpixel((x, y)) for y in range(H) for x in range(W))]
    rows += ['  ' + ','.join(f'{v:#06x}' for v in data[i:i + 16]) + ',' for i in range(0, len(data), 16)]
    rows.append(' },')
rows += ['};', '}', '']
(root / 'src/NeonIcons.h').write_text('\n'.join(rows))
if '--preview' in sys.argv:
    sheet = Image.new('RGB', (W * len(signs), H))
    for i, (_, image) in enumerate(signs): sheet.paste(image, (i * W, 0))
    sheet.resize((W * len(signs) * 4, H * 4), Image.NEAREST).save(sys.argv[sys.argv.index('--preview') + 1])
