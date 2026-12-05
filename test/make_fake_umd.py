#!/usr/bin/env python3
"""Build a folder laid out like a PSP game UMD, for the host vfat test.

    make_fake_umd.py <out_dir>

Then turn it into an ISO with `hdiutil makehybrid -iso`.
"""
import os
import struct
import sys
import zlib


def png(w, h, rgb):
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    raw = b"".join(b"\0" + bytes(rgb) * w for _ in range(h))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def sfo(entries):
    """entries: list of (key, value) where value is str or int."""
    keys = b""
    data = b""
    index = b""
    for k, v in entries:
        if isinstance(v, int):
            d, fmt, ln, mx = struct.pack("<I", v), 0x0404, 4, 4
        else:
            b = v.encode("utf-8") + b"\0"
            mx = (len(b) + 3) & ~3
            d, fmt, ln = b.ljust(mx, b"\0"), 0x0204, len(b)
        index += struct.pack("<HHIII", len(keys), fmt, ln, mx, len(data))
        keys += k.encode() + b"\0"
        data += d
    keys = keys.ljust((len(keys) + 3) & ~3, b"\0")
    kstart = 20 + len(index)
    dstart = kstart + len(keys)
    return b"\0PSF" + struct.pack("<IIII", 0x0101, kstart, dstart, len(entries)) + index + keys + data


def main(out):
    g = os.path.join(out, "PSP_GAME")
    os.makedirs(os.path.join(g, "SYSDIR"), exist_ok=True)
    with open(os.path.join(out, "UMD_DATA.BIN"), "wb") as f:
        f.write(b"ULJS-99999|DEADBEEF12345678|0001|G")
    with open(os.path.join(g, "PARAM.SFO"), "wb") as f:
        f.write(sfo([("CATEGORY", "UG"), ("DISC_ID", "ULJS99999"), ("DISC_NUMBER", 1),
                     ("DISC_TOTAL", 1), ("DISC_VERSION", "1.00"), ("PARENTAL_LEVEL", 3),
                     ("PSP_SYSTEM_VER", "6.20"), ("REGION", 32768),
                     ("TITLE", 'テスト "Quote" \\ Game')]))
    with open(os.path.join(g, "ICON0.PNG"), "wb") as f:
        f.write(png(144, 80, (200, 40, 40)))
    with open(os.path.join(g, "PIC1.PNG"), "wb") as f:
        f.write(png(480, 272, (20, 40, 160)))
    # Multi-cluster file with a size that isn't sector aligned.
    with open(os.path.join(g, "SND0.AT3"), "wb") as f:
        f.write(os.urandom(300_001))
    with open(os.path.join(g, "SYSDIR", "EBOOT.BIN"), "wb") as f:
        f.write(os.urandom(6 * 1024 * 1024 + 123))


if __name__ == "__main__":
    main(sys.argv[1])
