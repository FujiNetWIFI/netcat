; prompt.asm -- bank 2: the URL prompt and the connect.
;
; The URL lives in the cartridge, in path buffer 3, so it costs no console
; RAM and survives a reset: the last host is remembered. Typing appends to
; it, BACKSPACE drops a character, and the cart renders it into a row for us
; to see (FB_PATH), because the console can never read it back. ENTER or the
; joystick's FIRE opens it; the terminal bank takes over once it is open.

        CPU     6502
        INCLUDE "vcs.inc"
        INCLUDE "fujinet.inc"
        INCLUDE "ncdefs.inc"

NCLTX   EQU     1
NCLROW  EQU     1

; Rows
RTITLE  EQU     0
RLABEL  EQU     2
RURL    EQU     3
RHELP0  EQU     5
RKEYS0  EQU     8
RSTAT   EQU     12
RFOOT   EQU     13

URLMAX  EQU     200             ; the cart keeps 256; the query takes the rest

; PSUB
PR_EDIT EQU     0
PR_OPEN EQU     1               ; OPEN is out

        ORG     $1000

; START -- from the cold start or a hang-up, inside a frame's blank.
START:  jsr     DINIT
        jsr     K36ON
        lda     #0              ; no grid: the prompt is plain rows
        sta     BSL
        sta     BSH
        lda     #FB_TGRID
        jsr     BLIT
        lda     #FP_SEL3        ; the URL's buffer, seeded if empty
        sta     FNRSEL+FH_PATHO
        lda     FNPLNL
        ora     FNPLNH
        bne     ST1
        jsr     URLDEF
ST1:    lda     #PR_EDIT
        sta     PSUB
        jsr     DRAW
        jmp     DLRUN

; URLDEF -- the default URL into the (empty) buffer.
URLDEF: ldx     #0
UD1:    lda     DEFURL,x
        beq     UD9
        sta     FNRSEL+FH_PATHC
        inx
        bne     UD1
UD9:    rts

; ---------------------------------------------------------------------------
; APPVBL -- a frame's work: the keys, or the OPEN's answer.
APPVBL: lda     PSUB
        bne     AVOPEN
        jsr     SWPOLL
        and     #SW_FIRE
        bne     CONNECT
        jsr     KPOLL
        cmp     #$FF
        beq     AV9
        cmp     #KYENTER
        beq     CONNECT
        cmp     #KYBS
        beq     AVBS
        cmp     #KYESC
        beq     AVCLR
        cmp     #KYF10
        beq     AVDEF
        cmp     #' '
        bcc     AV9             ; other special keys: nothing here
        ldx     FNPLNL          ; a printable character: append it
        cpx     #URLMAX
        bcs     AV9
        sta     FNRSEL+FH_PATHC
        jmp     URLROW
AVBS:   lda     #FP_POPCH
        sta     FNRSEL+FH_PATHO
        jmp     URLROW
AVCLR:  lda     #FP_RST
        sta     FNRSEL+FH_PATHO
        jmp     URLROW
AVDEF:  lda     #FP_RST
        sta     FNRSEL+FH_PATHO
        jsr     URLDEF
        jmp     URLROW
AV9:    rts

; The OPEN's answer: the terminal on success, the error on failure.
AVOPEN: jsr     FNDONE
        bne     AV9
        jsr     FNJUDGE
        bne     AVFAIL
        lda     #PM_NONE
        sta     PMSG
        lda     #BANKTRM
        jmp     CFGOTO
AVFAIL: sta     PERR
        lda     #PM_FAIL
        sta     PMSG
        lda     #PR_EDIT
        sta     PSUB
        jmp     STATROW

; APPOS -- the overscan: nothing to do here.
APPOS:  rts

; ---------------------------------------------------------------------------
; CONNECT -- OPEN the URL, read and write, no translation. The cart streams
; the buffer into the TX page itself (FP_TXRAW); the query after it asks the
; firmware's TELNET (and SSH) for a VT100 of 80 x 24, which it tells the host
; with NAWS. TCP ignores it.
CONNECT: lda    #PR_OPEN
        sta     PSUB
        jsr     STATROW         ; "CONNECTING", before the cart is busy
        lda     #NCOPEN
        ldx     #2
        jsr     NBEG
        lda     #NMRDWR
        jsr     FNPB
        lda     #NTRNONE
        jsr     FNPB
        lda     #FP_TXRAW
        sta     FNRSEL+FH_PATHO
        ldx     #0
CN1:    lda     QUERY,x
        beq     CN2
        sta     FNTX
        inx
        bne     CN1
CN2:    jmp     FNSEND

