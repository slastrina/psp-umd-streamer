#!/usr/bin/env python3
"""XMB artwork for the EBOOT (launcher/ICON0.PNG 144x80, launcher/PIC1.PNG 480x272):
a UMD and a USB plug in the status screen's navy and green. Original art."""
import math, os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = os.path.join(os.path.dirname(__file__), "..", "launcher")
FUT = "/System/Library/Fonts/Supplemental/Futura.ttc"
MONO = "/System/Library/Fonts/SFNSMono.ttf"
GREEN, AMBER, INK = (92, 214, 120), (255, 176, 48), (230, 234, 242)

def font(path, size, index=0):
    try:
        return ImageFont.truetype(path, size, index=index)
    except Exception:
        return ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", size)

def backdrop(w, h):
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        t = y / (h - 1)
        d.line([(0, y), (w, y)], fill=(int(11 + 6 * t), int(15 + 10 * t), int(26 + 18 * t)))
    glow = Image.new("RGB", (w, h))
    gd = ImageDraw.Draw(glow)
    gd.ellipse([w * 0.55, -h * 0.4, w * 1.25, h * 0.8], fill=(40, 70, 130))
    return Image.blend(img, glow.filter(ImageFilter.GaussianBlur(w // 8)), 0.35)

def umd(d, cx, cy, r):
    # shell: a round top over a flatter bottom (the UMD's teardrop-ish outline)
    shell = (228, 230, 234)
    d.ellipse([cx - r, cy - r * 0.97, cx + r, cy + r * 0.93], fill=shell)
    d.rounded_rectangle([cx - r, cy, cx + r, cy + r * 1.05], radius=int(r * 0.22), fill=shell)
    d.rounded_rectangle([cx - r * 0.86, cy + r * 0.9, cx - r * 0.6, cy + r * 0.98], radius=int(r * 0.04) + 1, fill=(206, 209, 214))
    d.ellipse([cx - r * 0.88, cy - r * 0.86, cx + r * 0.88, cy + r * 0.9], fill=(190, 196, 204))
    for k, c in enumerate([(205, 210, 218), (236, 239, 243), (196, 202, 210)]):
        rr = r * (0.84 - k * 0.2)
        d.ellipse([cx - rr, cy - rr + r * 0.02, cx + rr, cy + rr + r * 0.02], outline=c, width=max(1, int(r * 0.05)))
    d.ellipse([cx - r * 0.3, cy - r * 0.28, cx + r * 0.3, cy + r * 0.32], fill=(244, 245, 247))
    d.ellipse([cx - r * 0.1, cy - r * 0.08, cx + r * 0.1, cy + r * 0.12], fill=(42, 44, 49))

def usb_plug(d, x, y, s, color):
    d.rounded_rectangle([x, y, x + 9 * s, y + 14 * s], radius=int(1.6 * s), fill=color)
    d.rectangle([x + 1.6 * s, y - 6 * s, x + 7.4 * s, y], fill=(200, 205, 212))
    d.rectangle([x + 2.6 * s, y - 4.6 * s, x + 3.8 * s, y - 2.8 * s], fill=(40, 44, 50))
    d.rectangle([x + 5.2 * s, y - 4.6 * s, x + 6.4 * s, y - 2.8 * s], fill=(40, 44, 50))

def arrow(d, x0, x1, y, w, color):
    d.line([(x0, y), (x1 - w * 2, y)], fill=color, width=w)
    d.polygon([(x1, y), (x1 - w * 3, y - w * 2), (x1 - w * 3, y + w * 2)], fill=color)

# PIC1: 480x272 background
pic = backdrop(480, 272)
d = ImageDraw.Draw(pic)
for k in range(9):                                   # faint data lines
    y = 30 + k * 26
    d.line([(0, y), (480, y)], fill=(30, 44, 70), width=1)
umd(d, 330, 132, 74)
usb_plug(d, 420, 168, 4.2, GREEN)
arrow(d, 336, 410, 225, 4, GREEN)
d.text((34, 92), "UMD-USB", font=font(FUT, 46, 4), fill=INK)
d.text((36, 146), "BRIDGE", font=font(FUT, 30, 4), fill=GREEN)
d.text((38, 196), "Power on. Insert a UMD.\nIt's on USB.", font=font(MONO, 13), fill=(140, 152, 172), spacing=5)
pic.save(os.path.join(OUT, "PIC1.PNG"), optimize=True)

# ICON0: 144x80
ic = backdrop(144, 80)
d = ImageDraw.Draw(ic)
umd(d, 36, 41, 24)
arrow(d, 64, 88, 41, 3, GREEN)
usb_plug(d, 96, 33, 2.2, GREEN)
d.text((118, 26), "", font=font(FUT, 10), fill=INK)
d.rectangle([0, 0, 143, 79], outline=(40, 52, 76))
ic.save(os.path.join(OUT, "ICON0.PNG"), optimize=True)
print("wrote ICON0.PNG and PIC1.PNG")
