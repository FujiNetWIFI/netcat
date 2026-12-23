#!/usr/bin/env python3
"""vtcmp.py TERMHOST FILE [SEED...] -- NetCat's C1P terminal (src/osic1p/
term.c, built for the host as TERMHOST) against pyte playing the same bytes.

Every cell of the 80 x 24 screen is compared: the glyph term.c stored with
the one it should have for pyte's character (term.c's own glyph[] and decgr[]
tables, read from the source), and the 630 colour nibble with the one pyte's
colours and inverse ask for; then the cursor, and the replies (DSR, DA: pyte
answers with a VT102's reply and NetCat with a VT100's, which alone is let by; and
Screen below mends pyte's IL, DL, ICH, CUU, CUD, CUP VPA and DSR in origin mode, ED,
DECSTBM, RIS, DECRC and G1 at the start, where they differ from a VT100).
tmuxcmp.py checks what pyte lacks. With
SEEDs the file also goes in pieces of random sizes, once a seed. Exit status
1 on any difference. Needs pyte (pip install pyte).
"""
import os
import re
import subprocess
import sys

import pyte
from pyte import charsets

SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "src", "osic1p",
                   "term.c")
HUE = {"default": 0x00, "black": 0x00, "red": 0x02, "green": 0x04, "brown": 0x06,
       "blue": 0x08, "magenta": 0x0A, "cyan": 0x0C, "white": 0x00}


def table(text, name):
    body = re.search(r"%s\[\d*\] = \{(.*?)\};" % name, text, re.S).group(1)
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    return [int(value, 16) for value in re.findall(r"0x[0-9A-Fa-f]+", body)]


class Screen(pyte.Screen):
    """pyte's screen, with its replies kept, and its ways put right where
    they differ from a VT100's (and term.c's)."""

    def __init__(self, *args):
        super().__init__(*args)
        self.sent = b""

    def write_process_input(self, data):
        self.sent += data.encode("latin-1")

    # IL and DL: pyte's buffer keeps only rows written to, and a row moving
    # in that never was leaves the old one where it lands
    def insert_lines(self, count=None):
        count = count or 1
        top, bottom = self.margins or pyte.screens.Margins(0, self.lines - 1)
        if top <= self.cursor.y <= bottom:
            for line in range(bottom, self.cursor.y - 1, -1):
                row = self.buffer.pop(line, None)
                if line + count <= bottom and row is not None:
                    self.buffer[line + count] = row
                elif line + count <= bottom:
                    self.buffer.pop(line + count, None)
            self.carriage_return()

    def delete_lines(self, count=None):
        count = count or 1
        top, bottom = self.margins or pyte.screens.Margins(0, self.lines - 1)
        if top <= self.cursor.y <= bottom:
            for line in range(self.cursor.y, bottom + 1):
                row = self.buffer.pop(line + count, None) if line + count <= bottom else None
                if row is not None:
                    self.buffer[line] = row
                else:
                    self.buffer.pop(line, None)
            self.carriage_return()

    # CUU, CUD: a cursor outside the region stops at the screen's edge, not
    # the region's (pyte moves it into the region)
    def cursor_up(self, count=None):
        top, _bottom = self.margins or pyte.screens.Margins(0, self.lines - 1)
        edge = top if self.cursor.y >= top else 0
        self.cursor.y = max(self.cursor.y - (count or 1), edge)

    def cursor_down(self, count=None):
        _top, bottom = self.margins or pyte.screens.Margins(0, self.lines - 1)
        edge = bottom if self.cursor.y <= bottom else self.lines - 1
        self.cursor.y = min(self.cursor.y + (count or 1), edge)

    # CUP in origin mode past the region goes to its edge (pyte stays put)
    def cursor_position(self, line=None, column=None):
        if self.margins is not None and pyte.modes.DECOM in self.mode:
            line = min((line or 1) + self.margins.top, self.margins.bottom + 1) - self.margins.top
        super().cursor_position(line, column)

    # VPA: CUP to the same column (pyte fails in origin mode with the
    # whole screen as the region)
    def cursor_to_line(self, line=None):
        self.cursor_position(line, min(self.cursor.x, self.columns - 1) + 1)

    # DSR 6 in origin mode with the whole screen as the region (pyte fails)
    def report_device_status(self, mode=0, **kwargs):
        if self.margins is None:
            self.margins = pyte.screens.Margins(0, self.lines - 1)
            super().report_device_status(mode, **kwargs)
            self.margins = None
        else:
            super().report_device_status(mode, **kwargs)

    # ED: every cell (pyte's buffer holds only the ones written to)
    def erase_in_display(self, how=0, *args, **kwargs):
        rows = {0: range(self.cursor.y + 1, self.lines), 1: range(self.cursor.y),
                2: range(self.lines), 3: range(self.lines)}.get(how, ())
        for row in rows:
            line = self.buffer[row]
            for col in range(self.columns):
                line[col] = self.cursor.attrs
        if how in (0, 1):
            self.erase_in_line(how)

    # DECSTBM: a missing or 0 bottom is the last line (pyte keeps the old
    # one, or takes 0 as 1), and with no parameters the cursor goes home
    # too
    def set_margins(self, top=None, bottom=None):
        if not top and not bottom:
            super().set_margins()
            self.cursor_position()
            return
        super().set_margins(top, bottom or self.lines)

    # ICH: the cells pushed past the last column go (pyte keeps one there)
    def insert_characters(self, count=None):
        count = count or 1
        line = self.buffer[self.cursor.y]
        for col in range(self.columns - 1, self.cursor.x - 1, -1):
            if col + count < self.columns:
                line[col + count] = line[col]
            line.pop(col, None)

    # RIS forgets DECSC's save; G1 starts as ASCII, as a VT100's (and
    # tmux's) does, not the line drawing (Linux's)
    def reset(self):
        super().reset()
        self.savepoints = []
        self.g1_charset = charsets.LAT1_MAP

    # DECSC/DECRC: one save, restored as often as asked; with none, the
    # defaults (pyte pops a stack, and keeps the modes when it is empty)
    def save_cursor(self):
        super().save_cursor()
        del self.savepoints[:-1]

    def restore_cursor(self):
        if self.savepoints:
            point = self.savepoints[-1]
            self.g0_charset = point.g0_charset
            self.g1_charset = point.g1_charset
            self.charset = point.charset
            for mode, kept in ((pyte.modes.DECOM, point.origin), (pyte.modes.DECAWM, point.wrap)):
                (self.mode.add if kept else self.mode.discard)(mode)
            self.cursor = pyte.screens.Cursor(point.cursor.x, point.cursor.y, point.cursor.attrs)
        else:
            self.g0_charset = charsets.LAT1_MAP
            self.g1_charset = charsets.LAT1_MAP
            self.charset = 0
            self.mode.discard(pyte.modes.DECOM)
            self.mode.add(pyte.modes.DECAWM)
            self.cursor = pyte.screens.Cursor(0, 0, self.default_char)


