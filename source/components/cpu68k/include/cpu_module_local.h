// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module_local.h
//      Purpose :   68000 emulation internals.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

//
//      The decoder : for each opcode, the number of its handler (0 is an illegal opcode).
//      Built by CPUInitialiseDecoder() from cpuPatterns[] (generated, src/cpu_patterns.c) :
//      each gives the opcode bits that are fixed, those that may be anything, the handler,
//      and the instruction's name. Later patterns replace earlier ones where they overlap.
//
extern uint16_t cpuDecode[65536];

typedef struct _CPUPattern {
    uint16_t match;                                                                 // The fixed bits
    uint16_t free;                                                                  // The bits that may be anything
    uint16_t handler;                                                               // Its number
    uint16_t name;                                                                  // In cpuNames[]
} CPUPATTERN;

extern const CPUPATTERN cpuPatterns[];
extern const int cpuPatternCount;
extern const char *const cpuNames[];
extern const uint16_t cpuHandlerNames[];                                            // Each handler's name, in cpuNames[]

//
//      The disassembly : each handler's format (see scripts/generate.py), in cpuFormats[].
//
extern const char *const cpuFormats[];
extern const uint16_t cpuHandlerFormats[];
