# NetCat for the OSI Challenger 1P

A VT100 terminal for the Ohio Scientific Challenger 1P (and Superboard II)
with the FujiNet Challenger 1P card. The terminal is 80 x 24 and lives in RAM.
The C1P shows a window of it, 24 x 24 on the stock screen or 48 x 12 on a
Series II, and the window follows the cursor.

## What you need

- A C1P with the FujiNet card and the card's RAM: the program fills $1000
  to about $6400, and its stack sits under $8000.
- A 630 board, if you want colour. Without one, NetCat is black and white.
- `nc.65d`. Boot it from CONFIG. One disk holds both layouts: the boot track
  loads the one CONFIG's screen setting names, and colour follows the same
  setting.

## Using it

The prompt asks for a host URL and offers the last one that connected. The
URL is kept in an appkey, creator 0x0909 app 0x04, keys 0-3, 64 bytes each,
so it survives a power cycle. The first default is
`N:TELNET://bbs.retrocampus.com/`.

- NetCat adds `?term=vt100&cols=80&rows=24` to TELNET and SSH URLs that have
  no query of their own. Firmware 1.6.1 and later pass these on to the host
  by TTYPE and NAWS, or on SSH's pty.
- SSH asks for a login and a password. The password shows as stars.
- `N:TCP://host:port/` works too.
- RETURN connects. ESC, or RETURN with no URL, quits to the ROM's D/C/W/M
  prompt. Its D boots CONFIG once the card has fujinet-firmware #2839.
- When a session ends, the prompt says why, e.g.
  `Could not connect (200): refused` or `The host hung up.`

| Key | In the session |
|---|---|
| CTRL with a key | that key's control code. CTRL with SHIFT-K (`[`) is ESC; CTRL with SPACE or `@` is NUL. |
| RUB OUT | DEL ($7F). CTRL-H sends BS. |
| RETURN, LINE FEED | CR, LF |
| ESC | ESC, as soon as another key follows it or after 0.35 s |
| ESC ESC | the NetCat key. The cursor turns into an arrow, and the next key is NetCat's: |
| ... I J K M | the arrows: `ESC [ A`-`D`, or `ESC O A`-`D` in cursor-key mode |
| ... 1 2 3 4 5 | `{` `}` `\|` `~` and the backtick, which the C1P has no keys for |
| ... P | pan mode |
| ... H | hang up |
| ... ESC | one ESC |
| BREAK | resets the C1P. Nothing can catch it. |

In pan mode a mark sits at the window's top right. I, J, K and M move the
window 8 columns, or a row on 48 x 12. P or ESC give the window back to the
cursor. Any other key gives it back too, and goes to the host.

SHIFT LOCK down gives capitals. With it up, letters are lower case, and SHIFT
gives capitals. `@` is SHIFT-P or SHIFT-0.

## Terminal

The VT100 set is the Atari 2600 port's:

- **Controls:** BEL, BS, HT (stops every 8), LF, VT, FF, CR, SO and SI. Inside
  a sequence, CAN and SUB end it.
- **ESC:** 7 8 D E M c Z, `# 8`, and `(` or `)` with `0` (line drawing) or any
  other set (ASCII). G1 starts as ASCII, as on a VT100.
- **CSI:** CUU CUD CUF CUB CNL CPL CHA HPA VPA CUP HVP, ED EL ECH, IL DL ICH
  DCH, SU SD, DECSTBM, SM/RM ?1 ?6 ?7 ?25, DSR 5 and 6, DA (a VT100, `?1;0c`),
  SCOSC/SCORC, and SGR.
- **SGR:** on a 630, a cell has one hue. A foreground colour is the cell's
  hue, and a background colour is that hue inverted. Reverse inverts, and
  bold, underline and blink are dropped. ED, EL and ECH leave the colours
  SGR chose, as xterm does. Without a 630, SGR is read and dropped.
- **Wrap:** deferred, at column 80.
- **Characters:** the line-drawing set uses the ROM's line glyphs. The ROM has
  no backtick, so one shows as an apostrophe. DEL and 8-bit bytes draw
  nothing.

In the emulator, at the C1P's 0.98 MHz, NetCat takes about 4 KB/s of plain
text and 1.8 KB/s of output that is mostly escape sequences. While text
streams, it scans the keys at least every 30 ms.

## Building

```
make osi-fnlib      # fujinet-lib's osic1p target, FNLIB_OSI_REV of FNLIB_OSI, into _cache/
make osic1p-dist    # both layouts and the boot track: r2r/osic1p/nc.65d
```

This needs cc65 on the host. fujinet-lib's osic1p target is on the tschak909
fork's `osic1p-dev` branch (31ccfb9) and in no release yet, so the C1P is not
in `PLATFORMS` or CI. One layout's program alone:
`make PLATFORMS=osic1p OSI_LAYOUT=48 osic1p`. A timing build for the rig:
`NC_DEFS=-DNC_TIMING tools/osi/build.sh nct`.

## Testing

`tools/osi/matrix.sh OUT` runs every check:

- `tools/osi/vt/termhost.c` builds `term.c` for the host. `vtcmp.py` compares
  every cell, colour, the cursor and the replies with
  [pyte](https://github.com/selectel/pyte), on the 2600 port's test data and
  on random streams from `vtgen.py`, each fed in pieces of three sizes.
  pyte's own departures from a VT100 are mended in `vtcmp.Screen`.
  `tmuxcmp.py` checks what pyte lacks (`cases/`) against tmux.
- `tools/osi/rig/rig.sh` runs the disk in FujiNet Go OSI's headless core,
  with a far end in a private network namespace: a fixture that plays files,
  a bash on a pty, GNU telnetd, an SSH server (`sshfar.py`), or a relay to a
  real host through a Unix socket.
- `vtrig.py` reads the C1P's 80 x 24 screen, its window in video RAM and the
  630's colours back, and compares them with the host build.
- `m2.py` checks the sessions: keys, cursor-key mode, pan, hanging up, the
  errors, SSH, TELNET's size and type, the appkey across a power cycle,
  quitting, and taps while text streams.
- `speed.sh` measures bytes a second and the longest gap between key scans,
  using the timing build.
- `sheets.py` makes contact sheets of both layouts.

The checks need a Python with pyte and paramiko (`PYTHON`), FujiNet Go OSI
built in `~/Workspace/fujinet-go-osi-desktop/build-gnome` (`OSI`), and
socat, telnetd, tmux and unshare. They are not run in CI.

## Files

- `main.c`: the prompt, the appkey, the session and the NetCat key.
- `term.c`, `term.h`: the VT100.
- `termrun.s`: runs of printable text.
- `rows.s`: scrolling by one line.
- `view.c`: the window, the cursor and pan mode.
- `input.c`, `kb.s`: the keyboard matrix as ASCII.
- `plat.c`, `osi.h`: the clock (the card's TICK), the 630, and the way back
  to CONFIG.
- `fujibus.c`, `fbrecv.s`, `portio.c`: the FujiBus over the card's pipe, in
  place of fujinet-lib's modules.
- `netcat.cfg`: the memory map.
- `tools/osi/`: the build and the boot track.
