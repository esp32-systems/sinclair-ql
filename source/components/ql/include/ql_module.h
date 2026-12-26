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
#define QL_MEMORY_DEFAULT   (896)                                                   // K of RAM : all of it

#define QL_CPU_HZ           (7500000)                                               // The 68008's clock
#define QL_FRAME_HZ         (50)                                                    // Frames a second (PAL)
#define QL_FRAME_US         (1000000 / QL_FRAME_HZ)                                 // How long one is
#define QL_FRAME_LINES      (312)                                                   // Lines in each, 256 shown
#define QL_KEY_F1           (0x39)                                                  // Key codes
#define QL_KEY_F2           (0x3B)
#define QL_BUS_FACTOR       (1.77)                                                  // The 68008's 8 bit bus : 68000
                                                                                    // cycles x this (7.5MHz only)
#define QL_MAX_SPEED        (16)                                                    // Times real speed, at most

//
//      The machine (ql_machine.c)
//
bool QLInitialise(void);                                                            // Its memory. false : there isn't enough
void QLSetROMs(const uint8_t *minerva,const uint8_t *js);                           // 48K each, NULL if it isn't there. They are used
bool QLSetRom(int rom);                                                             // from the next reset. false : it isn't there
void QLChooseRom(int rom);                                                          // Before they are given
int QLGetRom(void);                                                                 // The one chosen, QL_ROM_...
#define QL_ROM_MINERVA      (0)
#define QL_ROM_JS           (1)
void QLReset(void);
bool QLIsResetNeeded(void);                                                         // The ROM or the memory chosen isn't the one in use
void QLSetMemory(int size);                                                         // K of RAM, from the next reset
int QLGetMemory(void);                                                              // K of RAM now
int QLGetNextMemory(void);                                                          // and after the next reset
bool QLMemoryIsSize(int size);                                                      // 128, 384, 640 or 896
void QLSetToolkit(const uint8_t *data,uint32_t size);                               // Toolkit II (NULL none), at start up
bool QLHasToolkit(void);
void QLSetClock(int mhz);                                                           // The 68008's : 7 (for 7.5, the QL's), 10, 16 or 20
int QLGetClock(void);
bool QLClockIsSpeed(int mhz);
void QLRunFrame(bool draw);                                                         // A 50th of a second ; false : it isn't drawn
extern uint64_t qlTimeCPU,qlTimeVideo,qlTimeOther;                                  // Microseconds spent, in all
uint8_t QLRead(uint32_t address);                                                   // As the CPU sees it (I/O too), for
void QLWrite(uint32_t address,uint8_t data);                                        // the control link : between frames.
uint8_t QLPeek(uint32_t address);                                                   // For the debugger : the I/O reads 0
void QLGetDebugInfo(int item,const char **name,char *value);
bool QLIsStarting(void);                                                            // The RAM test : until the first frame
                                                                                    // interrupt is acknowledged
uint32_t QLLocalTime(void);                                                         // The time now, for the clock,
uint32_t QLFixedTime(void);                                                         // and one that is always the same

//
//      Running it in real time (ql_run.c)
//
void QLStartClock(void);                                                            // Start again from now
void QLSetSpeed(int times);                                                         // Times real speed, 0 for flat out
int QLGetSpeed(void);
bool QLUpdate(void);                                                                // Call it all the time : true if it ran a frame
void QLPause(bool on);
bool QLIsPaused(void);
void QLRunFrames(uint32_t frames);                                                  // Then pause
uint32_t QLFramesLeft(void);
uint32_t QLGetFrameCount(void);
uint32_t QLGetFramesDrawn(void);
void QLDrawNextFrame(void);
void QLUseFrameClock(void);                                                         // For tests : the date is always the same, and frames are its time
const char *QLBuildCommit(void);

//
//      The drives, the keyboard and the screen
//
#define QL_MDVS             (4)                                                     // MDV1_ to MDV4_
#define QL_WIN1             (QL_MDVS)                                               // then WIN1_, always a directory
#define QL_DRIVES           (QL_MDVS + 1)
bool QLMount(int drive,const char *path);                                           // A directory or .mdv image, "" none
const char *QLGetMount(int drive);
const char *QLDriveName(int drive);                                                 // "MDV1" ... "WIN1"
bool QLDriveInUse(int drive);                                                       // A file open on it
bool QLTypeText(const uint8_t *text,int count);                                     // Type (ql_type.c) : ASCII, $0A
int QLTypingLeft(void);                                                             // Characters the QL hasn't read yet
void QLKeyboardWait(void);                                                          // See no keys until they are all up
bool QLIsTyping(void);                                                              // ENTER, $81-$85 F1-F5 ...
bool QLIsReady(void);                                                               // SuperBASIC waiting for a line
int QLScreenText(char *buffer,int size);                                            // The screen as text (ql_screen.c)

#define QL_START_ASK        (0)                                                     // The start mode : the QL waits for
#define QL_START_MONITOR    (1)                                                     // F1 or F2, or it is pressed
#define QL_START_TV         (2)
void QLSetStart(int mode);
int QLGetStart(void);
