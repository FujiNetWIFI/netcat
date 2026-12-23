/*
 * term.c -- NetCat's VT100 on the Challenger 1P: an 80 x 24 screen in RAM,
 * which the window (view.c) shows a piece of. The set is the Atari 2600
 * port's (atari2600/src/escape.asm and term.asm), with SGR for the 630:
 *
 *   Controls: BEL BS HT LF VT FF CR SO SI, and CAN SUB inside a sequence.
 *   ESC: 7 8 D E M c Z, # 8, ( and ) with 0 (line drawing) or the rest.
 *   CSI: CUU CUD CUF CUB CNL CPL CHA HPA VPA CUP HVP, ED EL ECH, IL DL ICH
 *   DCH, SU SD, DECSTBM, SM/RM ?1 ?6 ?7 ?25, DSR 5 and 6, DA, SCOSC/SCORC,
 *   and SGR (the 630's colours and inverse; nothing without one).
 *   Wrap: deferred, at column 80. DEL and eight-bit bytes draw nothing.
 *
 * A cell holds the ROM's glyph, not the ASCII: the window copies rows as
 * they are. The rows are reached through trow[], so a scroll moves row
 * pointers and blanks the rows that come in, rather than moving 1.9K.
 */

#include <string.h>

#include "osi.h"
#include "term.h"

#define NPARM   8
#define ATTR    TATTR                   /* a cell's colour: this far on */
#define BLANK   ' '

/* the parser's states */
#define PS_TEXT 0
#define PS_ESC  1
#define PS_CSI  2
#define PS_HASH 3
#define PS_G0   4
#define PS_G1   5
#define PS_SKIP 6

/* termrun.s: a run of printable bytes */
extern const uint8_t *run_src;
extern uint8_t *run_dst;
#pragma zpsym ("run_src")
#pragma zpsym ("run_dst")
extern uint8_t run_max, run_attr;
uint8_t term_run(void);

/* rows.s: a scroll by one line */
extern uint8_t rs_from, rs_to;
void rows_up(void);
void rows_down(void);

/* tgrid and tattr are one block: a row's colours are ATTR on */
uint8_t tgrid[TROWS * TCOLS * 2];
uint8_t rdirty[TROWS];
uint8_t crow, ccol;
uint8_t tflag;
uint8_t *trow[TROWS];

uint8_t txq[TXQ];
uint8_t txn;

static uint8_t top, bot;                /* the scrolling region */
static uint8_t srow, scol, sflag;              /* DECSC's */
static uint8_t sattr, sfg, sbg, srev;
static uint8_t pstate;
static uint8_t parm[NPARM];
static uint8_t pcnt;                    /* the parameter being read */
static uint8_t priv;                    /* < = > ? came */
static uint8_t cattr;                   /* the colour SGR chose */
static uint8_t fore, back, rev;             /* (from these) */

/* ASCII to the ROM's glyphs: the same but for ` (blank in the ROM: the
   apostrophe), | } and ~ (at $7D, $7C and $7F), and DEL (blank) */
const uint8_t glyph[128] = {
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
    0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47,
    0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
    0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57,
    0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,
    0x27, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67,
    0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77,
    0x78, 0x79, 0x7A, 0x7B, 0x7D, 0x7C, 0x7F, 0x20
};

/* The DEC line-drawing set, $5F-$7E, in the ROM's glyphs. Its lines are
   2 dots wide ($94, $95) and so are its tees ($D7-$DB); its corners are
   one dot ($CB-$CE), inside the lines' width. */