; ---------------------------------------------------------------------------
; DRAW -- the whole screen.
DRAW:   lda     #COLTTL
        sta     TMPA
        lda     #RTITLE
        ldx     #(STITLE)&$FF
        ldy     #(STITLE)>>8
        jsr     ROWS
        lda     #COLHNT
        sta     TMPA
        lda     #RLABEL
        ldx     #(SLABEL)&$FF
        ldy     #(SLABEL)>>8
        jsr     ROWS
        lda     #COLTXT
        sta     TMPA
        lda     #RHELP0
        ldx     #(SHELP)&$FF
        ldy     #(SHELP)>>8
        jsr     ROWS
        lda     #COLHNT
        sta     TMPA
        lda     #RKEYS0
        ldx     #(SKEYS)&$FF
        ldy     #(SKEYS)>>8
        jsr     ROWS
        lda     #RFOOT
        ldx     #(SFOOT)&$FF
        ldy     #(SFOOT)>>8
        jsr     ROWS
        lda     #1              ; the rows nothing above draws
        jsr     BLANK
        lda     #4
        jsr     BLANK
        lda     #7
        jsr     BLANK
        lda     #11
        jsr     BLANK
        jsr     STATROW
        ; fall into URLROW

; URLROW -- the URL from the cart's buffer, its end in view, and a caret.
URLROW: jsr     FNFCHK
        lda     FNPLNL
        sec
        sbc     #TCOLS-1
        bcs     UR1
        lda     #0
UR1:    sta     BSL             ; from here, so the end shows
        lda     #0
        sta     BSH
        lda     #RURL
        sta     BDL
        lda     #0
        sta     BDH
        lda     #TCOLS
        sta     BCNT
        lda     #FB_PATH
        jsr     BLIT
        lda     FNPLNL          ; the caret's column
        cmp     #TCOLS-1
        bcc     UR2
        lda     #TCOLS-1
UR2:    clc
        adc     #(RURL*TCOLS)&$FF
        sta     BDL
        lda     #(RURL*TCOLS)>>8
        adc     #0
        sta     BDH
        lda     #'_'
        sta     BSL
        lda     #FB_TCELL
        jmp     BLIT

; STATROW -- what happened, or that a connect is under way.
STATROW: lda    #RSTAT
        jsr     FNROWA
        lda     PSUB
        beq     SR1
        ldx     #(SCONN)&$FF
        ldy     #(SCONN)>>8
        jmp     SRSTR
SR1:    ldx     PMSG
        beq     SR9
        lda     MSGL-1,x
        ldy     MSGH-1,x
        tax
        jsr     SRPUT
        lda     PMSG
        cmp     #PM_FAIL
        bne     SR9
        lda     PERR
        jsr     FNHEX
SR9:    lda     #COLERR
        jmp     FNENDR
SRSTR:  jsr     SRPUT
        lda     #COLTXT
        jmp     FNENDR
SRPUT:  stx     FNPTRL
        sty     FNPTRH
        ldy     #0
SRP1:   lda     (FNPTRL),y
        beq     SRP9
        sta     FNRSEL+FH_TCHR
        iny
        bne     SRP1
SRP9:   rts

; ROWS -- strings from X/Y into rows A up, one a row, until an empty one.
ROWS:   stx     FNPTRL
        sty     FNPTRH
        sta     KTROW
RW1:    ldy     #0
        lda     (FNPTRL),y
        beq     RW9
        lda     KTROW
        jsr     FNRSTR
        ldy     #0              ; past the string and its NUL
RW2:    lda     (FNPTRL),y
        iny
        tax
        bne     RW2
        tya
        clc
        adc     FNPTRL
        sta     FNPTRL
        bcc     RW3
        inc     FNPTRH
RW3:    inc     KTROW
        jsr     FNFCHK
        jmp     RW1
RW9:    rts

; BLANK -- row A empty.
BLANK:  jsr     FNROWA
        lda     #0
        jmp     FNENDR

; ---------------------------------------------------------------------------
STITLE: DB      "NETCAT                       FUJINET",0,0
SLABEL: DB      "HOST URL",0,0
SHELP:  DB      "ENTER OR FIRE CONNECTS",0
        DB      "ESC CLEARS IT, F10 PUTS BACK DEFAULT",0,0
SKEYS:  DB      "TYPE ON A KEYPORTARI IN ASCII MODE",0
        DB      "(DIP 2-3-4 ON OFF ON).  IN THE",0
        DB      "TERMINAL F5 OR SELECT PANS THE VIEW",0,0
SFOOT:  DB      "VT100 80X24     F10/RESET HANGS UP",0,0
SCONN:  DB      "CONNECTING...",0
SGONE:  DB      "THE HOST HUNG UP",0
SHUNG:  DB      "HUNG UP",0
SFAIL:  DB      "FAILED: ERROR $",0
MSGL:   DB      ((SGONE)&$FF),((SHUNG)&$FF),((SFAIL)&$FF)
MSGH:   DB      ((SGONE)>>8),((SHUNG)>>8),((SFAIL)>>8)

DEFURL: DB      "N:TELNET://bbs.retrocampus.com/",0
QUERY:  DB      "?term=vt100&cols=80&rows=24",0

        INCLUDE "nclib.inc"
        INCLUDE "fujidisp36.inc"
        END
