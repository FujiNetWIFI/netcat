/*
 * osi.h -- the Ohio Scientific Challenger 1P (Superboard II) with the
 * FujiNet card: its memory map, and the two screen layouts.
 *
 * The 600 board: a 0.983 MHz 6502, the screen's 1K at $D000 (32 x 32
 * characters, or 64 x 16 with $D800 bit 0), the keyboard matrix at $DF00
 * (write a row select, read the columns, active low both ways), $D800
 * (write only: the layout, the 630's colour). A 630 board adds a nibble of
 * colour a cell at $D400. The card: 24K of RAM at $2000-$7FFF, the 610's
 * floppy (the disk this program came from), and the FujiBus pipe at $C200
 * (GETC/PUTC, STATUS/CONTROL, and TICK, a free-running millisecond count).
 * Nothing on a stock C1P drives an interrupt: the clock is the card's TICK.
 *
 * OSI_LAYOUT is the screen the program is built for (a program each, both
 * on the disk; the boot track picks the one CONFIG's setting names): 24,
 * the 24 x 24 a TV shows of the 32 x 32, or 48, the Series II's 48 x 12 of
 * the 64 x 16.
 */
#ifndef OSI_H
#define OSI_H

#include <stdint.h>

#define OSI_VRAM   ((uint8_t *) 0xD000)
#define OSI_CRAM   ((uint8_t *) 0xD400)
#define OSI_VCTRL  (*(volatile uint8_t *) 0xD800)
#define VCTRL_48   0x01
#define VCTRL_CLR  0x02

/* The pipe. Every register is a constant address, read and written by
   plain LDA and STA: an NMOS 6502's indexed or read-modify-write access
   also reads, and a read of GETC takes a byte. */
#define PIPE_GETC    (*(volatile uint8_t *) 0xC200)
#define PIPE_STATUS  (*(volatile uint8_t *) 0xC201)
#define PIPE_CONTROL (*(volatile uint8_t *) 0xC201)
#define PIPE_TICK    (*(volatile uint8_t *) 0xC202)
#define ST_AVAIL     0x80
#define CTL_FLUSH    0x08
#define CTL_INFO     0x60       /* the card's settings: 'C' '1', four bytes */
#define PREF_48X12   0x01       /* (the last: CONFIG's screen) */
#define PREF_COLOR   0x02

/* The 630's tone generator (kept off) */
#define TONE_CONTROL (*(volatile uint8_t *) 0xF7E0)

#if OSI_LAYOUT == 48
#define SCR_COLS     48
#define SCR_ROWS     12
#define VFIRST       0x8B       /* the first cell a TV shows */
#define VSTRIDE      64
#define VCTRL_LAYOUT VCTRL_48
#else
#define SCR_COLS     24
#define SCR_ROWS     24
#define VFIRST       0x85
#define VSTRIDE      32
#define VCTRL_LAYOUT 0
#endif

/* The 630's colours: a nibble a cell, bit 0 inverting it, bits 3-1 its
   blue, green and red. The 630 draws a cell's unlit dots in a dim version
   of its colour and its lit ones in the full colour (inverted: the other
   way round), so only colour 0 is white on black, and 1 black on white. */
#define C_PLAIN   0x00
#define C_INVERT  0x01
#define C_RED     0x02
#define C_GREEN   0x04
#define C_YELLOW  0x06
#define C_BLUE    0x08
#define C_MAGENTA 0x0A
#define C_CYAN    0x0C
#define C_WHITE   0x0E

/* plat.c */
extern uint8_t  osi_color;      /* the 630's colour is on */
extern uint8_t  osi_prefs;      /* the card's screen setting (PREF_*) */
extern uint16_t osi_ms;         /* the card's milliseconds, widened */
void     osi_init(void);
void     osi_poll(void);        /* the clock and the keyboard */
void     osi_config(void);      /* back to CONFIG */

/* input.c */
void     kb_service(void);      /* a scan of the matrix (osi_poll's) */
uint8_t  kb_key(void);          /* a key in hand (ASCII), or KB_NONE */
#define KB_NONE 0xFF            /* (0 is a key: CTRL-@) */

/* kb.s */
extern uint8_t kb_rows[8];
uint8_t  kb_scan(void);

/* portio.c */
uint16_t port_ticks(void);

#endif
