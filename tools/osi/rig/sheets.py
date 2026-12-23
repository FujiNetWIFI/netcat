#!/usr/bin/env python3
"""sheets.py OUT -- NetCat's pictures on the emulated C1P: contact sheets of
each layout (24x24, 48x12) in black and white and with the 630's colour.

Scenes: the prompt; a BBS menu (bbs.retrocampus.com:23, through rig.sh's
relay, one run at a time); that menu with the window panned; top, a colour
and line-drawing test (tools/osi/rig/demo/colours.sh) and vi, in a bash on a
pty. Each row of a sheet is a scene: the C1P's screen in black and white,
in colour, and the whole 80 x 24 screen in the C1P's RAM (drawn with the
ROM's font), with the window marked.

Writes OUT/sheet-24.png and OUT/sheet-48.png, and each run in OUT/p<PREFS>-*.
Env: DISK (as rig.sh), OSI_ROM (the character ROM, default the Go OSI
desktop's tools/roms/chgsup2.u41).
"""
import concurrent.futures
import os
import re
import subprocess
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DISK = os.path.abspath(os.environ.get("DISK", os.path.join(REPO, "build", "osic1p", "nc.65d")))
ROM = os.environ.get("OSI_ROM", os.path.expanduser(
    "~/Workspace/fujinet-go-osi-desktop/tools/roms/chgsup2.u41"))

CONNECT = ["sleep 1", "hold CTRL", "key X", "release", "type N:%s", "type \\r"]


def labels(layout):
    syms = {}
    for line in open(DISK[:-4] + "-%d.lbl" % layout):
        part = line.split()
        if len(part) == 3 and part[0] == "al":
            syms[part[2].lstrip(".")] = int(part[1], 16)
    return syms


def grab(syms, name):
    """A shot and the screen in RAM"""
    lines = ["shot @/%s.ppm" % name, "peek %04X 48" % syms["_trow"]]
    lines += ["peek %04X 240" % (syms["_tgrid"] + off) for off in range(0, 3840, 240)]
    lines += ["peek %04X 1" % syms[name] for name in ("_crow", "_ccol", "_vrow", "_vcol")]
    return lines


def scenes_bbs(syms):
    steps = ["sleep 1", "shot @/prompt.ppm"]
    steps += [step % "TELNET://127.0.0.1:2323/" if "%s" in step else step for step in CONNECT[1:]]
    steps += ["sleep 14"] + grab(syms, "menu")
    steps += ["key ESC 0.1", "key ESC 0.1", "key P 0.1", "key K 0.1", "key K 0.1",
              "key K 0.1", "sleep 1"] + grab(syms, "pan")
    return steps, ["menu", "pan"]


def scenes_shell(syms):
    demo = os.path.join(HERE, "demo", "colours.sh")
    steps = [step % "TCP://127.0.0.1:2323/" if "%s" in step else step for step in CONNECT]
    steps += ["sleep 3", 'key "SHIFT LOCK"', "sleep 0.3",
              "type top -d 2", "type \\r", "sleep 6"] + grab(syms, "top")
    steps += ["type q", "sleep 1", "type clear", "type \\r", "sleep 1",
              "type sh %s" % demo, "type \\r", "sleep 4"] + grab(syms, "colours")
    steps += ["type clear", "type \\r", "sleep 1",
              "type vi -R %s" % os.path.join(REPO, "src", "osic1p", "term.h"), "type \\r",
              "sleep 5"] + grab(syms, "vi")
    steps += ["type :q", "type \\r", "sleep 1"]
    return steps, ["top", "colours", "vi"]


