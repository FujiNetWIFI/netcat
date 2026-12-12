; term.asm -- bank 0: the terminal.
;
; The 80 x 24 screen is the cartridge's text grid (FB_TGRID), and the
; 36-column kernel shows a 14-row window of it (FB_TVIEW), which follows the
; cursor unless the user pans it. Printable text streams from the reply
; window into path buffer 2 one store a character and lands as one FB_TPUT,
; so the bytes never pass through the console's 128 bytes of RAM. Control
; characters are handled here; escape sequences go to bank 1 (FARJSR).
;
; A frame: judge the transaction that was out, read the keys, parse text
; while the blank lasts, refresh the window, launch the next transaction;
; the overscan parses and refreshes again. One transaction is out at a time,
; and nothing blits while one is: core0 is busy with it and lands no blits.

        CPU     6502
        INCLUDE "vcs.inc"
        INCLUDE "fujinet.inc"
        INCLUDE "ncdefs.inc"

NCLTX   EQU     1

PMARGIN EQU     12              ; INTIM units (64 cycles) a slice keeps back
                                ;   for VIEW and NETLAUNCH after it
PSLOW   EQU     PMARGIN+5       ; ... and needs for anything but a plain run
READMAX EQU     255             ; a READ: what FNRPLY,x reaches

        ORG     $1000

; START -- the connection is open. Inside a frame's blank.
START:  jsr     DINIT
        ldx     #TROWS-1        ; every row white: the prompt's colours stay
ST0:    stx     FNRSEL+FH_TROW  ;   in the cart until a row is ended again
        lda     FNBTXG
        sta     LBGEN
        lda     #COLTXT
        sta     FNRSEL+FH_TEND
        ldy     #0              ; the cart's one row slot: wait for it
ST0W:   lda     FNBTXG
        eor     LBGEN
        bmi     ST0N
        dey
        bne     ST0W
ST0N:   dex
        bpl     ST0
        lda     #FP_SEL2        ; the runs' buffer
        sta     FNRSEL+FH_PATHO
        lda     #GCOLS          ; the terminal, all spaces
        sta     BSL
        lda     #GROWS
        sta     BSH
        lda     #FB_TGRID
        jsr     BLIT
        lda     #(CURGLY)&$FF        ; the cursor's two block glyphs, from here
        sta     BSL
        lda     #(CURGLY)>>8
        sta     BSH
        lda     #CURBLK0
        sta     BDL
        lda     #BANKTRM
        sta     BDH
        lda     #2
        sta     BCNT
        lda     #FB_K36GL
        jsr     BLIT
        lda     KLAST           ; every terminal and window variable to 0,
        pha                     ;   CROW through OUTN, but the keys held
        lda     SWLAST          ;   now: the ENTER or FIRE that connected
        pha                     ;   is not sent again
        ldx     #CROW
        lda     #0
ST1:    sta     0,x
        inx
        cpx     #OUTN+1
        bne     ST1
        pla
        sta     SWLAST
        pla
        sta     KLAST
        lda     #F_AWM
        sta     TFLAG
        sta     SFLAG
        lda     #GROWS-1
        sta     BOT
        lda     #$FF            ; a TVIEW on the first frame
        sta     LCODE
        lda     #COLBG          ; the rows' backgrounds, one a frame
        sta     BGCOL
        jmp     DLRUN

CURGLY: REPT    K36GLEN
        DB      $70             ; the even column's three pixels
        ENDM
        REPT    K36GLEN
        DB      $07             ; the odd one's
        ENDM

; ---------------------------------------------------------------------------
; APPVBL and APPOS, the bank's two slices of a frame.
APPVBL: jsr     NETJUDGE
        jsr     KEYS
        dec     BLINK           ; the cursor blinks every 16 frames
        bpl     AV1
        lda     #15
        sta     BLINK
        lda     VFLAG
        eor     #V_BLINK
        sta     VFLAG
AV1:    jsr     PARSE
        jsr     VIEW
        jmp     NETLAUNCH

APPOS:  jsr     NETJUDGE
        jsr     PARSE
        jsr     VIEW
        jmp     NETLAUNCH

; ---------------------------------------------------------------------------
; The network: STATUS, READ what is waiting, parse it, WRITE what was typed.

; NETJUDGE -- act on the transaction that was out, once it has answered.
NETJUDGE: lda   NETST
        beq     NJ9
        cmp     #NS_PARS
        beq     NJ9
        jsr     FNDONE
        bne     NJ9
        jsr     FNJUDGE
        beq     NJ1
        jmp     NJFAIL
