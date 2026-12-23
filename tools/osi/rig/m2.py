#!/usr/bin/env python3
"""m2.py OUTROOT [SCENARIO...] -- NetCat's session checks on the emulated
C1P: the keys, pan mode, hanging up, the errors, SSH's login, TELNET's
terminal, the URL kept in the appkey, quitting, and taps while text
streams. Each scenario is a tools/osi/rig/rig.sh run (its far end, its
steps after the boot), checked by what the far end got (fx.log), the
screen and peeks.

Runs every scenario (or those named) for each PREFS in $PREFS_LIST (default
"0 3": 24x24 black and white, 48x12 in colour), JOBS (default 4) at a time.
PYTHON is a Python with paramiko, for the SSH server. Exit status 1 on any
failure.
"""
import concurrent.futures
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DATA = os.path.join(REPO, "atari2600", "test", "data")
DISK = os.path.abspath(os.environ.get("DISK", os.path.join(REPO, "build", "osic1p", "nc.65d")))
ESC2 = ["key ESC 0.1", "key ESC 0.1"]           # the NetCat key


def connect(url):
    return ["sleep 1", "hold CTRL", "key X", "release", 'key "SHIFT LOCK"', "sleep 0.3",
            "type %s" % url, "type \\r"]


TCP = connect("N:TCP://127.0.0.1:2323/")


def fx(run):
    return open(os.path.join(run, "fx.log"), "rb").read()


def peeks(run):
    found = []
    for line in open(os.path.join(run, "stdout.txt")):
        hit = re.match(r"PEEK ([0-9A-F]{4}):((?: [0-9A-F]{2})*)", line)
        if hit:
            found.append(bytes.fromhex(hit.group(2).replace(" ", "")))
    return found


def screens(run):
    return re.findall(r"---- screen \(frame \d+\) ----\n(.*?)----\n",
                      open(os.path.join(run, "stdout.txt")).read(), re.S)


# --------------------------------------------------------------------------
# The scenarios: name -> (far end, steps, check(run, layout) -> problems)

def keys_check(run, layout):
    want = b"hello\x03\x7f\n\r\x1b\x1bx\x1b\x1b[A\x1b[B\x1b[C\x1b[D{}|~`[\\]^_@@\x00"
    got = fx(run)
    return [] if got == want else ["sent %r\n      want %r" % (got, want)]


KEYS = TCP + ["sleep 3", "type hello", "hold CTRL", "key C", "release", 'key "RUB OUT"',
              'key "LINE FEED"', "key RETURN",
              "key ESC 0.1", "sleep 1",                 # a lone ESC
              "key ESC 0.05", "type x",                 # ESC and a key
              ] + ESC2 + ["key ESC 0.1"] + \
    ESC2 + ["key I 0.1"] + ESC2 + ["key M 0.1"] + ESC2 + ["key K 0.1"] + ESC2 + ["key J 0.1"] + \
    sum([ESC2 + ["key %d 0.1" % num] for num in range(1, 6)], []) + \
    ["type [\\\\]^_", "hold RIGHT SHIFT", "key P", "release", "type @",
     "hold CTRL", "key SPACE", "release", "sleep 3"]


def ckm_check(run, layout):
    got = fx(run)
    return [] if got == b"\x1bOA\x1bOD" else ["sent %r, want ESC O A, ESC O D" % got]


CKM = TCP + ["sleep 3"] + ESC2 + ["key I 0.1"] + ESC2 + ["key J 0.1"] + ["sleep 2"]


def pan_check(run, layout):
    got = peeks(run)
    cols = 48 if layout == 48 else 24
    end = 80 - cols                     # the window's last column
    probs = []
    vpan, vcol, vrow = (one[0] for one in got[0:3])
    if (vpan, vcol) != (0, end):
        probs.append("following: vpan %d vcol %d, want 0 %d" % (vpan, vcol, end))
    vpan, vcol, vrow2 = (one[0] for one in got[3:6])
    if (vpan, vcol) != (1, end - 16):
        probs.append("panned left twice: vpan %d vcol %d, want 1 %d" % (vpan, vcol, end - 16))
    if layout == 48 and vrow2 != max(vrow - 1, 0):
        probs.append("panned up: vrow %d, want %d" % (vrow2, max(vrow - 1, 0)))
    vpan, vcol = got[6][0], got[7][0]
    if (vpan, vcol) != (0, end):
        probs.append("ESC: vpan %d vcol %d, want 0 %d (following again)" % (vpan, vcol, end))
    vpan = got[8][0]
    if vpan != 1:
        probs.append("panning again: vpan %d" % vpan)
    vpan, vcol = got[9][0], got[10][0]
    if (vpan, vcol) != (0, end):
        probs.append("a typed key: vpan %d vcol %d, want 0 %d" % (vpan, vcol, end))
    if fx(run) != b"z":
        probs.append("sent %r, want b'z' (the key that ended the pan)" % fx(run))
    return probs


