#!/usr/bin/env python3
"""README images from the rendered status screens (test/ui_preview.sh output).
    make_readme_images.py <shots_dir> <out_dir>"""
import sys, os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

shots, out = sys.argv[1], sys.argv[2]
FONT = "/System/Library/Fonts/Supplemental/Futura.ttc"

def screen(name, scale=2):
    im = Image.open(os.path.join(shots, name)).convert("RGB")
    return im.resize((im.width * scale, im.height * scale), Image.NEAREST)

def rounded(im, r):
    mask = Image.new("L", im.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, im.width - 1, im.height - 1], r, fill=255)
    o = Image.new("RGBA", im.size, (0, 0, 0, 0))
    o.paste(im, (0, 0), mask)
    return o

def shadowed(canvas, im, xy, blur=24, offset=(0, 14), alpha=150):
    sh = Image.new("RGBA", (im.width + blur * 4, im.height + blur * 4), (0, 0, 0, 0))
    a = im.split()[-1].point(lambda v: v * alpha // 255)
    sh.paste((0, 0, 0, 255), (blur * 2, blur * 2), a)
    sh = sh.filter(ImageFilter.GaussianBlur(blur))
    canvas.alpha_composite(sh, (xy[0] - blur * 2 + offset[0], xy[1] - blur * 2 + offset[1]))
    canvas.alpha_composite(im, xy)

# --- hero: the ready screen in a generic handheld --------------------------
scr = screen("3_ready.png")                       # 960x544
W, H = 1600, 900
bg = Image.new("RGBA", (W, H))
d = ImageDraw.Draw(bg)
for y in range(H):                                 # soft vertical gradient
    t = y / H
    d.line([(0, y), (W, y)], fill=(int(24 + 10 * t), int(26 + 14 * t), int(40 + 22 * t), 255))
bw, bh = 1460, 640
bx, by = (W - bw) // 2, (H - bh) // 2
body = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
bd = ImageDraw.Draw(body)
bd.rounded_rectangle([0, 0, bw - 1, bh - 1], 300, fill=(26, 27, 31, 255), outline=(70, 72, 80, 255), width=3)
bd.rounded_rectangle([12, 12, bw - 13, bh - 13], 290, outline=(44, 46, 52, 255), width=2)
sx, sy = (bw - scr.width) // 2, (bh - scr.height) // 2
bd.rounded_rectangle([sx - 18, sy - 18, sx + scr.width + 17, sy + scr.height + 17], 14, fill=(8, 8, 10, 255))
body.paste(scr, (sx, sy))
# d-pad
cx, cy = 125, bh // 2
for dx, dy in [(0, -48), (0, 48), (-48, 0), (48, 0)]:
    bd.rounded_rectangle([cx + dx - 22, cy + dy - 22, cx + dx + 22, cy + dy + 22], 6, fill=(48, 50, 56, 255))
bd.ellipse([cx - 14, cy - 14, cx + 14, cy + 14], fill=(40, 42, 48, 255))
# face buttons with drawn symbols
cx2 = bw - 125
glyph = (150, 156, 170, 255)
for (dx, dy, kind) in [(0, -50, "tri"), (50, 0, "circ"), (0, 50, "x"), (-50, 0, "sq")]:
    x, y = cx2 + dx, cy + dy
    bd.ellipse([x - 24, y - 24, x + 24, y + 24], fill=(48, 50, 56, 255))
    if kind == "tri": bd.polygon([(x, y - 11), (x - 11, y + 8), (x + 11, y + 8)], outline=glyph, width=3)
    if kind == "circ": bd.ellipse([x - 10, y - 10, x + 10, y + 10], outline=glyph, width=3)
    if kind == "x": bd.line([(x - 9, y - 9), (x + 9, y + 9)], fill=glyph, width=3); bd.line([(x - 9, y + 9), (x + 9, y - 9)], fill=glyph, width=3)
    if kind == "sq": bd.rectangle([x - 9, y - 9, x + 9, y + 9], outline=glyph, width=3)
# small buttons under the screen
for i, lab in enumerate(["HOME", "SELECT", "START"]):
    x = bw // 2 - 170 + i * 170
    bd.rounded_rectangle([x - 34, bh - 46, x + 34, bh - 30], 8, fill=(48, 50, 56, 255))
shadowed(bg, body, (bx, by), blur=30, offset=(0, 24), alpha=170)
bg.convert("RGB").save(os.path.join(out, "hero.png"), optimize=True)

# --- gallery: three states ---------------------------------------------------
tiles = [screen(n) for n in ("1_waiting.png", "3_ready.png", "4_update.png")]
tw, th = tiles[0].size
gap, pad = 48, 56
G = Image.new("RGBA", (pad * 2 + tw * 3 + gap * 2, pad * 2 + th), (0, 0, 0, 0))
gd = ImageDraw.Draw(G)
gd.rounded_rectangle([0, 0, G.width - 1, G.height - 1], 36, fill=(24, 26, 38, 255))
for i, t in enumerate(tiles):
    shadowed(G, rounded(t.convert("RGBA"), 18), (pad + i * (tw + gap), pad), blur=18, offset=(0, 10))
G = G.resize((G.width // 2, G.height // 2), Image.LANCZOS)
G.save(os.path.join(out, "screens.png"), optimize=True)

for n, dst in (("1_waiting.png", "screen-waiting.png"), ("3_ready.png", "screen-ready.png"), ("4_update.png", "screen-update.png")):
    rounded(screen(n).convert("RGBA"), 16).save(os.path.join(out, dst), optimize=True)
print("ok")