NJ1:    ldx     NETST
        cpx     #NS_STAT
        beq     NJSTAT
        cpx     #NS_READ
        beq     NJREAD
        cpx     #NS_WRIT
        beq     NJWRIT
        lda     #BANKPRM        ; NS_CLOS: back to the prompt, which says why
        jmp     CFGOTO

NJSTAT: lda     FNRPLY+NSAVHI   ; bytes waiting
        bne     NJS1
        lda     FNRPLY+NSAVLO
        bne     NJS2
        lda     FNRPLY+NSCONN   ; nothing waiting: still connected?
        bne     NJIDLE
        lda     #PM_GONE
        sta     PMSG
        bne     NJIDLE          ; always: NETLAUNCH closes
NJS1:   lda     #READMAX        ; 256 or more: READ 255, and note what is
        sta     NREST           ;   left, at most 255; a STATUS sees the rest
        bne     NREAD           ; always
NJS2:   ldx     #0
        stx     NREST
        ; fall into NREAD

; NREAD -- READ A bytes.
NREAD:  sta     NWANT
        lda     #NCREAD
        ldx     #1
        jsr     NBEG
        lda     NWANT
        ldx     #0
        jsr     FNPW
        lda     #NS_READ
        sta     NETST
        jmp     FNSEND

NJREAD: lda     FNRXLO
        ldx     FNRXHI
        beq     NJR1
        lda     #READMAX
NJR1:   sta     PLEN
        lda     #0
        sta     PIDX
        lda     #NS_PARS
        sta     NETST
NJ9:    rts

NJWRIT: ldx     #0              ; drop the bytes that went; keep any typed since
NJW1:   cpx     OUTN
        bcs     NJW3
        txa
        clc
        adc     NWANT
        tay
        cpy     OUTN
        bcs     NJW2
        lda     OUTQ,y
        sta     OUTQ,x
NJW2:   inx
        bne     NJW1
NJW3:   lda     OUTN
        sec
        sbc     NWANT
        bcs     NJW4
        lda     #0
NJW4:   sta     OUTN
NJIDLE: lda     #NS_IDLE
        sta     NETST
        rts

NJFAIL: sta     PERR
        lda     NETST
        cmp     #NS_CLOS
        bne     NJF1
        lda     #BANKPRM        ; even the CLOSE failed: the prompt anyway
        jmp     CFGOTO
NJF1:   lda     #PM_FAIL
        sta     PMSG
        bne     NJIDLE          ; always: NETLAUNCH closes

; NETLAUNCH -- the frame's last work: close, write, or poll.
NETLAUNCH: lda  NETST
        bne     NL9
        lda     PMSG
        bne     NLCLOS
        lda     OUTN
        bne     NLWRIT
        lda     NREST           ; STATUS said there was more: READ it
        beq     NLSTAT
        ldx     #0
        stx     NREST
        jmp     NREAD
NLWRIT: lda     OUTN
        sta     NWANT
        lda     #NCWRITE
        ldx     #1
        jsr     NBEG
        lda     NWANT
        ldx     #0
        jsr     FNPW
        ldx     #0
NLW1:   lda     OUTQ,x
        sta     FNTX
        inx
        cpx     NWANT
        bne     NLW1
        lda     #NS_WRIT
        bne     NLGO            ; always
NLSTAT: lda     #NCSTAT
        ldx     #2
        jsr     NBEG
        lda     #0
        jsr     FNPB
        lda     #0
        jsr     FNPB
        lda     #NS_STAT
NLGO:   sta     NETST
        jmp     FNSEND
NLCLOS: lda     #NCCLOSE
        ldx     #0
        jsr     NBEG
        lda     #NS_CLOS
        bne     NLGO
NL9:    rts

; ---------------------------------------------------------------------------
; PARSE -- text from the reply window, until it is done or the slice is.
PARSE:  lda     NETST
        cmp     #NS_PARS
        bne     PA9
PALOOP: lda     INTIM           ; time left, in 64-cycle units
        cmp     #PMARGIN
        bcc     PASTOP
        cmp     #$40            ; past the end it counts down from $FF, and
        bcc     PA1             ;   this read cleared the timer's flag, which
        sta     TIM1T           ;   the frame waits on: set it again at once
        bcs     PASTOP          ;   (always)
