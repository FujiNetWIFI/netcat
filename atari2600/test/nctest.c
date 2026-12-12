/*
 * nctest -- drive NetCat in the Go 2600 desktop's Stella core, with the
 * keyboard as a KeyPortari, and save frames for tools/k36text.py to read.
 *
 * It links the desktop's session library (liba2600_session.a and
 * libstella_core.a from a desktop build); see test/rig.sh.
 *
 * usage: nctest OUTDIR LIBFUJINET_DIR RUNTIME_SRC IMAGE token...
 *   t<text>    type text ('_' in a token is typed as a space: use T for '_')
 *   T          type '_'
 *   k<key>     a key: enter bs tab esc up down left right home end pgup pgdn
 *              f1 f4 f5 f10 ctrl del
 *   c<letter>  Ctrl and a letter, as a KeyPortari sends it ($00, then it)
 *   s r f      SELECT, RESET, FIRE
 *   S<left>    left stick: u d l r (held 300 ms)
 *   w<ms>      wait
 *   v<name>    four consecutive frames, OUTDIR/<name>_0.ppm to _3.ppm
 *   q<sec>     frame heights for <sec> seconds: min, max, and how many off 262
 *   K          attach the KeyPortari by hand (an untagged image: CONFIG)
 *   a          print whether the KeyPortari is attached
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "a2600debug.h"
#include "a2600session.h"

static uint32_t frame_px[A2600SESSION_FB_WIDTH * A2600SESSION_FB_MAX_HEIGHT];
static const char *outdir;
static a2600session *sess;
static FILE *say;    /* stdout as it was: the session takes fd 1 for its log */

static void sleep_ms(int msecs)
{
    struct timespec span = { msecs / 1000, (long)(msecs % 1000) * 1000000L };
    nanosleep(&span, NULL);
}

static void frames(int count)
{
    uint64_t until = a2600session_frame_count(sess) + (uint64_t)count;
    int waited = 0;
    while (a2600session_frame_count(sess) < until && waited < 20000) {
        sleep_ms(2);
        waited += 2;
    }
}

static void tap(uint32_t keysym, int shift)
{
    if (shift) a2600session_key(sess, A2600_KEYSYM_LSHIFT, 1);
    a2600session_key(sess, keysym, 1);
    frames(4);
    a2600session_key(sess, keysym, 0);
    if (shift) a2600session_key(sess, A2600_KEYSYM_LSHIFT, 0);
    frames(3);
}

/* The keysym and Shift for an ASCII character, on a US keyboard. */
static int keysym_for(int chr, uint32_t *keysym, int *shift)
{
    static const char plain[] = "1234567890-=[]\\;',./`";
    static const char shifted[] = "!@#$%^&*()_+{}|:\"<>?~";
    const char *hit;

    *shift = 0;
    if (chr >= 'a' && chr <= 'z') { *keysym = (uint32_t)chr; return 1; }
    if (chr >= 'A' && chr <= 'Z') { *keysym = (uint32_t)(chr - 'A' + 'a'); *shift = 1; return 1; }
    if (chr == ' ') { *keysym = A2600_KEYSYM_SPACE; return 1; }
    if ((hit = strchr(plain, chr)) != NULL) { *keysym = (uint32_t)chr; return 1; }
    if ((hit = strchr(shifted, chr)) != NULL) {
        *keysym = (uint32_t)plain[hit - shifted];
        *shift = 1;
        return 1;
    }
    return 0;
}

static void type(const char *text)
{
    for (; *text; text++) {
        uint32_t keysym;
        int shift;
        int chr = *text == '_' ? ' ' : *text;
        if (keysym_for(chr, &keysym, &shift))
            tap(keysym, shift);
    }
}

static const struct { const char *name; uint32_t keysym; } keys[] = {
    { "enter", A2600_KEYSYM_RETURN }, { "bs", A2600_KEYSYM_BACKSPACE },
    { "tab", A2600_KEYSYM_TAB }, { "esc", A2600_KEYSYM_ESCAPE },
    { "up", A2600_KEYSYM_UP }, { "down", A2600_KEYSYM_DOWN },
    { "left", A2600_KEYSYM_LEFT }, { "right", A2600_KEYSYM_RIGHT },
    { "home", 0xff50 }, { "end", 0xff57 }, { "pgup", 0xff55 }, { "pgdn", 0xff56 },
    { "f1", A2600_KEYSYM_F1 }, { "f4", A2600_KEYSYM_F4 }, { "f5", A2600_KEYSYM_F5 },
    { "f10", A2600_KEYSYM_F10 }, { "ctrl", A2600_KEYSYM_LCTRL }, { "del", 0xffff },
};

static void key(const char *name)
{
    size_t idx;
    for (idx = 0; idx < sizeof keys / sizeof keys[0]; idx++)
        if (strcmp(keys[idx].name, name) == 0) {
            tap(keys[idx].keysym, 0);
            return;
        }
    fprintf(stderr, "nctest: no key %s\n", name);
}