static const uint8_t decgr[32] = {
    0x20,                       /* _ blank */
    0xE8,                       /* ` diamond */
    0xBB,                       /* a checkerboard */
    0x48, 0x46, 0x43, 0x4C,     /* b-e HT FF CR LF */
    0x6F,                       /* f degree */
    0x23,                       /* g plus/minus */
    0x4E, 0x56,                 /* h-i NL VT */
    0xCE, 0xCD, 0xCC, 0xCB,     /* j-m corners: lower right, upper right,
                                   upper left, lower left */
    0xDB,                       /* n cross */
    0x87, 0x86, 0x94, 0x82, 0x80,       /* o-s scan lines 1 3 5 7 9 */
    0xD8, 0xDA, 0xD7, 0xD9,     /* t-w tees: left, right, bottom, top */
    0x95,                       /* x vertical */
    0x3C, 0x3E,                 /* y-z less, greater or equal */
    0xEA,                       /* { pi */
    0x23,                       /* | not equal */
    0x4C,                       /* } pound */
    0x2E                        /* ~ centred dot */
};

void tx_put(uint8_t byte)
{
    if (txn < TXQ)
        txq[txn++] = byte;
}

static void dirty_rows(uint8_t from, uint8_t last)
{
    memset(rdirty + from, 1, last - from + 1);
}

/* Whole rows from..to, glyph g in colour attr: a row at a time, with the
   clock and the keys every 4 (the whole screen is ~30 ms of memset) */
static void fill_rows(uint8_t from, uint8_t last, uint8_t code, uint8_t attr)
{
    uint8_t *cell;

    for (; from <= last; ++from) {
        cell = trow[from];
        memset(cell, code, TCOLS);
        memset(cell + ATTR, attr, TCOLS);
        rdirty[from] = 1;
        if (!(from & 3))
            osi_poll();
    }
}

/* n cells of a row from col, blank in colour attr. An erase (ED, EL,
   ECH) leaves the colours SGR chose, as xterm's and pyte's do; the cells
   ICH, DCH and a scroll bring in are plain. */
static void blank_cells(uint8_t row, uint8_t col, uint8_t cnt, uint8_t attr)
{
    uint8_t *cell = trow[row] + col;

    memset(cell, BLANK, cnt);
    memset(cell + ATTR, attr, cnt);
    rdirty[row] = 1;
}

static void erase_cells(uint8_t row, uint8_t col, uint8_t cnt)
{
    blank_cells(row, col, cnt, cattr);
}

/* Rows from..to by n: up (the top ones go, blank ones come in at the
   bottom) or down. Only the row pointers move. */
static uint8_t *spare[TROWS];

static void scroll(uint8_t from, uint8_t last, uint8_t lines, uint8_t down)
{
    uint8_t span = last - from + 1;

    if (lines == 1 && span > 1) {           /* the common one: rows.s */
        rs_from = from;
        rs_to = last;
        if (down)
            rows_down();
        else
            rows_up();
        return;
    }
    if (lines > span)
        lines = span;
    if (!down) {
        memcpy(spare, trow + from, lines * sizeof(uint8_t *));
        memmove(trow + from, trow + from + lines, (span - lines) * sizeof(uint8_t *));
        memcpy(trow + last + 1 - lines, spare, lines * sizeof(uint8_t *));
        fill_rows(last + 1 - lines, last, BLANK, 0);
    } else {
        memcpy(spare, trow + last + 1 - lines, lines * sizeof(uint8_t *));
        memmove(trow + from + lines, trow + from, (span - lines) * sizeof(uint8_t *));
        memcpy(trow + from, spare, lines * sizeof(uint8_t *));
        fill_rows(from, from + lines - 1, BLANK, 0);
    }
    dirty_rows(from, last);
}

static void nowrap(void)
{
    tflag &= ~F_WRAPP;
}

/* Down a line, scrolling the region at its bottom margin */
static void index_down(void)
{
    if (crow == bot)
        scroll(top, bot, 1, 0);
    else if (crow < TROWS - 1)
        ++crow;
}

static void index_up(void)
{
    if (crow == top)
        scroll(top, bot, 1, 1);
    else if (crow)
        --crow;
}

static void home(void)
{
    ccol = 0;
    crow = (tflag & F_DECOM) ? top : 0;
}


