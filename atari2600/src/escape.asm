; escape.asm -- bank 1: VT100 escape sequences.
;
; The terminal bank calls $1000 through FARJSR with each byte that arrives
; while PSTATE is not PS_TEXT, its open run already flushed. This bank keeps
; the sequence's state in zero page, acts on its final byte with the grid's
; blits (TFILL, TSCROLL, TSHIFT), and puts any reply (DSR, DA) in the send
; queue. It never touches path buffer 2, which is the terminal bank's.
;
; Done: CUU CUD CUF CUB CNL CPL CHA HPA VPA CUP HVP, ED EL ECH, IL DL ICH DCH,
; SU SD, DECSTBM, SM/RM ?1 ?6 ?7 ?25, DSR 5 and 6, DA, SCOSC/SCORC, and
; ESC 7 8 D E M c Z # 8 ( ). SGR is read and dropped: the kernel colours
; whole rows. Anything else is read to its end and dropped.

        CPU     6502
        INCLUDE "vcs.inc"
        INCLUDE "fujinet.inc"
        INCLUDE "ncdefs.inc"

        ORG     $1000

; ESCAPE -- one byte, A, of a sequence.
ESCAPE: tay
        cmp     #$1B            ; ESC starts over, CAN and SUB give up,
        beq     EBEGIN          ;   and other controls inside a sequence
        cmp     #$18            ;   are dropped
        beq     EDONE
        cmp     #$1A
        beq     EDONE
        cmp     #' '
        bcc     ERTS
        ldx     PSTATE
        cpx     #PS_ESC
        beq     ESC1
        cpx     #PS_CSI
        bne     ES1
        jmp     CSI1
ES1:    cpx     #PS_HASH
        beq     HASH1
        cpx     #PS_SKIP
        beq     SKIP1
        ; PS_G0, PS_G1: '0' is the line-drawing set, anything else ASCII
        lda     #F_G0GR
        cpx     #PS_G0
        beq     ES2
        lda     #F_G1GR
ES2:    sta     TMPA
        eor     #$FF
        and     TFLAG
        cpy     #'0'
        bne     ES3
        ora     TMPA
ES3:    sta     TFLAG
EDONE:  lda     #PS_TEXT
        sta     PSTATE
ERTS:   rts
EBEGIN: lda     #PS_ESC
        sta     PSTATE
        rts

; SKIP1 -- a sequence we do not do, to its final byte.
SKIP1:  cpy     #'0'
        bcs     EDONE
        rts

; HASH1 -- ESC # n: DECALN (8) fills the screen with E.
HASH1:  cpy     #'8'
        bne     EDONE
        jsr     HOME
        lda     #'E'
        jsr     FILLALL
        jmp     EDONE

; ESC1 -- the byte after ESC.
ESC1:   cpy     #'['
        bne     EC1
        lda     #0
        sta     PARM0
        sta     PARM1
        sta     PCNT
        lda     #PS_CSI
        sta     PSTATE
        rts
EC1:    ldx     #PS_G0
        cpy     #'('
        beq     ECST
        inx                     ; PS_G1
        cpy     #')'
        beq     ECST
        ldx     #PS_HASH
        cpy     #'#'
        beq     ECST
        cpy     #'0'            ; another intermediate: skip to the final
        bcs     EC2
        ldx     #PS_SKIP
ECST:   stx     PSTATE
        rts
EC2:    jsr     EDONE
        cpy     #'7'
        beq     DECSC
        cpy     #'8'
        beq     DECRC
        cpy     #'D'
        beq     IND
        cpy     #'E'
        beq     NEL
        cpy     #'M'
        beq     RI
        cpy     #'c'
        beq     RIS
        cpy     #'Z'
        bne     EC9
        jmp     DA
EC9:    rts                     ; = > H and the rest: nothing to do

; DECSC, DECRC -- save and restore the cursor, its origin and wrap modes and
; the character sets.
DECSC:  lda     CROW
        sta     SROW
        lda     CCOL
        sta     SCOL
        lda     TFLAG
        and     #F_DECOM|F_AWM|F_SO|F_G0GR|F_G1GR
        sta     SFLAG
        rts
