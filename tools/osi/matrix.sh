#!/usr/bin/env bash
# matrix.sh OUTROOT -- every check of NetCat for the Challenger 1P:
#   1. the terminal (src/osic1p/term.c) built for the host, against pyte on
#      the 2600 port's test data and SEEDS fuzz streams (tools/osi/vt/vtcmp.py),
#      and against tmux on what pyte lacks (tools/osi/vt/tmuxcmp.py);
#   2. the C1P build in FujiNet Go OSI's emulator, its screen in RAM and its
#      window against the host build (tools/osi/rig/vtrig.py), in each of the
#      four settings (24x24, 48x12, without and with the 630's colour);
#   3. the sessions (tools/osi/rig/m2.py: keys, pan, hanging up, errors, SSH,
#      TELNET, the appkey, quitting, taps while text streams), all four.
# Builds the disk first (tools/osi/build.sh). Env: PYTHON, a Python with pyte
# and paramiko; SEEDS (default 100); JOBS (default 4).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
OUT=$(realpath -m "${1:?usage: tools/osi/matrix.sh OUTROOT}")
PYTHON=${PYTHON:-python3}
SEEDS=${SEEDS:-100}
export PYTHON JOBS=${JOBS:-4}
mkdir -p "$OUT/fuzz"
fail=0

"$HERE/build.sh" | tail -1

echo "== the terminal on the host"
gcc -O1 -Wall -Wno-unknown-pragmas -DOSI_LAYOUT=24 -I "$REPO/src/osic1p" -o "$OUT/termhost" \
    "$HERE/vt/termhost.c" "$REPO/src/osic1p/term.c"
for data in "$REPO"/atari2600/test/data/*.txt; do
    "$PYTHON" "$HERE/vt/vtcmp.py" "$OUT/termhost" "$data" 0 1 2 3 || fail=1
done
bad=0
for seed in $(seq 1 "$SEEDS"); do
    "$PYTHON" "$HERE/vt/vtgen.py" "$seed" 400 "$OUT/fuzz/f$seed.bin"
    "$PYTHON" "$HERE/vt/vtcmp.py" "$OUT/termhost" "$OUT/fuzz/f$seed.bin" 0 3 11 \
        > "$OUT/fuzz/f$seed.txt" || { bad=$((bad + 1)); head -4 "$OUT/fuzz/f$seed.txt"; }
done
echo "fuzz: $bad of $SEEDS differ from pyte"
[ "$bad" = 0 ] || fail=1
(cd "$HERE/vt" && "$PYTHON" tmuxcmp.py "$OUT/termhost" cases/*.txt) || fail=1

echo "== the C1P's screen against the host's"
for prefs in 0 1 2 3; do
    # (pipefail: vtrig.py's status; grep always has its summary line)
    PREFS=$prefs "$HERE/rig/vtrig.py" "$OUT/vt-p$prefs" "$REPO"/atari2600/test/data/*.txt \
        "$HERE"/vt/cases/*.txt "$HERE/rig/data/slip.bin" "$OUT"/fuzz/f[1-4].bin |
        grep -v '^ok' || fail=1
done
echo "== the sessions"
PREFS_LIST="0 1 2 3" "$HERE/rig/m2.py" "$OUT/m2" | grep -v '^ok' || fail=1

echo "matrix: $([ "$fail" = 0 ] && echo PASS || echo FAIL)"
exit "$fail"