PAN = TCP + ["sleep 4", "peek @_vpan@ 1", "peek @_vcol@ 1", "peek @_vrow@ 1"] + ESC2 + \
    ["key P 0.1", "key J 0.1", "key J 0.1", "key I 0.1", "sleep 0.5",
     "peek @_vpan@ 1", "peek @_vcol@ 1", "peek @_vrow@ 1", "shot @/panned.ppm",
     "key ESC 0.1", "sleep 0.5", "peek @_vpan@ 1", "peek @_vcol@ 1"] + ESC2 + \
    ["key P 0.1", "key J 0.1", "sleep 0.3", "peek @_vpan@ 1",
     "type z", "sleep 1", "peek @_vpan@ 1", "peek @_vcol@ 1", "sleep 1"]


def hangup_check(run, layout):
    got = peeks(run)
    probs = []
    if got[0][0] != 1:
        probs.append("ESC ESC: vmark %d, want 1" % got[0][0])
    return probs


HANGUP = TCP + ["sleep 3"] + ESC2 + ["sleep 0.3", "peek @_vmark@ 1", "shot @/armed.ppm",
                                     "key H 0.1", 'wait "Hung up." 10']

WAITS = {
    "hostbye": ([os.path.join(DATA, "bye.txt")], ['wait "The host hung up." 30']),
}


def none_check(run, layout):
    return []


def ssh_check(run, layout):
    got = fx(run)
    probs = []
    if b"auth netcat c1p-secret\n" not in got:
        probs.append("no login: %r" % got[:120])
    if b"pty vt100 80x24\n" not in got:
        probs.append("pty: %r" % got[:120])
    if not got.endswith(b"hello\r"):
        probs.append("typed: %r" % got[-40:])
    if not any("$ hello" in screen for screen in screens(run)):
        probs.append("no echo on the screen")
    return probs


SSH = connect("N:SSH://127.0.0.1:2323/") + [
    'wait "Login:" 10', "type netcat", "type \\r", 'wait "Password:" 10',
    "type c1p-secret", "sleep 0.3", 'must "**********"', "type \\r",
    'wait "term vt100 80x24" 30', "type hello", "type \\r", 'wait "$ hello" 10', "dump"]

SSH_BAD = connect("N:SSH://127.0.0.1:2323/") + [
    'wait "Login:" 10', "type netcat", "type \\r", 'wait "Password:" 10',
    "type wrong", "type \\r", 'wait "Could not connect (167)" 60', 'must "access denied"', "dump"]


def telnet_check(run, layout):
    text = "\n".join(screens(run))
    probs = []
    if not re.search(r"^24 80", text, re.M):
        probs.append("stty size: no '24 80'")
    if not re.search(r"^vt100", text, re.M):
        probs.append("$TERM: no 'vt100'")
    return probs


TELNET = connect("N:TELNET://127.0.0.1:2323/") + [
    "sleep 6", "type stty size", "type \\r", 'wait "24 80" 10',
    "type echo $TERM", "type \\r", 'wait "vt100" 10', "dump"]

LONG = "N:TCP://127.0.0.1:2323/" + "".join("%d-abcdefgh-" % num for num in range(9))


def appkey_check(run, layout):
    keys = os.path.join(run, "data", "fujinet", "SD", "FujiNet")
    parts = []
    for key in range(4):
        path = os.path.join(keys, "090904%02X.key" % key)
        if os.path.exists(path):
            parts.append(open(path, "rb").read())
    probs = []
    if b"".join(parts) != LONG.encode():
        probs.append("keys %r" % parts)
    if [len(part) for part in parts][:-1] != [64] * (len(parts) - 1):
        probs.append("key sizes %r" % [len(part) for part in parts])
    return probs