DECRC:  lda     TFLAG
        and     #F_CKM|F_CHIDE
        ora     SFLAG
        sta     TFLAG
        lda     SROW
        sta     CROW
        lda     SCOL
        sta     CCOL
        rts

; IND, NEL, RI -- down a line (scrolling at the bottom margin), the same
; from the left edge, and up a line (scrolling at the top margin).
NEL:    lda     #0
        sta     CCOL
IND:    lda     CROW
        cmp     BOT
        bne     IND1
        lda     #1
        ldx     #0
        jmp     SCRREG
IND1:   cmp     #GROWS-1
        bcs     IND9
        inc     CROW
IND9:   rts
RI:     lda     CROW
        cmp     TOP
        bne     RI1
        lda     #1
        ldx     #1
        jmp     SCRREG
RI1:    tax
        beq     IND9
        dec     CROW
        rts

; RIS -- everything back as at the connect.
RIS:    lda     #' '
        jsr     FILLALL
        lda     #F_AWM
        sta     TFLAG
        sta     SFLAG
        lda     #0
        sta     TOP
        sta     SROW
        sta     SCOL
        lda     #GROWS-1
        sta     BOT
        ; fall into HOME

; HOME -- the top left, of the region under DECOM.
HOME:   lda     #0
        sta     CCOL
        sta     CROW
        lda     TFLAG
        and     #F_DECOM
        beq     HM9
        lda     TOP
        sta     CROW
HM9:    rts

; ---------------------------------------------------------------------------
; CSI1 -- a byte of a CSI sequence: parameters, a private marker, or the
; final byte, which acts.
CSI1:   cpy     #'0'
        bcc     CS2
        cpy     #'9'+1
        bcs     CS2
        lda     PCNT            ; a digit: the parameter * 10 + it, held at
        and     #$7F            ;   255; only the first two are kept
        cmp     #2
        bcs     CS9
        tax
        lda     PARM0,x
        cmp     #25
        bcs     CSSAT
        asl     a
        sta     TMPA
        asl     a
        asl     a
        adc     TMPA            ; * 10, no carry below 250
        sta     TMPA
        tya
        and     #$0F
        adc     TMPA
        bcc     CS1
CSSAT:  lda     #255
CS1:    sta     PARM0,x
CS9:    rts
CS2:    cpy     #';'
        bne     CS3
        inc     PCNT
        rts
CS3:    cpy     #'<'            ; < = > ?: private
        bcc     CS5
        cpy     #'@'
        bcs     CS4
        lda     PCNT
        ora     #$80
        sta     PCNT
        rts
CS4:    jsr     EDONE           ; a final byte, @ to ~
        tya
        sec
        sbc     #'@'
        cmp     #CSITOP
        bcs     CS9
        tax
        lda     CSIH,x
        pha
        lda     CSIL,x
        pha
        rts
CS5:    cpy     #'0'            ; an intermediate: skip to the final
        bcs     CS9             ; (':' is a sub-parameter: dropped)
        lda     #PS_SKIP
        sta     PSTATE
        rts

; COUNT -- PARM0 as a count: 0 means 1.
COUNT:  lda     PARM0
        bne     CT9
        lda     #1
CT9:    rts

; ---------------------------------------------------------------------------
; The cursor moves. Each clears a pending wrap.
CUU:    jsr     COUNT
        sta     TMPA
        lda     CROW
        sec
        sbc     TMPA
        bcs     CUU1
        lda     #0
CUU1:   ldx     CROW            ; stop at the top margin if inside the region
        cpx     TOP
        bcc     SETROW
        cmp     TOP
        bcs     SETROW
        lda     TOP
SETROW: sta     CROW
NOWRAP: lda     TFLAG
        and     #~F_WRAPP&$FF
        sta     TFLAG
        rts
CUD:    jsr     COUNT
        clc
        adc     CROW
        bcs     CUD0
        cmp     #GROWS
        bcc     CUD1
CUD0:   lda     #GROWS-1
CUD1:   ldx     CROW            ; stop at the bottom margin, unless below it
        cpx     BOT
        beq     CUD2
        bcs     SETROW
CUD2:   cmp     BOT
        bcc     SETROW
        lda     BOT
        jmp     SETROW
