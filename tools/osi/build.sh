#!/usr/bin/env bash
# build.sh [NAME] -- NetCat's Challenger 1P disk: both layouts of the
# program and the boot track, build/osic1p/NAME.65d (default nc, which is
# also copied to r2r/osic1p/nc.65d). (fujinet-rss-ticker's tools/osi/build.sh.)
#
# The layouts are separate programs of one source (OSI_LAYOUT), each built
# from scratch (build/osic1p/p24.bin, p48.bin); boot.s picks one at boot
# from the layout CONFIG saved on the card. Each layout's map and labels go
# beside the disk (NAME-24.map/.lbl, NAME-48.map/.lbl: tools/osi/rig/rig.sh
# reads them). NC_DEFS goes to the compiler (-DNC_TIMING for the rig's
# timings). Needs `make osi-fnlib` first, and cc65 (cl65, ca65, ld65).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
NAME=${1:-nc}
cd "$REPO"
mkdir -p build/osic1p
ARGS=(PLATFORMS=osic1p)
[ -n "${NC_DEFS:-}" ] && ARGS+=(NC_DEFS="$NC_DEFS")
for layout in 24 48; do
    # The objects don't depend on OSI_LAYOUT: start each layout from nothing
    rm -rf build/nc/osic1p r2r/osic1p
    make "${ARGS[@]}" OSI_LAYOUT=$layout osic1p > build/osic1p/make-$layout.log 2>&1 ||
        { tail -30 build/osic1p/make-$layout.log; exit 1; }
    cp r2r/osic1p/nc.bin build/osic1p/p$layout.bin
    cp build/nc-osic1p-$layout.map build/osic1p/$NAME-$layout.map
    cp build/nc-osic1p-$layout.lbl build/osic1p/$NAME-$layout.lbl
    awk -v l=$layout '$1 == "BSS" && $3 ~ /^[0-9A-F]+$/ { print "layout " l ": ends at $" $3 }' \
        build/nc-osic1p-$layout.map | head -1
done

ca65 -I tools/osi -o build/osic1p/boot.o tools/osi/boot.s
ld65 -C tools/osi/boot.cfg -S 0x0E00 -o build/osic1p/boot.bin build/osic1p/boot.o
python3 -I tools/osi/mkdisk.py build/osic1p/boot.bin build/osic1p/p24.bin \
    build/osic1p/p48.bin build/osic1p/$NAME.65d
# the plain build's disk is the release: r2r/osic1p/nc.65d (the last
# layout's program, left there by make, is half of it)
rm -f r2r/osic1p/nc.bin
[ "$NAME" = nc ] && cp build/osic1p/$NAME.65d r2r/osic1p/nc.65d
true
