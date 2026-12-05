#!/usr/bin/env python3
"""Compare png_mini output against macOS's decoder (sips -> uncompressed BMP).

    png_check.py <host_png binary> <workdir> <png>...

Also generates palette and RGBA test images to cover the other code paths.
"""
import os
import struct
import subprocess
import sys
import zlib


def write_png(path, w, h, ctype, rows, plte=None, trns=None):
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    # Use every filter type across rows to exercise the unfilter code.
    bpp = {2: 3, 3: 1, 6: 4}[ctype]
    raw = b""
    prev = bytes(len(rows[0]))
    for y, row in enumerate(rows):
        ft = y % 5
        out = bytearray()
        for x in range(len(row)):
            a = row[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if ft == 0: v = row[x]
            elif ft == 1: v = row[x] - a
            elif ft == 2: v = row[x] - b
            elif ft == 3: v = row[x] - ((a + b) >> 1)
            else:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                v = row[x] - pr
            out.append(v & 0xFF)
        raw += bytes([ft]) + bytes(out)
        prev = row
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, ctype, 0, 0, 0))
    if plte: data += chunk(b"PLTE", plte)
    if trns: data += chunk(b"tRNS", trns)
    z = zlib.compress(raw, 9)
    data += chunk(b"IDAT", z[: len(z) // 2]) + chunk(b"IDAT", z[len(z) // 2:])   # split IDAT
    data += chunk(b"IEND", b"")
    open(path, "wb").write(data)


def decode_ours(tool, png, out):
    subprocess.run([tool, png, out], check=True, stdout=subprocess.DEVNULL)
    d = open(out, "rb").read()
    w, h = struct.unpack_from("<II", d)
    return w, h, d[8:]


def decode_sips(png, work):
    bmp = os.path.join(work, os.path.basename(png) + ".bmp")
    subprocess.run(["sips", "-s", "format", "bmp", png, "--out", bmp], check=True, stdout=subprocess.DEVNULL)
    d = open(bmp, "rb").read()
    off = struct.unpack_from("<I", d, 10)[0]
    w, h = struct.unpack_from("<ii", d, 18)
    bpp = struct.unpack_from("<H", d, 28)[0] // 8
    stride = (w * bpp + 3) & ~3
    px = []
    for y in range(abs(h)):
        sy = abs(h) - 1 - y if h > 0 else y
        row = d[off + sy * stride: off + sy * stride + w * bpp]
        for x in range(w):
            b, g, r = row[x * bpp], row[x * bpp + 1], row[x * bpp + 2]
            a = row[x * bpp + 3] if bpp == 4 else 255
            px.append((r, g, b, a))
    return w, abs(h), px


def main():
    tool, work, pngs = sys.argv[1], sys.argv[2], sys.argv[3:]
    cases = [(p, None) for p in pngs]          # real files: compare against sips

    # Generated images: compare against the pixels we encoded.
    w, h = 37, 23
    rgb = [b"".join(bytes(((x * 7 + y * 3) & 255, (x * y) & 255, (255 - x * 5) & 255)) for x in range(w)) for y in range(h)]
    p = os.path.join(work, "gen_rgb.png"); write_png(p, w, h, 2, rgb)
    cases.append((p, [tuple(r[x * 3:x * 3 + 3]) + (255,) for r in rgb for x in range(w)]))
    plte = b"".join(bytes((i * 40 & 255, 255 - i * 30 & 255, i * 90 & 255)) for i in range(6))
    trns = bytes((255, 128, 0))
    pal = [bytes((x + y) % 6 for x in range(w)) for y in range(h)]
    p = os.path.join(work, "gen_pal.png"); write_png(p, w, h, 3, pal, plte=plte, trns=trns)
    cases.append((p, [tuple(plte[i * 3:i * 3 + 3]) + ((trns[i] if i < 3 else 255),) for r in pal for i in r]))
    rgba = [b"".join(bytes((x * 9 & 255, y * 11 & 255, 128, (x * 13 + y) & 255)) for x in range(w)) for y in range(h)]
    p = os.path.join(work, "gen_rgba.png"); write_png(p, w, h, 6, rgba)
    cases.append((p, [tuple(r[x * 4:x * 4 + 4]) for r in rgba for x in range(w)]))

    fail = 0
    for png, expect in cases:
        ow, oh, ours = decode_ours(tool, png, os.path.join(work, "out.rgba"))
        if expect is None:
            sw, sh, ref = decode_sips(png, work)
            n = 3                                   # sips BMP: compare RGB
        else:
            sw, sh, ref, n = w, h, expect, 4        # exact RGBA
        if (ow, oh) != (sw, sh):
            print(f"FAIL {png}: size {ow}x{oh} vs {sw}x{sh}"); fail = 1; continue
        bad = sum(1 for i, px in enumerate(ref) if tuple(ours[i * 4:i * 4 + n]) != tuple(px[:n]))
        print(("OK  " if bad == 0 else "FAIL") + f" {os.path.basename(png)} {ow}x{oh}, {bad} mismatched pixels")
        fail |= bad != 0
    sys.exit(fail)


if __name__ == "__main__":
    main()
