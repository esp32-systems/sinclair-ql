; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      driver.asm
;       Purpose :   The driver ROM : MDV1_ to MDV4_ and WIN1_, done by the emulator (ql_device.c).
;       Date :      14th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Assembled with Alfred Arnold's AS (asl, p2bin), by "make driver" in source/ql : ql_driverrom.c
;       is what it makes.
;
;       QDOS starts a ROM in the cartridge port ($C000) at start up : it prints the name,
;       and calls the initialisation. That links two directory device drivers, WIN and MDV,
;       ahead of the ROM's own, so WIN1_ and MDV1_ to MDV4_ are these. Each of its entries writes
;       its number to $1C000 : the emulator does the work in C, with the 68008's
;       registers, and puts QDOS's error code in D0. The flags are set from D0 here.
;
;       Then it puts Toolkit II, if the emulator has one, in the resident procedure area
;       (as LRESPR would), and starts it as QDOS starts a ROM : its keywords linked, its
;       initialisation called (A3 the ROM, A0 the channel ; it prints its own name).
;       Last, it tells the emulator it has started : the F1 / F2 the emulator presses
;       to answer the start up question is timed from then.
;
;       It adds two SuperBASIC procedures. MAKE_DIR name$ makes a directory in WIN1_. MOUNT drive [,name$] puts a directory or MDV
;       image on the storage in MDV1_ to MDV4_ (5 is WIN1_), or empties the drive. Their parameters
;       are fetched as strings (CA.GTSTR) : the emulator reads them (A1 the first, D3 how many)
;       and gives the error code.
;
;       Close : the emulator closes the file, then the channel is unlinked from the file
;       system's list (UT.UNLNK) and its memory given back (MM.RECHP), as a directory
;       driver must (QL Technical Guide). The vectors used ($C2, $D4, $110, $116) hold the
;       routines' addresses : jsr (a2), as Toolkit II calls them.
;
; *******************************************************************************************
; *******************************************************************************************

        cpu     68000
        supmode on
        org     $C000

TRAP_ADDRESS    equ     $1C000                      ; Writing here calls the emulator,
TRAP_RESET      equ     0                           ; for these.
TRAP_OPEN       equ     1
TRAP_IO         equ     2
TRAP_CLOSE      equ     3
TRAP_FORMAT     equ     4
TRAP_TOOLKIT_SIZE equ   5                           ; D1 : Toolkit II's size (0 none)
TRAP_TOOLKIT_COPY equ   6                           ; Toolkit II copied to A0
TRAP_STARTED    equ     7                           ; The ROM has started
TRAP_MOUNT      equ     8                           ; MOUNT : D3 strings at A1
TRAP_OPEN_WIN   equ     9                           ; WIN1_'s
TRAP_FORMAT_WIN equ     10
TRAP_MAKE_DIR   equ     11                          ; MAKE_DIR : a string at A1

MT_ALRES        equ     $0E                         ; QDOS
MT_ALCHP        equ     $18
MT_LDD          equ     $22
MM_RECHP        equ     $C2                         ; Vectors
UT_UNLNK        equ     $D4
BP_INIT         equ     $110
CA_GTSTR        equ     $116
BV_RIP          equ     $58                         ; SuperBASIC's arithmetic stack
SV_FSLST        equ     $140                        ; The file system's channels

LINKAGE_SIZE    equ     $40                         ; The driver's linkage block
PDB_SIZE        equ     $40                         ; A drive's physical definition block

; *******************************************************************************************
;
;                                       The ROM's header
;
; *******************************************************************************************

Header:
        dc.l    $4AFB0001                           ; A ROM
        dc.w    Keywords-Header                     ; SuperBASIC keywords
        dc.w    Initialise-Header                   ; The initialisation
        dc.w    NameEnd-Name                        ; The name, printed at start up
Name:   dc.b    "Emulator drives MDV1_-MDV4_ WIN1_",10
NameEnd:
        align   2

; *******************************************************************************************
;
;                                   SuperBASIC : MOUNT, MAKE_DIR
;
; *******************************************************************************************

