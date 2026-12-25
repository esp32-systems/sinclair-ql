// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      zx8302_module.h
//      Purpose :   The ZX8302 : the QL's clock, interrupts, IPC link, serial and
//                  microdrive control, interface.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Its registers, at $18000-$18003 and $18020-$18023, are in documents/components/zx8302.md
//
//      It has the real time clock, the interrupt register and the frame interrupt, the IPC
//      link (to the ipc part, never busy) and serial transmit. The microdrives do nothing.
//

#pragma once

#include "common_module.h"

#define ZX8302_INT_GAP          (0x01)                                              // Interrupt register bits
#define ZX8302_INT_INTERFACE    (0x02)                                              // (pending : write 1 to clear)
#define ZX8302_INT_TRANSMIT     (0x04)
#define ZX8302_INT_FRAME        (0x08)
#define ZX8302_INT_EXTERNAL     (0x10)

#define ZX8302_LINE_RATE        (312 * 50)                                          // Scanlines a second

void ZX8302Initialise(void (*interrupt)(bool on),uint8_t (*link)(uint8_t bit),      // interrupt : the line to the CPU (level 2)
                      bool (*send)(int port,uint8_t byte),void (*baud)(int rate));  // link : a bit to the IPC, its bit back
                                                                                    // send : a byte sent (false : try again)
                                                                                    // baud : the speed set
void ZX8302Reset(void);
uint8_t ZX8302Read(uint32_t address);                                               // $18000-$18003, $18020-$18023
void ZX8302Write(uint32_t address,uint8_t data);
void ZX8302Line(void);                                                              // Each scanline (ZX8302_LINE_RATE a second)
void ZX8302Interrupt(uint8_t bits);                                                 // Raise interrupts (ZX8302_INT_...)
void ZX8302SetClock(uint32_t seconds);                                              // The clock : seconds since the start
uint32_t ZX8302GetClock(void);                                                      // of 1961, local time.
void ZX8302SetClockSource(uint64_t (*source)(void));                                // Microseconds. The time passing, without this
