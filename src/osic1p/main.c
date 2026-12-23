/*
 * main.c -- NetCat for the Challenger 1P with the FujiNet card: a VT100,
 * 80 x 24 in RAM (term.c), shown through a window that follows the cursor
 * (view.c).
 *
 * The prompt asks for a host URL, offering the last one that connected (an
 * appkey, so it survives a power cycle). TELNET and SSH URLs with no query
 * of their own get ?term=vt100&cols=80&rows=24, which firmware 1.6.1 and
 * later tell the host (TTYPE, NAWS). SSH asks for a login and password.
 *
 * In the session every key goes to the host but ESC, which waits a moment:
 * a second ESC arms the NetCat key, and the key after it is NetCat's:
 *
 *   I J K M     the arrows (ESC [ A..D, or ESC O A..D in cursor-key mode)
 *   1 2 3 4 5   { } | ~ `, which the C1P has no keys for
 *   P           pan: I J K M move the window, P or ESC give it back
 *   H           hang up
 *   ESC         one ESC
 *
 * A lone ESC goes as soon as another key follows it, or after ESC_MS.
 * BREAK resets the C1P: nothing can catch it.
 */

#include <stdint.h>
#include <string.h>

#include <fujinet-fuji.h>
#include <fujinet-network.h>
#include <fujinet-bus.h>

#include "osi.h"
#include "term.h"

#define ESC         0x1B
#define DEL         0x7F
#define ESC_MS      350

/* How many unhappy STATUS polls in a row mean the connection has gone
   (the H89 port's): patient while dialling, brisk once up. A poll is
   happy when it says SUCCESS or has bytes waiting. */
#define GRACE_POLLS 400
#define DROP_POLLS  16

#define RX_CHUNK    512
#define FOLLOW_MS   500         /* the window follows a long stream too */
#define PAINT_MS    150         /* and is painted this often in one */

/* The appkey: 0x0909 (tschak909) app 0x04, keys 0-3, the URL 64 bytes a
   key; a key shorter than 64 (or a NUL) ends it */
#define AK_CREATOR  0x0909
#define AK_APP      0x04
#define AK_KEYS     4
#define AK_LEN      64

#define URL_MAX     (AK_KEYS * AK_LEN - 1)
#define TERM_PARAMS "?term=vt100&cols=80&rows=24"

static char     url[URL_MAX + 1];
static char     saved[URL_MAX + 1];
static char     spec[URL_MAX + sizeof(TERM_PARAMS) + 3];
static char     login[64], password[64];
static uint8_t  rxbuf[RX_CHUNK];
static uint8_t  netdev;
static const char *message;

static const char default_url[] = "N:TELNET://bbs.retrocampus.com/";

/* ------------------------------------------------------------------ */
/* The screen, outside the session                                     */
/* ------------------------------------------------------------------ */

static uint8_t *line_at(uint8_t row)
{
    return OSI_VRAM + VFIRST + row * VSTRIDE;
}

static void clear(void)
{
    uint8_t row;

    for (row = 0; row < SCR_ROWS; ++row) {
        memset(line_at(row), ' ', SCR_COLS);
        if (osi_color)
            memset(line_at(row) + (OSI_CRAM - OSI_VRAM), C_PLAIN, SCR_COLS);
    }
}

/* A literal: cc65 has put it in the ROM's codes already */
static void text(uint8_t row, uint8_t col, const char *str)
{
    uint8_t *cell = line_at(row) + col;

    while (*str && col++ < SCR_COLS)
        *cell++ = *str++;
}

/* A colour for a row's cells (630 only) */
static void tint(uint8_t row, uint8_t col, uint8_t cnt, uint8_t colour)
{
    if (osi_color)
        memset(line_at(row) + col + (OSI_CRAM - OSI_VRAM), colour, cnt);
}

/* ASCII from the user or the host, from rows row.. on, as many rows as it
   takes up to rows; returns the cell after it */
static uint8_t *ascii(uint8_t row, uint8_t rows, const char *str, uint8_t hide)
{
    uint8_t *cell = line_at(row);
    uint8_t  col = 0;

    for (; *str; ++str) {
        if (col == SCR_COLS) {
            if (!--rows)
                break;
            cell = line_at(++row);
            col = 0;
        }
        cell[col++] = hide ? '*' : glyph[(uint8_t) *str & 0x7F];
    }
    return col == SCR_COLS ? 0 : cell + col;
}

/* ------------------------------------------------------------------ */
/* Keys                                                                */
/* ------------------------------------------------------------------ */

