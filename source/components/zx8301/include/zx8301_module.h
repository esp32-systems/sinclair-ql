// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      zx8301_module.h
//      Purpose :   The ZX8301 : the QL's video, interface.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The ZX8301 shows 32K of RAM, screen 0 at $20000 or screen 1 at $28000, as 256 lines
//      of 128 bytes, in mode 4 (512 x 256, 4 colours) or mode 8 (256 x 256, 8 colours and
//      flashing). It has one register, the display control register at $18063, which can
//      only be written. See documents/library/zx8301.md
//
//      It is drawn a line at a time, doubled across and tripled down (1024 x 768), filling the display. Only
//      lines whose RAM has been written since they were drawn are drawn again : writes to
//      $20000-$2FFFF mark their line with ZX8301_WRITTEN().
//

#pragma once

#include "common_module.h"

#define ZX8301_LINES        (256)                                                   // Lines shown
#define ZX8301_LINE_BYTES   (128)                                                   // Bytes in each
#define ZX8301_SCREEN0      (0x20000)                                               // Where the screens are
#define ZX8301_SCREEN1      (0x28000)

#define ZX8301_BLANK        (0x02)                                                  // Display control register bits :
#define ZX8301_MODE8        (0x08)                                                  // blank, mode 8, screen 1.
#define ZX8301_SCREEN       (0x80)

extern uint8_t zx8301Written[2 * ZX8301_LINES];                                     // A line of either screen written
#define ZX8301_WRITTEN(address) { zx8301Written[((address) >> 7) & (2 * ZX8301_LINES - 1)] = 1; }

void ZX8301Initialise(const uint8_t *screens);                                      // The 64K at $20000 : both screens.
void ZX8301Reset(void);
void ZX8301Write(uint8_t data);                                                     // The display control register
uint8_t ZX8301Control(void);                                                        // (what was written)
void ZX8301DrawLine(int line);                                                      // Draw a line (0-255) if it is needed
void ZX8301EndFrame(void);                                                          // At the end of each frame.
void ZX8301RedrawAll(void);                                                         // Draw every line at the next frame.
void ZX8301SkipDrawing(bool skip);                                                  // Don't draw (flat out) : lines wait.