PA1:    ldx     PIDX
        cpx     PLEN
        bcs     PADONE
        tay                     ; INTIM
        lda     PSTATE          ; plain text: a run at 31 cycles a byte
        bne     PA2
        lda     TFLAG
        and     #F_WRAPP|F_SO|F_G0GR
        bne     PA2
        lda     FNRPLY,x
        cmp     #' '
        bcc     PA2
        cmp     #$7F
        bcs     PA2
        lda     CCOL
        cmp     #GCOLS-1
        bcs     PA2
        tya
        jsr     RUN
        jmp     PALOOP
PA2:    cpy     #PSLOW          ; the rest costs up to ~5 units
        bcc     PASTOP
        lda     FNRPLY,x
        inx
        stx     PIDX
        ldy     PSTATE
        bne     PAESC
        cmp     #' '
        bcc     PACTL
        cmp     #$7F
        bcs     PALOOP          ; DEL and eight-bit bytes: nothing
        jsr     PUTCH
        jmp     PALOOP
PAESC:  jsr     FARJSR          ; in a sequence: bank 1 takes every byte
        jmp     PALOOP
PACTL:  pha
        jsr     FLUSH
        pla
        jsr     CTRL
        jmp     PALOOP
PADONE: lda     #NS_IDLE
        sta     NETST
PASTOP: jmp     FLUSH
PA9:    rts

; RUN -- plain printable bytes from the reply, X their index, straight into
; the open run: up to the last column but one (PUTCH does that one), the
; end of the reply, or two a time unit left (A = INTIM) after the margin.
RUN:    sec
        sbc     #PMARGIN+1
        bcs     RN0
        lda     #0              ; at the margin: one byte, not 254
RN0:    asl     a
        ora     #1
        sta     TMPA            ; the bytes there is time for
        lda     #GCOLS-1
        sec
        sbc     CCOL            ; ... and room for
        cmp     TMPA
        bcs     RN1
        sta     TMPA
RN1:    lda     RUNLEN
        bne     RN2
        lda     CROW
        sta     RUNROW
        lda     CCOL
        sta     RUNCOL
        lda     #FP_RST
        sta     FNRSEL+FH_PATHO
RN2:    ldy     #0
RN3:    lda     FNRPLY,x
        cmp     #' '
        bcc     RN9
        cmp     #$7F
        bcs     RN9
        sta     FNRSEL+FH_PATHC
        inx
        iny
        cpx     PLEN
        bcs     RN9
        cpy     TMPA
        bcc     RN3
RN9:    stx     PIDX
        tya
        clc
        adc     CCOL
        sta     CCOL
        tya
        clc
        adc     RUNLEN
        sta     RUNLEN
        rts

; PUTCH -- printable A at the cursor: into the open run, or a new one.
PUTCH:  tay
        lda     TFLAG
        lsr     a               ; F_WRAPP: the last column was written
        bcc     PU1
        jsr     FLUSH
        lda     #0
        sta     CCOL
        jsr     INDEX
        lda     TFLAG
        and     #~F_WRAPP&$FF
        sta     TFLAG
PU1:    lda     TFLAG           ; the set in use: G1 after SO, else G0
        and     #F_SO
        beq     PU2
        lda     TFLAG
        and     #F_G1GR
        bne     PUGR
        beq     PU3
PU2:    lda     TFLAG
        and     #F_G0GR
        beq     PU3
PUGR:   tya                     ; the DEC line-drawing set, $5F-$7E
        sec
        sbc     #$5F
        bcc     PU3
        tax
        lda     DECGR,x
        tay
PU3:    lda     RUNLEN
        bne     PU4
        lda     CROW
        sta     RUNROW
        lda     CCOL
        sta     RUNCOL
        lda     #FP_RST
        sta     FNRSEL+FH_PATHO
PU4:    sty     FNRSEL+FH_PATHC
        inc     RUNLEN
        lda     CCOL
        cmp     #GCOLS-1
        bcs     PU5
        inc     CCOL
        rts
PU5:    lda     TFLAG           ; the last column: wrap before the next one
        and     #F_AWM
        beq     FLUSH
        lda     TFLAG
        ora     #F_WRAPP
        sta     TFLAG
        ; fall into FLUSH

; FLUSH -- the open run into the grid, in one blit.
FLUSH:  lda     RUNLEN
        beq     FL9
        sta     BCNT
        lda     #0
        sta     BSL
        sta     BSH
        sta     RUNLEN
        lda     RUNCOL
        sta     BDL
        lda     RUNROW
        sta     BDH
        lda     #FB_TPUT
        jsr     BLIT