static uint8_t wait_key(uint8_t *cursor)
{
    uint8_t  key, on = 0;
    uint16_t since = osi_ms;
    uint8_t  under = cursor ? *cursor : 0;

    for (;;) {
        key = kb_key();
        if (key != KB_NONE)
            break;
        if (cursor && (uint16_t) (osi_ms - since) >= 400) {
            since = osi_ms;
            on ^= 1;
            *cursor = on ? 0xA1 : under;
        }
    }
    if (cursor)
        *cursor = under;
    return key;
}

/* Edit buf (up to max) at row.., rows rows; RETURN ends it (1), ESC
   gives up (0) */
static uint8_t edit(char *buf, uint8_t max, uint8_t row, uint8_t rows, uint8_t hide)
{
    uint8_t  len = (uint8_t) strlen(buf);
    uint8_t  key, idx;
    uint8_t *end;

    for (;;) {
        for (idx = 0; idx < rows; ++idx)
            memset(line_at(row + idx), ' ', SCR_COLS);
        /* the tail of a URL longer than the rows */
        idx = 0;
        while (len - idx > rows * SCR_COLS - 1)
            idx += SCR_COLS;
        end = ascii(row, rows, buf + idx, hide);
        key = wait_key(end);
        if (key == '\r')
            return 1;
        if (key == ESC)
            return 0;
        if (key == DEL || key == 0x08) {
            if (len)
                buf[--len] = 0;
        } else if (key == 0x18 || key == 0x15) {        /* CTRL-X, CTRL-U */
            len = 0;
            buf[0] = 0;
        } else if (key >= ' ' && key < DEL && len < max) {
            buf[len++] = key;
            buf[len] = 0;
        }
    }
}

/* ------------------------------------------------------------------ */
/* The appkey                                                          */
/* ------------------------------------------------------------------ */

static void url_load(void)
{
    static uint8_t chunk[AK_LEN + 2];
    uint16_t got;
    uint8_t  key, len = 0;

    fuji_set_appkey_details(AK_CREATOR, AK_APP, DEFAULT);
    for (key = 0; key < AK_KEYS; ++key) {
        got = 0;
        if (!fuji_read_appkey(key, &got, chunk) || !got || got > AK_LEN)
            break;
        chunk[got] = 0;
        got = strlen((char *) chunk);
        memcpy(url + len, chunk, got);
        len += got;
        if (got < AK_LEN)
            break;
    }
    url[len] = 0;
    if (!len)
        strcpy(url, default_url);
    strcpy(saved, url);
}

static void url_save(void)
{
    uint8_t len = (uint8_t) strlen(url);
    uint8_t key, n, off = 0;

    if (!strcmp(url, saved))
        return;
    for (key = 0; key < AK_KEYS; ++key) {
        n = len - off > AK_LEN ? AK_LEN : len - off;
        /* a URL of 64 bytes a key ends with a NUL in the next */
        if (!n) {
            fuji_write_appkey(key, 1, (uint8_t *) "");
            break;
        }
        fuji_write_appkey(key, n, (uint8_t *) url + off);
        off += n;
        if (n < AK_LEN)
            break;
    }
    strcpy(saved, url);
}

/* ------------------------------------------------------------------ */
/* The prompt                                                          */
/* ------------------------------------------------------------------ */

static uint8_t upper(uint8_t chr)
{
    return (chr >= 'a' && chr <= 'z') ? chr - 0x20 : chr;
}

static uint8_t starts_with(const char *str, const char *prefix)
{
    while (*prefix)
        if (upper(*str++) != *prefix++)
            return 0;
    return 1;
}

/* N:, or N1: to N8: */
static uint8_t has_device(const char *str)
{
    if (upper(str[0]) != 'N')
        return 0;
    if (str[1] == ':')
        return 1;
    return str[1] >= '1' && str[1] <= '8' && str[2] == ':';
}

static uint8_t is_ssh;

/* The devicespec: N: in front if it has no device, and the terminal on
   TELNET and SSH URLs with no query of their own */
static void make_spec(void)
{
    const char *from = url;
    char *colon;

    while (*from == ' ')
        ++from;
    spec[0] = 0;
    if (!has_device(from))
        strcpy(spec, "N:");
    strcat(spec, from);
    colon = strchr(spec, ':') + 1;
    is_ssh = starts_with(colon, "SSH://");
    if ((is_ssh || starts_with(colon, "TELNET://")) && !strchr(spec, '?'))
        strcat(spec, TERM_PARAMS);
    netdev = FUJI_DEVICEID_NETWORK + (spec[1] == ':' ? 0 : spec[1] - '1');
}

