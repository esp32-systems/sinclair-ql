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
//          $0C000-$0FFFF   The ROM cartridge port (empty : reads 0)
//          $10000-$1FFFF   I/O (ql_io.c)
//          $20000-$3FFFF   RAM, 128K : the screens at $20000 and $28000
//          $40000-$FFFFF   Expansion RAM, 768K (or 512K, 256K, none : QLSetMemory())
//
//      It is 16 pages of 64K : each page is memory (a pointer for reading, and one for
//      writing, NULL for the ROM) or the I/O. The ROM and the 128K are in the board's
//      internal memory, the expansion in PSRAM.
//

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ql_drive.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

static uint8_t *rom;                                                                // 64K : the ROM, then the cartridge
static uint8_t *ram;                                                                // 128K
static uint8_t *expansion;                                                          // 768K
static uint8_t *readPage[16],*writePage[16];                                        // Each 64K : memory, or NULL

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
static const int memorySizes[] = { 128,384,640,896 };
#define MEMORY_SIZES    ((int)(sizeof(memorySizes) / sizeof(memorySizes[0])))

static int memory = QL_MEMORY_DEFAULT;                                              // K of RAM now,
static int nextMemory = QL_MEMORY_DEFAULT;                                          // and from the next reset

bool QLMemoryIsSize(int size) {
    for (int i = 0;i < MEMORY_SIZES;i++) if (memorySizes[i] == size) return true;
    return false;
}

int QLMemoryStep(int size,int step) {
    int n = 0;
    for (int i = 0;i < MEMORY_SIZES;i++) if (memorySizes[i] == size) n = i;
    return memorySizes[(n + MEMORY_SIZES + step) % MEMORY_SIZES];
}

void QLSetMemory(int size) {
    if (QLMemoryIsSize(size)) nextMemory = size;
}

int QLGetMemory(void) {
    return memory;
}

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
 * @brief      Set up the machine, and reset it.
 *
 * @param[in]  romImage  The 48K ROM
 *
 * @return     false if there is not the memory for it.
 */
bool QLInitialise(const uint8_t *romImage) {
    rom = _Allocate(0x10000,true);
    ram = _Allocate(QL_RAM_SIZE,true);
    expansion = _Allocate(QL_EXPANSION_SIZE,false);
    if (rom == NULL || ram == NULL || expansion == NULL) return false;
    memset(rom,0,0x10000);
    memset(ram,0,QL_RAM_SIZE);
    memcpy(rom,romImage,QL_ROM_SIZE);
    ZX8301Initialise(ram);
    ZX8302Initialise(_Interrupt,IPCLink,QLSerialSend,QLSerialBaud);
    IPCSoundInitialise();                                                           // The beeper is the sound.
    ZX8302SetClock(QLLocalTime());
    QLReset();
    return true;
}

/**
 * @brief      Change the ROM (the drive menu), and reset.
 *
 * @param[in]  romImage  The 48K ROM
 */
void QLSetRom(const uint8_t *romImage) {
    memcpy(rom,romImage,QL_ROM_SIZE);
    QLReset();
}

/**
 * @brief      A ROM in the cartridge port ($C000-$FFFF) : the driver ROM. QDOS starts it
 *             at the next reset.
 *
 * @param[in]  data  The ROM
 * @param[in]  size  Its size (16K at most)
 */
void QLSetCartridge(const uint8_t *data,uint32_t size) {
    memset(rom + 0xC000,0,0x4000);
    memcpy(rom + 0xC000,data,size < 0x4000 ? size : 0x4000);
}

/**
 * @brief      Reset the machine : the RAM is cleared, as at power on, and is the size last
 *             chosen.
 */
void QLReset(void) {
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
}

/**
 * @brief      The speed : 68000 cycles in a frame. 7.5MHz is the QL's own : its 8 bit
 *             bus makes it QL_BUS_FACTOR slower than a 68000 (measured : the extra 4
 *             cycles each word, running SuperBASIC, with either ROM). The ZX8301's
 *             contention isn't counted. The other speeds are a 68000 at that clock, with
 *             no bus or contention worked out. Unlimited runs 7.5MHz's 68000 cycles each
 *             frame, the frames one after another.
 */
static const char *speedNames[QL_SPEEDS] = { "7.5","10","16","20","unlimited" };
static int speed = QL_SPEED_7_5;
static int frameCycles = (int)(QL_CPU_HZ / QL_BUS_FACTOR / QL_FRAME_HZ);

void QLSetSpeed(int s) {
    static const int hz[QL_SPEEDS] = { QL_CPU_HZ,10000000,16000000,20000000,QL_CPU_HZ };
    if (s < 0 || s >= QL_SPEEDS) return;
    speed = s;
    frameCycles = hz[s] / QL_FRAME_HZ;
    if (s == QL_SPEED_7_5) frameCycles = (int)(QL_CPU_HZ / QL_BUS_FACTOR / QL_FRAME_HZ);
    IPCSetStartPolls((QL_CPU_HZ + frameCycles - 1) / frameCycles);                  // The start key : 7.5 million cycles
}                                                                                   // after starting, at any speed.

int QLGetSpeed(void) { return speed; }
bool QLIsFast(void) { return speed == QL_SPEED_UNLIMITED; }
const char *QLSpeedName(int s) { return (s >= 0 && s < QL_SPEEDS) ? speedNames[s] : "?"; }

int QLSpeedFromName(const char *name) {
    for (int s = 0;s < QL_SPEEDS;s++) if (strcmp(name,speedNames[s]) == 0) return s;
    return -1;
}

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

bool QLIsRunningFast(void) {
    return speed == QL_SPEED_UNLIMITED || starting;
}

/**
 * @brief      Run a scanline : the ZX8301 draws it (if it is shown, and has changed), then
 *             the CPU runs a line's cycles. The frame interrupt is at the end of the lines
 *             shown.
 *
 * @return     true at the end of a frame.
 */
uint64_t qlTimeCPU,qlTimeVideo;

bool QLRunScanline(void) {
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
 * @brief      Run a frame (a 50th of a second). Flat out, it is only drawn every 50th of
 *             a second.
 */
void QLRunFrame(void) {
    static uint32_t lastDrawn = 0;
    bool draw = !QLIsRunningFast() || COMClock() - lastDrawn >= 20;
    if (draw) lastDrawn = COMClock();
    ZX8301SkipDrawing(!draw);
    while (!QLRunScanline()) {}
    QLKeyboardUpdate();
    QLTypeUpdate();
    QLSerialUpdate();
    IPCSoundFrame();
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
 *             time. On the PC, its clock ; the board has none, so a fixed date (until the
 *             control link sets it).
 */
uint32_t QLLocalTime(void) {
    #ifdef RUNTIME
    time_t now = time(NULL);
    struct tm local = *localtime(&now);
    return _DaysSince1961(local.tm_year + 1900,local.tm_mon + 1,local.tm_mday) * 86400u +
           local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
    #else
    return _DaysSince1961(2026,12,13) * 86400u + 12 * 3600;                         // Noon, 13th December 2026.
    #endif
}