DIRTY:  lda     VFLAG
        ora     #V_DIRTY
        sta     VFLAG
FL9:    rts

; CTRL -- a control character A, outside any sequence.
CTRL:   cmp     #$1B
        beq     CTESC
        cmp     #$0D
        beq     CTCR
        cmp     #$0A
        bcc     CT1
        cmp     #$0D            ; LF, VT, FF
        bcc     CTLF
        cmp     #$0E
        beq     CTSO
        cmp     #$0F
        beq     CTSI
        rts
CT1:    cmp     #$08
        beq     CTBS
        cmp     #$09
        beq     CTHT
        cmp     #$07
        bne     CT9
        jmp     SNDBEL
CTESC:  lda     #PS_ESC
        sta     PSTATE
CT9:    rts
CTCR:   lda     #0
        sta     CCOL
        beq     NOWRAP          ; always
CTLF:   jsr     INDEX
        jmp     NOWRAP
CTBS:   lda     CCOL
        beq     NOWRAP
        dec     CCOL
        bpl     NOWRAP          ; always
CTHT:   lda     CCOL            ; to the next multiple of 8
        ora     #7
        cmp     #GCOLS-1
        bcs     CTHT1
        adc     #1
        bne     CTHT2           ; always
CTHT1:  lda     #GCOLS-1
CTHT2:  sta     CCOL
        ; fall into NOWRAP
NOWRAP: lda     TFLAG
        and     #~F_WRAPP&$FF
        sta     TFLAG
        rts
CTSO:   lda     TFLAG
        ora     #F_SO
        sta     TFLAG
        rts
CTSI:   lda     TFLAG
        and     #~F_SO&$FF
        sta     TFLAG
        rts

; INDEX -- down a line, scrolling the region at its bottom margin.
INDEX:  lda     CROW
        cmp     BOT
        bne     IX1
        lda     TOP
        sta     BSL
        lda     BOT
        sta     BSH
        lda     #1
        sta     BDL
        lda     #0
        sta     BDH
        lda     #' '
        sta     BCNT
        lda     #FB_TSCRL
        jsr     BLIT
        jmp     DIRTY
IX1:    cmp     #GROWS-1
        bcs     IX9
        inc     CROW
IX9:    rts

; ---------------------------------------------------------------------------
; KEYS -- the console's buttons and the KeyPortari.
KEYS:   jsr     SWPOLL
        lsr     a
        bcc     KS1
        pha                     ; RESET hangs up
        lda     #PM_HUNG
        sta     PMSG
        pla
KS1:    lsr     a
        bcs     KSPAN           ; SELECT pans
        lsr     a
        bcc     KS2
KSPAN:  jsr     PANTOG          ; and so does FIRE
KS2:    lda     VFLAG
        and     #V_PAN
        beq     KS3
        lda     KRAW            ; panning: the left stick pushed right, which
        bmi     KS3             ;   no key can look like, moves every 8 frames
        lda     BLINK
        and     #7
        bne     KS3
        jsr     PANR
KS3:    jsr     KPOLL
        cmp     #$FF
        beq     KS9
        tay
        lda     VFLAG
        and     #V_PAN
        beq     KTERM
        jmp     KPAN
KS9:    rts

; KTERM -- key Y to the host.
KTERM:  tya
        bne     KT1
        lda     VFLAG           ; Ctrl, Alt...: Ctrl for the next key
        ora     #V_CTRL
        sta     VFLAG
        rts
KT1:    lda     VFLAG           ; any other key uses Ctrl up
        tax
        and     #~V_CTRL&$FF
        sta     VFLAG
        tya
        cmp     #' '
        bcc     KTSPEC
        txa                     ; printable: Ctrl makes @-_ and a-z controls
        and     #V_CTRL
        beq     KT2
        tya
        cmp     #'@'
        bcc     KT2
        and     #$1F
        tay
KT2:    tya
        jmp     QPUT

; KTSPEC -- a special key: what a VT100 sends for it, or ours to act on.
KTSPEC: cpy     #KYF5
        bne     KTS0
        jmp     PANTOG
KTS0:   cpy     #KYF10
        beq     HANGUP
        ldx     #KSIMPN-1       ; one byte: Enter, Backspace, Tab, Esc