void term_reset(void)
{
    uint8_t row;

    for (row = 0; row < TROWS; ++row)
        trow[row] = tgrid + row * TCOLS;
    fill_rows(0, TROWS - 1, BLANK, 0);
    tflag = sflag = F_AWM;
    top = srow = scol = 0;
    bot = TROWS - 1;
    pstate = PS_TEXT;
    cattr = sattr = back = rev = sbg = srev = 0;
    fore = sfg = 7;
    home();
}

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */

static void put(uint8_t chr)
{
    uint8_t *cell;

    if (tflag & F_WRAPP) {
        ccol = 0;
        index_down();
        nowrap();
    }
    if (chr >= 0x5F && (tflag & ((tflag & F_SO) ? F_G1GR : F_G0GR)))
        chr = decgr[chr - 0x5F];
    else
        chr = glyph[chr];
    cell = trow[crow] + ccol;
    *cell = chr;
    cell[ATTR] = cattr;
    rdirty[crow] = 1;
    if (ccol < TCOLS - 1)
        ++ccol;
    else if (tflag & F_AWM)
        tflag |= F_WRAPP;
}

static void control(uint8_t chr)
{
    switch (chr) {
    case 0x07:                          /* BEL */
        break;
    case 0x08:                          /* BS */
        if (ccol)
            --ccol;
        nowrap();
        break;
    case 0x09:                          /* HT: the next stop of 8 */
        ccol = (ccol | 7) + 1;
        if (ccol > TCOLS - 1)
            ccol = TCOLS - 1;
        nowrap();
        break;
    case 0x0A: case 0x0B: case 0x0C:    /* LF VT FF */
        index_down();
        nowrap();
        break;
    case 0x0D:                          /* CR */
        ccol = 0;
        nowrap();
        break;
    case 0x0E:                          /* SO */
        tflag |= F_SO;
        break;
    case 0x0F:                          /* SI */
        tflag &= ~F_SO;
        break;
    case 0x1B:
        pstate = PS_ESC;
        break;
    }
}

/* ------------------------------------------------------------------ */
/* ESC sequences                                                       */
/* ------------------------------------------------------------------ */

static void decsc(void)
{
    srow = crow;
    scol = ccol;
    sflag = tflag & (F_DECOM | F_AWM | F_SO | F_G0GR | F_G1GR);
    sattr = cattr;
    sfg = fore;
    sbg = back;
    srev = rev;
}

static void decrc(void)
{
    tflag = (tflag & (F_CKM | F_CHIDE)) | sflag;
    crow = srow;
    ccol = scol;
    cattr = sattr;
    fore = sfg;
    back = sbg;
    rev = srev;
}

static void da(void)
{
    tx_put(0x1B);
    tx_put('[');
    tx_put('?');
    tx_put('1');
    tx_put(';');
    tx_put('0');
    tx_put('c');
}

static void esc_final(uint8_t chr)
{
    pstate = PS_TEXT;
    switch (chr) {
    case '7':   decsc();        break;
    case '8':   decrc();        break;
    case 'E':   ccol = 0;       /* NEL: and down */
                index_down();   break;
    case 'D':   index_down();   break;
    case 'M':   index_up();     break;
    case 'Z':   da();           break;
    case 'c':                   /* RIS */
        term_reset();
        break;
    }
}

static void esc_byte(uint8_t chr)
{
    switch (chr) {
    case '[':
        memset(parm, 0, sizeof parm);
        pcnt = priv = 0;
        pstate = PS_CSI;
        return;
    case '(':   pstate = PS_G0;         return;
    case ')':   pstate = PS_G1;         return;
    case '#':   pstate = PS_HASH;       return;
    }
    if (chr < '0')                /* another intermediate: to the final */
        pstate = PS_SKIP;
    else
        esc_final(chr);
}

/* ------------------------------------------------------------------ */
/* CSI sequences                                                       */
/* ------------------------------------------------------------------ */

/* parm[0] as a count: 0 means 1 */
static uint8_t count(void)
{
    return parm[0] ? parm[0] : 1;
}

