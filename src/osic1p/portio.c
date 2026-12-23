/*
 * portio.c -- the Challenger 1P card's pipe: fujinet-lib's bus/osic1p/
 * portio.c, with plat.c's clock. While it waits for the card's answer it
 * runs osi_poll every millisecond, whether a byte is waiting or not, so the
 * clock keeps counting and the keyboard is scanned while the FujiNet
 * dials a host (an SSH open takes seconds). The program's module stands
 * in for the lib's whole one (the lib's is never linked), so it has all of
 * its functions (fujinet-gmail-client's src/osic1p/portio.c, after
 * fujinet-weather's osic1p/src/portio.c).
 *
 * STATUS carries a signature, AVAIL for a byte to read and TXFULL while the
 * card's queue is full. Each register is a constant address, so cc65 reads
 * and writes it with plain LDA and STA: an NMOS 6502's indexed or
 * read-modify-write access would also read GETC and lose a byte.
 */

#include <stdint.h>

#include "osi.h"

#define PIPE_PUTC    (*(volatile uint8_t *) 0xC200)
#define ST_TXFULL    0x01

/* TXFULL is advisory: after this many looks the byte goes anyway. */
#define TXFULL_WAIT 256

/* The card's millisecond count, widened (plat.c's) */
uint16_t port_ticks(void)
{
    osi_poll();
    return osi_ms;
}

void port_init(void)
{
    PIPE_CONTROL = CTL_FLUSH;
}

void port_drain(void)
{
    PIPE_CONTROL = CTL_FLUSH;
}

int port_getc_timeout(uint16_t timeout)
{
    uint16_t start = port_ticks();
    uint16_t now;

    /* The poll first: a reply of a few hundred bytes comes in a burst that
       keeps a byte waiting at every look, longer than a tap lasts
       (fujinet-fujitzee's src/osic1p/portio.c) */
    do {
        now = port_ticks();
        if (PIPE_STATUS & ST_AVAIL)
            return PIPE_GETC;
    } while ((uint16_t) (now - start) < timeout);
    return -1;
}

/* A frame (an OPEN carries its URL) takes longer than a tap: the clock
   and the keyboard every 16 bytes */
static uint8_t sent;

void port_putc(uint8_t value)
{
    uint16_t look;

    if (!(++sent & 15))
        osi_poll();
    for (look = 0; look < TXFULL_WAIT && (PIPE_STATUS & ST_TXFULL); look++)
        ;
    PIPE_PUTC = value;
}
