// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Sinclair QL emulator
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the QL in real time, a frame (a 50th of a second) at a time. Scroll Lock stops it, in the
//      debugger (the runtime's -debug starts it stopped), and Print Screen opens the menu. In the runtime
//      the options in help.txt can be given.
//

#include "qlpc.h"
#include "cpu_module.h"
#include "ql_module.h"
#include "input.h"
#include "menu.h"
#include "roms_module.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

//
//      Where the usual directories and boot.mdv are : on the board, in the computer's own directory.
//
#ifdef RUNTIME
#define HOME            ""
#else
#define HOME            "software/sinclair-ql/"
#endif

static ROMFILE romFiles[] = {                                                       // In /systems/roms/sinclair-ql
    { "minerva.rom",QL_ROM_SIZE,NULL },                                             // (As QL_ROM_MINERVA,
    { "js.rom",QL_ROM_SIZE,NULL },                                                  // QL_ROM_JS : one of them is enough.)
    { "toolkit2.rom",0x4000,NULL }
};
#define TOOLKIT         (2)

static const char *mounts[QL_DRIVES];                                               // -mdv1 to -mdv4, -win1, and -load
static const char *typeOption = NULL,*screenshot = NULL,*dumpFile = NULL;
#ifdef RUNTIME
static const char *romOption = NULL;
#endif
static int framesOption = 0,speedOption = -1,romWanted = -1;

/**
 * @brief      Read the command line (the runtime's ; the board has none), over the settings.
 */
static void _Options(void) {
    bool loading = false;
    int start = -1;
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-minerva") == 0) romWanted = QL_ROM_MINERVA;
        if (strcmp(option,"-js") == 0) romWanted = QL_ROM_JS;
        if (strcmp(option,"-ask") == 0) start = QL_START_ASK;
        if (strcmp(option,"-monitor") == 0) start = QL_START_MONITOR;
        if (strcmp(option,"-tv") == 0) start = QL_START_TV;
        if (value == NULL) continue;
        if (strcmp(option,"-load") == 0) { mounts[0] = value;loading = true; }
        for (int d = 0;d < QL_DRIVES;d++) if (option[0] == '-' && strcasecmp(option + 1,QLDriveName(d)) == 0) mounts[d] = value;
        if (strcmp(option,"-type") == 0) { typeOption = value;loading = true; }
        if (strcmp(option,"-speed") == 0) speedOption = (strcasecmp(value,"max") == 0) ? 0 : atoi(value);
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        #ifdef RUNTIME
        if (strcmp(option,"-rom") == 0) romOption = value;
        #endif
        if (strcmp(option,"-cpu") == 0) {
            if (QLClockIsSpeed(atoi(value))) QLSetClock(atoi(value)); else LOG("-cpu : 7.5, 10, 16 or 20");
        }
        if (strcmp(option,"-memory") == 0) {
            if (QLMemoryIsSize(atoi(value))) QLSetMemory(atoi(value)); else LOG("-memory : 128, 384, 640 or 896");
        }
    }
    if (start < 0 && loading && QLGetStart() == QL_START_ASK) start = QL_START_MONITOR;
    if (start >= 0) QLSetStart(start);
}

/**
 * @brief      What is in the drives. The settings' are in already, and the command line's come after.
 *             With neither, MDV1_ is the directory "default", or "boot.mdv", if there is one, and WIN1_ the directory "win1".
 */
static void _FillDrives(bool settings) {
    if (!settings && mounts[0] == NULL && !QLMount(0,HOME "default")) {
        const int32_t h = STGIsAvailable() ? FSOpenMode("/" HOME "boot.mdv",FSMODE_READ) : -1;
        if (h >= 0) { FSClose(h);QLMount(0,HOME "boot.mdv"); }
    }
    if (!settings && mounts[QL_WIN1] == NULL) QLMount(QL_WIN1,HOME "win1");
    for (int d = 0;d < QL_DRIVES;d++) {
        if (mounts[d] != NULL && !QLMount(d,mounts[d])) LOG("%s_ : %s isn't there",QLDriveName(d),mounts[d]);
        if (QLGetMount(d)[0] != '\0') LOG("%s_ : %s",QLDriveName(d),QLGetMount(d));
    }
}

/**
 * @brief      What -type is given, with \\n as ENTER.
 */