static void setrow(uint8_t row)
{
    crow = row;
    nowrap();
}

static void setcol(uint8_t col)
{
    ccol = col;
    nowrap();
}

static void cuu(void)
{
    uint8_t cnt = count();
    uint8_t row = crow >= cnt ? crow - cnt : 0;

    if (crow >= top && row < top)       /* stop at the top margin */
        row = top;
    setrow(row);
}

static void cud(void)
{
    uint16_t row = crow + count();

    if (row > TROWS - 1)
        row = TROWS - 1;
    if (crow <= bot && row > bot)       /* stop at the bottom margin */
        row = bot;
    setrow((uint8_t) row);
}

/* to row n (1-based), from the top margin under DECOM */
static void rowto(uint8_t num)
{
    uint16_t row = num - 1;

    if (tflag & F_DECOM) {
        row += top;
        if (row > bot)
            row = bot;
    } else if (row > TROWS - 1)
        row = TROWS - 1;
    setrow((uint8_t) row);
}

static uint8_t colof(uint8_t num)
{
    num = num ? num - 1 : 0;
    return num > TCOLS - 1 ? TCOLS - 1 : num;
}

static void ed(void)
{
    switch (parm[0]) {
    case 0:                             /* the cursor to the end */
        erase_cells(crow, ccol, TCOLS - ccol);
        if (crow < TROWS - 1)
            fill_rows(crow + 1, TROWS - 1, BLANK, cattr);
        break;
    case 1:                             /* the top left to the cursor */
        if (crow)
            fill_rows(0, crow - 1, BLANK, cattr);
        erase_cells(crow, 0, ccol + 1);
        break;
    case 2:
        fill_rows(0, TROWS - 1, BLANK, cattr);
        break;
    }
}

static void el(void)
{
    switch (parm[0]) {
    case 0:     erase_cells(crow, ccol, TCOLS - ccol);  break;
    case 1:     erase_cells(crow, 0, ccol + 1);         break;
    case 2:     erase_cells(crow, 0, TCOLS);            break;
    }
}

static void ech(void)
{
    uint8_t cnt = count();

    if (cnt > TCOLS - ccol)
        cnt = TCOLS - ccol;
    erase_cells(crow, ccol, cnt);
}

/* IL, DL: lines open (down) or close (up) at the cursor, in the region */
static void ildl(uint8_t down)
{
    if (crow < top || crow > bot)
        return;
    scroll(crow, bot, count(), down);
    ccol = 0;
    nowrap();
}

/* ICH, DCH: the rest of the row right (blanks come in) or left */
static void icdc(uint8_t ins)
{
    uint8_t cnt = count();
    uint8_t room = TCOLS - ccol;
    uint8_t *cell = trow[crow] + ccol;

    if (cnt > room)
        cnt = room;
    if (ins) {
        memmove(cell + cnt, cell, room - cnt);
        memmove(cell + cnt + ATTR, cell + ATTR, room - cnt);
        blank_cells(crow, ccol, cnt, 0);
    } else {
        memmove(cell, cell + cnt, room - cnt);
        memmove(cell + ATTR, cell + cnt + ATTR, room - cnt);
        blank_cells(crow, TCOLS - cnt, cnt, 0);
    }
}

static void stbm(void)
{
    uint8_t first = parm[0] ? parm[0] - 1 : 0;
    uint8_t last = (parm[1] && parm[1] <= TROWS) ? parm[1] - 1 : TROWS - 1;

    if (last <= first)
        return;
    top = first;
    bot = last;
    home();
    nowrap();
}

/* SM, RM with ?, in any of the parameters: 1 the cursor keys, 6 origin,
   7 autowrap, 25 the cursor shown (which RM hides) */