# (after the power cycle the disk is still in slot 1: ESC at the slots boots it)
APPKEY = connect(LONG) + ["sleep 4"] + ESC2 + ["key H 0.1", 'wait "Hung up." 10', "restart",
                                              'wait "HOST SLOTS" 60', "sleep 1", "key ESC 0.3",
                                              'wait "Host URL:" 30', 'wait "7-abcdefgh-8" 10',
                                              "dump"]

QUIT = ["sleep 1", "key ESC 0.1", 'wait "D/C/W/M" 15']


def taps_check(run, layout):
    got = fx(run)
    want = b"abcdefghijklmnopqrstuvwxyz0123456789"
    return [] if got == want else ["sent %r (some taps lost while streaming)" % got]


TAPS = TCP + ["sleep 1", "type abcdefghijkl", "sleep 1", "type mnopqrstuvwx", "sleep 1",
              "type yz0123456789", "sleep 3"]
TAPS_FILES = [os.path.join(DATA, "burst.txt"), os.path.join(DATA, "top.txt")] * 3

SCENARIOS = {
    "keys": (["fixture", "--hold", "120", os.path.join(DATA, "ready.txt")], KEYS, keys_check),
    "ckm": (["fixture", "--hold", "120", os.path.join(HERE, "data", "ckm.txt")], CKM, ckm_check),
    "pan": (["fixture", "--hold", "120", os.path.join(DATA, "wide.txt")], PAN, pan_check),
    "hangup": (["fixture", "--hold", "120", os.path.join(DATA, "ready.txt")], HANGUP, hangup_check),
    "hostbye": (["fixture", "--hold", "3", os.path.join(DATA, "bye.txt")],
                TCP + ['wait "The host hung up." 30'], none_check),
    "refused": (["none"], TCP + ['wait "Could not connect (200)" 60', 'must "refused"', "dump"],
                none_check),
    "nohost": (["none"], connect("N:TELNET://no.such.host/") + ['wait "Could not connect" 90',
                                                               "dump"], none_check),
    "ssh": (["ssh"], SSH, ssh_check),
    "sshbad": (["ssh"], SSH_BAD, none_check),
    "telnet": (["telnet"], TELNET, telnet_check),
    "appkey": (["fixture", "--hold", "120", os.path.join(DATA, "ready.txt")], APPKEY, appkey_check),
    "quit": (["none"], QUIT, none_check),
    "taps": (["fixture", "--echo", "--hold", "120"] + TAPS_FILES, TAPS, taps_check),
}


def run_one(outroot, name, prefs):
    far, steps, check = SCENARIOS[name]
    layout = 48 if prefs % 2 else 24
    run = os.path.join(outroot, "%s-p%d" % (name, prefs))
    path = run + ".steps"
    with open(path, "w") as out:
        out.write("\n".join(steps) + "\n")
    env = dict(os.environ, STEPS=path, DISK=DISK, PREFS=str(prefs), SECS="300")
    subprocess.run([os.path.join(HERE, "rig.sh"), run] + far, env=env, capture_output=True,
                   text=True)
    text = open(os.path.join(run, "stdout.txt")).read()
    fails = [line for line in text.splitlines() if line.startswith("FAIL")]
    if fails or "PASS" not in text:
        return name, prefs, fails or ["no PASS"]
    try:
        return name, prefs, check(run, layout)
    except (IndexError, OSError) as err:
        return name, prefs, ["check: %r" % err]


def main():
    outroot = os.path.abspath(sys.argv[1])
    os.makedirs(outroot, exist_ok=True)
    names = sys.argv[2:] or list(SCENARIOS)
    prefs_list = [int(word) for word in os.environ.get("PREFS_LIST", "0 3").split()]
    jobs = [(name, prefs) for prefs in prefs_list for name in names]
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as pool:
        for name, prefs, probs in pool.map(lambda job: run_one(outroot, *job), jobs):
            print("%s %s p%d" % ("FAIL" if probs else "ok  ", name, prefs), flush=True)
            for line in probs:
                print("      " + line)
            bad += bool(probs)
    print("%d of %d failed" % (bad, len(jobs)))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
