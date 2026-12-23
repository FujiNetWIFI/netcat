/*
 * termhost.c -- src/osic1p/term.c on the host (with termrun.s and rows.s
 * in C), for vtcmp.py: feeds it a file's bytes in pieces (so sequences
 * split across reads, as they do from the FujiNet) and prints the 80 x 24
 * screen it made.
 *
 *   termhost FILE [SEED]
 *
 * Out: 24 lines "G" + 160 hex digits (the glyphs), 24 lines "A" + 160
 * (the 630 nibbles), "C row col flags", "T" + the replies' hex. SEED picks
 * the piece sizes (1-600 bytes); without it the file goes in 512s, as
 * main.c reads.
 */
#include <stdio.h>
#include <stdlib.h>

#include "osi.h"
#include "term.h"

uint8_t  osi_color;
uint16_t osi_ms;

void osi_poll(void)
{
}

/* rows.s, in C */
uint8_t rs_from, rs_to;

static void rows_blank(uint8_t row)
{
    uint8_t col, idx;

    for (col = 0; col < TCOLS; ++col) {
        trow[row][col] = 0x20;
        trow[row][col + TATTR] = 0;
    }
    for (idx = rs_from; idx <= rs_to; ++idx)
        rdirty[idx] = 1;
}

void rows_up(void)
{
    uint8_t *keep = trow[rs_from];
    uint8_t idx;

    for (idx = rs_from; idx < rs_to; ++idx)
        trow[idx] = trow[idx + 1];
    trow[rs_to] = keep;
    rows_blank(rs_to);
}

void rows_down(void)
{
    uint8_t *keep = trow[rs_to];
    uint8_t idx;

    for (idx = rs_to; idx > rs_from; --idx)
        trow[idx] = trow[idx - 1];
    trow[rs_from] = keep;
    rows_blank(rs_from);
}

/* termrun.s, in C */
const uint8_t *run_src;
uint8_t *run_dst;
uint8_t run_max, run_attr;

uint8_t term_run(void)
{
    uint8_t took, chr;

    for (took = 0; took < run_max; ++took) {
        chr = run_src[took];
        if (chr < 0x20 || chr >= 0x7F)
            break;
        run_dst[took] = glyph[chr];
        run_dst[took + TATTR] = run_attr;
    }
    return took;
}

int main(int argc, char **argv)
{
    static uint8_t data[1 << 20];
    FILE *file = fopen(argv[1], "rb");
    size_t len, off, n;
    unsigned seed = argc > 2 ? (unsigned) atoi(argv[2]) : 0;
    int row, col;

    if (!file)
        return 2;
    len = fread(data, 1, sizeof data, file);
    fclose(file);
    srand(seed);
    term_reset();
    for (off = 0; off < len; off += n) {
        n = seed ? (size_t) (rand() % 600 + 1) : 512;
        if (n > len - off)
            n = len - off;
        term_feed(data + off, (uint16_t) n);
    }
    for (row = 0; row < TROWS; ++row) {
        putchar('G');
        for (col = 0; col < TCOLS; ++col)
            printf("%02X", trow[row][col]);
        putchar('\n');
    }
    for (row = 0; row < TROWS; ++row) {
        putchar('A');
        for (col = 0; col < TCOLS; ++col)
            printf("%02X", trow[row][col + TATTR]);
        putchar('\n');
    }
    printf("C %d %d %d\nT", crow, ccol, tflag);
    for (col = 0; col < txn; ++col)
        printf("%02X", txq[col]);
    putchar('\n');
    return 0;
}