def run(out, prefs, kind, far):
    layout = 48 if prefs % 2 else 24
    syms = labels(layout)
    steps, names = (scenes_bbs if kind == "bbs" else scenes_shell)(syms)
    path = "%s/p%d-%s.steps" % (out, prefs, kind)
    with open(path, "w") as dst:
        dst.write("\n".join(steps) + "\n")
    rundir = "%s/p%d-%s" % (out, prefs, kind)
    env = dict(os.environ, STEPS=path, DISK=DISK, PREFS=str(prefs), SECS="240")
    subprocess.run([os.path.join(HERE, "rig.sh"), rundir] + far, env=env,
                   capture_output=True, text=True)
    peeks = []
    for line in open(os.path.join(rundir, "stdout.txt")):
        hit = re.match(r"PEEK ([0-9A-F]{4}):((?: [0-9A-F]{2})*)", line)
        if hit:
            peeks.append((int(hit.group(1), 16), bytes.fromhex(hit.group(2).replace(" ", ""))))
    grids = {}
    for idx, name in enumerate(names):
        chunk = peeks[idx * 21:(idx + 1) * 21]
        if len(chunk) < 21:
            break
        trow = [int.from_bytes(chunk[0][1][off:off + 2], "little") for off in range(0, 48, 2)]
        block = b"".join(data for _addr, data in chunk[1:17])
        base = chunk[1][0]
        rows = [block[addr - base:addr - base + 80] for addr in trow]
        grids[name] = (rows,) + tuple(chunk[17 + num][1][0] for num in range(4))
    return prefs, kind, rundir, grids


def render(rows, crow, ccol, vrow, vcol, layout, path):
    rom = open(ROM, "rb").read()
    img = Image.new("RGB", (80 * 8, 24 * 8), (0, 0, 0))
    pixels = img.load()
    for row in range(24):
        for col in range(80):
            code = rows[row][col]
            for line in range(8):
                bits = rom[code * 8 + line]
                for dot in range(8):
                    if bits & (0x80 >> dot):
                        pixels[col * 8 + dot, row * 8 + line] = (230, 230, 230)
    img = img.resize((80 * 8 * 2, 24 * 8 * 2), Image.NEAREST)
    draw = ImageDraw.Draw(img)
    cols, nrows = (48, 12) if layout == 48 else (24, 24)
    draw.rectangle([vcol * 16, vrow * 16, (vcol + cols) * 16 - 1, (vrow + nrows) * 16 - 1],
                   outline=(255, 160, 0), width=3)
    draw.rectangle([ccol * 16, crow * 16, ccol * 16 + 15, crow * 16 + 15], outline=(0, 200, 255),
                   width=2)
    img.save(path)


def main():
    out = os.path.abspath(sys.argv[1])
    os.makedirs(out, exist_ok=True)
    results = []
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        shells = [pool.submit(run, out, prefs, "shell", ["shell"]) for prefs in range(4)]
        for prefs in range(4):          # the real BBS: one run at a time
            results.append(run(out, prefs, "bbs", ["relay", "bbs.retrocampus.com:23"]))
        results += [job.result() for job in shells]

    shots = {}
    for prefs, kind, rundir, grids in results:
        layout = 48 if prefs % 2 else 24
        for name in os.listdir(rundir):
            if name.endswith(".png"):
                shots[(prefs, name[:-4])] = os.path.join(rundir, name)
        for name, (rows, crow, ccol, vrow, vcol) in grids.items():
            path = os.path.join(rundir, "%s-ram.png" % name)
            render(rows, crow, ccol, vrow, vcol, layout, path)
            shots[(prefs, name + "-ram")] = path

    for layout, mono, colour in ((24, 0, 2), (48, 1, 3)):
        args = []
        for scene in ("prompt", "menu", "pan", "top", "colours", "vi"):
            for key, label in (((mono, scene), "%s, black and white" % scene),
                               ((colour, scene), "%s, 630 colour" % scene),
                               ((colour, scene + "-ram"), "%s: the 80 x 24 in RAM" % scene)):
                if key in shots:
                    args += ["-label", label, shots[key]]
                else:
                    args += ["-label", label + " (none)", "xc:gray20"]
        sheet = os.path.join(out, "sheet-%d.png" % layout)
        subprocess.run(["montage"] + args + ["-tile", "3x", "-geometry", "+6+6", "-background",
                                             "gray15", "-fill", "white", "-pointsize", "18",
                                             sheet], check=True)
        print(sheet)
    for prefs, kind, rundir, grids in results:
        fails = [line for line in open(os.path.join(rundir, "stdout.txt")) if line.startswith("FAIL")]
        if fails or not grids:
            print("p%d %s: %s" % (prefs, kind, fails[0].strip() if fails else "no screens"))


if __name__ == "__main__":
    main()
