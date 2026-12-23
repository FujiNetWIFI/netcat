#!/usr/bin/env bash
# speed.sh OUTROOT -- how fast NetCat on the emulated C1P takes text: bytes a
# second over 5 seconds of a stream, and the longest the keys went unscanned
# meanwhile, for plain text (burst.txt), top's redraws (top.txt) and the
# fuzzer's escape sequences (vtgen.py), in each layout. Needs the timing build:
#   NC_DEFS=-DNC_TIMING tools/osi/build.sh nct
# Env: PYTHON, a Python with pyte (for vtgen.py).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)
OUT=$(realpath -m "${1:?usage: tools/osi/rig/speed.sh OUTROOT}")
DISK=$REPO/build/osic1p/nct.65d
DATA=$REPO/atari2600/test/data
PYTHON=${PYTHON:-python3}
mkdir -p "$OUT"
[ -f "$DISK" ] || { echo "speed.sh: no $DISK (NC_DEFS=-DNC_TIMING tools/osi/build.sh nct)" >&2; exit 2; }
for seed in 1 2 3 4 5 6 7 8; do
    [ -f "$OUT/f$seed.bin" ] || "$PYTHON" "$REPO/tools/osi/vt/vtgen.py" "$seed" 400 "$OUT/f$seed.bin"
done
for prefs in 0 3; do
    layout=$(( prefs % 2 ? 48 : 24 ))
    lbl=$REPO/build/osic1p/nct-$layout.lbl
    sym() { awk -v n="._$1" '$3 == n { print substr($2, 3) }' "$lbl"; }
    gap=$(sym tm_gap)
    cat > "$OUT/p$prefs.steps" <<EOF
sleep 1
hold CTRL
key X
release
type N:TCP://127.0.0.1:2323/
type \\r
sleep 1
poke $gap 0
poke $(printf '%04X' $(( 0x$gap + 1 ))) 0
rate $(sym tm_bytes) 5 bytes
peek $gap 2
EOF
    for kind in text top escapes; do
        files=()
        case $kind in
        text)    for i in $(seq 30); do files+=("$DATA/burst.txt"); done ;;
        top)     for i in $(seq 30); do files+=("$DATA/top.txt"); done ;;
        escapes) for i in 1 2; do files+=("$OUT"/f?.bin); done ;;
        esac
        run=$OUT/$kind-p$prefs
        DISK=$DISK PREFS=$prefs STEPS=$OUT/p$prefs.steps "$HERE/rig.sh" "$run" fixture \
            --hold 600 "${files[@]}" > /dev/null
        rate=$(awk '/^RATE/ { print $3 }' "$run/stdout.txt")
        ms=$(awk '/^PEEK/ { print strtonum("0x" $4 $3) }' "$run/stdout.txt")
        printf '%dx%-2d %-8s %8s bytes/s   longest gap %3s ms\n' \
            $layout $(( layout == 48 ? 12 : 24 )) "$kind" "${rate%/s}" "$ms"
    done
done
