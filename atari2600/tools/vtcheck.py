#!/usr/bin/env python3
"""vtcheck.py DATA PREFIX VROW VCOL [CROW CCOL] -- compare NetCat's window
with an independent VT100's screen.

DATA is the byte stream the fixture sent; pyte (pip install pyte) plays it
on an 80 x 24 screen, and the 14 x 36 window at VROW, VCOL is compared with
what tools/k36text.py reads off the frames at PREFIX. The font draws O and
0 alike, so they compare equal; the cursor's cell (CROW CCOL, if given) is
skipped, since the block blinks; DEC line drawing compares as NetCat draws
it. Exit status 1 on any difference.
"""
import sys

import pyte

import k36text

DRAW = {"─": "-", "│": "|", "┌": "+", "┐": "+", "└": "+", "┘": "+", "├": "+",
        "┤": "+", "┬": "+", "┴": "+", "┼": "+"}


def norm(cell):
    cell = DRAW.get(cell, cell)
    return "0" if cell in "0O" else cell


def main():
    data, prefix = sys.argv[1], sys.argv[2]
    vrow, vcol = int(sys.argv[3]), int(sys.argv[4])
    cursor = (int(sys.argv[5]), int(sys.argv[6])) if len(sys.argv) > 6 else None
    screen = pyte.Screen(80, 24)
    stream = pyte.ByteStream(screen)
    stream.use_utf8 = False         # or pyte ignores the line-drawing set
    stream.feed(open(data, "rb").read())
    want = [line[vcol:vcol + 36].ljust(36) for line in screen.display[vrow:vrow + 14]]
    got = k36text.decode(prefix, k36text.font_from_firmware())[0]
    bad = 0
    for row in range(14):
        cells = [col for col in range(36)
                 if norm(want[row][col]) != norm(got[row][col])
                 and (vrow + row, vcol + col) != cursor]
        mark = " " if not cells else "X"
        print("%s%2d|%s|  |%s|" % (mark, row, got[row], want[row]))
        bad += len(cells)
    print("%d cell(s) differ" % bad)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
