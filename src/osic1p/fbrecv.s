; fbrecv.s -- a FujiBus reply off the card's pipe: SLIP decoded, stored and
; summed in one pass (fujibus.c's receive; the lib's C decoder and C sum
; cost ~0.9 ms a byte on the 1 MHz 6502, this ~45 us).
;
;   uint16_t fb_recv(void)
;       Reads one SLIP frame: its first fb_hlen bytes to fb_hdr, the rest
;       to fb_data, up to fb_dlen of them. Returns the bytes stored (the
;       frame stops early when both are full), 0 when a byte takes longer
;       than BYTE_WAIT. fb_sum gets the FujiBus sum of what was stored,
;       the header's checksum byte (its fifth) taken as 0: a byte at a
;       time, sum += byte with the carry added back in (fujibus.c's
;       checksum(), the same steps).
;
; The header goes a byte at a time; the data in blocks of up to a page,
; with Y the place in the block (~42 cycles a byte while bytes are
; waiting). The clock and the keys (plat.c's osi_poll) run after each
; block, and every millisecond of a wait. Every pipe register is read with
; a plain LDA at a constant address: an NMOS 6502's indexed read would
; also read GETC.

        .export _fb_recv, _fb_hdr, _fb_hlen, _fb_data, _fb_dlen, _fb_sum
        .import _osi_poll

PIPE_GETC   = $C200
PIPE_STATUS = $C201
PIPE_TICK   = $C202

SLIP_END     = $C0
SLIP_ESC     = $DB
SLIP_ESC_END = $DC
SLIP_ESC_ESC = $DD

BYTE_WAIT   = 5000              ; ms
SUM_AT      = 4                 ; the header's checksum byte

.segment "ZEROPAGE"

dst:    .res 2                  ; where the next byte goes
left:   .res 2                  ; data room left after this block
total:  .res 2                  ; bytes stored before this block
block:  .res 1                  ; this block's size (0: 256)
sum:    .res 1
idx:    .res 1                  ; bytes into the header
wait:   .res 2
tick:   .res 1
savey:  .res 1

.segment "BSS"

_fb_hdr:  .res 2
_fb_hlen: .res 1
_fb_data: .res 2
_fb_dlen: .res 2
_fb_sum:  .res 1

.segment "CODE"

; getc -- the next byte in A, carry clear; carry set after BYTE_WAIT ms
; with none. Keeps Y.
getc:   lda PIPE_STATUS
        bpl getw
        lda PIPE_GETC
        clc
        rts
getw:   sty savey
        lda #<BYTE_WAIT
        sta wait
        lda #>BYTE_WAIT
        sta wait+1
        lda PIPE_TICK
        sta tick
@look:  lda PIPE_STATUS
        bmi @have
        lda PIPE_TICK
        cmp tick
        beq @look
        sta tick
        jsr _osi_poll           ; a millisecond: the clock and the keys
        lda wait
        bne @dec
        dec wait+1
@dec:   dec wait
        lda wait
        ora wait+1
        bne @look
        ldy savey
        sec
        rts
@have:  ldy savey
        lda PIPE_GETC
        clc
        rts

; unesc -- the byte after an ESC, as what it stands for, in A with the
; carry clear; carry set when none came. Keeps Y.
unesc:  jsr getc
        bcs @out
        cmp #SLIP_ESC_END
        bne @esc2
        lda #SLIP_END
        clc
        rts
@esc2:  cmp #SLIP_ESC_ESC
        bne @raw
        lda #SLIP_ESC
@raw:   clc
@out:   rts

_fb_recv:
        lda _fb_hdr
        sta dst
        lda _fb_hdr+1
        sta dst+1
        lda #0
        sta total
        sta total+1
        sta sum
        sta idx

@sync:  jsr getc                ; to a frame's END
        bcs @quit
        cmp #SLIP_END
        bne @sync
@skip:  jsr getc                ; past any more of them
        bcs @quit
        cmp #SLIP_END
        beq @skip
        ldy _fb_hlen
        bne @hbyte
        jmp data1               ; (no header: all data)
@quit:  jmp done

; The header, a byte at a time (A holds the next one)
@hbyte: cmp #SLIP_END
        beq @quit
        cmp #SLIP_ESC
        bne @hput
        jsr unesc
        bcs @quit
@hput:  ldy idx
        sta (dst),y
        cpy #SUM_AT             ; the sum, but for its own byte
        beq @hnext
        clc
        adc sum
        adc #0                  ; the carry back in
        sta sum
@hnext: inc idx
        lda idx
        cmp _fb_hlen
        beq @hdone
        jsr getc
        bcc @hbyte
        bcs @quit               ; (always)
@hdone: sta total               ; (the header's length)
        jsr getc
        bcs @quit
        jmp data1

; The data: blocks of up to a page into fb_data, A the first byte
data1:  tax
        lda _fb_data
        sta dst
        lda _fb_data+1
        sta dst+1
        lda _fb_dlen
        sta left
        lda _fb_dlen+1
        sta left+1
        txa

; the next block: up to 256 of what room is left
dblock: tax
        lda left
        ora left+1
        beq done                ; full: the rest of the frame stays
        lda left+1
        beq @part
        dec left+1              ; a whole page
        lda #0
        beq @set                ; (always)
@part:  lda left                ; the last part
        ldy #0
        sty left
@set:   sta block
        txa
        ldy #0
        jmp dbyte

dnext:  lda PIPE_STATUS
        bpl dslow
        lda PIPE_GETC
dbyte:  cmp #SLIP_END
        beq dend
        cmp #SLIP_ESC
        beq desc
dput:   sta (dst),y
        clc
        adc sum
        adc #0                  ; the carry back in
        sta sum
        iny
        cpy block
        bne dnext
        ; the block is full: on to the next page
        clc
        tya                     ; (0 for a page)
        bne dshort
        inc total+1
        inc dst+1
        jmp dmore
dshort: adc total
        sta total
        bcc dmore
        inc total+1
dmore:  jsr _osi_poll
        jsr getc
        bcs done
        jmp dblock
dslow:  jsr getc
        bcs dend
        bcc dbyte               ; (always)
desc:   jsr unesc
        bcs dend
        bcc dput                ; (always)

; the frame ended (or a byte never came) Y bytes into a block
dend:   tya
        clc
        adc total
        sta total
        bcc done
        inc total+1

done:   lda sum
        sta _fb_sum
        lda total
        ldx total+1
        rts