CUF:    jsr     COUNT
        clc
        adc     CCOL
        bcs     CUF0
        cmp     #GCOLS
        bcc     SETCOL
CUF0:   lda     #GCOLS-1
SETCOL: sta     CCOL
        jmp     NOWRAP
CUB:    jsr     COUNT
        sta     TMPA
        lda     CCOL
        sec
        sbc     TMPA
        bcs     SETCOL
        lda     #0
        beq     SETCOL          ; always
CNL:    jsr     CUD
        jmp     CR0
CPL:    jsr     CUU
CR0:    lda     #0
        beq     SETCOL          ; always
CHA:    jsr     COUNT
        sec
        sbc     #1
        cmp     #GCOLS
        bcc     SETCOL
        lda     #GCOLS-1
        bcs     SETCOL          ; always
VPA:    jsr     COUNT
        jmp     ROWTO
CUP:    lda     PARM1           ; the column first
        bne     CUP1
        lda     #1
CUP1:   sec
        sbc     #1
        cmp     #GCOLS
        bcc     CUP2
        lda     #GCOLS-1
CUP2:   sta     CCOL
        jsr     COUNT
        ; fall into ROWTO
; ROWTO -- to row A (1-based), counted from the top margin under DECOM.
ROWTO:  sec
        sbc     #1
        tax
        lda     TFLAG
        and     #F_DECOM
        beq     RT1
        txa
        clc
        adc     TOP
        bcs     RT0
        cmp     BOT
        bcc     RT2
RT0:    lda     BOT
        jmp     SETROW
RT1:    txa
        cmp     #GROWS
        bcc     RT2
        lda     #GROWS-1
RT2:    jmp     SETROW

; ---------------------------------------------------------------------------
; The erases. FILL fills BSH:BSL cells from BDH (row), BDL (col) with A.
ED:     lda     PARM0
        beq     ED0
        cmp     #2
        beq     ED2
        bcs     ED9
        lda     CROW            ; 1: from the top left to the cursor
        jsr     MUL80
        lda     CCOL
        sec                     ; + CCOL + 1
        adc     BSL
        sta     BSL
        bcc     ED1A
        inc     BSH
ED1A:   lda     #0
        sta     BDH
        sta     BDL
        beq     FILLSP          ; always
ED2:    lda     #' '
        jmp     FILLALL
ED0:    lda     #GROWS-1        ; 0: from the cursor to the end
        sec
        sbc     CROW
        jsr     MUL80
        lda     #GCOLS
        sec
        sbc     CCOL
        clc
        adc     BSL
        sta     BSL
        bcc     HERE
        inc     BSH
HERE:   lda     CROW
        sta     BDH
        lda     CCOL
        sta     BDL
FILLSP: lda     #' '
FILL:   sta     BCNT
        lda     #FB_TFILL
        jmp     BLITD
ED9:    rts

; FILLALL -- the whole grid, A.
FILLALL: ldx    #0
        stx     BDH
        stx     BDL
        ldx     #(GROWS*GCOLS)&$FF
        stx     BSL
        ldx     #(GROWS*GCOLS)>>8
        stx     BSH
        jmp     FILL

EL:     lda     #0
        sta     BSH
        lda     PARM0
        beq     EL0
        cmp     #2
        beq     EL2
        bcs     ED9
        ldx     CCOL            ; 1: the row up to the cursor
        inx
        stx     BSL
        bne     ELROW           ; always
EL2:    lda     #GCOLS          ; 2: the whole row
        sta     BSL
ELROW:  lda     CROW
        sta     BDH
        lda     #0
        sta     BDL
        beq     FILLSP          ; always
EL0:    lda     #GCOLS          ; 0: from the cursor on
        sec
        sbc     CCOL
        sta     BSL
        jmp     HERE

ECH:    jsr     COUNT           ; n cells from the cursor, within the row
        sta     TMPA
        lda     #GCOLS
        sec
        sbc     CCOL
        cmp     TMPA
        bcc     ECH1
        lda     TMPA
ECH1:   sta     BSL
        lda     #0
        sta     BSH
        jmp     HERE

; MUL80 -- A rows (0-24) as cells, into BSH:BSL.
MUL80:  sta     TMPA
        asl     a
        asl     a
        adc     TMPA            ; * 5, at most 120
        ldx     #0
        stx     BSH
        ldx     #4              ; * 16
