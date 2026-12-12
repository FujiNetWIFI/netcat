; fujinet.inc -- equates for the FujiNet cartridge mailbox.
;
; Hand-mirrored from firmware/include/fuji_mailbox.h; keep the two in step.
;
; Split from fujilib.inc because that file contains CODE, and code has to be
; assembled inside the ORG'd program. The equates have to come first, so they
; live here. (Including the code half early instead assembles the whole
; transport at address $0000 and every JSR to it becomes `20 00 00` -- which
; assembles cleanly and fails at run time.)

; ---------------- cart -> console, painted ----------------
FNTEXT  EQU     $1800           ; six 128-byte text planes
FNRPLY  EQU     $1B00           ; the reply window, 512 bytes
FNACKS  EQU     $1F00           ; echoes SEQ when the reply is ready
FNSTAT  EQU     $1F01           ; bit0 link up, bit1 busy
FNERR   EQU     $1F02           ; FNE* below
FNRCMD  EQU     $1F03           ; $06 ACK / $15 NAK
FNRXLO  EQU     $1F04           ; reply length, little-endian
FNRXHI  EQU     $1F05
FNBST   EQU     $1F06           ; boot state
FNBPC   EQU     $1F07           ; boot percent
FNBER   EQU     $1F08           ; boot error
FNMAG0  EQU     $1F09           ; 'F'
FNMAG1  EQU     $1F0A           ; 'N'
FNPVER  EQU     $1F0B
FNSECH  EQU     $1F0C           ; slice echo, published last after a repaint
FNBTXG  EQU     $1F0D           ; last text row rendered, plus a toggle
FNBBNK  EQU     $1F0E           ; the live bank
FNBFLG  EQU     $1F0F           ; bit0 armed, bit1 claim honoured
FNPLNL  EQU     $1F17           ; path buffer length, little-endian
FNPLNH  EQU     $1F18
FNBLTG  EQU     $1F19           ; bumped once a blit has landed

; ---------------- console -> cart, write-only ----------------
; NEVER READ THESE PAGES. The cart does not drive them -- not driving them is
; exactly what lets it sample the data bus -- so a read returns the floating
; bus, and worse, is decoded as an access.
FNRSEL  EQU     $1D00           ; + n (n < $80): arm register n
FNCMT   EQU     $1DFF           ; commit the armed register with this data
FNTX    EQU     $1E00           ; a write anywhere in the page appends

; Registers, unchanged from the sibling ports so fujimail.c compiles verbatim.
FR_DEV  EQU     $00
FR_CMD  EQU     $01
FR_NPAR EQU     $02
FR_DRST EQU     $05             ; any value: rewind the TX write pointer
FR_RXSL EQU     $06
FR_SEQ  EQU     $10             ; nonzero and != ACKSEQ: launch
FR_BLCK EQU     $11             ; FNBLKM: arm the ROM swap

; One-shot operations, in the bit7-set half of the control page.
FH_BANK EQU     $80
FH_TROW EQU     $F0
FH_TCHR EQU     $F1
FH_TEND EQU     $F2
FH_PATHC EQU    $F3             ; append A to the cartridge path buffer
FH_PATHO EQU    $F4             ; act on it: FP_* below
FP_RST  EQU     0
FP_POP  EQU     1               ; drop a whole component: this is ".."
FP_TX   EQU     2
FP_TXRAW EQU    3
FP_POPCH EQU    4               ; drop ONE character: this is backspace
FP_SEL0 EQU     5               ; working directory   (SSID, during WiFi setup)
FP_SEL1 EQU     6               ; directory filter    (pass, during WiFi setup)
FP_SEL2 EQU     7               ; a pending copy's source path
FP_SEL3 EQU     8               ; the edit scratch
FP_CMIT EQU     9               ; selected <- scratch: accept an edit
FP_SEED EQU     10              ; scratch <- selected: begin editing it
FPSCRAT EQU     3               ; the scratch buffer's index
FH_ARM1 EQU     $FC
FH_ARM2 EQU     $FD
FH_SWAP EQU     $FE

; The blit port. Six stores move a screenful the console has neither the RAM
; nor the raster time to move itself. FB_PATH is the one this client needs:
; the cartridge renders the active path buffer into a text row, which is the
; ONLY way to see a string that lives on the other side of a write-only page.
FH_BLTSL EQU    $F5
FH_BLTSH EQU    $F6
FH_BLTDL EQU    $F7
FH_BLTDH EQU    $F8
FH_BLTCN EQU    $F9
FH_BLTGO EQU    $FA
FB_RAW  EQU     0
FB_TEXT EQU     1
FB_PATH EQU     7
FB_TCELL EQU    8               ; one character into one cell: how a list
                                ;   moves its cursor with no round trip
