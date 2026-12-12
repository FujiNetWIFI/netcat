; nctail.asm -- NetCat's fixed half: the cold stub, the bank trampolines,
; and what every bank calls.
;
; $1800-$1F1F is the mailbox, which the cartridge paints; the client owns
; $1F20-$1FFB, fuji_mailbox.h's fixed tail, and the vectors. A store that
; switches bank is the last instruction fetched from the old bank, so the code
; that goes on after it has to be here, at an address no bank moves.

        CPU     6502
        INCLUDE "vcs.inc"
        INCLUDE "fujinet.inc"
        INCLUDE "ncdefs.inc"

; AT -- continue at a fixed entry point, failing the build if the routine
; before it has grown into it.
AT      MACRO   ADDR
        IF      * > ADDR
        FATAL   "the fixed tail: a routine overruns the next entry point"
        ENDIF
        ORG     ADDR
        ENDM

        ORG     CFGOTO

; ---------------------------------------------------------------------------
; CFGOTO -- select bank A and enter it at $1000, with a fresh stack: nothing
; ever returns through a bank switch. KGO is the same without the reset, for
; the 36-column kernel, which has S by then. The index cannot carry ($80 +
; a bank), so STA abs,X's dummy read lands on the address it writes.
        ldx     #$FF
        txs
        IF      * <> KGO
        FATAL   "KGO is not CFGOTO's tax"
        ENDIF
        tax
        sta     FNRSEL+FH_BANK,x
        jmp     $1000

; ---------------------------------------------------------------------------
; FARJSR -- call the escape bank's $1000 with A, then come back to the
; terminal bank. Only the terminal calls it. A bank op ignores its data, so
; A rides through both switches.
        AT      FARJSR
        sta     FNRSEL+FH_BANK+BANKESC
        jsr     $1000
        sta     FNRSEL+FH_BANK+BANKTRM
        rts

; ---------------------------------------------------------------------------
; BLIT -- fire blit A with BSL, BSH, BDL, BDH and BCNT, and wait for it to
; land: the cart has one blit slot and no queue. Skipped while a transaction
; is out, when core0 is busy and lands nothing; callers never blit then.
; Bounded at 256 polls. Clobbers A and X; keeps Y.
        AT      BLIT
        pha
        lda     BSL
        sta     FNRSEL+FH_BLTSL
        lda     BSH
        sta     FNRSEL+FH_BLTSH
        lda     BDL
        sta     FNRSEL+FH_BLTDL
        lda     BDH
        sta     FNRSEL+FH_BLTDH
        lda     BCNT
        sta     FNRSEL+FH_BLTCN
        lda     FNBLTG
        sta     LBGEN
        pla
        sta     FNRSEL+FH_BLTGO
        lda     FNACKS
        cmp     FNSEQ
        bne     BL9
        ldx     #0
BL1:    lda     FNBLTG
        cmp     LBGEN
        bne     BL9
        dex
        bne     BL1
BL9:    rts

; ---------------------------------------------------------------------------
; QPUT -- append A to the send queue; a full queue drops it. Clobbers X.
        AT      QPUT
        ldx     OUTN
        cpx     #OUTMAX
        bcs     QP9
        sta     OUTQ,x
        inc     OUTN
QP9:    rts

; ---------------------------------------------------------------------------
; SNDTIK -- one frame of the bell. AUDV0 is written every frame, so nothing
; can leave a tone running. Keeps X and Y.
        AT      SNDTIK
        lda     SNDDUR
        beq     SK0
        dec     SNDDUR
        lda     #8
SK0:    sta     AUDV0
        rts

; SNDBEL -- BEL: a short tone.
        AT      SNDBEL
        lda     #4
        sta     AUDC0
        lda     #10
        sta     AUDF0
        lda     #12
        sta     SNDDUR
        rts

; ---------------------------------------------------------------------------
; VBTAIL -- the end of the frame's blank, with TIM64T counting down to the
; first visible line: the bell, then VBLANK off on a line boundary.
        AT      VBTAIL
        jsr     SNDTIK
VBT4:   bit     TIMINT
        bpl     VBT4
        sta     WSYNC
        lda     #0
        sta     VBLANK
        rts

; ---------------------------------------------------------------------------
; CFCOLD -- power-on and RESET. The connector has no reset line, so whatever
; restarts the 6507 does it with the last bank still mapped: the cold start
; has to be here.
CFCOLD: sei
        cld
        ldx     #0              ; zero $00-$FF, the TIA and all of RAM,
        txa                     ;   through the stack, leaving SP at $FF
CFCL1:  dex
        txs
        pha
        bne     CFCL1

        lda     #2
        sta     VBLANK
        sta     TIM1T           ; run the frame timer out: frames start now

        ; The control page is dead until this ordered pair arrives.
        lda     #FNAM1
        sta     FNRSEL+FH_ARM1
        lda     #FNAM2
        sta     FNRSEL+FH_ARM2

        ; Path buffers are cartridge state and survive a reset. Empty 0-2;
        ; buffer 3 is the URL, kept so a reset remembers the last host.
        ldx     #FP_SEL2
CFCL2:  txa
        sta     FNRSEL+FH_PATHO
        lda     #FP_RST
        sta     FNRSEL+FH_PATHO
        dex
        cpx     #FP_SEL0
        bcs     CFCL2

        ; The cart keeps ACKSEQ across a reset: start from it, so no
        ; transaction looks out.
        lda     FNACKS
        sta     FNSEQ

        lda     #BANKPRM
        jmp     CFGOTO

        IF      * > $1FFC
        FATAL   "the fixed tail runs into the vectors"
        ENDIF

        ORG     $1FFC
        DW      CFCOLD
        DW      CFCOLD

        END