static void _Type(void) {
    static uint8_t text[1024];
    unsigned n = 0;
    for (const char *p = typeOption;*p != '\0' && n < sizeof(text);p++) {
        if (p[0] == '\\' && p[1] == 'n') { text[n++] = '\n';p++; } else text[n++] = *p;
    }
    if (!QLTypeText(text,n)) LOG("The QL can't type that");
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(screenshot,"wb");
    if (f == NULL) { LOG("Can't write %s",screenshot);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Save memory, for -dump : the RAM, and a line of text about the rest.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = QL_RAM_START;a < QL_RAM_START + QLGetMemory() * 1024;a++) fputc(QLRead(a),f);
    for (int i = 0;i < 16;i++) fprintf(f,"%08X ",(unsigned)cpu68k.r[i]);
    fprintf(f,"%06X %04X %08X %08X display %02X sound %d cycles %llu\n",(unsigned)cpu68k.pc,CPUGetSR(),(unsigned)CPUGetUSP(),
            (unsigned)CPUGetSSP(),ZX8301Control(),IPCSoundPlaying(),(unsigned long long)cpu68k.totalCycles);
    return fclose(f) == 0;
}

#ifdef RUNTIME
/**
 * @brief      -rom : another ROM, a file on the PC, in place of the one chosen.
 */
static bool _OtherROM(ROMFILE *rom) {
    FILE *f = fopen(romOption,"rb");
    uint8_t *data = malloc(QL_ROM_SIZE);
    const bool ok = f != NULL && data != NULL && fread(data,1,QL_ROM_SIZE,f) == QL_ROM_SIZE && fgetc(f) == EOF;
    if (f != NULL) fclose(f);
    if (!ok) { LOG("%s is not a 48K ROM",romOption);free(data);return false; }
    rom->data = data;
    return true;
}
#endif

/**
 * @brief      Get its ROMs, from the storage. It starts with whichever of Minerva and JS is there, but if
 *             neither is it waits for the one chosen. It can do without Toolkit II.
 *
 * @return     false if it never will be there, or it is being closed.
 */
static bool _LoadROMs(void) {
    int rom = (romWanted >= 0) ? romWanted : QLGetRom();
    #ifdef RUNTIME
    if (romOption != NULL) _OtherROM(&romFiles[rom]);
    #endif
    for (int i = 0;i <= TOOLKIT;i++) ROMLoadOptional("sinclair-ql",&romFiles[i]);
    if (romFiles[rom].data == NULL && romFiles[1 - rom].data != NULL) {
        LOG("There is no %s : using %s",romFiles[rom].name,romFiles[1 - rom].name);
        rom = 1 - rom;
    }
    ROMFILE needed[] = { romFiles[rom],{ NULL,0,NULL } };
    CTLSetWaiting(true);
    if (!ROMLoad("sinclair-ql",needed,CTLUpdate)) return false;
    CTLSetWaiting(false);
    romFiles[rom] = needed[0];
    for (int i = 0;i <= TOOLKIT;i++) ROMLoadOptional("sinclair-ql",&romFiles[i]);            // (They may have come meanwhile.)
    QLSetROMs(romFiles[QL_ROM_MINERVA].data,romFiles[QL_ROM_JS].data);
    QLSetRom(rom);
    if (romFiles[TOOLKIT].data != NULL) QLSetToolkit(romFiles[TOOLKIT].data,romFiles[TOOLKIT].size);
    else LOG("There is no %s : Toolkit II's commands won't work",romFiles[TOOLKIT].name);
    return true;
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
    if (!QLInitialise()) { LOG("There isn't enough memory");return 1; }
    const bool settings = SETLoad();
    _Options();
    if (!_LoadROMs()) return 1;
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    if (speedOption >= 0) QLSetSpeed(speedOption);
    if (framesOption > 0) QLUseFrameClock();                                        // (Every run is then the same.)
    _FillDrives(settings);
    QLReset();
    #ifdef CPU_DEBUGGER
    DBGSetMachine(QLPeek,QLGetDebugInfo,QLReset);
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    LOG("Sinclair QL : Print Screen the menu, Scroll Lock the debugger");
    QLStartClock();
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from control.py
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the QL is stopped
        INPUpdate();
        const int next = QLGetFrameCount() + 1;
        if (framesOption > 0 && next >= framesOption) QLDrawNextFrame();
        if (typeOption != NULL && QLIsReady()) { _Type();typeOption = NULL; }
        const bool frame = QLUpdate();
        if (frame && framesOption > 0 && next >= framesOption) break;
        COMUpdate();
    }
    if (screenshot != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
