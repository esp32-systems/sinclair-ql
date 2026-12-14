// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_module.h
//      Purpose :   The Sinclair QL : the chips, memory and I/O together, interface.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"
#include "zx8301_module.h"
#include "zx8302_module.h"
#include "ipc_module.h"

#define QL_ROM_SIZE         (0xC000)                                                // 48K ROM at $00000
#define QL_RAM_START        (0x20000)                                               // 128K RAM at $20000
#define QL_RAM_SIZE         (0x20000)
#define QL_EXPANSION_START  (0x40000)                                               // 768K expansion RAM at $40000
#define QL_EXPANSION_SIZE   (0xC0000)

#define QL_CPU_HZ           (7500000)                                               // The 68008's clock
#define QL_FRAME_HZ         (50)                                                    // Frames a second (PAL)
#define QL_FRAME_LINES      (312)                                                   // Lines in each, 256 shown
#define QL_KEY_F1           (0x39)                                                  // Key codes
#define QL_KEY_F2           (0x3B)
#define QL_LINE_CYCLES      (QL_CPU_HZ / QL_FRAME_HZ / QL_FRAME_LINES)              // CPU cycles in each line

bool QLInitialise(const uint8_t *rom);                                              // The machine, reset (rom : 48K)
void QLReset(void);
void QLSetCartridge(const uint8_t *data,uint32_t size);                             // A ROM at $C000 (the drives)
bool QLRunScanline(void);                                                           // true at the end of a frame
void QLRunFrame(void);                                                              // A frame (1/50s)
extern uint64_t qlTimeCPU,qlTimeVideo;                                              // Microseconds in each (QLRunScanline)
uint8_t QLRead(uint32_t address);                                                   // As the CPU sees it (I/O too), for
void QLWrite(uint32_t address,uint8_t data);                                        // the control link : between frames.
void QLSetFast(bool fast);                                                          // Flat out
bool QLIsFast(void);
bool QLIsRunningFast(void);                                                         // Flat out, or starting up
bool QLIsStarting(void);                                                            // The RAM test : until the first frame
                                                                                    // interrupt is acknowledged
uint32_t QLLocalTime(void);                                                         // The time now, for the clock
#define QL_DRIVES           (8)                                                     // MDV1_ to MDV8_
bool QLMount(int drive,const char *path);                                           // A directory or .mdv image, "" none
const char *QLGetMount(int drive);
bool QLDriveInUse(int drive);                                                       // A file open on it
bool QLTypeText(const uint8_t *text,int count);                                     // Type (ql_type.c) : ASCII, $0A
bool QLIsTyping(void);                                                              // ENTER, $81-$85 F1-F5 ...
bool QLIsReady(void);                                                               // SuperBASIC waiting for a line
int QLScreenText(char *buffer,int size);                                            // The screen as text (ql_screen.c)
