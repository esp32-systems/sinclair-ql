// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      musashi.h
//      Purpose :   Musashi's core, as random.c sees it (musashi.c).
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

typedef struct {
    uint32_t r[15];                                                                 // D0-D7 A0-A6
    uint32_t usp,ssp,sr,pc;
    bool stopped;
} MUSSTATE;

#define MUS_MAXWRITTEN  (4096)

extern uint8_t *musMemory;
extern uint32_t musWritten[MUS_MAXWRITTEN];
extern int musWrittenCount;
extern bool musLateInterrupt;                                                       // Taken at the end of the step

void MUSInitialise(void);
void MUSSetState(const MUSSTATE *s);                                                // (And no interrupt asserted.)
void MUSKeepIRQ(int irqLevel);                                                      // Asserted, as if it had been
void MUSGetState(MUSSTATE *s);
uint32_t MUSPC(void);
int MUSStep(int irqLevel);                                                          // One instruction (or interrupt and one)