def want_attr(char):
    fore, back = char.fg.replace("bright", ""), char.bg.replace("bright", "")
    if char.reverse:
        fore, back = ("black" if back == "default" else back), ("white" if fore == "default" else fore)
    if back not in ("default", "black"):
        return HUE[back] | 0x01
    return HUE[fore]


def main():
    host, path = sys.argv[1], sys.argv[2]
    seeds = sys.argv[3:] or ["0"]
    text = open(SRC).read()
    glyph = table(text, "glyph")
    decgr = table(text, "decgr")
    dec = {charsets.VT100_MAP[code]: decgr[code - 0x5F] for code in range(0x5F, 0x7F)}
    # pyte's set (Linux's) has arrows and a block at + , - . 0 too; a
    # VT100's, and term.c's, leave them ASCII
    dec.update({charsets.VT100_MAP[code]: glyph[code] for code in b"+,-.0"})

    screen = Screen(80, 24)
    stream = pyte.ByteStream(screen)
    stream.use_utf8 = False
    stream.feed(open(path, "rb").read())
    want_g = [[dec.get(cell.data, glyph[ord(cell.data)] if cell.data and ord(cell.data) < 128 else 0x20)
               for cell in (screen.buffer[row][col] for col in range(80))] for row in range(24)]
    want_a = [[want_attr(screen.buffer[row][col]) for col in range(80)] for row in range(24)]
    wrow, wcol = screen.cursor.y, min(screen.cursor.x, 79)

    bad = 0
    for seed in seeds:
        out = subprocess.run([host, path, seed], capture_output=True, text=True, check=True).stdout
        lines = out.splitlines()
        got_g = [[int(line[1 + 2 * col:3 + 2 * col], 16) for col in range(80)] for line in lines[0:24]]
        got_a = [[int(line[1 + 2 * col:3 + 2 * col], 16) for col in range(80)] for line in lines[24:48]]
        crow, ccol = lines[48].split()[1:3]
        sent = bytes.fromhex(lines[49][1:])
        diffs = []
        for row in range(24):
            for col in range(80):
                if got_g[row][col] != want_g[row][col]:
                    diffs.append("glyph %d,%d: %02X want %02X" % (row, col, got_g[row][col],
                                                                  want_g[row][col]))
                if got_a[row][col] != want_a[row][col]:
                    diffs.append("attr %d,%d: %X want %X" % (row, col, got_a[row][col],
                                                             want_a[row][col]))
        if (int(crow), int(ccol)) != (wrow, wcol):
            diffs.append("cursor %s,%s want %d,%d" % (crow, ccol, wrow, wcol))
        # (pyte answers DA as a VT102, ESC [ ? 6 c; NetCat as a VT100)
        if sent != screen.sent.replace(b"\x1b[?6c", b"\x1b[?1;0c"):
            diffs.append("sent %r want %r" % (sent, screen.sent))
        if diffs:
            bad += 1
            print("%s seed %s: %d difference(s)" % (os.path.basename(path), seed, len(diffs)))
            for line in diffs[:12]:
                print("   ", line)
    if not bad:
        print("%s: same (%d run(s))" % (os.path.basename(path), len(seeds)))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
