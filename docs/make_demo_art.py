#!/usr/bin/env python3
"""Original artwork for a fictional demo disc, used for screenshots
(docs/demo-disc/PSP_GAME/ICON0.PNG and PIC1.PNG). No game assets involved."""
import math, os, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "demo-disc", "PSP_GAME")
FONT = "/System/Library/Fonts/Supplemental/Futura.ttc"

def font(size, index=4):          # Futura Condensed ExtraBold
    try:
        return ImageFont.truetype(FONT, size, index=index)
    except Exception:
        return ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", size)

def gradient(w, h, top, bottom):
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        t = y / (h - 1)
        d.line([(0, y), (w, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)))
    return img

def disc(d, cx, cy, r, ring, hub):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=ring, width=max(2, r // 14))
    d.ellipse([cx - r * 0.72, cy - r * 0.72, cx + r * 0.72, cy + r * 0.72], outline=ring, width=max(1, r // 30))
    d.ellipse([cx - r * 0.24, cy - r * 0.24, cx + r * 0.24, cy + r * 0.24], fill=hub)

# PIC1: 480x272 background
w, h = 480, 272
pic = gradient(w, h, (18, 10, 52), (8, 40, 78))
glow = Image.new("RGB", (w, h), (0, 0, 0))
g = ImageDraw.Draw(glow)
for i, (x, y, r, c) in enumerate([(370, 70, 120, (190, 60, 160)), (90, 220, 140, (30, 140, 200)), (250, 150, 60, (240, 170, 60))]):
    g.ellipse([x - r, y - r, x + r, y + r], fill=c)
glow = glow.filter(ImageFilter.GaussianBlur(60))
pic = Image.blend(pic, Image.eval(glow, lambda v: v), 0.45)
d = ImageDraw.Draw(pic)
for k in range(14):                                   # sweeping lines
    y0 = 40 + k * 16
    pts = [(x, y0 + 18 * math.sin((x / 480) * math.pi * 2 + k * 0.4)) for x in range(0, 481, 8)]
    d.line(pts, fill=(120, 170, 255) if k % 3 else (255, 190, 90), width=1)
disc(d, 360, 136, 70, (230, 236, 255), (240, 170, 60))
d.text((40, 96), "DEMO", font=font(64), fill=(255, 255, 255))
d.text((44, 166), "D I S C", font=font(26, 0), fill=(255, 196, 90))
pic.save(os.path.join(OUT, "PIC1.PNG"))

# ICON0: 144x80
icon = gradient(144, 80, (34, 20, 86), (10, 60, 110))
d = ImageDraw.Draw(icon)
disc(d, 112, 40, 26, (230, 236, 255), (240, 170, 60))
d.text((10, 14), "DEMO", font=font(30), fill=(255, 255, 255))
d.text((12, 50), "D I S C", font=font(12, 0), fill=(255, 196, 90))
icon.save(os.path.join(OUT, "ICON0.PNG"))
print("wrote", OUT)