Keywords:
        dc.w    3                                   ; Procedures (by their names' lengths)
        dc.w    Mount-*
        dc.b    5,"MOUNT"
        dc.w    MakeDir-*
        dc.b    8,"MAKE_DIR",0
        dc.w    0
        dc.w    0                                   ; Functions
        dc.w    0

MakeDir:
        moveq   #TRAP_MAKE_DIR,d7
        bra.s   Strings
Mount:                                              ; A3, A5 : the parameters
        moveq   #TRAP_MOUNT,d7
Strings:
        move.l  BV_RIP(a6),a1
        move.l  a1,-(a7)                            ; (The stack, as it was.)
        move.w  CA_GTSTR.w,a2                       ; All as strings
        jsr     (a2)
        bne.s   MountDone
        lea     0(a6,a1.l),a1                       ; The first, its address
        move.b  d7,TRAP_ADDRESS
MountDone:
        move.l  (a7)+,BV_RIP(a6)
        tst.l   d0
        rts

; *******************************************************************************************
;
;                       Initialisation : link the directory device drivers
;
; *******************************************************************************************

Initialise:
        movem.l d1-d3/a0-a3,-(a7)
        move.b  #TRAP_RESET,TRAP_ADDRESS            ; The emulator : no files open.
        lea     EntryOpenWin(pc),a2
        lea     EntryFormatWin(pc),a3
        move.l  #"WIN1",d3
        bsr.s   Link
        lea     EntryOpen(pc),a2
        lea     EntryFormat(pc),a3
        move.l  #"MDV1",d3
        bsr.s   Link
        bsr.s   Toolkit
        move.b  #TRAP_STARTED,TRAP_ADDRESS
        movem.l (a7)+,d1-d3/a0-a3
        moveq   #0,d0
        rts

;
;       Link one : A2 and A3 its open and format entries, D3 its name (3 characters, and another).
;
Link:
        movem.l d3/a2-a3,-(a7)
        moveq   #MT_ALCHP,d0                        ; The linkage block
        move.l  #LINKAGE_SIZE,d1
        moveq   #0,d2
        trap    #1
        movem.l (a7)+,d3/a2-a3
        tst.l   d0
        bne.s   LinkDone
        lea     4(a0),a1                            ; Its entries
        move.l  a2,-(a7)
        lea     EntryIO(pc),a2
        move.l  a2,(a1)+
        move.l  (a7)+,(a1)+
        lea     EntryClose(pc),a2
        move.l  a2,(a1)+
        lea     EntrySlave(pc),a2
        move.l  a2,(a1)+
        clr.l   (a1)+                               ; (Not used.)
        clr.l   (a1)+
        move.l  a3,(a1)+
        move.l  #PDB_SIZE,(a1)+
        move.w  #3,(a1)+                            ; The name
        move.l  d3,(a1)+
        moveq   #MT_LDD,d0                          ; Link it.
        trap    #1
LinkDone:
        rts

;
;       Toolkit II, from the emulator. The channel QDOS gave is 12(a7) here : the saved A0.
;
Toolkit:
        move.b  #TRAP_TOOLKIT_SIZE,TRAP_ADDRESS     ; Its size, in D1
        tst.l   d1
        beq.s   ToolkitDone
        moveq   #MT_ALRES,d0                        ; Room for it
        trap    #1
        tst.l   d0
        bne.s   ToolkitDone
        move.b  #TRAP_TOOLKIT_COPY,TRAP_ADDRESS     ; Copied there
        move.l  a0,a3                               ; A3 : the ROM, as QDOS has it
        cmp.l   #$4AFB0001,(a3)
        bne.s   ToolkitDone
        move.w  4(a3),d0                            ; Its keywords
        beq.s   ToolkitInit
        lea     0(a3,d0.w),a1
        move.w  BP_INIT.w,a2
        jsr     (a2)
ToolkitInit:
        move.w  6(a3),d0                            ; Its initialisation
        beq.s   ToolkitDone
        move.l  16(a7),a0
        jsr     0(a3,d0.w)
ToolkitDone:
        rts

; *******************************************************************************************
;
;                                       The entries
;
; *******************************************************************************************

EntryOpen:                                          ; A0 channel, A1 physical definition
        move.b  #TRAP_OPEN,TRAP_ADDRESS
        tst.l   d0
        rts

EntryOpenWin:
        move.b  #TRAP_OPEN_WIN,TRAP_ADDRESS
        tst.l   d0
        rts

EntryFormatWin:
        move.b  #TRAP_FORMAT_WIN,TRAP_ADDRESS
        tst.l   d0
        rts

EntryIO:                                            ; A0 channel, D0 operation
        move.b  #TRAP_IO,TRAP_ADDRESS
        tst.l   d0
        rts

EntryFormat:                                        ; D1 drive, A1 name
        move.b  #TRAP_FORMAT,TRAP_ADDRESS
        tst.l   d0
        rts

EntryClose:                                         ; A0 channel
        move.b  #TRAP_CLOSE,TRAP_ADDRESS
        lea     $18(a0),a0                          ; Unlinked from the list
        lea     SV_FSLST(a6),a1
        move.w  UT_UNLNK.w,a2
        jsr     (a2)
        lea     -$18(a0),a0                         ; and its memory given back.
        move.w  MM_RECHP.w,a2
        jsr     (a2)
        moveq   #0,d0
        rts

EntrySlave:                                         ; Forced slaving : nothing to do.
        moveq   #0,d0
        rts
