#!/usr/bin/env python3
"""k36text.py PREFIX -- read the text off a 36-column kernel frame pair.

nctest's v<name> saves PREFIX_0.ppm to PREFIX_3.ppm, consecutive frames: the
kernel draws each glyph line of a character on alternate frames, so a pixel
is ink if it differs from its scanline's most common colour in any of them.
Each cell's 3 x 12 pixels are matched against the kernel's font (Glacier
Belle, parsed from the firmware's vcs_k36.c: $FN2600, default
~/Workspace/fujinet-firmware/pico/atari-2600). The grid's origin is found by
NetCat's frame, measured once (ORIGIN); --search finds it again.

Prints the 14 rows, '?' for a cell no glyph matches and a full block for
the cursor. --raw also prints each row's match distances; --search finds
the origin instead of using the measured one.
"""
import os
import re
import sys
from collections import Counter

ROWS, COLS, LINES, PITCH = 14, 36, 12, 14


def font_from_firmware():
    root = os.environ.get("FN2600", os.path.expanduser(
        "~/Workspace/fujinet-firmware/pico/atari-2600"))
    src = open(os.path.join(root, "firmware", "src", "vcs_k36.c")).read()
    body = src[src.index("static const uint8_t font[96]"):]
    body = body[:body.index("};")]
    glyphs = {}
    code = 32
    for row in re.finditer(r"\{([0-9,\s]+)\}", body):
        glyphs[chr(code)] = tuple(int(value) for value in row.group(1).split(","))
        code += 1
    glyphs["\u2588"] = (7,) * LINES  # the cursor's block
    return glyphs


def read_ppm(path):
    with open(path, "rb") as src:
        data = src.read()
    parts = data.split(b"\n", 3)
    width, height = (int(value) for value in parts[1].split())
    pix = parts[3]
    return width, height, [[tuple(pix[(ypos * width + xpos) * 3:(ypos * width + xpos) * 3 + 3])
                            for xpos in range(width)] for ypos in range(height)]


def ink_map(prefix):
    frames = [read_ppm("%s_%d.ppm" % (prefix, idx)) for idx in range(4)
              if os.path.exists("%s_%d.ppm" % (prefix, idx))]
    width, height = frames[0][0], min(frame[1] for frame in frames)
    ink = [[False] * width for _row in range(height)]
    for frame in frames:
        pix = frame[2]
        for ypos in range(height):
            mode = Counter(pix[ypos]).most_common(1)[0][0]
            for xpos in range(width):
                if pix[ypos][xpos] != mode:
                    ink[ypos][xpos] = True
    return ink


def cell_bits(ink, left, top, row, col):
    xpos = left + 4 * col
    out = []
    for line in range(LINES):
        ypos = top + PITCH * row + line
        bits = 0
        for dot in range(3):
            bits <<= 1
            if 0 <= ypos < len(ink) and 0 <= xpos + dot < len(ink[0]) and ink[ypos][xpos + dot]:
                bits |= 1
        out.append(bits)
    return tuple(out)


def best(glyphs, bits):
    if not any(bits):
        return " ", 0
    score = {chr_: sum(bin(want ^ have).count("1") for want, have in zip(bits, glyph))
             for chr_, glyph in glyphs.items()}
    pick = min(score, key=lambda cand: (score[cand], not cand.isalpha()))  # O over 0
    return (pick if score[pick] <= 2 else "?"), score[pick]


ORIGIN = (8, 17)        # where the kernel puts row 0, column 0 (measured)


def decode(prefix, glyphs, search=False):
    ink = ink_map(prefix)
    if not search:
        return read_rows(ink, glyphs, ORIGIN)
    found = None
    for top in range(0, 40):
        for left in range(6, 11):
            # The most cells that read as a glyph, less those that read as none
            total = 0
            for row in range(ROWS):
                for col in range(COLS):
                    pick, score = best(glyphs, cell_bits(ink, left, top, row, col))
                    if pick == "?":
                        total -= 1
                    elif pick != " ":
                        total += 2 - score
            if found is None or total > found[0]:
                found = (total, left, top)
    return read_rows(ink, glyphs, found[1:])


def read_rows(ink, glyphs, origin):
    left, top = origin
    rows, dists = [], []
    for row in range(ROWS):
        text, dist = "", []
        for col in range(COLS):
            pick, score = best(glyphs, cell_bits(ink, left, top, row, col))
            text += pick
            dist.append(score)
        rows.append(text)
        dists.append(dist)
    return rows, dists, origin


def main():
    args = [arg for arg in sys.argv[1:] if not arg.startswith("--")]
    rows, dists, origin = decode(args[0], font_from_firmware(), "--search" in sys.argv)
    for row, text in enumerate(rows):
        print("%2d|%s|" % (row, text))
        if "--raw" in sys.argv:
            print("  ", dists[row])
    if "--raw" in sys.argv:
        print("origin", origin)


if __name__ == "__main__":
    main()
