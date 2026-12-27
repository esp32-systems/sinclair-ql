// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_machine.c
//      Purpose :   The Sinclair QL : memory, the CPU, and running a scanline at a time.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The 68008 has 20 address lines, so the memory map is 1MB, repeated :
//
//          $00000-$0BFFF   ROM, 48K
//          $0C000-$0FFFF   The ROM cartridge port : the driver ROM (ql_driverrom.c)
//          $10000-$1FFFF   I/O (ql_io.c)
//          $20000-$3FFFF   RAM, 128K : the screens at $20000 and $28000
//          $40000-$FFFFF   Expansion RAM, 768K (or 512K, 256K, none : QLSetMemory())
//
//      It is 16 pages of 64K : each page is memory (a pointer for reading, and one for
//      writing, NULL for the ROM) or the I/O. The ROM and the 128K are in the board's
//      internal memory, the expansion in PSRAM.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ql_drive.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

static uint8_t *rom;                                                                // 64K : the ROM, then the cartridge
static uint8_t *ram;                                                                // 128K
static uint8_t *expansion;                                                          // 768K
static uint8_t *readPage[16],*writePage[16];                                        // Each 64K : memory, or NULL

#define SET_AFTER       (1700000000)                                                // A time before this isn't set
#define PAGE(a)         (((a) >> 16) & 15)
#define IO_PAGE         (1)
#define SCREEN_PAGE     (2)                                                         // $20000-$2FFFF : both screens

// *******************************************************************************************
//
//                                  The memory, as the CPU sees it
//
// *******************************************************************************************

static inline __attribute__((always_inline)) uint8_t _Read8(uint32_t a) {
    uint8_t *p = readPage[PAGE(a)];
    if (__builtin_expect(p != NULL,1)) return p[a & 0xFFFF];
    return QLIORead(a & 0xFFFFF);
}

static inline __attribute__((always_inline)) uint16_t _Read16(uint32_t a) {         // (Even addresses : never past the
    uint8_t *p = readPage[PAGE(a)];                                                 // end of a page.)
    if (__builtin_expect(p != NULL,1)) { p += a & 0xFFFF;return (p[0] << 8) | p[1]; }
    a &= 0xFFFFF;
    return (QLIORead(a) << 8) | QLIORead(a + 1);
}

static uint8_t _Peek8(uint32_t a) {                                                 // For the debugger : the I/O reads 0.
    uint8_t *p = readPage[PAGE(a)];
    return (p != NULL) ? p[a & 0xFFFF] : 0x00;
}

static inline __attribute__((always_inline)) void _Write8(uint32_t a,uint8_t d) {
    uint32_t page = PAGE(a);
    uint8_t *p = writePage[page];
    if (__builtin_expect(p != NULL,1)) {
        p[a & 0xFFFF] = d;
        if (page == SCREEN_PAGE) ZX8301_WRITTEN(a);
    } else if (page == IO_PAGE) {
        QLIOWrite(a & 0xFFFFF,d);
    }
}

static inline __attribute__((always_inline)) void _Write16(uint32_t a,uint16_t d) {
    uint32_t page = PAGE(a);
    uint8_t *p = writePage[page];
    if (__builtin_expect(p != NULL,1)) {
        p += a & 0xFFFF;p[0] = d >> 8;p[1] = d & 0xFF;
        if (page == SCREEN_PAGE) ZX8301_WRITTEN(a);
    } else if (page == IO_PAGE) {
        a &= 0xFFFFF;
        QLIOWrite(a,d >> 8);QLIOWrite(a + 1,d & 0xFF);
    }
}

#define CPU_READ8(a)        _Read8(a)
#define CPU_READ16(a)       _Read16(a)
#define CPU_WRITE8(a,d)     _Write8(a,d)
#define CPU_WRITE16(a,d)    _Write16(a,d)
#define CPU_PEEK8(a)        _Peek8(a)
#include "cpu_execute.h"

/**
 * @brief      Read or write as the CPU would (I/O too), for the control link : between
 *             frames, not while the CPU runs.
 */
uint8_t QLRead(uint32_t address) {
    return _Read8(address);
}

uint8_t QLPeek(uint32_t address) { return _Peek8(address); }

void QLWrite(uint32_t address,uint8_t data) {
    _Write8(address,data);
}

// *******************************************************************************************
//
//                                      Set up and run
//
// *******************************************************************************************

static int line,cyclesOver;                                                         // The line being run, cycles past it
static bool starting;                                                               // The ROM's RAM test : run flat out

/**
 * @brief      The ZX8302's interrupt line : the 68008's IPL1, so level 2.
 */
static void _Interrupt(bool on) {
    CPUSetIRQ(on ? 2 : 0);
}

/**
 * @brief      Memory : internal, or PSRAM if that is all there is.
 */
