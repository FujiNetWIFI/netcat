#!/usr/bin/env python3
"""vtgen.py SEED COUNT OUT -- a random stream of what NetCat's C1P terminal
reads (printable runs, controls, ESC and CSI sequences with random
parameters, SGR colours, the line-drawing set), for vtcmp.py.

It plays each piece into pyte along the way, and after any piece leaving
pyte's cursor past the last column (a wrap pending), it sends a CUP: pyte
keeps that state as column 81, where its relative moves, BS and erases
count from one column further right than a VT100's (and term.c's). The wrap
itself is in wrap12.txt. What pyte lacks or does otherwise than a VT100 is
left out: SU, SD, SCOSC, SCORC, HPA, NEL, DECALN (vtcases.txt has them).
"""
import random
import sys

import pyte

import vtcmp

CTRLS = b"\r\n\b\t\x0b\x0c\x0e\x0f\x07"


def csi(rng):
    final = rng.choice("ABCDEFGHJKLMPX@dfrhlmn")       # (pyte has no S T s u `)
    big = rng.random() < 0.1
    most = 2 if final in "Hfr" else 0 if final in "su" else 1
    nums = [rng.randint(0, 90 if big else 30) for _num in range(rng.randint(0, most))]
    if final in "hl":
        mode = rng.choice((1, 6, 7, 25))
        # (pyte fails on DECOM with no margins set)
        return "%s\x1b[?%d%s" % ("\x1b[1;24r" if mode == 6 else "", mode, final)
    if final == "m":
        nums = [rng.choice((0, 7, 27, 39, 49) + tuple(range(30, 38)) + tuple(range(40, 48))
                           + tuple(range(90, 98))) for _num in range(rng.randint(1, 3))]
    if final == "n":
        nums = [rng.choice((5, 6))]
    if final in "JK":           # (pyte fails on ED 3 and up)
        nums = [rng.choice((0, 1, 2))] if nums else []
    if final == "r" and rng.random() < 0.5:
        top = rng.randint(1, 20)
        nums = [top, rng.randint(top + 1, 24)]
    return "\x1b[" + ";".join(str(num) for num in nums) + final


def piece(rng):
    pick = rng.random()
    if pick < 0.35:
        return bytes(rng.randint(0x20, 0x7E) for _num in range(rng.randint(1, 40)))
    if pick < 0.5:
        return bytes([rng.choice(CTRLS)])
    if pick < 0.85:
        return csi(rng).encode()
    # (pyte's NEL has no CR, and its DECALN leaves the cursor)
    esc = rng.choice(["7", "8", "D", "M", "(0", "(B", ")0", ")B", "c"])
    if esc == "c" and rng.random() < 0.8:
        esc = "D"
    return ("\x1b" + esc).encode()


def main():
    rng = random.Random(int(sys.argv[1]))
    count = int(sys.argv[2])
    screen = vtcmp.Screen(80, 24)
    stream = pyte.ByteStream(screen)
    stream.use_utf8 = False
    out = bytearray()
    for _num in range(count):
        data = piece(rng)
        stream.feed(data)
        out += data
        if screen.cursor.x >= 80:
            fix = b"\x1b[%d;%dH" % (rng.randint(1, 24), rng.randint(1, 80))
            stream.feed(fix)
            out += fix
    open(sys.argv[3], "wb").write(out)


if __name__ == "__main__":
    main()
