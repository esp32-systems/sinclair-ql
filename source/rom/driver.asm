; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      driver.asm
;       Purpose :   The driver ROM : MDV1_ to MDV8_, done by the emulator (ql_device.c).
;       Date :      14th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Assembled with Alfred Arnold's AS (asl, p2bin), by source/apps/ql/Makefile.
;
;       QDOS starts a ROM in the cartridge port ($C000) at start up : it prints the name,
;       and calls the initialisation. That links a directory device driver named MDV,
;       ahead of the ROM's own, so MDV1_ to MDV8_ are these. Each of its entries writes
;       its number to $1C000 : the emulator does the work in C, with the 68008's
;       registers, and puts QDOS's error code in D0. The flags are set from D0 here.
;
;       Close : the emulator closes the file, then the channel is unlinked from the file
;       system's list (UT.UNLNK) and its memory given back (MM.RECHP), as a directory
;       driver must (QL Technical Guide). The vectors at $C0-$D4 hold the routines'
;       addresses (those from $100 on hold the address less $4000).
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

MT_ALCHP        equ     $18                         ; QDOS
MT_LDD          equ     $22
MM_RECHP        equ     $C2                         ; Vectors
UT_UNLNK        equ     $D4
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
        dc.w    0                                   ; No SuperBASIC keywords
        dc.w    Initialise-Header                   ; The initialisation
        dc.w    NameEnd-Name                        ; The name, printed at start up
Name:   dc.b    "Emulator drives MDV1_-MDV8_",10
NameEnd:
        align   2

; *******************************************************************************************
;
;                       Initialisation : link the directory device driver
;
; *******************************************************************************************

Initialise:
        movem.l d1-d3/a0-a3,-(a7)
        moveq   #MT_ALCHP,d0                        ; The linkage block
        move.l  #LINKAGE_SIZE,d1
        moveq   #0,d2
        trap    #1
        tst.l   d0
        bne.s   InitDone
        lea     4(a0),a1                            ; Its entries
        lea     EntryIO(pc),a2
        move.l  a2,(a1)+
        lea     EntryOpen(pc),a2
        move.l  a2,(a1)+
        lea     EntryClose(pc),a2
        move.l  a2,(a1)+
        lea     EntrySlave(pc),a2
        move.l  a2,(a1)+
        clr.l   (a1)+                               ; (Not used.)
        clr.l   (a1)+
        lea     EntryFormat(pc),a2
        move.l  a2,(a1)+
        move.l  #PDB_SIZE,(a1)+
        move.w  #3,(a1)+                            ; The name : MDV
        move.b  #'M',(a1)+
        move.b  #'D',(a1)+
        move.b  #'V',(a1)+
        move.b  #TRAP_RESET,TRAP_ADDRESS            ; The emulator : no files open.
        moveq   #MT_LDD,d0                          ; Link it.
        trap    #1
InitDone:
        movem.l (a7)+,d1-d3/a0-a3
        moveq   #0,d0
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