static void smrm(uint8_t set)
{
    uint8_t idx, bit;

    if (!priv)
        return;
    for (idx = 0; idx <= pcnt && idx < NPARM; ++idx) {
        switch (parm[idx]) {
        case 1:  bit = F_CKM;   break;
        case 6:  bit = F_DECOM; break;
        case 7:  bit = F_AWM;   break;
        case 25:
            if (set)
                tflag &= ~F_CHIDE;
            else
                tflag |= F_CHIDE;
            continue;
        default: continue;
        }
        if (set)
            tflag |= bit;
        else
            tflag &= ~bit;
        if (bit == F_DECOM)
            home();
    }
}

static void decout(uint8_t num)
{
    if (num >= 10)
        tx_put('0' + num / 10);
    tx_put('0' + num % 10);
}

static void dsr(void)
{
    if (parm[0] == 5) {
        tx_put(0x1B);
        tx_put('[');
        tx_put('0');
        tx_put('n');
    } else if (parm[0] == 6) {
        tx_put(0x1B);
        tx_put('[');
        decout((uint8_t) (((tflag & F_DECOM) && crow >= top ? crow - top : crow) + 1));
        tx_put(';');
        decout((uint8_t) (ccol + 1));
        tx_put('R');
    }
}

/* SGR: the 630's nibble for the colours (C_ names in osi.h). A cell with
   the default background shows its foreground's hue, and a cell with
   another background shows that hue inverted (the 630 draws the cell's
   unlit dots in the full hue). White is the plain cell. */
static const uint8_t hue[8] = {
    C_PLAIN, C_RED, C_GREEN, C_YELLOW, C_BLUE, C_MAGENTA, C_CYAN, C_PLAIN
};

static void sgr(void)
{
    uint8_t idx, val, fcol, bcol;

    for (idx = 0; idx <= pcnt && idx < NPARM; ++idx) {
        val = parm[idx];
        if (val == 0) {
            fore = 7;
            back = rev = 0;
        } else if (val == 7)
            rev = 1;
        else if (val == 27)
            rev = 0;
        else if (val >= 30 && val <= 37)
            fore = val - 30;
        else if (val == 39)
            fore = 7;
        else if (val >= 40 && val <= 47)
            back = val - 40;
        else if (val == 49)
            back = 0;
        else if (val >= 90 && val <= 97)
            fore = val - 90;
        else if (val >= 100 && val <= 107)
            back = val - 100;
    }
    fcol = fore;
    bcol = back;
    if (rev) {
        fcol = back;
        bcol = fore;
    }
    cattr = bcol ? (uint8_t) (hue[bcol] | C_INVERT) : hue[fcol];
}

static void csi_final(uint8_t chr)
{
    pstate = PS_TEXT;
    if (priv && chr != 'h' && chr != 'l')
        return;                         /* ESC [ > c and the like */
    switch (chr) {
    case '@':   icdc(1);                        break;
    case 'A':   cuu();                          break;
    case 'B':   cud();                          break;
    case 'C':
        setcol((uint8_t) (ccol + count() > TCOLS - 1 ? TCOLS - 1 : ccol + count()));
        break;
    case 'D':   setcol(ccol >= count() ? ccol - count() : 0);   break;
    case 'E':   cud(); setcol(0);               break;
    case 'F':   cuu(); setcol(0);               break;
    case 'G':
    case '`':   setcol(colof(parm[0]));         break;
    case 'H':
    case 'f':
        ccol = colof(parm[1]);
        rowto(count());
        break;
    case 'J':   ed();                           break;
    case 'K':   el();                           break;
    case 'L':   ildl(1);                        break;
    case 'M':   ildl(0);                        break;
    case 'P':   icdc(0);                        break;
    case 'S':   scroll(top, bot, count(), 0);   break;
    case 'T':   scroll(top, bot, count(), 1);   break;
    case 'X':   ech();                          break;
    case 'c':   if (!parm[0]) da();             break;
    case 'd':   rowto(count());                 break;
    case 'h':   smrm(1);                        break;
    case 'l':   smrm(0);                        break;
    case 'm':   sgr();                          break;
    case 'n':   dsr();                          break;
    case 'r':   stbm();                         break;
    case 's':   decsc();                        break;
    case 'u':   decrc();                        break;
    }
}