MU1:    asl     a
        rol     BSH
        dex
        bne     MU1
        sta     BSL
        rts

; ---------------------------------------------------------------------------
; Lines and characters in and out. IL and DL act only inside the region.
IL:     ldx     #1              ; down: lines open at the cursor
        bne     ILDL            ; always
DL:     ldx     #0              ; up: lines close over it
ILDL:   lda     CROW
        cmp     TOP
        bcc     ID9
        cmp     BOT
        beq     ID1
        bcs     ID9
ID1:    stx     BDH
        sta     BSL
        lda     BOT
        sta     BSH
        jsr     COUNT
        sta     BDL
        lda     #0
        sta     CCOL
        jsr     NOWRAP
        jmp     SCRL
ID9:    rts

SU:     ldx     #0              ; the whole region up
        beq     SUSD            ; always
SD:     ldx     #1              ; ... or down
SUSD:   jsr     COUNT
; SCRREG -- the region by A lines, X 0 up or 1 down.
SCRREG: sta     BDL
        stx     BDH
        lda     TOP
        sta     BSL
        lda     BOT
        sta     BSH
SCRL:   lda     #' '
        sta     BCNT
        lda     #FB_TSCRL
        jmp     BLITD

ICH:    lda     #1              ; insert: the rest moves right
        bne     ICDC            ; always
DCH:    lda     #0              ; delete: the rest moves left
ICDC:   sta     BSH
        jsr     COUNT
        sta     BSL
        lda     CROW
        sta     BDH
        lda     CCOL
        sta     BDL
        lda     #' '
        sta     BCNT
        lda     #FB_TSHFT
        ; fall into BLITD

; BLITD -- blit A, and the window shows the change.
BLITD:  jsr     BLIT
        lda     VFLAG
        ora     #V_DIRTY
        sta     VFLAG
        rts

; ---------------------------------------------------------------------------
; DECSTBM -- the scrolling region; the cursor goes home.
STBM:   lda     PARM0
        beq     SB1
        sec
        sbc     #1
SB1:    sta     TMPA            ; the top, 0-based
        lda     PARM1
        beq     SB2
        cmp     #GROWS+1
        bcc     SB3
SB2:    lda     #GROWS
SB3:    sec
        sbc     #1
        cmp     TMPA            ; the bottom must be below the top
        beq     SB9
        bcc     SB9
        sta     BOT
        lda     TMPA
        sta     TOP
        jsr     HOME
        jmp     NOWRAP
SB9:    rts

; SM, RM -- the private modes in either parameter: ?1 the cursor keys, ?6
; origin, ?7 autowrap, ?25 the cursor shown (RM hides it).
SM:     lda     #$FF
        bne     SMRM            ; always
RM:     lda     #0
SMRM:   sta     TMPB
        bit     PCNT
        bpl     SR9             ; not private: insert mode and the like
        lda     PARM0
        jsr     MODE
        lda     PARM1
MODE:   ldx     #MODEN-1
MD1:    cmp     MODEK,x
        beq     MD2
        dex
        bpl     MD1
SR9:    rts
MD2:    lda     MODEF,x
        cpx     #3              ; ?25: the flag is "hidden", set by RM
        bne     MD3
        lda     TMPB
        eor     #$FF
        and     #F_CHIDE
        sta     TMPA
        lda     TFLAG
        and     #~F_CHIDE&$FF
        ora     TMPA
        sta     TFLAG
        rts
MD3:    sta     TMPA
        and     TMPB
        sta     TMPC
        lda     TMPA
        eor     #$FF
        and     TFLAG
        ora     TMPC
        sta     TFLAG
        cpx     #2              ; ?6 moves the cursor home
        bne     SR9
        jmp     HOME

MODEK:  DB      1,7,6,25
MODEN   EQU     *-MODEK
MODEF:  DB      F_CKM,F_AWM,F_DECOM,F_CHIDE

