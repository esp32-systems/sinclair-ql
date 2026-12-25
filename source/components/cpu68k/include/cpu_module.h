// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module.h
//      Purpose :   Motorola 68000 (and so 68008) CPU emulation, interface.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <common_module.h>

//
//      The CPU's state. It can be read or changed between calls to CPUExecute(), not during
//      one. A7 is r[15], the stack pointer in use : the other one (the USP in supervisor
//      mode, the SSP in user mode) is in usp or ssp. CPUGetSSP() and CPUGetUSP() give
//      either, CPUSetStackPointers() sets both.
//
typedef struct _CPU68KState {
    uint32_t r[16];                                                                 // D0-D7, then A0-A7
    uint32_t usp,ssp;                                                               // The stack pointer not in use
    uint32_t pc;
    uint32_t x,n,z,v,c;                                                             // Flags, each 0 or 1
    uint32_t s,t;                                                                   // Supervisor, trace : 0 or 1
    uint32_t intMask;                                                               // Interrupt mask, 0-7
    uint32_t ir;                                                                    // The opcode running (or last run)
    uint32_t irqLevel;                                                              // Interrupt level asserted, 0-7
    bool nmiTaken;                                                                  // Level 7 taken : not again until it drops
    bool stopped;                                                                   // STOP : waiting for an interrupt
    bool halted;                                                                    // Double fault : stopped until reset
    volatile bool stopExecution;                                                    // CPUStopExecution() was called
    int32_t breakAddress[2];                                                        // Debugger : the breakpoint, step over (-1 none)
    bool breakHit;                                                                  // and a stop at one
    uint64_t totalCycles;                                                           // Cycles run since the reset.
} CPU68KSTATE;

extern CPU68KSTATE cpu68k;

#define CPU_SR_T            (0x8000)                                                // Status register bits.
#define CPU_SR_S            (0x2000)
#define CPU_SR_X            (0x0010)
#define CPU_SR_N            (0x0008)
#define CPU_SR_Z            (0x0004)
#define CPU_SR_V            (0x0002)
#define CPU_SR_C            (0x0001)

uint32_t CPUGetSR(void);                                                            // The status register
void CPUSetSR(uint32_t sr);                                                         // (changing S swaps the stack pointers)
uint32_t CPUGetSSP(void);                                                           // Either stack pointer, in use or not
uint32_t CPUGetUSP(void);
void CPUSetStackPointers(uint32_t usp,uint32_t ssp);                                // Both, A7 is the one S selects.
void CPUSetIRQ(int level);                                                          // Interrupt level asserted, 0 (none) to 7
void CPUStopExecution(void);                                                        // End CPUExecute() after this instruction.

//
//      The decoding : each opcode's handler, and its name in the 68000's opcode map
//      (src/cpu_decode.c, from the generated tables).
//
void CPUInitialiseDecoder(void);                                                    // Called by CPUReset().
const char *CPUInstructionName(uint16_t opcode);                                    // e.g. "ADD.w", or NULL if illegal

//
//      Disassembly (src/cpu_disassemble.c) : read16 reads a word of memory.
//
int CPUDisassemble(uint32_t address,uint16_t (*read16)(uint32_t),char *buffer);     // Returns the length in bytes.

//
//      These two are in cpu_execute.h, which one C file of the application includes after
//      defining how memory is read and written. See documents/components/cpu68k.md
//
void CPUReset(void);                                                                // Reset : SSP and PC from $000000.
int CPUExecute(int cycles);                                                         // Run for at least that many cycles, returns cycles run.
void CPUBusError(uint32_t address,bool read) __attribute__((noreturn));             // Only from the memory's macros
int CPUCyclesNow(void);                                                             // Since CPUExecute() began, to this instruction
uint32_t CPUOpcodeAddress(void);                                                    // This instruction's
