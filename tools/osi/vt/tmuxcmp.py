#!/usr/bin/env python3
"""tmuxcmp.py TERMHOST FILE... -- NetCat's C1P terminal (src/osic1p/term.c on
the host, TERMHOST) against tmux playing the same bytes in an 80 x 24 pane:
for what pyte lacks or has otherwise than a VT100 (tools/osi/vt/cases: SU,
SD, SCOSC, SCORC, HPA, NEL, DECALN, G1 as ASCII at the start; tmux ignores
ESC ) 0, which vtcmp.py's fuzzing covers). Compares the text and the cursor. Runs its own tmux server (-L) and stops it. Exit status 1 on any
difference.
"""
import os
import re
import subprocess
import sys
import time

import vtcmp

SOCK = "nc-vt-%d" % os.getpid()
BOX = dict(zip("─│┌┐└┘├┤┬┴┼◆▒°±≤≥π≠£·", "qxlkmjtuwvn`afgyz{|}~"))


def tmux(*args):
    return subprocess.run(["tmux", "-L", SOCK, "-f", "/dev/null"] + list(args),
                          capture_output=True, text=True).stdout


def tmux_screen(path):
    tmux("new-session", "-d", "-x", "80", "-y", "24",
         "stty -opost; cat '%s'; sleep 30" % path)
    time.sleep(0.8)
    text = tmux("capture-pane", "-p", "-N")
    col, row = tmux("display", "-p", "#{cursor_x} #{cursor_y}").split()
    tmux("kill-server")
    rows = [row.ljust(80)[:80] for row in text.split("\n")[:24]]
    return rows, int(row), int(col)


def main():
    text = open(vtcmp.SRC).read()
    glyph = vtcmp.table(text, "glyph")
    decgr = vtcmp.table(text, "decgr")
    bad = 0
    for path in sys.argv[2:]:
        path = os.path.abspath(path)
        rows, wrow, wcol = tmux_screen(path)
        out = subprocess.run([sys.argv[1], path, "0"], capture_output=True, text=True,
                             check=True).stdout.splitlines()
        diffs = []
        for row in range(24):
            for col in range(80):
                got = int(out[row][1 + 2 * col:3 + 2 * col], 16)
                char = rows[row][col]
                want = decgr[ord(BOX[char]) - 0x5F] if char in BOX else glyph[ord(char) & 0x7F]
                if got != want:
                    diffs.append("%d,%d: %02X want %02X (%r)" % (row, col, got, want, char))
        crow, ccol = (int(word) for word in out[48].split()[1:3])
        if (crow, ccol) != (wrow, min(wcol, 79)):
            diffs.append("cursor %d,%d want %d,%d" % (crow, ccol, wrow, wcol))
        name = os.path.basename(path)
        if diffs:
            bad += 1
            print("%s: %d difference(s)" % (name, len(diffs)))
            for line in diffs[:10]:
                print("   ", line)
        else:
            print("%s: same as tmux" % name)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
