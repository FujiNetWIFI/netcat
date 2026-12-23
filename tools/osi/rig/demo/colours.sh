#!/bin/sh
# colours.sh -- SGR and the line-drawing set, for NetCat's pictures
# (tools/osi/rig/sheets.sh): each line fits the 24-column window.
e=$(printf '\033')
for c in 31 32 33 34 35 36 37; do
    printf '%s[%sm fg %s %s[0m %s[%sm bg %s %s[0m\n' "$e" "$c" "$c" "$e" "$e" "$((c + 10))" "$((c + 10))" "$e"
done
printf '%s[7m reverse %s[0m %s[1m bold %s[0m plain\n' "$e" "$e" "$e" "$e"
printf '%s(0lqqqqwqqqqk%s(B\n' "$e" "$e"
printf '%s(0x%s(B NET%s(0x%s(B CAT%s(0x%s(B\n' "$e" "$e" "$e" "$e" "$e" "$e"
printf '%s(0tqqqqnqqqqu%s(B\n' "$e" "$e"
printf '%s(0mqqqqvqqqqj%s(B\n' "$e" "$e"
printf '%s(0` a f g ~ { | }%s(B\n' "$e" "$e"
