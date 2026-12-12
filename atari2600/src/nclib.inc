; nclib.inc -- the code every NetCat bank may carry: the mailbox transport,
; text rows, and the KeyPortari. Included inside the ORG; a bank defines
; NCLTX (transactions) and NCLROW (text rows) for the parts it needs.
;
; The transport is fujinet-lobby/atari-2600's fujilib.inc (4e1cf75) cut to
; what NetCat uses. Two rules from there that still bite: a register write is
; two stores, an arm and a commit; and nothing but STA/STX/STY may touch the
; control or TX pages (tools/checkrom.py fails the build otherwise).

        IFDEF   NCLTX

; FNRW -- register X = A. The base's low byte is $00, so the index never
; carries and STA abs,X's dummy read lands on the address it writes.
FNRW:   sta     FNRSEL,x
        sta     FNCMT
        rts

; FNBEG -- begin a transaction on FNDEV/FNCMD/FNNPR; the TX stream rewinds
; last, so parameters may follow at once.
FNBEG:  lda     FNDEV
        ldx     #FR_DEV
        jsr     FNRW
        lda     FNCMD
        ldx     #FR_CMD
        jsr     FNRW
        lda     FNNPR
        ldx     #FR_NPAR
        jsr     FNRW
        lda     #0
        ldx     #FR_DRST
        jmp     FNRW

; NBEG -- an N1: transaction, command A, X parameters.
NBEG:   sta     FNCMD
        stx     FNNPR
        lda     #FNDEVN
        sta     FNDEV
        jmp     FNBEG

; FNPB -- a one-byte parameter, A. FNPW -- a two-byte one, A low, X high:
; READ and WRITE take ONE parameter of TWO bytes, not two of one.
FNPB:   ldx     #1
        stx     FNTX
        sta     FNTX
        rts
FNPW:   ldy     #2
        sty     FNTX
        sta     FNTX
        stx     FNTX
        rts

; FNSEND -- launch and return at once; the caller polls FNACKS == FNSEQ on
; later frames. The sequence comes from the cart's own ACKSEQ + 1, never from
; RAM: a console reset does not reset the cart. 0 means never used.
FNSEND: lda     FNACKS
        clc
        adc     #1
        bne     FNSN1
        lda     #1
FNSN1:  sta     FNSEQ
        ldx     #FR_SEQ
        jmp     FNRW

; FNDONE -- Z set once the launched transaction has answered.
FNDONE: lda     FNACKS
        cmp     FNSEQ
        rts

; FNJUDGE -- after FNDONE: A = 0 (Z set) if it completed and was ACKed, else
; the error, FNENAK for a NAK.
FNJUDGE: lda    FNERR
        bne     FNJ9
        lda     FNRCMD
        cmp     #$06
        beq     FNJ8
        lda     #FNENAK
        rts
FNJ8:   lda     #0
FNJ9:   rts

        ENDIF                   ; NCLTX

        IFDEF   NCLROW

; FNROWA -- begin text row A. FNENDR -- render it in colour A, then wait for
; the cart's one row slot to take it (FN_B_TEXTGEN's bit 7 flips).
FNROWA: sta     FNRSEL+FH_TROW
        rts
FNENDR: tay
        lda     FNBTXG
        sta     LBGEN
        sty     FNRSEL+FH_TEND
        jsr     FNDONE
        bne     FNEND9          ; a transaction is out: the cart is busy
        ldx     #0
FNEND1: lda     FNBTXG
        eor     LBGEN
        bmi     FNEND9
        dex
        bne     FNEND1
FNEND9: rts

; FNRSTR -- the NUL-terminated string at FNPTRL/H into row A, colour TMPA.
FNRSTR: jsr     FNROWA
        ldy     #0
FNRS1:  lda     (FNPTRL),y
        beq     FNRS2
        sta     FNRSEL+FH_TCHR
        iny
        cpy     #TCOLS
        bne     FNRS1
FNRS2:  lda     TMPA
        jmp     FNENDR

; FNHEX -- A as two hex digits into the row being composed.
FNHEX:  pha
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        jsr     FNHEX1
        pla
        and     #$0F
FNHEX1: cmp     #10
        bcc     FNHEX2
        adc     #6              ; carry set: 7 in all
FNHEX2: adc     #'0'
        sta     FNRSEL+FH_TCHR
        rts

        ENDIF                   ; NCLROW

; ---------------------------------------------------------------------------
; KPOLL -- the KeyPortari, once a frame. A = a key newly down (its code), a
; held key's repeat, or $FF for nothing. KRAW keeps SWCHA as read: bit 7 low
; is the left stick pushed right, which a held key never shows, because the
; adapter leaves bit 7, its chip enable, to the console and it reads high.
;
; There is no strobe: a key is a change of the byte. Releasing any key floats
; the bus, even with another held, and the keyboard's own repeat brings that
; one back, which reads as a new press. Ctrl ($00) never repeats.
KPOLL:  lda     SWCHA
        sta     KRAW
        and     #$7F
        cmp     KLAST
        beq     KPHELD
        sta     KLAST
        cmp     #KYIDLE
        beq     KPNONE
        ldx     #KDELAY
        stx     KREP
        rts
KPHELD: cmp     #KYIDLE
        beq     KPNONE
        cmp     #KYCTRL
        beq     KPNONE
        dec     KREP
        bne     KPNONE
        ldx     #KRATE
        stx     KREP
        rts
KPNONE: lda     #$FF
        rts

; SWPOLL -- RESET, SELECT and FIRE newly pressed, as SW_* bits in A.
SWPOLL: lda     #0
        sta     TMPB
        lda     SWCHB
        lsr     a               ; bit 0, RESET, active low
        bcs     SWP1
        ldx     #SW_RST
        stx     TMPB
SWP1:   lsr     a               ; bit 1, SELECT
        bcs     SWP2
        lda     TMPB
        ora     #SW_SEL
        sta     TMPB
SWP2:   lda     INPT4           ; bit 7 low: FIRE
        bmi     SWP3
        lda     TMPB
        ora     #SW_FIRE
        sta     TMPB
SWP3:   lda     SWLAST
        eor     #$FF
        and     TMPB
        ldx     TMPB
        stx     SWLAST
        rts
