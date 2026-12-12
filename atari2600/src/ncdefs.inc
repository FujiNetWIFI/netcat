; ncdefs.inc -- what every NetCat bank agrees on. Equates only: included
; before the ORG, after vcs.inc and fujinet.inc.
;
; The banks share no code, only zero page and what the cartridge holds: the
; 80 x 24 terminal (the text grid), the URL (path buffer 3) and the run being
; written (path buffer 2). Each bank carries its own copy of what it calls,
; and the fixed tail ($1F20-$1FFB) holds what all of them call.

; ---------------- banks ----------------
BANKTRM EQU     0               ; the terminal: frames, keys, network, text
BANKESC EQU     1               ; escape sequences, called through FARJSR
BANKPRM EQU     2               ; the URL prompt and the connect

; ---------------- the fixed tail's entry points ----------------
; At fixed addresses because the banks are assembled separately; nctail.asm
; ORGs each one at its equate and fails the build if one runs into the next.
CFGOTO  EQU     FNTAIL          ; select bank A, reset the stack, enter $1000
KGO     EQU     CFGOTO+3        ; ... without the stack reset (the kernel)
FARJSR  EQU     $1F2A           ; call the escape bank with A, come back
BLIT    EQU     $1F34           ; fire blit A with BSL..BCNT, wait for it
QPUT    EQU     $1F6C           ; append A to the send queue
SNDTIK  EQU     $1F78           ; one frame of sound
SNDBEL  EQU     $1F84           ; start the bell
VBTAIL  EQU     $1F92           ; the end of the blank: sound, VBLANK off

; ---------------- the screen ----------------
TROWS   EQU     K36ROW          ; 14 rows of 36 on the 36-column kernel
TCOLS   EQU     K36COL
GCOLS   EQU     80              ; the terminal
GROWS   EQU     24
VCOLMAX EQU     GCOLS-TCOLS     ; the window's last column, 44
VROWMAX EQU     GROWS-TROWS     ; ... and row, 10

CURBLK0 EQU     K36USER         ; the cursor, a block over an even column
CURBLK1 EQU     K36USER+1       ;   ... and an odd one
CURCTL  EQU     '^'             ; the cursor while Ctrl is armed

COLTXT  EQU     $0E             ; white text
COLBG   EQU     $00             ; on black
COLPAN  EQU     $82             ; dark blue rows: the window is panned by hand
COLTTL  EQU     $1E             ; the prompt's gold title
COLHNT  EQU     $08             ; grey hints
COLERR  EQU     $46             ; red

; ---------------- the KeyPortari ----------------
; Its 7-bit ASCII mode puts a held key's code on SWCHA bits 0-6; with no key
; held the lines float and read $7F. These are its firmware's special keys.
KYIDLE  EQU     $7F
KYCTRL  EQU     $00             ; Ctrl, Alt, CapsLock, F7-F9, F12...
KYHOME  EQU     $02
KYEND   EQU     $03
KYLEFT  EQU     $04
KYBS    EQU     $08
KYTAB   EQU     $09
KYDOWN  EQU     $0A
KYUP    EQU     $0B
KYENTER EQU     $0D
KYF1    EQU     $0E
KYF4    EQU     $11
KYF5    EQU     $12             ; pan mode
KYF10   EQU     $14             ; hang up
KYRIGHT EQU     $15
KYPGUP  EQU     $19
KYPGDN  EQU     $1A
KYESC   EQU     $1B

KDELAY  EQU     30              ; frames before a held key repeats
KRATE   EQU     6               ;   ... and between repeats

; The console's own inputs, SWLAST bits, active high.
SW_RST  EQU     $01
SW_SEL  EQU     $02
SW_FIRE EQU     $04

; ---------------- the terminal's flags (TFLAG) ----------------
F_WRAPP EQU     $01             ; the last column was written: wrap first
F_AWM   EQU     $02             ; DECAWM, autowrap
F_DECOM EQU     $04             ; DECOM, rows count from the top margin
F_CKM   EQU     $08             ; DECCKM, the cursor keys send ESC O
F_CHIDE EQU     $10             ; DECTCEM off, the cursor hidden
F_SO    EQU     $20             ; SO: G1 is in use
F_G0GR  EQU     $40             ; G0 is the DEC line-drawing set
F_G1GR  EQU     $80             ; ... and G1

; VFLAG
V_DIRTY EQU     $01             ; the grid changed: TVIEW
V_PAN   EQU     $02             ; pan mode: the window is the user's
V_CTRL  EQU     $04             ; Ctrl armed for the next key
V_BLINK EQU     $80             ; the cursor's blink phase

