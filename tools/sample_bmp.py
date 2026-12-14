#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
"""Sample representative colors from upstream Blobby Volley 2 BMPs.

Read-only analysis tool for the asset step; prints average colors of image
bands so the N64 renderer can use vertex colors sampled from the original
beach. Runs inside the builder container; no host deps.
"""
import struct
import sys


def read_bmp(path):
    with open(path, "rb") as f:
        data = f.read()
    assert data[:2] == b"BM", "not a BMP"
    offset = struct.unpack("<I", data[10:14])[0]
    width, height = struct.unpack("<ii", data[18:26])
    bpp = struct.unpack("<H", data[28:30])[0]
    compression = struct.unpack("<I", data[30:34])[0]
    assert compression == 0, f"compressed bmp not supported (comp={compression})"
    dib_size = struct.unpack("<I", data[14:18])[0]
    palette = None
    if bpp == 8:
        palette_off = 14 + dib_size  # palette follows the DIB header
        ncolors = 256
        palette = []
        for i in range(ncolors):
            ent = data[palette_off + i * 4 : palette_off + i * 4 + 4]
            palette.append((ent[2], ent[1], ent[0]))  # BGR -> RGB
    assert bpp in (8, 24, 32), f"unsupported bmp {bpp}bpp"
    rows = []
    row_bytes = ((bpp * width + 31) // 32) * 4
    bottom_up = height > 0
    h = abs(height)
    for y in range(h):
        row_off = offset + y * row_bytes
        row = []
        for x in range(width):
            i = row_off + x * (bpp // 8)
            if bpp == 8:
                row.append(palette[data[i]])
            else:
                b, g, r = data[i], data[i + 1], data[i + 2]
                row.append((r, g, b))
        rows.append(row if bottom_up else row[::-1])
    return rows


def avg(rows, y0, y1, x0=0, x1=None):
    if x1 is None:
        x1 = len(rows[0])
    rs = gs = bs = n = 0
    for y in range(max(0, y0), min(len(rows), y1)):
        for x in range(max(0, x0), min(x1, len(rows[y]))):
            r, g, b = rows[y][x]
            rs += r
            gs += g
            bs += b
            n += 1
    return (rs // n, gs // n, bs // n) if n else (0, 0, 0)


def main():
    for path in sys.argv[1:]:
        rows = read_bmp(path)
        h = len(rows)
        w = len(rows[0])
        print(f"{path}: {w}x{h}")
        # Sample horizontal bands: top (sky), middle, bottom (sand/foreground).
        bands = 8
        for i in range(bands):
            y0 = h * i // bands
            y1 = h * (i + 1) // bands
            print(f"  band {i} y[{y0}:{y1}] avg = {avg(rows, y0, y1)}")
        # A few specific points.
        print(f"  center = {avg(rows, h//2-2, h//2+2, w//2-2, w//2+2)}")


if __name__ == "__main__":
    main()