/*
 * fujibus.c -- fujinet-lib's bus/fujiversal/fuji_bus_call_portio.c (the
 * FujiBus call over the Challenger 1P card's pipe), after
 * fujinet-gmail-client's src/osic1p/fujibus.c, with these changes:
 *
 *   The reply comes in through fbrecv.s, which decodes, stores and sums
 *   it in one pass at ~45 us a byte, running the clock and the keyboard
 *   (osi_poll) every 32 bytes. The lib's C decoder and C sum took ~0.9 ms
 *   a byte, and a terminal reads replies of 512 bytes.
 *
 *   It sums what it sends the same way as the lib, but runs osi_poll every
 *   32 bytes.
 *
 *   It waits for a reply's first byte fn_default_timeout seconds (15), and
 *   each byte after it within fbrecv.s's BYTE_WAIT.
 *
 * The program's module stands in for the lib's (whose only export is
 * fuji_bus_call_portio), as portio.c does for the pipe's.
 *
 * A frame: a header (device, command, length, checksum, fields), up to 4
 * aux bytes, then the data, sent SLIP-framed; the reply comes the same
 * way, into the header and then the caller's buffer.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <fujinet-bus.h>

#include "osi.h"

#define SLIP_END        0xC0
#define PACKET_ACK      6
#define DIR_READ        0x40
#define DIR_WRITE       0x80

/* seconds for a reply's first byte */
unsigned char fn_default_timeout = 15;

typedef struct {
    uint8_t  device;
    uint8_t  command;
    uint16_t length;                    /* the whole frame's */
    uint8_t  checksum;
    uint8_t  fields;
} fujibus_header;

typedef struct {
    fujibus_header header;
    uint8_t        data[4];             /* the aux bytes */
} fujibus_packet;

static const uint8_t aux_bytes[8] = { 0, 1, 2, 3, 4, 2, 4, 4 };

/* the lib's (bus/portslip/port_slip.c), portio.c's and fbrecv.s's */
uint16_t port_putbuf_slip(const void *buf, uint16_t len);
extern void    *fb_hdr, *fb_data;
extern uint8_t  fb_hlen, fb_sum;
extern uint16_t fb_dlen;
uint16_t fb_recv(void);
void     port_putc(uint8_t chr);
void     port_drain(void);
void     port_init(void);

static bool did_init;

/* The reply's first byte, up to fn_default_timeout seconds: 0 when none */
static uint8_t first_byte(void)
{
    uint8_t  secs = fn_default_timeout;
    uint16_t start = port_ticks();

    while (!(PIPE_STATUS & ST_AVAIL)) {
        if ((uint16_t) (port_ticks() - start) >= 1000) {
            if (!--secs)
                return 0;
            start += 1000;
        }
    }
    return 1;
}

static uint8_t checksum(const void *ptr, uint16_t len, uint16_t chk)
{
    const uint8_t *buf = (const uint8_t *) ptr;
    uint16_t       idx;

    for (idx = 0; idx < len; ++idx) {
        if (!((uint8_t) idx & 31))
            osi_poll();
        chk += buf[idx];
        chk = (chk >> 8) + (chk & 0xFF);
    }
    return (uint8_t) chk;
}

static bool packet_call(uint8_t dir, fujibus_packet *pkt, void *buf, uint16_t len)
{
    uint8_t  dev = pkt->header.device;
    uint8_t  aux = aux_bytes[pkt->header.fields & 7];
    uint8_t  ck1;
    uint16_t rlen;

    if (!did_init) {
        port_init();
        did_init = true;
    }
    pkt->header.length = sizeof(pkt->header) + aux;
    if (dir == DIR_WRITE)
        pkt->header.length += len;
    ck1 = checksum(pkt, aux + sizeof(pkt->header), 0);
    if (dir == DIR_WRITE)
        ck1 = checksum(buf, len, ck1);
    pkt->header.checksum = ck1;

    port_drain();
    port_putc(SLIP_END);
    port_putbuf_slip(pkt, aux + sizeof(pkt->header));
    if (dir == DIR_WRITE)
        port_putbuf_slip(buf, len);
    port_putc(SLIP_END);

    if (dir != DIR_READ) {
        buf = NULL;
        len = 0;
    }
#ifdef NC_TIMING
    {
        extern uint16_t tm_first;
        uint16_t since = port_ticks();
        uint8_t  got = first_byte();
        tm_first += port_ticks() - since;
        if (!got)
            return false;
    }
#else
    if (!first_byte())
        return false;
#endif
    fb_hdr = pkt;
    fb_hlen = sizeof(pkt->header);
    fb_data = buf;
    fb_dlen = len;
    rlen = fb_recv();
    if (rlen < sizeof(fujibus_header) || rlen != pkt->header.length)
        return false;
    return pkt->header.checksum == fb_sum && pkt->header.device == dev
        && pkt->header.command == PACKET_ACK;
}

bool fuji_bus_call_portio(uint8_t device, uint8_t fuji_cmd, uint8_t fields,
                          uint8_t aux1, uint8_t aux2, uint8_t aux3, uint8_t aux4,
                          const void *buf, size_t buf_length)
{
    fujibus_packet pkt;

    pkt.header.device = device;
    pkt.header.command = fuji_cmd;
    pkt.header.length = sizeof(fujibus_header);
    pkt.header.checksum = 0;
    pkt.header.fields = fields;
    pkt.data[0] = aux1;
    pkt.data[1] = aux2;
    pkt.data[2] = aux3;
    pkt.data[3] = aux4;
    return packet_call(fields & FUJI_FIELD_REPLY ? DIR_READ : DIR_WRITE, &pkt, (void *) buf,
                       (uint16_t) buf_length);
}
