# NetCat for the Atari 2600

A VT100 terminal for the Atari 2600 with a FujiNet cartridge. The terminal is
80 x 24. The 2600 shows a 14-row, 36-column window of it on the cartridge's
36-column text kernel, and the window follows the cursor.

## What you need

- A FujiNet cartridge for the 2600, with firmware that has the text grid
  (`FN_BLIT_TGRID`, fujinet-firmware #2675).
- A [KeyPortari](https://github.com/Al-Nafuur/KeyPortari) keyboard adapter in
  its 7-bit ASCII mode: DIP switches 2-3-4 ON OFF ON. Typing works only through
  a KeyPortari. A joystick's FIRE still connects, and the stick pans in pan
  mode, so you can read without one.
- The Go 2600 desktop (v0.15.0 and later) attaches an emulated KeyPortari by
  itself while NetCat runs. The image says it wants one: "KP" after the FUJI
  claim, `FN_IMG_KEYPORTARI` (fujinet-firmware #2676).

A joystick plugged into the KeyPortari's forward ports reads as characters
while you type: push it up and you send `o`. Leave the stick still, or unplug
it, while you type.

## Using it

The prompt shows the host URL, kept in the cartridge, so it survives a reset.
Type to change it; ENTER or FIRE connects. The default is
`N:TELNET://bbs.retrocampus.com/`. NetCat adds `?term=vt100&cols=80&rows=24`,
so the firmware's TELNET (and SSH) gives the host an 80 x 24 VT100 by NAWS and
TTYPE. `N:TCP://host:port/` works too.

| Key | In the terminal |
|---|---|
| Ctrl then a key | that key's control character. The KeyPortari sends Ctrl on its own ($00), so it applies to the next key: press and release Ctrl, then the letter, or hold it. The cursor shows `^` while Ctrl is armed. |
| Arrows | `ESC [ A`-`D`, or `ESC O A`-`D` in cursor-key mode |
| F1-F4 | PF1-PF4 (`ESC O P`-`S`) |
| Home, End, PgUp, PgDn | `ESC [ 1 ~`, `4 ~`, `5 ~`, `6 ~` |
| Backspace | DEL ($7F); Ctrl then H sends BS |
| F5, SELECT, FIRE | pan mode on and off |
| F10, RESET | hang up |

In pan mode the rows turn dark blue and the window stays where you put it:
- the arrows (or the stick) move it 4 columns or a row;
- PgUp and PgDn move it 7 rows;
- Home and End go to the left and right edges;
- F5, SELECT, FIRE or Esc go back to following the cursor;
- a typed character goes back too, and is sent.

Up, down and left on the stick read as `o`, `_` and `?`, so those three keys
pan in pan mode instead of typing.

## Terminal

- **Control characters:** BEL, BS, HT (stops every 8), LF, VT, FF, CR, and SO/SI.
- **Character sets:** the DEC line-drawing set is drawn with `+ - |`.
- **ESC sequences:** 7 8 D E M c Z # 8 ( ).
- **CSI sequences:** CUU CUD CUF CUB CNL CPL CHA HPA VPA CUP HVP, ED EL ECH,
  IL DL ICH DCH, SU SD, DECSTBM, modes ?1 ?6 ?7 ?25, DSR 5 and 6, DA, and
  SCOSC/SCORC.
- **Wrap:** deferred, at column 80.
- **SGR:** read and dropped, because the kernel colours whole rows, not
  characters.

## Building

```
./build.sh          # build/netcat.bin, 8K: three 2K banks and the fixed half
```

Macroassembler AS (`asl`, `p2bin`) on PATH or in `~/asl`. With
`FN2600=<fujinet-firmware>/pico/atari-2600` it checks the mailbox equates
against the firmware's `fuji_mailbox.h` first.

- **Bank 0** (`src/term.asm`): the terminal. It handles frames, keys, the
  network and text.
- **Bank 1** (`src/escape.asm`): escape sequences, called through the tail's
  FARJSR.
- **Bank 2** (`src/prompt.asm`): the URL prompt.
- **`src/nctail.asm`:** the fixed tail, with the cold start, the bank
  trampolines, BLIT and the bell.
- **`src/fujidisp36.inc`:** the frame engine for the 36-column kernel. It comes
  from the lobby and 2600 CONFIG, and NetCat adds an overscan hook.

The 80 x 24 screen lives in the cartridge, not in the console's 128 bytes.
Text goes from the reply window into a path buffer one store a character, and
lands in the grid as one blit. The window is one more blit.

## Testing

The tests run NetCat in the Go 2600 desktop's Stella core, with a far end in a
private network namespace. They are not run in CI.

- `test/nctest.c` drives the session: keys as a KeyPortari, frames, frame
  heights. It links a desktop build's `liba2600_session.a` and
  `libstella_core.a`.
- `test/rig.sh` runs it against `tools/fixture.py`, a bash on a pty (`--shell`)
  or GNU telnetd (`--telnet`).
- `tools/k36text.py` reads the text back off the frames.
- `tools/vtcheck.py` compares the window with [pyte](https://github.com/selectel/pyte)
  playing the same bytes.
- `test/runall.py` runs every check.

```
gcc -O1 -o nctest test/nctest.c -I<desktop>/core/include -L<desktop build>/core \
    -la2600_session -lstella_core -lstdc++ $(pkg-config --libs sdl3) -lz -lpthread -ldl -lm
NCTEST=./nctest RUNTIME=<copy of desktop tools/fujinet/work/out> IMAGE=build/netcat.bin \
    FN2600=<firmware>/pico/atari-2600 PYTHON=<python with pyte> test/runall.py /tmp/nc
```

The 36-column kernel is Omegamatrix's "36 Character Kernel (redux)", used with
his permission; the cartridge generates it.