KTS1:   tya
        cmp     KSIMPK,x
        beq     KTS2
        dex
        bpl     KTS1
        cpy     #KYF1           ; F1-F4: PF1-PF4, ESC O P-S
        bcc     KTS3
        cpy     #KYF4+1
        bcs     KTS3
        tya
        clc
        adc     #'P'-KYF1
        tay
        lda     #'O'
        bne     KTESC2          ; always
KTS2:   lda     KSIMPV,x
        jmp     QPUT
KTS3:   ldx     #3              ; the arrows: ESC [ A-D, or ESC O A-D
KTS4:   tya
        cmp     ARRKEY,x
        beq     KTS5
        dex
        bpl     KTS4
        ldx     #3              ; Home, End, PgUp, PgDn: ESC [ n ~
KTS6:   tya
        cmp     TILKEY,x
        beq     KTS7
        dex
        bpl     KTS6
        rts
KTS5:   txa
        clc
        adc     #'A'
        tay
        lda     TFLAG
        and     #F_CKM
        beq     KTESC1
        lda     #'O'
        bne     KTESC2          ; always
KTESC1: lda     #'['
KTESC2: pha                     ; ESC, A, then Y
        lda     #$1B
        jsr     QPUT
        pla
        jsr     QPUT
        tya
        jmp     QPUT
KTS7:   lda     TILDIG,x        ; first: QPUT takes X
        tay
        lda     #'['
        jsr     KTESC2
        lda     #'~'
        jmp     QPUT

HANGUP: lda     #PM_HUNG
        sta     PMSG
        rts

; KPAN -- key Y while panning: the arrows, the page keys and the stick move
; the window; F5 or Esc goes back to following the cursor; a character goes
; back and is sent. Stick up, down and left read as 'o', '_' and '?', so
; those three pan here.
KPAN:   cpy     #KYF5
        beq     PANTOG
        cpy     #KYESC
        beq     PANTOG
        cpy     #KYF10
        beq     HANGUP
        cpy     #KYUP
        beq     PANU
        cpy     #'o'
        beq     PANU
        cpy     #KYDOWN
        beq     PAND
        cpy     #'_'
        beq     PAND
        cpy     #KYLEFT
        beq     PANL
        cpy     #'?'
        beq     PANL
        cpy     #KYRIGHT
        beq     PANR
        cpy     #KYPGUP
        beq     PANPU
        cpy     #KYPGDN
        beq     PANPD
        cpy     #KYHOME
        beq     PANHM
        cpy     #KYEND
        beq     PANEN
        cpy     #' '
        bcc     KP9
        tya
        pha
        jsr     PANTOG
        pla
        tay
        jmp     KTERM
KP9:    rts

PANU:   lda     VROW
        beq     KP9
        dec     VROW
        rts
PAND:   lda     VROW
        cmp     #VROWMAX
        bcs     KP9
        inc     VROW
        rts
PANL:   lda     VCOL
        sec
        sbc     #4
        bcs     PANSC
        lda     #0
        beq     PANSC           ; always
PANPU:  lda     VROW
        sec
        sbc     #7
        bcs     PANSR
        lda     #0
        beq     PANSR           ; always
PANPD:  lda     VROW
        clc
        adc     #7
        cmp     #VROWMAX
        bcc     PANSR
        lda     #VROWMAX
PANSR:  sta     VROW
        rts
PANHM:  lda     #0
        beq     PANSC           ; always
PANEN:  lda     #VCOLMAX
        bne     PANSC           ; always

; PANTOG, PANR -- in and out of pan mode; the window right.
PANTOG: lda     VFLAG
        eor     #V_PAN
        sta     VFLAG
        and     #V_PAN
        beq     PT1
        lda     #COLPAN
        bne     PT2
PT1:    lda     #COLBG
PT2:    sta     BGCOL
        lda     #0
        sta     BGROW
        rts
PANR:   lda     VCOL
        clc
        adc     #4
        cmp     #VCOLMAX
        bcc     PANSC
        lda     #VCOLMAX
PANSC:  sta     VCOL
        rts

; ---------------------------------------------------------------------------
; VIEW -- the window: follow the cursor, then TVIEW if anything shows
; differently. Not while a transaction is out.
VIEW:   jsr     FNDONE
        bne     VW9
        lda     BGROW           ; a stale background, one row a frame
        cmp     #TROWS
        bcs     VW1
        sta     BDL
        lda     #0
        sta     BDH
        lda     BGCOL
        sta     BCNT
        lda     #FB_K36BG
        jsr     BLIT
        inc     BGROW
