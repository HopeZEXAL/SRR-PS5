#!/usr/bin/env python3
"""The title's icon0.png (512x512) and pic0.png (1920x1080): original art, drawn here at build time with the
standard library only (no picture files in git: tools/check_no_game_data.py refuses binaries).

  make_art.py OUT_DIR [TITLE]

A blue-to-teal gradient, speed streaks, and TITLE (default SRR-PS5) in a blocky pixel font."""
import os
import struct
import sys
import zlib

# 5x7 pixel font: only the letters the titles use
FONT = {
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    " ": ["00000"] * 7,
}


def png(path, w, h, rows):
    raw = b"".join(b"\x00" + bytes(r) for r in rows)
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def draw(w, h, title):
    px = [bytearray(w * 3) for _ in range(h)]
    for y in range(h):
        t = y / h
        c = bytes((int(10 + 20 * t), int(30 + 90 * t), int(90 + 80 * t)))
        px[y][:] = c * w

    def rect(x0, y0, x1, y1, col):
        for y in range(max(0, y0), min(h, y1)):
            for x in range(max(0, x0), min(w, x1)):
                px[y][3 * x:3 * x + 3] = col

    th = max(3, h // 150)
    for i in range(7):  # speed streaks
        y = int(h * (0.12 + 0.05 * i))
        x0 = int(w * (0.08 + 0.04 * (i % 3)))
        rect(x0, y, x0 + int(w * (0.4 + 0.08 * (i % 4))), y + th, bytes((120, 220, 255)))
    cell = max(2, int(w * 0.8 / (len(title) * 6)))  # pixel size of the font
    tw = len(title) * 6 * cell - cell
    x, y = (w - tw) // 2, int(h * 0.58)
    for ch in title:
        for r, line in enumerate(FONT.get(ch, FONT[" "])):
            for cidx, bit in enumerate(line):
                if bit == "1":
                    rect(x + cidx * cell, y + r * cell, x + (cidx + 1) * cell, y + (r + 1) * cell, b"\xff\xff\xff")
        x += 6 * cell
    return px


def main():
    out = sys.argv[1]
    title = sys.argv[2] if len(sys.argv) > 2 else "SRR-PS5"
    os.makedirs(out, exist_ok=True)
    png(os.path.join(out, "icon0.png"), 512, 512, draw(512, 512, title))
    png(os.path.join(out, "pic0.png"), 1920, 1080, draw(1920, 1080, title))


if __name__ == "__main__":
    main()
