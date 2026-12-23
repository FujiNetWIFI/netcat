#!/usr/bin/env python3
"""vtrig.py OUTROOT FILE... -- NetCat's terminal on the emulated C1P against
the same terminal built for the host (tools/osi/vt/termhost.c, which
vtcmp.py checks against pyte).

For each FILE: tools/osi/rig/rig.sh boots the disk, connects NetCat to the
fixture playing FILE, waits, and reads back the C1P's 80 x 24 screen (tgrid,
through trow[]), the cursor, the window's place, and the video RAM. Then:
  - the screen and the cursor are the host build's (glyphs, and the 630
    nibbles when the run has colour);
  - the window's cells in video RAM are the screen's at vrow, vcol (the
    cursor's cell aside: it blinks);
  - the window holds the cursor.
Runs JOBS (default 4) at a time. Env: DISK, PREFS (as rig.sh), WAIT (seconds
after connecting, default 12), JOBS.
"""
import concurrent.futures
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DISK = os.path.abspath(os.environ.get("DISK", os.path.join(REPO, "build", "osic1p", "nc.65d")))
PREFS = int(os.environ.get("PREFS", "0"))
WAIT = float(os.environ.get("WAIT", "12"))
LAYOUT = 48 if PREFS % 2 else 24
COLS, ROWS, VFIRST, STRIDE = (48, 12, 0x8B, 64) if LAYOUT == 48 else (24, 24, 0x85, 32)


def labels():
    syms = {}
    for line in open(DISK[:-4] + "-%d.lbl" % LAYOUT):
        part = line.split()
        if len(part) == 3 and part[0] == "al":
            syms[part[2].lstrip(".")] = int(part[1], 16)
    return syms


def steps(path, syms):
    grid = syms["_tgrid"]
    lines = ["sleep 1", "hold CTRL", "key X", "release",
             "type N:TCP://127.0.0.1:2323/", "type \\r", "sleep %g" % WAIT]
    lines.append("peek %04X 48" % syms["_trow"])
    for off in range(0, 3840, 240):
        lines.append("peek %04X 240" % (grid + off))
    for name in ("_crow", "_ccol", "_vrow", "_vcol", "_tflag"):
        lines.append("peek %04X 1" % syms[name])
    for row in range(ROWS):
        lines.append("peek %04X %d" % (0xD000 + VFIRST + row * STRIDE, COLS))
        lines.append("peek %04X %d" % (0xD400 + VFIRST + row * STRIDE, COLS))
    lines.append("shot @/end.ppm")
    with open(path, "w") as out:
        out.write("\n".join(lines) + "\n")


def peeks(stdout):
    found = []
    for line in open(stdout):
        hit = re.match(r"PEEK ([0-9A-F]{4}):((?: [0-9A-F]{2})*)", line)
        if hit:
            found.append((int(hit.group(1), 16), bytes.fromhex(hit.group(2).replace(" ", ""))))
    return found


def check(outroot, host, data, syms):
    name = os.path.splitext(os.path.basename(data))[0]
    out = os.path.join(outroot, name)
    os.makedirs(outroot, exist_ok=True)
    stepfile = os.path.join(outroot, name + ".steps")
    steps(stepfile, syms)
    env = dict(os.environ, STEPS=stepfile, DISK=DISK, PREFS=str(PREFS), SECS=str(int(WAIT) + 150))
    subprocess.run([os.path.join(HERE, "rig.sh"), out, "fixture", "--hold", "600", data],
                   env=env, capture_output=True, text=True)
    if not os.path.exists(os.path.join(out, "stdout.txt")):
        return name, ["the run never started (%s)" % out]
    got = peeks(os.path.join(out, "stdout.txt"))
    if len(got) != 1 + 16 + 5 + 2 * ROWS:
        return name, ["the run stopped: %d peeks (%s)" % (len(got), os.path.join(out, "stdout.txt"))]
    trow = [int.from_bytes(got[0][1][off:off + 2], "little") for off in range(0, 48, 2)]
    block = b"".join(data_ for _addr, data_ in got[1:17])
    base = got[1][0]
    crow, ccol, vrow, vcol, tflag = (got[17 + num][1][0] for num in range(5))
    vram = [got[22 + 2 * row][1] for row in range(ROWS)]
    cram = [got[23 + 2 * row][1] for row in range(ROWS)]
    rows = [block[addr - base:addr - base + 80] for addr in trow]
    attrs = [block[addr - base + 1920:addr - base + 2000] for addr in trow]

    want = subprocess.run([host, data, "0"], capture_output=True, text=True, check=True).stdout.splitlines()
    colour = PREFS >= 2
    diffs = []
    for row in range(24):
        if rows[row] != bytes.fromhex(want[row][1:]):
            diffs.append("row %d: %s" % (row, rows[row].hex()))
        if attrs[row] != bytes.fromhex(want[24 + row][1:]):
            diffs.append("colours of row %d" % row)
    wrow, wcol = want[48].split()[1:3]
    if (crow, ccol) != (int(wrow), int(wcol)):
        diffs.append("cursor %d,%d want %s,%s" % (crow, ccol, wrow, wcol))
    if not (vrow <= crow < vrow + ROWS and vcol <= ccol < vcol + COLS):
        diffs.append("the window %d,%d doesn't hold the cursor %d,%d" % (vrow, vcol, crow, ccol))
    for row in range(ROWS):
        for col in range(COLS):
            if (vrow + row, vcol + col) == (crow, ccol):
                continue
            if vram[row][col] != rows[vrow + row][vcol + col]:
                diffs.append("window %d,%d: %02X want %02X" % (row, col, vram[row][col],
                                                               rows[vrow + row][vcol + col]))
            if colour and (cram[row][col] & 0x0F) != attrs[vrow + row][vcol + col]:
                diffs.append("window colour %d,%d: %X want %X" % (row, col, cram[row][col] & 0x0F,
                                                                  attrs[vrow + row][vcol + col]))
    return name, diffs


def main():
    outroot = os.path.abspath(sys.argv[1])
    os.makedirs(outroot, exist_ok=True)
    host = os.path.join(outroot, "termhost")
    subprocess.run(["gcc", "-O1", "-Wno-unknown-pragmas", "-DOSI_LAYOUT=24", "-I", os.path.join(REPO, "src", "osic1p"),
                    "-o", host, os.path.join(REPO, "tools", "osi", "vt", "termhost.c"),
                    os.path.join(REPO, "src", "osic1p", "term.c")], check=True)
    syms = labels()
    files = [os.path.abspath(path) for path in sys.argv[2:]]
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as pool:
        for name, diffs in pool.map(lambda path: check(outroot, host, path, syms), files):
            if diffs:
                bad += 1
                print("FAIL %s: %d difference(s)" % (name, len(diffs)))
                for line in diffs[:8]:
                    print("    ", line)
            else:
                print("ok   %s" % name)
    print("%d of %d failed (PREFS %d)" % (bad, len(files), PREFS))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
