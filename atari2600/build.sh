#!/usr/bin/env bash
# build.sh -- assemble NetCat for the Atari 2600: build/netcat.bin, 8192 bytes.
#
# Macroassembler AS (asl and p2bin, on PATH or in ~/asl), as 2600 CONFIG and
# the lobby use. The image is three 2K banks then the fixed half, the order
# vcs_set_image() expects; (N+1)*2048 is on MAME's size whitelist.
#
# Env:
#   FN2600=...   the cartridge tree, for the equate check (optional)
set -euo pipefail
cd "$(dirname "$0")"

ASL="${ASL:-}"
P2BIN="${P2BIN:-}"
if [ -z "$ASL" ]; then
    if command -v asl >/dev/null 2>&1; then
        ASL=asl P2BIN=p2bin
    elif [ -x "$HOME/asl/asl" ]; then
        ASL="$HOME/asl/asl" P2BIN="$HOME/asl/p2bin"
    else
        echo "build.sh: no Macroassembler AS found (tried PATH and ~/asl)" >&2
        exit 1
    fi
fi

FN2600="${FN2600:-$HOME/Workspace/fujinet-firmware/pico/atari-2600}"
die() { echo "build.sh: $*" >&2; exit 1; }
mkdir -p build

# The equates are mirrored by hand from the firmware's fuji_mailbox.h: check
# them first, because a drifted address assembles and runs and talks to
# nothing. --extra names what NetCat uses beyond the table every client shares.
EXTRA="FNBLTG=FN_B_BLITGEN,FP_POPCH=FN_PATH_POPCH,FP_SEL0=FN_PATH_SEL0"
EXTRA+=",FP_SEL2=FN_PATH_SEL2,FP_SEL3=FN_PATH_SEL3"
EXTRA+=",FH_BLTSL=FN_HOT_BLIT_SL,FH_BLTSH=FN_HOT_BLIT_SH,FH_BLTDL=FN_HOT_BLIT_DL"
EXTRA+=",FH_BLTDH=FN_HOT_BLIT_DH,FH_BLTCN=FN_HOT_BLIT_CNT,FH_BLTGO=FN_HOT_BLIT_GO"
EXTRA+=",FB_PATH=FN_BLIT_PATH,FB_TCELL=FN_BLIT_TCELL,FB_K36=FN_BLIT_K36"
EXTRA+=",FB_K36BG=FN_BLIT_K36BG,FB_K36GL=FN_BLIT_K36GLYPH,K36USER=FN_K36_USER"
EXTRA+=",K36GLEN=FN_K36_GLYPHLEN,FB_TGRID=FN_BLIT_TGRID,FB_TPUT=FN_BLIT_TPUT"
EXTRA+=",FB_TFILL=FN_BLIT_TFILL,FB_TSCRL=FN_BLIT_TSCROLL,FB_TSHFT=FN_BLIT_TSHIFT"
EXTRA+=",FB_TVIEW=FN_BLIT_TVIEW,K36COL=FN_K36_COLS,K36ROW=FN_K36_ROWS"
EXTRA+=",K36BK0=FN_K36_BANK0,K36NBK=FN_K36_NBANK,K36BACK=FN_K36_BACK"
HDR="$FN2600/firmware/include/fuji_mailbox.h"
if [ -f "$HDR" ] && grep -q FN_BLIT_TGRID "$HDR"; then
    python3 tools/checkdefs.py "$HDR" src/fujinet.inc --extra "$EXTRA"
else
    echo "build.sh: no fuji_mailbox.h with the text grid at $FN2600 -- skipping the equate check" >&2
fi

BANKS=(term escape prompt)
TAIL=nctail

# p2bin prints "(N Bytes)": the span it actually transferred out of the .p.
emitted() {
    "$P2BIN" "$1" "$2" -r "$3" -l 0 2>&1 \
        | sed -n 's/.*(\([0-9][0-9]*\) Bytes).*/\1/p' | head -1
}

asm() {
    ( cd src && "$ASL" -q -L -i ../build "$1.asm" )
    mv "src/$1.p" "build/$1.p"
    mv -f "src/$1.lst" "build/$1.lst" 2>/dev/null || true
}

# p2bin -r truncates a bank past $17FF SILENTLY; fail instead.
assert_fits() {
    local spill
    spill=$(emitted "build/$1.p" "build/$1.spill" '$1800-$1FFF')
    rm -f "build/$1.spill"
    [ "${spill:-0}" -eq 0 ] \
        || die "bank '$1' puts $spill byte(s) past \$17FF -- p2bin would truncate it"
}

parts=()
for b in "${BANKS[@]}"; do
    asm "$b"
    emitted "build/$b.p" "build/$b.bin" '$1000-$17FF' >/dev/null
    assert_fits "$b"
    python3 tools/checkbanks.py "build/$b.lst" 0x17FD "$b"
    parts+=("build/$b.bin")
    rm -f "build/$b.p"
done

asm "$TAIL"
emitted "build/$TAIL.p" build/fixedhalf.bin '$1800-$1FFF' >/dev/null
rm -f "build/$TAIL.p"

cat "${parts[@]}" build/fixedhalf.bin > build/netcat.bin
rm -f build/fixedhalf.bin
for b in "${BANKS[@]}"; do rm -f "build/$b.bin"; done

# The claim: "FUJI" at FN_R_CLAIM keeps the mailbox decoding after the boot.
# Then "KP" at FN_IMG_KEYPORTARI: an emulator that knows it attaches a
# KeyPortari while NetCat runs. Both in the last 2K, under the status page.
size=$(stat -c%s build/netcat.bin)
printf 'FUJI' | dd of=build/netcat.bin bs=1 seek=$(( size - 0x800 + 0x0710 )) \
    conv=notrunc status=none
printf 'KP' | dd of=build/netcat.bin bs=1 seek=$(( size - 0x800 + 0x071A )) \
    conv=notrunc status=none

python3 tools/checkrom.py build/netcat.bin
echo "build/netcat.bin: $size bytes"
