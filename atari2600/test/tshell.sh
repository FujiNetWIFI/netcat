#!/bin/sh
# telnetd's login for the rig: a shell, at whatever size the client's NAWS set
export PS1='$ '
exec bash --norc --noprofile -i