; ---------------------------------------------------------------------------
; The replies, into the send queue.
DSR:    lda     PARM0
        cmp     #5
        beq     DSR5
        cmp     #6
        bne     SR9
        jsr     CSIOUT          ; 6: the cursor, ESC [ row ; col R
        lda     TFLAG           ; counted from the top margin under DECOM
        and     #F_DECOM
        beq     DS1
        lda     CROW
        sec
        sbc     TOP
        bcs     DS2
DS1:    lda     CROW
DS2:    clc
        adc     #1
        jsr     DECOUT
        lda     #';'
        jsr     QPUT
        lda     CCOL
        clc
        adc     #1
        jsr     DECOUT
        lda     #'R'
        jmp     QPUT
DSR5:   jsr     CSIOUT          ; 5: all is well, ESC [ 0 n
        lda     #'0'
        jsr     QPUT
        lda     #'n'
        jmp     QPUT

DA:     bit     PCNT            ; not ESC [ > c, the secondary DA
        bmi     DA9
        lda     PARM0           ; ESC [ ? 1 ; 0 c: a VT100, no options
        bne     DA9
        ldx     #0
DA1:    lda     DAREP,x
        beq     DA9
        jsr     QPUTX
        inx
        bne     DA1
DA9:    rts
DAREP:  DB      $1B,"[?1;0c",0

; QPUTX -- QPUT, keeping X.
QPUTX:  stx     TMPC
        jsr     QPUT
        ldx     TMPC
        rts

CSIOUT: lda     #$1B
        jsr     QPUT
        lda     #'['
        jmp     QPUT

; DECOUT -- A (1-99) in decimal.
DECOUT: ldy     #'0'-1
DO1:    iny
        sec
        sbc     #10
        bcs     DO1
        adc     #10+'0'
        pha
        cpy     #'0'
        beq     DO2
        tya
        jsr     QPUT
DO2:    pla
        jmp     QPUT

; ---------------------------------------------------------------------------
; The final bytes @ to u, as RTS addresses: CSIH/CSIL hold each handler - 1.
; NOP is a final byte we read and drop (SGR m among them).
NOP:    rts
CSITAB:
CSIL:   DB      ((ICH-1)&$FF),((CUU-1)&$FF),((CUD-1)&$FF),((CUF-1)&$FF),((CUB-1)&$FF),((CNL-1)&$FF),((CPL-1)&$FF),((CHA-1)&$FF)
        DB      ((CUP-1)&$FF),((NOP-1)&$FF),((ED-1)&$FF),((EL-1)&$FF),((IL-1)&$FF),((DL-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF)
        DB      ((DCH-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((SU-1)&$FF),((SD-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF)
        DB      ((ECH-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF)
        DB      ((CHA-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((DA-1)&$FF),((VPA-1)&$FF),((NOP-1)&$FF),((CUP-1)&$FF),((NOP-1)&$FF)
        DB      ((SM-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((NOP-1)&$FF),((RM-1)&$FF),((NOP-1)&$FF),((DSR-1)&$FF),((NOP-1)&$FF)
        DB      ((NOP-1)&$FF),((NOP-1)&$FF),((STBM-1)&$FF),((DECSC-1)&$FF),((NOP-1)&$FF),((DECRC-1)&$FF)
CSITOP  EQU     *-CSIL
CSIH:   DB      ((ICH-1)>>8),((CUU-1)>>8),((CUD-1)>>8),((CUF-1)>>8),((CUB-1)>>8),((CNL-1)>>8),((CPL-1)>>8),((CHA-1)>>8)
        DB      ((CUP-1)>>8),((NOP-1)>>8),((ED-1)>>8),((EL-1)>>8),((IL-1)>>8),((DL-1)>>8),((NOP-1)>>8),((NOP-1)>>8)
        DB      ((DCH-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((SU-1)>>8),((SD-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((NOP-1)>>8)
        DB      ((ECH-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((NOP-1)>>8)
        DB      ((CHA-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((DA-1)>>8),((VPA-1)>>8),((NOP-1)>>8),((CUP-1)>>8),((NOP-1)>>8)
        DB      ((SM-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((NOP-1)>>8),((RM-1)>>8),((NOP-1)>>8),((DSR-1)>>8),((NOP-1)>>8)
        DB      ((NOP-1)>>8),((NOP-1)>>8),((STBM-1)>>8),((DECSC-1)>>8),((NOP-1)>>8),((DECRC-1)>>8)
CSIEND:

        END