#if OSI_LAYOUT == 48
#define URL_ROW     3
#define URL_ROWS    2
#define MSG_ROW     6
static void prompt_screen(void)
{
    clear();
    text(0, 0, "NetCat - a FujiNet terminal for the C1P");
    tint(0, 0, 48, C_INVERT);
    text(2, 0, "Host URL:");
    text(7, 0, "RETURN connects, ESC quits. In the session,");
    text(8, 0, "ESC ESC then:  I J K M arrows, 1-5 { } | ~ \x27,");
    text(9, 0, "P pans the window, H hangs up, ESC sends ESC.");
    text(10, 0, "CTRL with a key sends its control code.");
}
#else
#define URL_ROW     4
#define URL_ROWS    4
#define MSG_ROW     9
static void prompt_screen(void)
{
    clear();
    text(0, 0, "NetCat");
    text(1, 0, "A FujiNet terminal");
    tint(0, 0, 24, C_INVERT);
    tint(1, 0, 24, C_INVERT);
    text(3, 0, "Host URL:");
    text(11, 0, "RETURN connects,");
    text(12, 0, "ESC quits.");
    text(14, 0, "In the session, ESC ESC");
    text(15, 0, "then:");
    text(16, 1, "I J K M  arrows");
    text(17, 1, "1-5      { } | ~ \x27");
    text(18, 1, "P        pan the window");
    text(19, 1, "H        hang up");
    text(20, 1, "ESC      sends ESC");
    text(22, 0, "CTRL+key: control code");
}
#endif

/* A message under the URL, and a second part after it: on the next row
   in 24 columns, after it in 48 */
static const char *detail;

static void say(const char *str)
{
    memset(line_at(MSG_ROW), ' ', SCR_COLS);
#if OSI_LAYOUT != 48
    memset(line_at(MSG_ROW + 1), ' ', SCR_COLS);
#endif
    if (str)
        text(MSG_ROW, 0, str);
    if (str && detail)
#if OSI_LAYOUT == 48
        text(MSG_ROW, (uint8_t) strlen(str) + 1, detail);
#else
        text(MSG_ROW + 1, 0, detail);
#endif
}

/* FujiNet's reasons (the firmware's status_error_codes.h), for the
   common ones */
static const uint8_t why_code[] = {
    138, 144, 165, 167, 170, 200, 201, 202, 203, 204, 207, 208, 210, 211, 212
};
static const char * const why_text[] = {
    "timed out", "failed", "bad URL", "access denied", "not found", "refused",
    "network unreachable", "timed out", "network down", "reset", "not connected",
    "no server", "no service", "aborted", "login refused"
};

static void why(uint8_t err)
{
    static char head[26];
    uint8_t idx;

    strcpy(head, "Could not connect (000):");
    head[19] = '0' + err / 100;
    head[20] = '0' + err / 10 % 10;
    head[21] = '0' + err % 10;
    message = head;
    detail = 0;
    for (idx = 0; idx < sizeof why_code; ++idx)
        if (why_code[idx] == err)
            detail = why_text[idx];
}

/* 0: quit */
static uint8_t prompt(void)
{
    for (;;) {
        prompt_screen();
        say(message);
        message = detail = 0;
        if (!edit(url, URL_MAX, URL_ROW, URL_ROWS, 0))
            return 0;
        if (!url[0])
            return 0;
        make_spec();
        login[0] = password[0] = 0;
        if (is_ssh) {
            say("Login:");
            if (!edit(login, sizeof login - 1, MSG_ROW + 1, 1, 0))
                continue;
            say("Password:");
            memset(line_at(MSG_ROW + 1), ' ', SCR_COLS);
            if (!edit(password, sizeof password - 1, MSG_ROW + 1, 1, 1))
                continue;
            memset(line_at(MSG_ROW + 1), ' ', SCR_COLS);
        }
        return 1;
    }
}

/* ------------------------------------------------------------------ */
/* The session                                                         */
/* ------------------------------------------------------------------ */

#ifdef NC_TIMING
/* For the rig: reads and bytes, and the milliseconds in each part */
uint16_t tm_rx, tm_bytes, tm_status, tm_read, tm_feed, tm_paint, tm_write, tm_first;
static uint16_t tm_at;
#define TM_START()  (tm_at = osi_ms)
#define TM_ADD(var)  (osi_poll(), (var) += osi_ms - tm_at, tm_at = osi_ms)
#else
#define TM_START()
#define TM_ADD(var)
#endif

static uint8_t esc_state;       /* 0, 1 one ESC held, 2 NetCat key armed */
static uint16_t esc_at;
static uint8_t hangup;

static void send_arrow(uint8_t letter)
{
    tx_put(ESC);
    tx_put((tflag & F_CKM) ? 'O' : '[');
    tx_put(letter);
}

