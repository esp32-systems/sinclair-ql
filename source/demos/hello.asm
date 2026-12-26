; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      hello.asm
;       Purpose :   A machine code job, using QDOS : it opens a window, prints, and waits for a key.
;       Date :      26th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       "make" here assembles it, with Alfred Arnold's AS, to hello.exe. A job can be loaded
;       anywhere, so everything is found from the program counter.
;
        cpu     68008
        supmode off
        org     0

MT_FRJOB        equ     5                           ; Trap 1 : end a job
IO_OPEN         equ     1                           ; Trap 2
IO_FBYTE        equ     1                           ; Trap 3 : a character
SD_BORDR        equ     $0C                         ; a border
SD_CLEAR        equ     $20                         ; clear the window
UT_MTEXT        equ     $D0                         ; A vector : print a string

Start:  bra.s   Begin
        dc.l    0
        dc.w    $4AFB                               ; This, then a name, for the lists of jobs
        dc.w    5
        dc.b    "Hello",0

Begin:  lea     Stack(pc),a7
        lea     Window(pc),a0                       ; Open it
        moveq   #IO_OPEN,d0
        moveq   #-1,d1                              ; for this job
        moveq   #0,d3
        trap    #2
        tst.l   d0
        bne.s   Finish

        moveq   #SD_BORDR,d0                        ; Red, 2 dots wide
        moveq   #2,d1
        moveq   #2,d2
        moveq   #-1,d3                              ; (Wait as long as it takes.)
        trap    #3
        moveq   #SD_CLEAR,d0
        moveq   #-1,d3
        trap    #3

        lea     Text(pc),a1
        move.w  UT_MTEXT.w,a2
        jsr     (a2)

        moveq   #IO_FBYTE,d0                        ; Wait for a key
        moveq   #-1,d3
        trap    #3
        moveq   #0,d0

Finish: move.l  d0,d3                               ; The error, 0 for none
        moveq   #-1,d1                              ; This job. Its window closes with it.
        moveq   #MT_FRJOB,d0
        trap    #1

Window: dc.w    WindowEnd-Window-2
        dc.b    "con_260x34a120x90_4"
WindowEnd:
        align   2
Text:   dc.w    TextEnd-Text-2
        dc.b    " Hello from machine code",10," Press a key"
TextEnd:
        align   2
        ds.b    256
Stack:  dc.w    0
