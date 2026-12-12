#!/usr/bin/env bash
# rig.sh OUT FAR_END_ARGS -- NCTEST_TOKENS
#
# Runs nctest against a far end on 127.0.0.1:2323 in a private network
# namespace (only loopback), so nothing reaches or collides with the real
# network. The far end is tools/fixture.py with FAR_END_ARGS; with "--shell"
# a bash on a pty (TERM=vt100, 80 x 24) through socat; with "--telnet" a bash
# behind GNU telnetd, sized and named by the client's NAWS and TTYPE. OUT gets
# nctest's frames and, from the fixture, fx.log: the bytes the terminal sent.
#
#   test/rig.sh /tmp/out --hold 30 test/data/vt1.txt -- kesc tN:TCP://127.0.0.1:2323/ kenter w3000 vscreen
#   test/rig.sh /tmp/out --shell -- kesc tN:TCP://127.0.0.1:2323/ kenter w3000 tls kenter w2000 vls
#
# Env: NCTEST (the built harness), RUNTIME (a FujiNet-PC runtime dir with
# libfujinet.so: a desktop's tools/fujinet/work/out, copied), IMAGE
# (build/netcat.bin).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
out="$1"; shift
fx=()
while [ $# -gt 0 ] && [ "$1" != "--" ]; do fx+=("$1"); shift; done
[ $# -gt 0 ] && shift
mkdir -p "$out"
: > "$out/fx.log"
exec unshare -rn bash -c '
    ip link set lo up
    if [ "$6" = "--shell" ]; then
        HOME="$2" socat TCP-LISTEN:2323,reuseaddr \
            EXEC:"$1/test/shell.sh",pty,stderr,setsid,sigint,sane,ctty >/dev/null 2>&1 &
    elif [ "$6" = "--telnet" ]; then
        HOME="$2" socat TCP-LISTEN:2323,reuseaddr \
            EXEC:"telnetd -h -E $1/test/tshell.sh" >/dev/null 2>&1 &
    else
        python3 "$1/tools/fixture.py" --port 2323 --log "$2/fx.log" "${@:6:$3}" >/dev/null 2>&1 &
    fi
    farpid=$!
    sleep 0.5
    "$4" "$2" "$5" "$5" "$IMAGE" "${@:$((6 + $3))}" 2>/dev/null | grep -v "^\[fujinet\]" || true
    kill $farpid 2>/dev/null || true
' rig "$here" "$out" "${#fx[@]}" "$NCTEST" "$RUNTIME" "${fx[@]}" "$@"