/* The NetCat key's key */
static void command(uint8_t key)
{
    static const uint8_t symbols[5] = { 0x7B, 0x7D, 0x7C, 0x7E, 0x60 };

    key = upper(key);
    switch (key) {
    case ESC:   tx_put(ESC);            break;
    case 'I':   send_arrow('A');        break;
    case 'M':   send_arrow('B');        break;
    case 'K':   send_arrow('C');        break;
    case 'J':   send_arrow('D');        break;
    case 'P':   vpan = 1;               break;
    case 'H':   hangup = 1;             break;
    default:
        if (key >= '1' && key <= '5')
            tx_put(symbols[key - '1']);
    }
}

static void take_keys(void)
{
    uint8_t key;

    for (;;) {
        if (esc_state == 1 && (uint16_t) (osi_ms - esc_at) >= ESC_MS) {
            tx_put(ESC);
            esc_state = 0;
        }
        if (txn > TXQ - 4)
            return;
        key = kb_key();
        if (key == KB_NONE)
            return;

        if (vpan) {
            /* panning: I J K M move the window, P or ESC end it; any
               other key ends it and goes on */
            switch (upper(key)) {
            case 'I': case 'J': case 'K': case 'M':
                view_pan(upper(key));
                continue;
            case 'P': case ESC:
                vpan = 0;
                view_follow();
                continue;
            }
            vpan = 0;
            view_follow();
        }

        switch (esc_state) {
        case 0:
            if (key == ESC) {
                esc_state = 1;
                esc_at = osi_ms;
            } else
                tx_put(key);
            break;
        case 1:
            if (key == ESC) {
                esc_state = 2;
                vmark = 1;
            } else {
                tx_put(ESC);
                tx_put(key);
                esc_state = 0;
            }
            break;
        default:
            command(key);
            esc_state = 0;
            vmark = 0;
        }
    }
}

static void send_keys(void)
{
    take_keys();
    if (txn) {
        TM_START();
        network_write(spec, txq, txn);
        txn = 0;
        TM_ADD(tm_write);
    }
}


/* What the host sent; 0 when the connection has gone. A STATUS says how
   many bytes wait; while more wait than one READ takes, the next READs go
   without asking again. */
static uint16_t waiting;        /* bytes known to be waiting */
static uint8_t  streaming;      /* (so paint now and then, not each read) */

static uint8_t from_host(void)
{
    static uint16_t bad, followed;
    static uint8_t  live;
    uint16_t avail, take;
    uint8_t  conn, err;

    TM_START();
    if (waiting)
        avail = waiting;
    else {
        if (network_status(spec, &avail, &conn, &err) != FN_ERR_OK)
            avail = err = 0;
        TM_ADD(tm_status);
        if (err == NETWORK_SUCCESS || avail) {
            live = 1;
            bad = 0;
        } else if (++bad > (live ? DROP_POLLS : GRACE_POLLS)) {
            live = bad = 0;
            return 0;
        }
    }

    waiting = 0;
    streaming = avail > RX_CHUNK;
    if (avail) {
        take = avail > RX_CHUNK ? RX_CHUNK : avail;
        if (network_bus_read(netdev, rxbuf, take)) {
            waiting = avail - take;
#ifdef NC_TIMING
            ++tm_rx;
            tm_bytes += take;
#endif
            TM_ADD(tm_read);
            term_feed(rxbuf, take);
            TM_ADD(tm_feed);
        }
        /* the window follows once the text rests, so a screen being
           drawn doesn't drag it over every line, and now and then in a
           long stream */
        if (avail <= RX_CHUNK || (uint16_t) (osi_ms - followed) >= FOLLOW_MS) {
            view_follow();
            followed = osi_ms;
        }
    }
    return 1;
}

static uint16_t painted;

static void session(void)
{
    uint16_t avail;
    uint8_t  conn, err;

    say("Connecting...");
    if (login[0]) {
        network_set_username(spec, login);
        network_set_password(spec, password);
    }
    if (network_open(spec, OPEN_MODE_RW, OPEN_TRANS_NONE) != FN_ERR_OK) {
        message = "Could not connect.";
        if (network_status(spec, &avail, &conn, &err) == FN_ERR_OK && err > NETWORK_SUCCESS)
            why(err);
        return;
    }
    url_save();

    term_reset();
    view_reset();
    clear();
    esc_state = hangup = txn = 0;
    waiting = 0;
    painted = osi_ms;
    for (;;) {
        send_keys();
        if (hangup) {
            network_close(spec);
            message = "Hung up.";
            return;
        }
        if (!from_host()) {
            network_close(spec);
            message = "The host hung up.";
            return;
        }
        if (!streaming || (uint16_t) (osi_ms - painted) >= PAINT_MS) {
            TM_START();
            view_paint();
            TM_ADD(tm_paint);
            painted = osi_ms;
        }
    }
}

int main(void)
{
    osi_init();
    clear();
    network_init();
    url_load();
    while (prompt())
        session();
    osi_config();
    return 0;
}
