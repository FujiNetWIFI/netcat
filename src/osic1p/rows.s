; rows.s -- term.c's scroll by one line, the common one (a LF at the
; bottom margin, RI at the top): ~2K cycles, where the C took ~5.5K.
;
;   void rows_up(void)
;       Rows rs_from..rs_to of the screen up a line: trow[] moves (the
;       rows' cells stay where they are), the row that comes in at rs_to
;       is blank (spaces, colour 0), and each row of the region is marked
;       for the window (rdirty).
;   void rows_down(void)
;       The same, down: the blank row comes in at rs_from.

        .export _rows_up, _rows_down, _rs_from, _rs_to
        .import _trow, _rdirty

TCOLS = 80
TATTR = 24 * 80                 ; (term.h's)

.segment "ZEROPAGE"

row:    .res 2                  ; the row coming in
attr:   .res 2                  ; (its colours)

.segment "BSS"

_rs_from:   .res 1
_rs_to:     .res 1
keep:       .res 2

.segment "CODE"

_rows_up:
        lda _rs_from            ; X = from * 2
        asl a
        tax
        lda _trow,x             ; the top row goes to the bottom
        sta keep
        lda _trow+1,x
        sta keep+1
        lda _rs_to
        asl a
        sta row                 ; (the bottom's place, * 2)
@move:  cpx row
        bcs @last
        lda _trow+2,x
        sta _trow,x
        lda _trow+3,x
        sta _trow+1,x
        inx
        inx
        bne @move               ; (always)
@last:  lda keep
        sta _trow,x
        lda keep+1
        sta _trow+1,x
        jmp blank

_rows_down:
        lda _rs_to              ; X = to * 2
        asl a
        tax
        lda _trow,x             ; the bottom row goes to the top
        sta keep
        lda _trow+1,x
        sta keep+1
        lda _rs_from
        asl a
        sta row                 ; (the top's place, * 2)
@move:  cpx row
        beq @last
        lda _trow-2,x
        sta _trow,x
        lda _trow-1,x
        sta _trow+1,x
        dex
        dex
        bne @move               ; (always: X > the top's place >= 0)
@last:  lda keep
        sta _trow,x
        lda keep+1
        sta _trow+1,x
        ; fall into blank

; blank -- the row at keep: spaces, colour 0; then the marks
blank:  lda keep
        sta row
        clc
        adc #<TATTR
        sta attr
        lda keep+1
        sta row+1
        adc #>TATTR
        sta attr+1
        ldy #TCOLS - 1
@cell:  lda #$20                ; (a space)
        sta (row),y
        lda #0
        sta (attr),y
        dey
        bpl @cell
        ldx _rs_from
        lda #1
@mark:  sta _rdirty,x
        cpx _rs_to
        inx
        bcc @mark
        rts