static void csi_byte(uint8_t chr)
{
    uint8_t val;

    if (chr >= '0' && chr <= '9') {
        if (pcnt < NPARM) {             /* held at 255 */
            val = parm[pcnt];
            if (val < 26) {
                val = (uint8_t) ((val << 3) + (val << 1));    /* * 10, at most 250 */
                chr -= '0';
                val = val > 255 - chr ? 255 : val + chr;
            } else
                val = 255;
            parm[pcnt] = val;
        }
    } else if (chr == ';')
        ++pcnt;
    else if (chr >= '<' && chr <= '?')
        priv = 1;
    else if (chr >= '@')
        csi_final(chr);
    else if (chr < '0')                   /* an intermediate: to the final */
        pstate = PS_SKIP;
    /* ':' (a sub-parameter): dropped */
}

/* ------------------------------------------------------------------ */

/* The bytes being read, kept in statics: cc65 reaches them faster than
   a parameter on its stack */
static const uint8_t *src;
static uint16_t left;

void term_feed(const uint8_t *buf, uint16_t len)
{
    static uint8_t  chr, took, polls;
    static uint16_t most;

    src = buf;
    left = len;
    while (left) {
        chr = *src++;
        --left;
        if (!(++polls & 31))
            osi_poll();
        if (pstate == PS_TEXT) {
            if (chr >= 0x20) {
                if (chr == 0x7F)
                    continue;           /* (and 8-bit bytes, below) */
                if (chr > 0x7F)
                    continue;
                /* a run up to the last column but one, in ASCII, to
                   termrun.s; put() does the last column (and its wrap) */
                if (ccol < TCOLS - 1 && !(tflag & F_WRAPP)
                    && !(tflag & ((tflag & F_SO) ? F_G1GR : F_G0GR))) {
                    most = TCOLS - 1 - ccol;
                    if (most > left + 1)
                        most = left + 1;
                    run_src = src - 1;
                    run_dst = trow[crow] + ccol;
                    run_max = (uint8_t) most;
                    run_attr = cattr;
                    took = term_run();
                    ccol += took;
                    src += took - 1;
                    left -= took - 1;
                    rdirty[crow] = 1;
                    osi_poll();
                } else
                    put(chr);
                continue;
            }
            /* CR and LF, the most of the controls, here */
            if (chr == 0x0D) {
                ccol = 0;
                tflag &= ~F_WRAPP;
            } else if (chr == 0x0A) {
                index_down();
                tflag &= ~F_WRAPP;
            } else
                control(chr);
            continue;
        }

        /* In a sequence: ESC starts over, CAN and SUB give it up, and the
           other controls act as they would outside it */
        if (chr < 0x20) {
            if (chr == 0x18 || chr == 0x1A)
                pstate = PS_TEXT;
            else if (chr == 0x1B)
                pstate = PS_ESC;
            else
                control(chr);
            continue;
        }
        if (chr >= 0x7F)
            continue;
        switch (pstate) {
        case PS_ESC:
            esc_byte(chr);
            break;
        case PS_CSI:
            csi_byte(chr);
            break;
        case PS_HASH:                   /* DECALN: the screen full of E */
            if (chr == '8') {
                for (took = 0; took < TROWS; ++took) {
                    memset(trow[took], 'E', TCOLS);
                    rdirty[took] = 1;
                }
                home();
            }
            pstate = PS_TEXT;
            break;
        case PS_G0:
        case PS_G1:
            if (pstate == PS_G0)
                tflag = (chr == '0') ? tflag | F_G0GR : tflag & ~F_G0GR;
            else
                tflag = (chr == '0') ? tflag | F_G1GR : tflag & ~F_G1GR;
            pstate = PS_TEXT;
            break;
        case PS_SKIP:
            if (chr >= '0')
                pstate = PS_TEXT;
            break;
        }
    }
}
