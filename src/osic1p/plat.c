/*
 * plat.c -- the Challenger 1P's clock, its start-up and the way back to
 * CONFIG (after fujinet-gmail-client's src/osic1p/plat.c).
 *
 * Nothing on a C1P interrupts, so the clock is the card's TICK, an 8-bit
 * millisecond count, folded into 16 bits whenever anything looks at it:
 * osi_poll, which the key waits call all the time, the terminal calls
 * every few dozen bytes it draws, and the pipe's byte wait (portio.c)
 * calls every millisecond while the FujiNet works. A fold has to come at
 * least every quarter second or a lap of TICK is lost.
 *
 * The keyboard is scanned from here, every SCAN_MS (input.c's kb_service).
 */

#include <string.h>

#include <fujinet-fuji.h>

#include "osi.h"

#define INFO_LEN    6
#define INFO_WAIT   300         /* ms for each byte of the card's INFO */
#define SCAN_MS     8

uint8_t  osi_color;
uint8_t  osi_prefs;
uint16_t osi_ms;

static uint8_t  tick_last;
static uint16_t scan_at;

/* A 630 board's colour memory keeps 4 bits; with none, nothing is there. */
static uint8_t probe_630(void)
{
    uint8_t old, low, high;

    old = OSI_CRAM[0];
    OSI_CRAM[0] = 0x05;
    low = OSI_CRAM[0] & 0x0F;
    OSI_CRAM[0] = 0x0A;
    high = OSI_CRAM[0] & 0x0F;
    OSI_CRAM[0] = old;
    return low == 0x05 && high == 0x0A;
}

/* CONFIG's screen setting, from the card's INFO ('C' '1', then four
   settings, the last the screen); 0 when no card answers. */
static uint8_t card_prefs(void)
{
    static uint8_t info[INFO_LEN];
    uint8_t  idx, last;
    uint16_t waited;

    PIPE_CONTROL = CTL_FLUSH;
    PIPE_CONTROL = CTL_INFO;
    for (idx = 0; idx < INFO_LEN; ++idx) {
        for (waited = 0; !(PIPE_STATUS & ST_AVAIL); ) {
            last = PIPE_TICK;
            while (PIPE_TICK == last && !(PIPE_STATUS & ST_AVAIL))
                ;
            if (++waited > INFO_WAIT)
                return 0;
        }
        info[idx] = PIPE_GETC;
    }
    if (info[0] != 'C' || info[1] != '1')
        return 0;
    return info[5];
}

void osi_init(void)
{
    osi_prefs = card_prefs();
    osi_color = probe_630() && (osi_prefs & PREF_COLOR);
    TONE_CONTROL = 0;
    OSI_VCTRL = VCTRL_LAYOUT | (osi_color ? VCTRL_CLR : 0);
    PIPE_CONTROL = CTL_FLUSH;
    tick_last = PIPE_TICK;
}

#ifdef NC_TIMING
/* For the rig: the longest time between two looks at the clock and the
   keys */
uint16_t tm_gap, tm_seen;
#endif

void osi_poll(void)
{
    uint8_t now = PIPE_TICK;
    uint8_t add = (uint8_t) (now - tick_last);

    if (!add)
        return;
    tick_last = now;
    osi_ms += add;
#ifdef NC_TIMING
    if ((uint16_t) (osi_ms - tm_seen) > tm_gap)
        tm_gap = osi_ms - tm_seen;
    tm_seen = osi_ms;
#endif
    if ((uint16_t) (osi_ms - scan_at) >= SCAN_MS) {
        scan_at = osi_ms;
        kb_service();
    }
}

/* Back to CONFIG: the card boots it at the ROM's next D (fw #2839; before
   it a track-cache card boots this disk again). The ROM's reset, $FF00,
   starts over at its D/C/W/M prompt. */
void osi_config(void)
{
    fuji_set_boot_mode(FUJI_BOOT_MODE_CONFIG);
    OSI_VCTRL = 0;
    memset(OSI_VRAM, ' ', 0x400);
    __asm__("jmp $FF00");
}
