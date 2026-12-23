; kb.s -- the C1P's keyboard matrix, read whole (FujiBlast's
; src/osic1p/kb.s, with the debounce here).
;
;   uint8_t kb_scan(void)
;       Reads the 8 rows. A row that reads the same as at the last scan is
;       settled, and becomes kb_rows[r] (its keys held: 1 down, a bit a
;       column); one still changing keeps its old kb_rows. Returns non-zero
;       when kb_rows changed. Called every few milliseconds (plat.c), so a
;       key is taken once it has read the same twice: past its bounce.
;
; A row is selected by a 0 in its bit of $DF00, a held key reads as a 0 in
; its column's bit: active low both ways (the SYN600 ROM's own scan, and
; cc65's kbhit, invert both). The column lines get as long to settle after
; a row select as the ROM's scan gives them.

        .export _kb_scan, _kb_rows

KBD = $DF00

.segment "BSS"

_kb_rows: .res 8
last:     .res 8
sel:      .res 1
chg:      .res 1

.segment "CODE"

_kb_scan:
        lda #0
        sta chg
        ldx #7
        lda #$7F                ; row 7's select
        sta sel
@row:   lda sel
        sta KBD
        nop                     ; (the lines settle)
        nop
        nop
        nop
        nop
        nop
        nop
        lda KBD
        eor #$FF
        cmp last,x              ; as at the last scan?
        sta last,x
        bne @next               ; not yet: still changing
        cmp _kb_rows,x
        beq @next
        sta _kb_rows,x
        inc chg
@next:  sec                     ; the 0 one row down
        ror sel
        dex
        bpl @row
        lda chg
        ldx #0
        rts
