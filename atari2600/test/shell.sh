#!/bin/sh
# the far end's shell: an 80 x 24 VT100
stty rows 24 cols 80
export TERM=vt100 PS1='$ '
exec bash --norc --noprofile -i