static void ctrl(int letter)
{
    a2600session_key(sess, A2600_KEYSYM_LCTRL, 1);
    frames(4);
    tap((uint32_t)letter, 0);
    a2600session_key(sess, A2600_KEYSYM_LCTRL, 0);
    frames(3);
}

static void stick(int dir)
{
    int act = dir == 'u' ? A2600_ACT_JOY_UP : dir == 'd' ? A2600_ACT_JOY_DOWN
            : dir == 'l' ? A2600_ACT_JOY_LEFT : A2600_ACT_JOY_RIGHT;
    a2600session_press(sess, A2600_TARGET_PORT(0, act), 1);
    sleep_ms(300);
    a2600session_press(sess, A2600_TARGET_PORT(0, act), 0);
    frames(3);
}

static void save_frame(const char *name, int partial)
{
    char path[1024];
    int height = a2600debug_frame_snapshot(a2600session_debugger(sess), frame_px, partial);
    FILE *out;

    snprintf(path, sizeof path, "%s/%s.ppm", outdir, name);
    out = fopen(path, "wb");
    if (!out) return;
    fprintf(out, "P6\n%d %d\n255\n", A2600SESSION_FB_WIDTH, height);
    for (int idx = 0; idx < A2600SESSION_FB_WIDTH * height; idx++) {
        uint8_t rgb[3] = { (uint8_t)(frame_px[idx] >> 16), (uint8_t)(frame_px[idx] >> 8), (uint8_t)frame_px[idx] };
        fwrite(rgb, 1, 3, out);
    }
    fclose(out);
}

/* Four consecutive frames, OUTDIR/<name>_0.ppm to _3.ppm: the kernel draws
 * each glyph line on alternate frames, so k36text.py merges them. The core
 * runs frames in pairs, so the machine is stopped and stepped a frame at a
 * time, then let go. */
static void pair(const char *name)
{
    a2600debug *dbg = a2600session_debugger(sess);
    char part[256];

    a2600debug_stop(dbg);
    for (int idx = 0; idx < 500 && !a2600debug_is_stopped(dbg); idx++)
        sleep_ms(2);
    for (int idx = 0; idx < 4; idx++) {
        a2600debug_tia tia;
        int frame;
        a2600debug_tia_get(dbg, &tia);
        frame = tia.frame_count;
        do {                    /* to line 250 of the next frame */
            a2600debug_scanline(dbg, 1);
            a2600debug_tia_get(dbg, &tia);
        } while (tia.frame_count == frame || tia.scanlines < 250);
        snprintf(part, sizeof part, "%s_%d", name, idx);
        save_frame(part, 1);
    }
    {
        uint8_t ram[4];         /* CROW CCOL ... VROW VCOL, from ncdefs.inc */
        a2600debug_read(dbg, 0x99, ram, 2);
        a2600debug_read(dbg, 0xA1, ram + 2, 2);
        a2600debug_resume(dbg);
        fprintf(say, "frames %s cursor %d %d window %d %d\n", name,
                ram[0], ram[1], ram[2], ram[3]);
    }
}

/* The TIA's line count for every frame over <secs>, and the frames NetCat
 * blanked because its work ran past the mark (FRMPH set). */
static void heights(double secs)
{
    a2600debug *dbg = a2600session_debugger(sess);
    a2600debug_tia tia;
    int low = 1000, high = 0, off = 0, count = 0, blank = 0, last = -1, inblank = 0;
    struct timespec start, now;

    a2600debug_tia_get(dbg, &tia);
    const int first = tia.frame_count;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (;;) {
        uint8_t phase = 0;
        a2600debug_tia_get(dbg, &tia);
        a2600debug_read(dbg, 0x85, &phase, 1);
        if (phase) inblank = 1;
        if (tia.frame_count != last) {
            if (last >= 0) {
                int lines = tia.scanlines_last;
                count++;
                if (lines < low) low = lines;
                if (lines > high) high = lines;
                if (lines != 262) off++;
                blank += inblank;
            }
            inblank = phase;
            last = tia.frame_count;
        }
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((double)(now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) / 1e9 > secs)
            break;
        sleep_ms(2);
    }
    a2600debug_tia_get(dbg, &tia);
    fprintf(say, "heights: %d frames, %d-%d lines, %d not 262, %d blank; %.1f frames/s\n",
            count, low, high, off, blank, (tia.frame_count - first) / secs);
}

/* NETST ($B5) once a frame for <secs>: how the frames divide between the
 * transactions and the parse. */
