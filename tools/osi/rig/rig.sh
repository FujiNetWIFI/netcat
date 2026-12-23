#!/usr/bin/env bash
# rig.sh OUT FAR [FAR_ARGS...] -- NetCat on the Challenger 1P with the
# FujiNet card, in FujiNet Go OSI's headless runner (tools/osi/rig/
# mkprobe.py: the emulated C1P, the card and the in-process FujiNet, with
# steps to hold keys and read memory), against a far end on
# 127.0.0.1:2323, all in a network namespace of their own (only loopback),
# in real time. (fujinet-rss-ticker's emu/osic1p/rig.sh, with the far ends
# of atari2600/test/rig.sh.)
#
# The runner boots CONFIG from the card, which mounts the disk from the SD
# folder and boots it (boot.inc); then STEPS. OUT gets the runner's output
# (stdout.txt), fx.log (what the terminal sent, from the fixture) and any
# shots as PNGs.
#
# FAR is one of:
#   fixture FILES...   atari2600/tools/fixture.py (--echo, --hold SECS, and
#                      the files it plays on each connection)
#   shell              a bash on a pty, TERM=vt100, 80 x 24
#   telnet             a bash behind GNU telnetd, sized by the client's NAWS
#   ssh                tools/osi/rig/sshfar.py: an SSH server that lets in
#                      netcat / c1p-secret (PYTHON: a Python with paramiko)
#   relay HOST:PORT    the real HOST:PORT, through a Unix socket out of the
#                      namespace (the only way out of it); the bytes each
#                      way go to OUT/sent.bin and OUT/host.bin
#   none               nothing listens
#
# Env:
#   DISK    the disk (default build/osic1p/nc.65d: tools/osi/build.sh)
#   PREFS   CONFIG's saved screen: 0 24x24 (default), 1 48x12, 2 24x24 in
#           colour, 3 48x12 in colour (the 630 board is always there)
#   STEPS   the run's steps, after the boot (required); "@/" in it is OUT/,
#           "@sym@" a symbol's address (from the disk's .lbl)
#   SECS    the runner's time limit (default 300)
#   OSI     the desktop's tree (default ~/Workspace/fujinet-go-osi-desktop,
#           built in build-gnome)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)
OUT=$(realpath -m "${1:?usage: tools/osi/rig/rig.sh OUT FAR [FAR_ARGS...]}")
FAR=${2:?usage: tools/osi/rig/rig.sh OUT FAR [FAR_ARGS...]}
shift 2
DISK=$(realpath -m "${DISK:-$REPO/build/osic1p/nc.65d}")
OSI=${OSI:-$HOME/Workspace/fujinet-go-osi-desktop}
PREFS=${PREFS:-0}
SECS=${SECS:-300}
[ -n "${STEPS:-}" ] || { echo "rig.sh: no STEPS" >&2; exit 2; }
PROBE=$REPO/build/osirig/osiprobe
# (one build at a time: parallel runs share the probe)
mkdir -p "$(dirname "$PROBE")"
(
    flock 9
    [ -x "$PROBE" ] && [ "$PROBE" -nt "$HERE/mkprobe.py" ] ||
        python3 -I "$HERE/mkprobe.py" "$OSI" "$PROBE"
) 9> "$PROBE.lock"
[ -f "$DISK" ] || { echo "rig.sh: no $DISK (tools/osi/build.sh)" >&2; exit 2; }
LAYOUT=$(( PREFS % 2 ? 48 : 24 ))
LBL=${DISK%.65d}-$LAYOUT.lbl                    # (tools/osi/build.sh's)
rm -rf "$OUT"
mkdir -p "$OUT/data/fujinet/SD/FujiNet"
cp "$DISK" "$OUT/nc.65d"
: > "$OUT/fx.log"

# the steps: the boot's, then the run's
{
    cat "$HERE/boot.inc"
    cat "$STEPS"
} | sed "s|@/|$OUT/|g" > "$OUT/steps.in"
python3 -I - "$LBL" "$OUT/steps.in" "$OUT/steps" <<'PY'
import re, sys
syms = {}
for line in open(sys.argv[1]):
    part = line.split()
    if len(part) == 3 and part[0] == "al":
        syms[part[2].lstrip(".")] = part[1][2:]
text = open(sys.argv[2]).read()
def sub(m):
    if m.group(1) not in syms:
        sys.exit("rig.sh: no symbol %s in the labels" % m.group(1))
    return syms[m.group(1)]
open(sys.argv[3], "w").write(re.sub(r"@([A-Za-z_][A-Za-z0-9_]*)@", sub, text))
PY

FNLIB=$OSI/tools/fujinet/work/out/libfujinet.so
TMO=$SECS
PYTHON=${PYTHON:-python3}
export OUT PROBE FNLIB PREFS TMO REPO FAR PYTHON
run() {
    ip link set lo up
    case "$FAR" in
    fixture)
        python3 -I "$REPO/atari2600/tools/fixture.py" --port 2323 --log "$OUT/fx.log" "$@" \
            > "$OUT/far.out" 2>&1 & ;;
    shell)
        HOME="$OUT" socat TCP-LISTEN:2323,reuseaddr \
            EXEC:"$REPO/atari2600/test/shell.sh",pty,stderr,setsid,sigint,sane,ctty \
            > "$OUT/far.out" 2>&1 & ;;
    telnet)
        HOME="$OUT" socat TCP-LISTEN:2323,reuseaddr \
            EXEC:"telnetd -h -E $REPO/atari2600/test/tshell.sh" > "$OUT/far.out" 2>&1 & ;;
    ssh)
        "$PYTHON" -I "$REPO/tools/osi/rig/sshfar.py" --port 2323 --log "$OUT/fx.log" \
            > "$OUT/far.out" 2>&1 & ;;
    relay)
        socat TCP-LISTEN:2323,reuseaddr,fork UNIX-CONNECT:"$OUT/relay.sock" \
            > "$OUT/far.out" 2>&1 & ;;
    none) ;;
    esac
    for i in $(seq 40); do
        [ "$FAR" = none ] || ss -ltn | grep -q ":2323 " && break
        sleep 0.25
    done
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL "$TMO" \
        "$PROBE" --data "$OUT/data" --fujinet-lib "$FNLIB" --set card_prefs="$PREFS" \
        --set enable_gamepad=0 --set enable_audio=0 --import "$OUT/nc.65d" \
        --steps "$OUT/steps" > "$OUT/stdout.txt" 2>&1 || true
    echo "exit" >> "$OUT/stdout.txt"
    kill -9 $(jobs -p) 2>/dev/null || true
}
export -f run
RELAY=
if [ "$FAR" = relay ]; then
    socat -r "$OUT/sent.bin" -R "$OUT/host.bin" UNIX-LISTEN:"$OUT/relay.sock",fork TCP:"$1" \
        > "$OUT/relay.out" 2>&1 &
    RELAY=$!
    for i in $(seq 40); do [ -S "$OUT/relay.sock" ] && break; sleep 0.1; done
    shift
fi
unshare -rn bash -c 'run "$@"' run "$@"
[ -z "$RELAY" ] || kill "$RELAY" 2>/dev/null || true
for f in "$OUT"/*.ppm; do
    [ -e "$f" ] || continue
    magick "$f" -filter point -resize 768x576! "${f%.ppm}.png" && rm -f "$f"
done
grep -E "^(PASS|FAIL)" "$OUT/stdout.txt" | tail -n 5
