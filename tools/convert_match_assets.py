# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
"""Bake Blobby Volley 2 match assets into ROM data. GPL-2.0-or-later."""
import argparse
from pathlib import Path
import wave

from sample_bmp import read_bmp

notice = ("// Blobby Volley 2 v1.1.1 asset data, GPL-2.0-or-later. Converted for Blobby 64\n"
          "// in 2026 by tools/convert_match_assets.py from the unmodified originals in\n"
          "// assets/upstream/data/. Do not edit. CREDITS.md names the authors and changes.\n")


def numbers(values):
    return ",".join(map(str, values))


def whistle(data):
    with wave.open(str(data / "sounds/pfiff.wav")) as wav:
        assert (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) == (44100, 1, 1)
        raw = wav.readframes(wav.getnframes())
    # Pair-average into signed mono at the mixer's 22050 Hz.
    pcm = [(a + b) // 2 - 128 for a, b in zip(raw[::2], raw[1::2])]
    return "constexpr int8_t kWhistle[] = {" + numbers(pcm) + "};\n"


def ball(data):
    lines = ["alignas(16) constexpr uint8_t kBallFrames[16][32][32] = {"]
    for frame in range(1, 17):
        rows = read_bmp(data / f"gfx/ball{frame:02}.bmp")[::-1]
        assert len(rows) == len(rows[0]) == 64
        lines.append("{")
        for y in range(0, 64, 2):
            line = []
            for x in range(0, 64, 2):
                # Skip the transparent black border when averaging the gray skin.
                pixels = [p[0] for row in rows[y:y+2] for p in row[x:x+2] if p[0]]
                line.append(sum(pixels) // len(pixels) if pixels else 0)
            lines.append("{" + numbers(line) + "},")
        lines.append("},")
    return "\n".join(lines) + "\n};\n"


def courts(data):
    """Filter the indexed beach and stadium into native RGBA5551 backdrops."""
    lines = ["alignas(16) constexpr uint16_t kCourts[2][240][320] = {"]
    for strand in (2, 1):
        rows = read_bmp(data / f"backgrounds/strand{strand}.bmp")[::-1]
        assert len(rows) == 600 and len(rows[0]) == 800
        # Replace the baked post and net shadow with nearby scenery.
        # Blend toward the untouched sand beyond the right edge of the net.
        for y in range(274, 600):
            row = rows[y]
            end = 413 if y < 390 else 453 + (y-390)//2
            for x in range(388, end+14):
                src = row[387-(x-388)] if y >= 390 else row[x-40]
                weight = min(14, end+14-x)
                row[x] = tuple((a*weight + b*(14-weight))//14 for a,b in zip(src,row[x]))

        # Floyd-Steinberg error diffusion to five bits per channel: the sky
        # and sand gradients would band otherwise. The copy blit shows the
        # result as it is, so this costs nothing in the game.
        carry = [[[0.0]*3 for _ in range(322)] for _ in range(241)]
        lines.append("{")
        for y in range(240):
            line = []
            for x in range(320):
                samples = [row[i] for row in rows[y*5//2:(y+1)*5//2]
                           for i in range(x*5//2, (x+1)*5//2)]
                packed = 1
                for c, shift in enumerate((11, 6, 1)):
                    # Level n stands for 8n+4, the centre of what >>3 maps to it.
                    level = sum(s[c] for s in samples)/len(samples)/8 - .5 + carry[y][x+1][c]
                    q = min(31, max(0, int(level + .5)))
                    for dx, dy, weight in ((1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)):
                        carry[y+dy][x+1+dx][c] += (level - q)*weight/16
                    packed |= q << shift
                line.append(packed)
            lines.append("{" + numbers(line) + "},")
        lines.append("},")
    return "\n".join(lines) + "\n};\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path, help="upstream game data directory")
    parser.add_argument("output", type=Path, help="directory for the converted C++ includes")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for convert in (courts, ball, whistle):
        target = args.output / f"{convert.__name__}.inc"
        target.write_text(notice + convert(args.data))