static void netstates(double secs)
{
    a2600debug *dbg = a2600session_debugger(sess);
    a2600debug_tia tia;
    int hist[8] = {0}, last = -1;
    struct timespec start, now;
    static const char *const names[8] = { "idle", "status", "read", "write", "parse", "close", "?", "?" };

    clock_gettime(CLOCK_MONOTONIC, &start);
    for (;;) {
        a2600debug_tia_get(dbg, &tia);
        if (tia.frame_count != last) {
            uint8_t state = 0;
            a2600debug_read(dbg, 0xB5, &state, 1);
            hist[state & 7]++;
            last = tia.frame_count;
        }
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((double)(now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) / 1e9 > secs)
            break;
        sleep_ms(1);
    }
    fprintf(say, "netst:");
    for (int idx = 0; idx < 6; idx++)
        fprintf(say, " %s %d", names[idx], hist[idx]);
    fprintf(say, "\n");
}

/* The cursor and the window once a frame for <secs>, printing each change:
 * CROW CCOL VROW VCOL VFLAG and NETST. */
static void watchview(double secs)
{
    a2600debug *dbg = a2600session_debugger(sess);
    a2600debug_tia tia;
    uint8_t last[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    int frame = -1, shown = 0;
    struct timespec start, now;

    clock_gettime(CLOCK_MONOTONIC, &start);
    for (;;) {
        a2600debug_tia_get(dbg, &tia);
        if (tia.frame_count != frame) {
            uint8_t cur[6];
            frame = tia.frame_count;
            a2600debug_read(dbg, 0x99, cur, 2);
            a2600debug_read(dbg, 0xA1, cur + 2, 3);
            a2600debug_read(dbg, 0xB5, cur + 5, 1);
            if (memcmp(cur, last, 6) && shown++ < 40)
                fprintf(say, "frame %d: cursor %d,%d window %d,%d vflag %02X netst %d\n",
                        frame, cur[0], cur[1], cur[2], cur[3], cur[4], cur[5]);
            memcpy(last, cur, 6);
        }
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((double)(now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) / 1e9 > secs)
            break;
        sleep_ms(1);
    }
}

int main(int argc, char **argv)
{
    char cfg[1024], data[1024];
    a2600session_paths paths;
    a2600session_start_opts opts;
    int waited = 0;

    if (argc < 5) {
        fprintf(stderr, "usage: nctest OUTDIR LIBFUJINET_DIR RUNTIME_SRC IMAGE token...\n");
        return 2;
    }
    say = fdopen(dup(1), "w");
    setvbuf(say, NULL, _IOLBF, 0);
    outdir = argv[1];
    snprintf(cfg, sizeof cfg, "%s/cfg", outdir);
    snprintf(data, sizeof data, "%s/data", outdir);
    setenv("FUJINET_LIB_DIR", argv[2], 1);
    memset(&paths, 0, sizeof paths);
    paths.config_dir = cfg;
    paths.data_dir = data;
    paths.fujinet_runtime_src = argv[3];
    sess = a2600session_new(&paths);
    if (!sess) return 1;
    a2600session_default_opts(sess, &opts);
    opts.enable_audio = 0;
    opts.enable_gamepad = 0;
    opts.enable_fujinet = 1;
    opts.cart_path = argv[4];
    if (a2600session_start(sess, &opts) != 0) {
        fprintf(say, "start: %s\n", a2600session_last_error(sess));
        return 1;
    }
    while (waited < 15000 && a2600session_cart_link_up(sess) != 1) {
        sleep_ms(50);
        waited += 50;
    }
    fprintf(say, "link up after %d ms\n", waited);
    frames(60);         /* past Stella's input clear, 0.5 s after the start */

    for (int idx = 5; idx < argc; idx++) {
        const char *tok = argv[idx];
        switch (tok[0]) {
        case 't': type(tok + 1); break;
        case 'T': tap('-', 1); break;
        case 'k': key(tok + 1); break;
        case 'c': ctrl(tok[1]); break;
        case 's': a2600session_switch_pulse(sess, A2600_SW_SELECT); frames(20); break;
        case 'r': a2600session_switch_pulse(sess, A2600_SW_RESET); frames(20); break;
        case 'f':
            a2600session_press(sess, A2600_TARGET_PORT(0, A2600_ACT_JOY_FIRE), 1);
            sleep_ms(200);
            a2600session_press(sess, A2600_TARGET_PORT(0, A2600_ACT_JOY_FIRE), 0);
            frames(3);
            break;
        case 'S': stick(tok[1]); break;
        case 'w': sleep_ms(atoi(tok + 1)); break;
        case 'v': pair(tok + 1); break;
        case 'q': heights(atof(tok + 1)); break;
        case 'N': netstates(atof(tok + 1)); break;
        case 'W': watchview(atof(tok + 1)); break;
        case 'K': a2600session_set_keyportari(sess, 1); frames(10); break;
        case 'a': fprintf(say, "keyportari %s\n", a2600session_keyportari_attached(sess) ? "attached" : "not attached"); break;
        default: fprintf(stderr, "nctest: unknown token %s\n", tok); break;
        }
        fflush(say);
    }
    a2600session_stop(sess);
    fflush(say);
    _exit(0);           /* libfujinet's static destructors can crash at exit */
}
