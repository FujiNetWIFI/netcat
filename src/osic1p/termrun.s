; termrun.s -- term.c's fast path: a run of printable ASCII onto a row,
; each byte as its ROM glyph (term.c's glyph[]) with the colour SGR chose,
; at ~40 cycles a byte (term.c's put() takes ~600).
;
;   uint8_t term_run(void)
;       From run_src, at most run_max bytes (1-255), while each is printable
;       ($20-$7E): glyph[byte] to run_dst[i], run_attr to run_dst[i] +
;       TATTR. Returns how many it took (0 when the first isn't printable).
;
; term.c sets the four, and moves the cursor and run_src on by the count.

        .export _term_run, _run_src, _run_dst, _run_max, _run_attr
        .import _glyph

TATTR = 24 * 80                 ; (term.h's)

.segment "ZEROPAGE"

_run_src:   .res 2
_run_dst:   .res 2
adst:       .res 2

.segment "BSS"

_run_max:   .res 1
_run_attr:  .res 1

.segment "CODE"

_term_run:
        clc
        lda _run_dst
        adc #<TATTR
        sta adst
        lda _run_dst+1
        adc #>TATTR
        sta adst+1
        ldy #0
@loop:  lda (_run_src),y
        cmp #$20
        bcc @end
        cmp #$7F
        bcs @end
        tax
        lda _glyph,x
        sta (_run_dst),y
        lda _run_attr
        sta (adst),y
        iny
        cpy _run_max
        bcc @loop
@end:   tya
        ldx #0
        rts
