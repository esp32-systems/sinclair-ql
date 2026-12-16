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
#define QL_FRAME_LINES      (312)                                                   // Lines in each, 256 shown
#define QL_KEY_F1           (0x39)                                                  // Key codes
#define QL_KEY_F2           (0x3B)
#define QL_BUS_FACTOR       (1.77)                                                  // The 68008's 8 bit bus : 68000
                                                                                    // cycles x this (7.5MHz only)
#define QL_SPEED_7_5        (0)                                                     // The speeds
#define QL_SPEED_10         (1)
#define QL_SPEED_16         (2)
#define QL_SPEED_20         (3)
#define QL_SPEED_UNLIMITED  (4)
#define QL_SPEEDS           (5)

bool QLInitialise(const uint8_t *rom);                                              // The machine, reset (rom : 48K)
void QLReset(void);
#define QL_MACHINE_QL       (0)                                                     // The machines
#define QL_MACHINE_GOLD     (1)                                                     // A Gold Card : 68000, 2MB
void QLSetMachine(int machine);                                                     // From the next reset
int QLGetMachine(void);
void QLSetGoldCardRom(const uint8_t *rom);                                          // Its ROM, 64K (NULL : none)
void QLSetMemory(int size);                                                         // K of RAM, from the next reset
int QLGetMemory(void);                                                              // K of RAM now
int QLMemoryStep(int size,int step);                                                // The size before (-1) or after (1)
bool QLMemoryIsSize(int size);                                                      // 128, 384, 640 or 896
void QLSetRom(const uint8_t *rom);                                                   // Another ROM (48K), and reset
void QLSetCartridge(const uint8_t *data,uint32_t size);                             // A ROM at $C000 (the drives)
void QLSetToolkit(const uint8_t *data,uint32_t size);                               // Toolkit II (NULL none), at start up
bool QLRunScanline(void);                                                           // true at the end of a frame
void QLRunFrame(void);                                                              // A frame (1/50s)
extern uint64_t qlTimeCPU,qlTimeVideo;                                              // Microseconds in each (QLRunScanline)
uint8_t QLRead(uint32_t address);                                                   // As the CPU sees it (I/O too), for
void QLWrite(uint32_t address,uint8_t data);                                        // the control link : between frames.
void QLSetSpeed(int speed);                                                         // QL_SPEED_...
int QLGetSpeed(void);
bool QLIsFast(void);                                                                // Unlimited
const char *QLSpeedName(int speed);                                                 // "7.5" ... "unlimited" (ql.cfg, -speed)
int QLSpeedFromName(const char *name);                                              // -1 if it isn't one
bool QLIsRunningFast(void);                                                         // Flat out, or starting up
bool QLIsStarting(void);                                                            // The RAM test : until the first frame
                                                                                    // interrupt is acknowledged
uint32_t QLLocalTime(void);                                                         // The time now, for the clock
#define QL_DRIVES           (4)                                                     // MDV1_ to MDV4_
bool QLMount(int drive,const char *path);                                           // A directory or .mdv image, "" none
const char *QLGetMount(int drive);
bool QLDriveInUse(int drive);                                                       // A file open on it
bool QLTypeText(const uint8_t *text,int count);                                     // Type (ql_type.c) : ASCII, $0A
bool QLIsTyping(void);                                                              // ENTER, $81-$85 F1-F5 ...
bool QLIsReady(void);                                                               // SuperBASIC waiting for a line
int QLScreenText(char *buffer,int size);                                            // The screen as text (ql_screen.c)

#define QL_START_ASK        (0)                                                     // The start mode : the QL waits for
#define QL_START_MONITOR    (1)                                                     // F1 or F2, or it is pressed
#define QL_START_TV         (2)
#define QL_PATH_MAX         (128)                                                   // (The storage's FS_MAXFILENAMESIZE)

typedef struct _QLConfig {                                                          // The settings (ql.cfg)
    bool js;                                                                        // The JS ROM, not Minerva
    int speed;                                                                      // QL_SPEED_...
    int memory;                                                                     // K of RAM
    int machine;                                                                    // QL_MACHINE_...
    int start;                                                                      // QL_START_...
    bool found;                                                                     // ql.cfg was there
    char drives[QL_DRIVES][QL_PATH_MAX + 1];                                        // What is in each, "" nothing
} QLCONFIG;

extern QLCONFIG qlConfig;
bool QLConfigLoad(void);                                                            // ql.cfg into qlConfig (ql_config.c)
bool QLConfigSave(void);                                                            // qlConfig, and the drives, to ql.cfg
void QLDriveMenuSetRoms(const uint8_t *minerva,const uint8_t *js);                  // The ROMs it can choose (NULL : -rom)
bool QLDriveMenuUpdate(void);                                                       // F12, F7, F8 : true if one is open