static uint8_t *_Allocate(uint32_t size,bool internal) {
    #ifndef RUNTIME
    uint8_t *p = internal ? heap_caps_malloc(size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : NULL;
    if (p == NULL) p = heap_caps_malloc(size,MALLOC_CAP_SPIRAM);
    return p;
    #else
    return malloc(size);
    #endif
}

//
//      The sizes of RAM : the QL's 128K alone, or with 256K, 512K or 768K of expansion.
//
bool QLMemoryIsSize(int size) { return size == 128 || size == 384 || size == 640 || size == 896; }

static int memory = QL_MEMORY_DEFAULT;                                              // K of RAM now,
static int nextMemory = QL_MEMORY_DEFAULT;                                          // and from the next reset

void QLSetMemory(int size) {
    if (QLMemoryIsSize(size)) nextMemory = size;
}

int QLGetMemory(void) { return memory; }
int QLGetNextMemory(void) { return nextMemory; }

/**
 * @brief      What is in each 64K page. With no memory there, it reads 0 and writes are
 *             lost : that is where the ROM's RAM test stops.
 */
static void _MapMemory(void) {
    memory = nextMemory;
    int end = 2 + memory / 64;                                                      // The page after the RAM
    for (int p = 0;p < 16;p++) {
        uint8_t *m = NULL;
        if (p == 0) m = rom;
        if (p == 2 || p == 3) m = ram + (p - 2) * 0x10000;
        if (p >= 4 && p < end) m = expansion + (p - 4) * 0x10000;
        readPage[p] = m;
        writePage[p] = (p == 0) ? NULL : m;
    }
}

/**
 * @brief      Get the machine's memory, and set up its parts. It is to be given its ROMs, and reset.
 *
 * @return     false if there is not the memory for it.
 */
bool QLInitialise(void) {
    rom = _Allocate(0x10000,true);
    ram = _Allocate(QL_RAM_SIZE,true);
    expansion = _Allocate(QL_EXPANSION_SIZE,false);
    if (rom == NULL || ram == NULL || expansion == NULL) return false;
    memset(rom,0,0x10000);
    memset(ram,0,QL_RAM_SIZE);
    memcpy(rom + QL_ROM_SIZE,qlDriverRom,qlDriverRomSize);
    _MapMemory();
    ZX8301Initialise(ram);
    ZX8302Initialise(_Interrupt,IPCLink,QLSerialSend,QLSerialBaud);
    IPCSoundInitialise();                                                           // The beeper is the sound.
    ZX8302SetClock(QLLocalTime());
    QLSetClock(7);
    return true;
}

static const uint8_t *roms[2];                                                      // Minerva and JS
static int nextRom = QL_ROM_MINERVA,romInUse = -1;                                  // From the next reset, and now

/**
 * @brief      Give it its ROMs, which must stay where they are.
 */
void QLSetROMs(const uint8_t *minerva,const uint8_t *js) {
    roms[QL_ROM_MINERVA] = minerva;roms[QL_ROM_JS] = js;
    romInUse = -1;
}

bool QLSetRom(int which) {
    if (roms[which] == NULL) return false;
    nextRom = which;
    return true;
}

void QLChooseRom(int which) { nextRom = which; }
int QLGetRom(void) { return nextRom; }

/**
 * @return     true if what was chosen isn't used until it is reset.
 */
bool QLIsResetNeeded(void) { return nextMemory != memory || nextRom != romInUse; }

/**
 * @brief      Reset the machine : the RAM is cleared, as at power on, and the ROM and the size of
 *             the RAM are those last chosen.
 */
void QLReset(void) {
    if (roms[nextRom] != NULL) memcpy(rom,roms[nextRom],QL_ROM_SIZE);
    romInUse = nextRom;
    _MapMemory();
    memset(ram,0,QL_RAM_SIZE);
    memset(expansion,0,QL_EXPANSION_SIZE);
    ZX8301Reset();
    ZX8302Reset();
    IPCReset();
    QLDeviceReset();
    QLKeyboardReset();
    QLTypeReset();
    line = cyclesOver = 0;
    starting = true;
    CPUReset();
    #ifdef CPU_DEBUGGER
    DBGAfterReset();                                                                // (That forgot the breakpoints.)
    #endif
}

/**
 * @brief      The 68008's clock : 68000 cycles in a frame. 7.5MHz is the QL's own : its 8 bit
 *             bus makes it QL_BUS_FACTOR slower than a 68000 (measured : the extra 4
 *             cycles each word, running SuperBASIC, with either ROM). The ZX8301's
 *             contention isn't counted. The others are a 68000 at that clock, with no bus
 *             or contention worked out.
 *
 * @param[in]  mhz   7 (which is 7.5), 10, 16 or 20
 */
static int clockSpeed = 7;
static int frameCycles;

void QLSetClock(int mhz) {
    if (!QLClockIsSpeed(mhz)) return;
    clockSpeed = mhz;
    frameCycles = (mhz == 7) ? (int)(QL_CPU_HZ / QL_BUS_FACTOR / QL_FRAME_HZ) : mhz * (1000000 / QL_FRAME_HZ);
    IPCSetStartPolls((QL_CPU_HZ + frameCycles - 1) / frameCycles);                  // The start key : 7.5 million cycles
}                                                                                   // after starting, at any speed.

int QLGetClock(void) { return clockSpeed; }
bool QLClockIsSpeed(int mhz) { return mhz == 7 || mhz == 10 || mhz == 16 || mhz == 20; }

/**
 * @brief      What answers the QL's F1 / F2 question. It is used at the next reset.
 */
static int startMode = QL_START_ASK;

void QLSetStart(int mode) {
    startMode = mode;
    IPCSetStartKey(mode == QL_START_MONITOR ? QL_KEY_F1 : mode == QL_START_TV ? QL_KEY_F2 : -1);
}

int QLGetStart(void) { return startMode; }

/**
 * @brief      Starting up, the ROM tests the RAM (896K takes seconds) with interrupts off,
 *             so until it first acknowledges a frame interrupt the QL runs flat out. That
 *             works for any ROM, with no patches.
 */
bool QLIsStarting(void) {
    return starting;
}

void QLStarted(void) {
    starting = false;
}

/**
 * @brief      Run a scanline : the ZX8301 draws it (if it is shown, and has changed), then
 *             the CPU runs a line's cycles. The frame interrupt is at the end of the lines
 *             shown.
 *
 * @return     true at the end of a frame.
 */
uint64_t qlTimeCPU,qlTimeVideo,qlTimeOther;

static bool _RunScanline(void) {
    uint64_t t0 = COMClockMicroseconds();
    #ifdef CPU_DEBUGGER
    if (line < ZX8301_LINES && !DBGIsShowing()) ZX8301DrawLine(line);               // (Not over the debugger.)
    #else
    if (line < ZX8301_LINES) ZX8301DrawLine(line);
    #endif
    uint64_t t1 = COMClockMicroseconds();
    int lineCycles = (int)((int64_t)frameCycles * (line + 1) / QL_FRAME_LINES -     // This line's share of the frame's
                           (int64_t)frameCycles * line / QL_FRAME_LINES);           // cycles.
    while (cyclesOver < lineCycles) cyclesOver += CPUExecute(lineCycles - cyclesOver);
    cyclesOver -= lineCycles;
    qlTimeVideo += t1 - t0;qlTimeCPU += COMClockMicroseconds() - t1;
    ZX8302Line();                                                                   // The serial transmitter
    if (++line == ZX8301_LINES) ZX8302Interrupt(ZX8302_INT_FRAME);
    if (line < QL_FRAME_LINES) return false;
    line = 0;
    ZX8301EndFrame();
    return true;
}

/**
 * @brief      Run a frame (a 50th of a second).
 *
 * @param[in]  draw  false : the lines written stay to be drawn in another.
 */
void QLRunFrame(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    ZX8301SkipDrawing(!draw);
    while (!_RunScanline()) {}
    const uint64_t t = COMClockMicroseconds();
    QLKeyboardUpdate();
    QLTypeUpdate();
    QLSerialUpdate();
    IPCSoundFrame();
    qlTimeOther += COMClockMicroseconds() - t;
}

/**
 * @brief      The debugger's lines about the QL.
 */
void QLGetDebugInfo(int item,const char **name,char *value) {
    switch (item) {
        case 0: *name = "LIN";sprintf(value,"%d",line);break;
        case 1: *name = "VID";sprintf(value,"%02X",ZX8301Control());break;
        case 2: *name = "RAM";sprintf(value,"%dK",memory);break;
        case 3: *name = "ROM";strcpy(value,nextRom == QL_ROM_JS ? "JS" : "MIN");break;
    }
}

// *******************************************************************************************
//
//                                          The clock
//
// *******************************************************************************************

/**
 * @brief      Days from the start of 1961 to a date.
 */
static uint32_t _DaysSince1961(int year,int month,int day) {
    static const int before[12] = { 0,31,59,90,120,151,181,212,243,273,304,334 };
    uint32_t days = 0;
    for (int y = 1961;y < year;y++) days += (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365;
    days += before[month - 1] + day - 1;
    if (month > 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) days++;
    return days;
}

/**
 * @brief      The time now, for the QL's clock : seconds since the start of 1961, local
 *             time. The board has no clock of its own, so if nothing has set its time it is a fixed date.
 */
uint32_t QLLocalTime(void) {
    time_t now = time(NULL);
    if (now >= SET_AFTER) {
        struct tm local = *localtime(&now);
        return _DaysSince1961(local.tm_year + 1900,local.tm_mon + 1,local.tm_mday) * 86400u +
               local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
    }
    return QLFixedTime();
}

/**
 * @brief      Noon, 13th December 2026.
 */
uint32_t QLFixedTime(void) { return _DaysSince1961(2026,12,13) * 86400u + 12 * 3600; }
