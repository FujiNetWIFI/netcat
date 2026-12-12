#!/usr/bin/env python3
"""runall.py OUTDIR -- every NetCat check, in the Go 2600 desktop's Stella core.

Each scenario runs test/rig.sh, which puts the far end in a private network
namespace and has nctest drive NetCat with the keyboard as its KeyPortari, then
checks what came back: the screen against pyte playing the same bytes (tools/vtcheck.py), the
bytes the terminal sent (the fixture's log), the prompt's message, and that
every frame is 262 lines.

Env: NCTEST, RUNTIME, IMAGE as rig.sh wants; FN2600 for k36text.py's font;
PYTHON, a Python with pyte (default python3).
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TOOLS = os.path.join(ROOT, "tools")
PYTHON = os.environ.get("PYTHON", "python3")
CONNECT_TCP = ["kesc", "tN:TCP://127.0.0.1:2323/", "kenter"]
CONNECT_TELNET = ["kesc", "tN:TELNET://127.0.0.1:2323/", "kenter"]

failures = []


def rig(out, far, tokens):
    cmd = [os.path.join(HERE, "rig.sh"), out] + far + ["--"] + tokens
    res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=600)
    return res.stdout


def frames(log, name):
    hit = re.search(r"frames %s cursor (\d+) (\d+) window (\d+) (\d+)" % name, log)
    return tuple(int(value) for value in hit.groups()) if hit else None


def screen(prefix):
    res = subprocess.run([sys.executable, os.path.join(TOOLS, "k36text.py"), prefix],
                         capture_output=True, text=True)
    return [line[3:39] for line in res.stdout.splitlines()]


def check(name, passed, detail=""):
    print("%s %s %s" % ("ok  " if passed else "FAIL", name, detail))
    if not passed:
        failures.append(name)


def heights_ok(log):
    rows = re.findall(r"heights: \d+ frames, (\d+)-(\d+) lines, (\d+) not 262", log)
    return bool(rows) and all(row[0] == "262" and row[1] == "262" for row in rows), rows


def vt(out, name, data, tokens):
    log = rig(os.path.join(out, name), ["--hold", "120", os.path.join(HERE, "data", data)],
              CONNECT_TCP + tokens + ["v" + name])
    pos = frames(log, name)
    if not pos:
        check(name, False, "no frames")
        return log
    crow, ccol, vrow, vcol = pos
    res = subprocess.run([PYTHON, os.path.join(TOOLS, "vtcheck.py"), os.path.join(HERE, "data", data),
                          os.path.join(out, name, name), str(vrow), str(vcol), str(crow), str(ccol)],
                         capture_output=True, text=True, cwd=TOOLS)
    check(name, res.returncode == 0, res.stdout.strip().splitlines()[-1] if res.stdout else res.stderr)
    return log


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)

    # The screen, against pyte
    vt(out, "vt1", "vt1.txt", ["w4000"])
    vt(out, "region", "region.txt", ["w4000"])
    vt(out, "wrap", "wrap12.txt", ["w4000"])
    log = vt(out, "burst", "burst.txt", ["q3", "q3", "w6000"])
    passed, rows = heights_ok(log)
    check("burst frames", passed, str(rows))
    log = vt(out, "top", "top.txt", ["q3", "q3", "w5000"])
    passed, rows = heights_ok(log)
    check("top frames", passed, str(rows))

    # DSR and DA, answered into the fixture's log
    sent = open(os.path.join(out, "vt1", "fx.log"), "rb").read()
    check("vt1 replies", sent == b"\x1b[14;21R\x1b[?1;0c", repr(sent))

    # The keys a VT100 sends, and the hang-up
    log = rig(os.path.join(out, "keys"), ["--echo", "--hold", "90", os.path.join(HERE, "data", "ready.txt")],
              CONNECT_TCP + ["w3000", "thello", "w800", "vecho", "kup", "cc", "kenter", "kbs", "kf1",
                             "khome", "kend", "kpgup", "kpgdn", "kesc", "ktab", "w1500", "kf10", "w3000",
                             "vgone"])
    sent = open(os.path.join(out, "keys", "fx.log"), "rb").read()
    want = b"hello\x1b[A\x03\r\x7f\x1bOP\x1b[1~\x1b[4~\x1b[5~\x1b[6~\x1b\t"
    check("keys sent", sent == want, repr(sent))
    check("keys echoed", screen(os.path.join(out, "keys", "echo"))[1].rstrip() == "hello")
    check("hang up (F10)", screen(os.path.join(out, "keys", "gone"))[12].rstrip() == "HUNG UP")

    # The host hangs up
    rig(os.path.join(out, "gone"), ["--hold", "4", os.path.join(HERE, "data", "bye.txt")],
        CONNECT_TCP + ["w8000", "vgone"])
    check("host hung up", screen(os.path.join(out, "gone", "gone"))[12].rstrip() == "THE HOST HUNG UP")

    # The window: following the cursor, pan mode, the stick, SELECT
    wide = os.path.join(out, "wide")
    rig(wide, ["--hold", "90", os.path.join(HERE, "data", "wide.txt")],
        CONNECT_TCP + ["w3000", "vfollow", "kf5", "w400", "khome", "w400", "vhome", "Sr", "w400",
                       "vstick", "kend", "w300", "kleft", "w300", "vleft", "kesc", "w600", "vback"])
    line = "".join("%s123456789" % letter for letter in "ABCDEFGH")
    want = {"follow": line[44:79], "home": line[0:36], "left": line[40:76], "back": line[44:79]}
    for name, text in want.items():
        got = screen(os.path.join(wide, name))[0].replace("O", "0")
        check("window " + name, got.startswith(text.replace("O", "0")), got)
    # The stick pans every 8 frames while held, so how far depends on the frames
    # in 400 ms: any step right of 4 columns will do
    got = screen(os.path.join(wide, "stick"))[0].replace("O", "0")
    check("window stick", any(got == line[off:off + 36] for off in range(4, 45, 4)), got)

    # TELNET: NAWS and TTYPE from the query NetCat appends
    tel = os.path.join(out, "telnet")
    rig(tel, ["--telnet"], CONNECT_TELNET + ["w4000", "tstty_size", "kenter", "w1500",
                                             "techo_$TERM", "kenter", "w1500", "vtel"])
    rows = screen(os.path.join(tel, "tel"))
    check("telnet NAWS", rows[1].rstrip().replace("O", "0") == "24 80", rows[1])
    check("telnet TTYPE", rows[3].rstrip().replace("O", "0") == "vt100", rows[3])

    print("%d failure(s)%s" % (len(failures), (": " + ", ".join(failures)) if failures else ""))
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
