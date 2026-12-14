// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Sinclair QL.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the QL in real time, a frame every 50th of a second. Minerva is the ROM, or JS
//      with -js. In the runtime, these options can be given too (as make run ARGS="...") :
//
//          -js                 Start with the JS ROM
//          -rom <file>         The ROM (a file on the PC, 48K) instead of the ones built in
//          -fast               Run flat out
//          -monitor            Answer the start up question with F1 (monitor)
//          -tv                 Answer it with F2 (TV). Without either, it waits for a key.
//          -mdv1 <name> ...    What is in MDV1_ (to -mdv8) : a directory on the storage, or
//                              an MDV image (.mdv). MDV1_ is "default" (or "boot.mdv") if
//                              there is one.
//

#include "qlpc.h"
#include "cpu_module.h"
#include "ql_module.h"
#include <string.h>
#include <stdlib.h>

extern const uint8_t minervaRom[],jsRom[];                                          // minerva_rom.c, js_rom.c : made from
extern const uint32_t minervaRom_size,jsRom_size;                                   // the ROMs in documents/
extern const uint8_t driverRom[];                                                   // driver_rom.c : source/rom/driver.asm
extern const uint32_t driverRom_size;

#define FRAME_US        (20000)                                                     // 50 frames a second

static const char *romFile = NULL;
static bool useJS = false,fastOption = false;
static int startKey = -1;                                                           // F1 or F2 for the start up question
static const char *mounts[QL_DRIVES];                                               // -mdv1 ... -mdv8

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-js") == 0) useJS = true;
        if (strcmp(option,"-fast") == 0) fastOption = true;
        if (strcmp(option,"-monitor") == 0) startKey = QL_KEY_F1;
        if (strcmp(option,"-tv") == 0) startKey = QL_KEY_F2;
        if (value != NULL && strcmp(option,"-rom") == 0) romFile = value;
        if (value != NULL && strncmp(option,"-mdv",4) == 0 && option[4] >= '1' && option[4] <= '8' && option[5] == '\0') {
            mounts[option[4] - '1'] = value;
        }
    }
}

/**
 * @brief      Read -rom's file.
 *
 * @return     The ROM (48K, to be freed), or NULL to use one built in.
 */
static uint8_t *_ReadRom(void) {
    if (romFile == NULL) return NULL;
    uint8_t *rom = malloc(QL_ROM_SIZE);
    bool ok = false;
    FILE *f = fopen(romFile,"rb");
    if (rom != NULL && f != NULL) ok = fread(rom,1,QL_ROM_SIZE,f) == QL_ROM_SIZE && fgetc(f) == EOF;
    if (f != NULL) fclose(f);
    if (!ok) { LOG("%s is not a 48K ROM",romFile);free(rom);return NULL; }
    LOG("ROM : %s",romFile);
    return rom;
}

/**
 * @brief      Run the QL.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    _Options();
    uint8_t *rom = _ReadRom();
    const uint8_t *builtIn = useJS ? jsRom : minervaRom;
    bool ok = (rom != NULL) ? QLInitialise(rom) :
              ((useJS ? jsRom_size : minervaRom_size) == QL_ROM_SIZE && QLInitialise(builtIn));
    free(rom);                                                                      // (It is copied.)
    if (!ok) {
        LOG("Cannot start the QL");
        while (COMAppRunning()) COMUpdate();
        return 1;
    }
    QLSetCartridge(driverRom,driverRom_size);                                       // The drives
    if (mounts[0] == NULL && !QLMount(0,"default")) {                               // MDV1_ : default, or boot.mdv
        int32_t h = FSOpen("boot.mdv");
        if (h >= 0) { FSClose(h);QLMount(0,"boot.mdv"); }
    }
    for (int d = 0;d < QL_DRIVES;d++) {
        if (mounts[d] != NULL && !QLMount(d,mounts[d])) LOG("MDV%d_ : %s is not there",d + 1,mounts[d]);
    }
    for (int d = 0;d < QL_DRIVES;d++) if (QLGetMount(d)[0] != '\0') LOG("MDV%d_ : %s",d + 1,QLGetMount(d));
    QLSetFast(fastOption);
    IPCSetStartKey(startKey);                                                       // F1 or F2 (-1, none) when starting
    LOG("QL running at $%06X, the %s ROM",(unsigned)cpu68k.pc,romFile != NULL ? romFile : (useJS ? "JS" : "Minerva"));
    uint64_t next = COMClockMicroseconds(),busy = 0,cycles = cpu68k.totalCycles,timed = next;
    uint32_t frames = 0;
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        uint64_t now = COMClockMicroseconds();
        if (QLIsRunningFast()) next = now;                                                 // Flat out : no waiting.
        if (now >= next && !CTLIsPaused()) {
            if (now - next > 10 * FRAME_US) next = now;                             // Too far behind : catch up.
            next += FRAME_US;
            QLRunFrame();
            busy += COMClockMicroseconds() - now;
            if (++frames == 250) {                                                  // Every 5 seconds, how busy.
                uint64_t all = COMClockMicroseconds() - timed;                      // (Flat out, more than 5 seconds.)
                uint64_t mhz10 = (cpu68k.totalCycles - cycles) * 10 / all;          // The 68000's cycles a second
                LOG("%u%% of the time running the QL (CPU %u%%, ZX8301 %u%%), the CPU at %u.%uMHz, %uK of on chip memory free",
                    (unsigned)(busy * 100 / all),(unsigned)(qlTimeCPU * 100 / all),(unsigned)(qlTimeVideo * 100 / all),
                    (unsigned)(mhz10 / 10),(unsigned)(mhz10 % 10),(unsigned)(COMGetFreeSystemMemory() / 1024));
                cycles = cpu68k.totalCycles;timed = COMClockMicroseconds();
                frames = 0;busy = 0;qlTimeCPU = qlTimeVideo = 0;
            }
        }
        COMUpdate();
    }
    return 0;
}