VW1:    lda     VFLAG           ; follow the cursor once the text rests, so a
        and     #V_PAN          ;   screen being redrawn does not drag the
        bne     VW2             ;   window over every line
        lda     NETST
        cmp     #NS_PARS
        beq     VW2
        lda     NREST
        bne     VW2
        jsr     FOLLOW
VW2:    jsr     CURCODE
        cmp     LCODE
        bne     VWGO
        lda     VFLAG
        lsr     a               ; V_DIRTY
        bcs     VWGO
        lda     CROW
        cmp     LCROW
        bne     VWGO
        lda     CCOL
        cmp     LCCOL
        bne     VWGO
        lda     VROW
        cmp     LVROW
        bne     VWGO
        lda     VCOL
        cmp     LVCOL
        bne     VWGO
VW9:    rts
VWGO:   jsr     CURCODE
        sta     LCODE
        sta     BCNT
        lda     VCOL
        sta     LVCOL
        sta     BSL
        lda     VROW
        sta     LVROW
        sta     BSH
        lda     CCOL
        sta     LCCOL
        sta     BDL
        lda     CROW
        sta     LCROW
        sta     BDH
        lda     #FB_TVIEW
        jsr     BLIT
        lda     VFLAG
        and     #~V_DIRTY&$FF
        sta     VFLAG
        rts

; CURCODE -- the cursor's glyph code in A: 0 hidden or blinked off, '^' with
; Ctrl armed, else the block for the cursor's column parity on the screen.
CURCODE: lda    TFLAG
        and     #F_CHIDE
        bne     CC0
        lda     VFLAG
        and     #V_CTRL
        beq     CC1
        lda     #CURCTL
        rts
CC1:    lda     VFLAG
        bmi     CC0             ; V_BLINK: the off phase
        lda     CCOL
        sec
        sbc     VCOL
        and     #1
        ora     #CURBLK0
        rts
CC0:    lda     #0
        rts

; FOLLOW -- the window keeps the cursor in view: rows by the least move;
; columns the leftmost window that holds it, in steps of 8.
FOLLOW: lda     CROW
        cmp     VROW
        bcs     FO1
        sta     VROW
FO1:    sec
        sbc     #TROWS-1
        bcc     FO2
        cmp     VROW
        bcc     FO2
        sta     VROW
FO2:    lda     CCOL
        cmp     #TCOLS
        bcs     FO3
        lda     #0
        beq     FO4             ; always
FO3:    sbc     #TCOLS-8-7      ; carry set: 8 to 15 columns to the cursor's right
        and     #$F8
        cmp     #VCOLMAX
        bcc     FO4
        lda     #VCOLMAX
FO4:    sta     VCOL
        rts

; ---------------------------------------------------------------------------
; DECGR -- the DEC line-drawing set, $5F-$7E, as the font can draw it.
DECGR:  DB      ' '             ; _ blank
        DB      '*'             ; ` diamond
        DB      '#'             ; a checkerboard
        DB      'H','F','C','L' ; b-e HT FF CR LF
        DB      'o'             ; f degree
        DB      '#'             ; g plus/minus
        DB      'N','V'         ; h-i NL VT
        DB      '+','+','+','+','+' ; j-n corners and the cross
        DB      '-','-','-','-','_' ; o-s scan lines
        DB      '+','+','+','+' ; t-w tees
        DB      '|'             ; x vertical
        DB      '<','>'         ; y-z less, greater or equal
        DB      'n'             ; { pi
        DB      '!'             ; | not equal
        DB      'L'             ; } pound
        DB      '.'             ; ~ centred dot

; The special keys: one byte (KSIMP), VT100's cursor keys in A-D order
; (ARRKEY), and the VT220 keys VT100 lacks, sent as ESC [ n ~ (TILKEY).
KSIMPK: DB      KYENTER,KYBS,KYTAB,KYESC
KSIMPN  EQU     *-KSIMPK
KSIMPV: DB      $0D,$7F,$09,$1B
ARRKEY: DB      KYUP,KYDOWN,KYRIGHT,KYLEFT
TILKEY: DB      KYHOME,KYEND,KYPGUP,KYPGDN
TILDIG: DB      '1','4','5','6'

        INCLUDE "nclib.inc"
        INCLUDE "fujidisp36.inc"
        END