; PSTATE: what the escape bank is in the middle of. 0 is text.
PS_TEXT EQU     0
PS_ESC  EQU     1               ; after ESC
PS_CSI  EQU     2               ; after ESC [
PS_G0   EQU     3               ; after ESC (
PS_G1   EQU     4               ; after ESC )
PS_HASH EQU     5               ; after ESC #
PS_SKIP EQU     6               ; a sequence we do not do: to its end

; NETST
NS_IDLE EQU     0               ; nothing out: launch at the end of the frame
NS_STAT EQU     1               ; STATUS out
NS_READ EQU     2               ; READ out
NS_WRIT EQU     3               ; WRITE out
NS_PARS EQU     4               ; the reply is being parsed
NS_CLOS EQU     5               ; CLOSE out: then the prompt

; PMSG: what the prompt says when it comes back.
PM_NONE EQU     0
PM_GONE EQU     1               ; the host hung up
PM_HUNG EQU     2               ; we hung up
PM_FAIL EQU     3               ; a transaction failed (PERR has its error)

OUTMAX  EQU     16              ; the send queue

; ---------------- zero page ----------------
; The stack runs down from $FF; it must stay above $E0.
FNSEQ   EQU     $80             ; the sequence the last launch used
LBGEN   EQU     $81             ; BLIT: the generation before the store
LBGCNT  EQU     $82             ;   ... and the bound on the wait
FRMPH   EQU     $85             ; 1 while a blank frame runs out (FNFCHK)
FNDEV   EQU     $86             ; transaction set-up, read by FNBEG
FNCMD   EQU     $87
FNNPR   EQU     $88
FNPTRL  EQU     $8A
FNPTRH  EQU     $8B
TMPA    EQU     $8C
TMPB    EQU     $8D
TMPC    EQU     $8E
K36PAR  EQU     $90             ; the kernel's frame: 0 or 4
SAVSP   EQU     $91             ; S, while the kernel has it
KTROW   EQU     $92             ; the prompt's row being composed
SNDDUR  EQU     $93             ; the bell's frames left

BSL     EQU     $94             ; BLIT's operands
BSH     EQU     $95
BDL     EQU     $96
BDH     EQU     $97
BCNT    EQU     $98

CROW    EQU     $99             ; the cursor, 0-23
CCOL    EQU     $9A             ;   ... 0-79
TFLAG   EQU     $9B             ; F_*
TOP     EQU     $9C             ; the scrolling region, inclusive
BOT     EQU     $9D
SROW    EQU     $9E             ; DECSC's saved cursor and flags
SCOL    EQU     $9F
SFLAG   EQU     $A0
VROW    EQU     $A1             ; the window's top left
VCOL    EQU     $A2
VFLAG   EQU     $A3             ; V_*
BLINK   EQU     $A4             ; frames to the next blink
LVROW   EQU     $A5             ; what the last TVIEW showed
LVCOL   EQU     $A6
LCROW   EQU     $A7
LCCOL   EQU     $A8
LCODE   EQU     $A9
BGROW   EQU     $AA             ; the next row whose background is stale
BGCOL   EQU     $AB             ;   ... and the colour it should be

PSTATE  EQU     $AC             ; PS_*
PARM0   EQU     $AD             ; CSI parameters
PARM1   EQU     $AE
PCNT    EQU     $AF             ; parameters seen; bit 7 = '?' private
RUNLEN  EQU     $B0             ; the run in path buffer 2: characters
RUNROW  EQU     $B1             ;   ... where it starts
RUNCOL  EQU     $B2
PIDX    EQU     $B3             ; the reply being parsed
PLEN    EQU     $B4

NETST   EQU     $B5             ; NS_*
NWANT   EQU     $B6             ; the READ asked for this many
KLAST   EQU     $B7             ; the KeyPortari's last byte
KREP    EQU     $B8             ; frames to its next repeat
KRAW    EQU     $B9             ; SWCHA as read, bit 7 the left stick's right
SWLAST  EQU     $BA             ; SW_* held last frame
PMSG    EQU     $BB             ; PM_*
PERR    EQU     $BC             ; the failed transaction's error
PSUB    EQU     $BD             ; the prompt's state
OUTN    EQU     $BE             ; bytes in the send queue
OUTQ    EQU     $BF             ; ... OUTMAX of them, $BF-$CE
NREST   EQU     $CF             ; bytes STATUS counted that no READ took yet
