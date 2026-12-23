/*
 * term.h -- NetCat's VT100: an 80 x 24 screen kept in RAM (term.c), and
 * the window of it the C1P shows (view.c).
 */
#ifndef TERM_H
#define TERM_H

#include <stdint.h>

#define TCOLS   80
#define TROWS   24

/* tflag */
#define F_WRAPP 0x01            /* the last column was written: wrap first */
#define F_AWM   0x02            /* ?7 autowrap */
#define F_DECOM 0x04            /* ?6 origin mode */
#define F_CKM   0x08            /* ?1 cursor keys send ESC O */
#define F_CHIDE 0x10            /* ?25 reset: the cursor hidden */
#define F_SO    0x20            /* SO: G1 in use */
#define F_G0GR  0x40            /* G0 is the line-drawing set */
#define F_G1GR  0x80            /* G1 is */

/* The screen: a glyph of the C1P's ROM a cell (term.c turns ASCII into
   them), and the 630's colour nibble a cell, TATTR bytes further on.
   Each row is reached through trow[] (a scroll moves the pointers), and
   marked while the window has yet to show it. */
#define TATTR   (TROWS * TCOLS)
extern uint8_t tgrid[TROWS * TCOLS * 2];
extern uint8_t *trow[TROWS];
extern uint8_t rdirty[TROWS];
extern uint8_t crow, ccol;      /* the cursor */
extern uint8_t tflag;

/* What goes to the host: keys (main.c) and the terminal's replies */
#define TXQ     128
extern uint8_t txq[TXQ];
extern uint8_t txn;
void tx_put(uint8_t byte);

void term_reset(void);
void term_feed(const uint8_t *buf, uint16_t len);

/* The ROM's glyph for an ASCII character (cc65's osic1p map: | } ~ ` move) */
extern const uint8_t glyph[128];

/* view.c: the window */
extern uint8_t vrow, vcol;      /* its top left in the screen */
extern uint8_t vpan;            /* the user has it: no following */
extern uint8_t vmark;           /* the cursor shows the NetCat key armed */
void view_reset(void);
void view_follow(void);
void view_paint(void);
void view_pan(uint8_t key);     /* I J K M: a step that way */

#endif
