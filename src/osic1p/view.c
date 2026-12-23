/*
 * view.c -- the window: SCR_COLS x SCR_ROWS of the 80 x 24 screen on the
 * C1P's own (osi.h's layout), with the cursor. It follows the cursor
 * unless the user pans it (the Atari 2600 port's FOLLOW): rows by the
 * least move, columns the leftmost window that holds the cursor, in steps
 * of 8.
 *
 * A paint copies the rows term.c has marked, a row of glyphs (and of the
 * 630's colours) at a time, then draws the cursor over its cell: in
 * colour the cell inverted, without colour the ROM's block. The cursor
 * blinks; with the NetCat key armed it is an arrow that does not.
 */

#include <string.h>

#include "osi.h"
#include "term.h"

#define VCOLMAX     (TCOLS - SCR_COLS)
#define VROWMAX     (TROWS - SCR_ROWS)
#define BLINK_MS    400
#define G_BLOCK     0xA1        /* the cursor, without colour */
#define G_ARMED     0x10        /* the cursor, NetCat key armed: an arrow */
#define G_PAN       0x9C        /* the window's top right, panning */

uint8_t vrow, vcol;
uint8_t vpan;
uint8_t vmark;

static uint8_t  lvrow, lvcol;   /* the window at the last paint */
static uint8_t  lpan;
static uint8_t  drawn;          /* what the cursor was drawn as (CUR_*) ... */
static uint8_t  drow, dcol;     /* ... at this cell of the screen */
static uint8_t  phase;          /* the blink's: 1 on */
static uint16_t blink_at;

#define CUR_NONE    0
#define CUR_ON      1
#define CUR_ARMED   2

static uint8_t *vline(uint8_t row)
{
    return OSI_VRAM + VFIRST + row * VSTRIDE;
}

void view_reset(void)
{
    vrow = vcol = 0;
    vpan = vmark = 0;
    lvrow = lvcol = 0xFF;       /* everything to paint */
    lpan = 0;
    drawn = CUR_NONE;
    phase = 1;
    blink_at = osi_ms;
}

void view_follow(void)
{
    uint8_t col;

    if (vpan)
        return;
#if SCR_ROWS < TROWS
    if (crow < vrow)
        vrow = crow;
    else if (crow >= vrow + SCR_ROWS)
        vrow = crow - (SCR_ROWS - 1);
#endif
    if (ccol < SCR_COLS)
        col = 0;
    else {
        /* 8 to 15 columns to the cursor's right */
        col = (uint8_t) ((ccol - (SCR_COLS - 15)) & 0xF8);
        if (col > VCOLMAX)
            col = VCOLMAX;
    }
    vcol = col;
}

void view_pan(uint8_t key)
{
    switch (key) {
#if VROWMAX
    case 'I':
        if (vrow)
            --vrow;
        break;
    case 'M':
        if (vrow < VROWMAX)
            ++vrow;
        break;
#endif
    case 'J':
        vcol = vcol >= 8 ? vcol - 8 : 0;
        break;
    case 'K':
        vcol = vcol + 8 > VCOLMAX ? VCOLMAX : vcol + 8;
        break;
    }
}

void view_paint(void)
{
    uint8_t  row, srow, want, *v;
    uint8_t *from;

    /* the blink */
    if ((uint16_t) (osi_ms - blink_at) >= BLINK_MS) {
        blink_at = osi_ms;
        phase ^= 1;
    }
    want = CUR_NONE;
    if (vmark)
        want = CUR_ARMED;
    else if (!(tflag & F_CHIDE) && phase)
        want = CUR_ON;

    /* the cell the cursor was drawn on comes back; so does the pan mark's */
    if (drawn && (drow != crow || dcol != ccol || drawn != want))
        rdirty[drow] = 1;
    if (lpan != vpan) {
        rdirty[vrow] = 1;
        lpan = vpan;
    }
    if (lvrow != vrow || lvcol != vcol) {
        memset(rdirty, 1, TROWS);
        lvrow = vrow;
        lvcol = vcol;
    }

    for (row = 0; row < SCR_ROWS; ++row) {
        srow = vrow + row;
        if (!rdirty[srow])
            continue;
        rdirty[srow] = 0;
        from = trow[srow] + vcol;
        v = vline(row);
        memcpy(v, from, SCR_COLS);
        if (osi_color)
            memcpy(v + (OSI_CRAM - OSI_VRAM), from + TATTR, SCR_COLS);
        osi_poll();
    }

    /* the cursor, if its cell is in the window */
    drawn = CUR_NONE;
    drow = crow;
    dcol = ccol;
    if (want && crow >= vrow && crow < vrow + SCR_ROWS && ccol >= vcol && ccol < vcol + SCR_COLS) {
        v = vline(crow - vrow) + (ccol - vcol);
        if (want == CUR_ARMED)
            *v = G_ARMED;
        else if (osi_color)
            v[OSI_CRAM - OSI_VRAM] = trow[crow][ccol + TATTR] ^ C_INVERT;
        else
            *v = G_BLOCK;
        drawn = want;
    }

    /* panning: a mark at the window's top right */
    if (vpan)
        vline(0)[SCR_COLS - 1] = G_PAN;
}