FB_K36BG EQU    21              ; a row's background: dst = row, cnt = colour
FB_K36GL EQU    22              ; load glyphs from this ROM: src = table,
                                ;   dst = bank << 8 | first code, cnt = count
K36USER EQU     $80             ; the first glyph code a client may load
K36GLEN EQU     12              ; bytes a glyph, one a line

; The text grid behind the kernel: the cart keeps the 80 x 24 terminal and
; TVIEW copies a 36 x 14 window of it, with the cursor, into the screen.
; Cells are dst = row << 8 | col.
FB_TGRID EQU    23              ; src = height << 8 | width (0 = off)
FB_TPUT EQU     24              ; path buffer [src, src+cnt) at dst
FB_TFILL EQU    25              ; src cells from dst set to cnt
FB_TSCRL EQU    26              ; rows src lo..hi by dst lo lines; dst hi
                                ;   0 up, 1 down; cnt fills
FB_TSHFT EQU    27              ; dst's row from dst on: src lo cells; src hi
                                ;   0 delete, 1 insert; cnt fills
FB_TVIEW EQU    28              ; window at src (row << 8 | col); cursor at
                                ;   dst, cnt its code (0 none)

FNAM1   EQU     $B5             ; the arming pair
FNAM2   EQU     $4A
FNBLKM  EQU     $B5             ; bootlock

FNTCOL  EQU     12              ; text columns
FNTROW  EQU     21              ; text rows

; The 36-column kernel, which the cartridge generates (vcs_k36.h): FB_K36 turns
; it on or off, and while it is on a frame runs from bank K36BK0, or K36BK0 +
; K36NBK on the odd frame, back to K36BACK in the bank that entered it.
FB_K36  EQU     20
K36COL  EQU     36
K36ROW  EQU     14
K36BK0  EQU     $10
K36NBK  EQU     7
K36BACK EQU     $17FD

; $1F20-$1FFB is the client's fixed tail: the cold stub, the bank trampolines,
; and anything else that must be at the same address from every bank.
FNTAIL  EQU     $1F20

; Devices and commands, from include/fujiCommandID.h and fujiDeviceID.h.
FNDEVF  EQU     $70             ; the FUJI device
FNDEVN  EQU     $71             ; N1:
FNCMHST EQU     $F9             ; MOUNT_HOST
FNCMIMG EQU     $F8             ; MOUNT_IMAGE
FNCSDFP EQU     $E2             ; SET_DEVICE_FULLPATH
FNCRHST EQU     $F4             ; READ_HOST_SLOTS
FNCWHST EQU     $F3             ; WRITE_HOST_SLOTS -- all eight, always
FNCAKOP EQU     $DC             ; OPEN_APPKEY
FNCAKCL EQU     $DB             ; CLOSE_APPKEY
FNCAKRD EQU     $DD             ; READ_APPKEY
FNCAKWR EQU     $DE             ; WRITE_APPKEY

; The N: device's commands, and how the lobby opens a URL.
NCOPEN  EQU     $4F             ; 'O'
NCCLOSE EQU     $43             ; 'C'
NCREAD  EQU     $52             ; 'R'
NCSTAT  EQU     $53             ; 'S'
NCWRITE EQU     $57             ; 'W'
NMHTTPG EQU     $0C             ; open mode: HTTP GET
NMRDWR  EQU     $0C             ; open mode: read and write (TCP, TELNET)
NTRNONE EQU     0               ; translation: none

; The NET_STATUS reply: four bytes.
NSAVLO  EQU     0               ; bytes waiting, low
NSAVHI  EQU     1               ; ...high
NSCONN  EQU     2               ; connected flag
NSDEVST EQU     3               ; nDevStatus_t; 1 = SUCCESS, anything else is
                                ;   the HTTP request failing -- a 404 included

; Appkeys: creator 1, app 1. Key 0 is the username every FujiNet game shares;
; the lobby writes the joined table's server url under the GAME'S appkey, which
; is how the game it boots learns where to connect.
AKCREAT EQU     1
AKAPP   EQU     1
AKKEY   EQU     0
AKMRD   EQU     0
AKMWR   EQU     1

FMREAD  EQU     1               ; disk access mode: read

; FN_R_BOOT_STATE values.
FNBIDL  EQU     0
FNBXFR  EQU     1
FNBRDY  EQU     2
FNBFAIL EQU     $80

FNEOK   EQU     0
FNEWAIT EQU     $FF             ; the cart never answered at all
FNENAK  EQU     $EE             ; the server said NAK
FNENOC  EQU     $FD             ; no cartridge answered at all -- deliberately
                                ;   not 1, which is FN_ERR_NOLINK

; Zero page and the client's own equates are in ncdefs.inc.
