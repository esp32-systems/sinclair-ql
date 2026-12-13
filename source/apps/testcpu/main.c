// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Tests the 68000 emulation on the board : a small program, in 64K of
//                  plain memory, which fills a 40 x 25 "screen" at $4000, shown as blocks,
//                  and the speed the core could run at.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The CPU runs at 7.5MHz, the QL's, in 68000 cycles (the 68008's slower bus comes with
//      the machine). The program is shown, disassembled, in the log as it starts.
//

#include "qlpc.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

static uint8_t *memory;                                                             // 64K, from the heap, repeating.

#define CPU_READ8(a)        (memory[(a) & 0xFFFF])
#define CPU_READ16(a)       ((memory[(a) & 0xFFFF] << 8) | memory[((a) + 1) & 0xFFFF])
#define CPU_WRITE8(a,d)     { memory[(a) & 0xFFFF] = (d); }
#define CPU_WRITE16(a,d)    { memory[(a) & 0xFFFF] = (d) >> 8;memory[((a) + 1) & 0xFFFF] = (d) & 0xFF; }
#include "cpu_execute.h"

#define CPU_HZ          (7500000)                                                   // The QL's 68008.
#define PROGRAM         (0x1000)
#define SCREEN          (0x4000)                                                    // The "screen", 40 x 25 bytes.
#define FRAMES          (0x3000)                                                    // A byte, counting passes
#define PASSES          (0x0010)                                                    // A long, counting them too
#define CELL            (24)                                                        // Each byte, as a block of pixels.

//
//      The program, at $1000 (the stack at $8000) :
//
//      1000  41F8 4000         start:  lea     ($4000).w,a0
//      1004  303C 03E7                 move.w  #999,d0
//      1008  1238 3000                 move.b  ($3000).w,d1        the pass, so the pattern moves
//      100C  10C1              loop:   move.b  d1,(a0)+
//      100E  5201                      addq.b  #1,d1
//      1010  51C8 FFFA                 dbf     d0,loop
//      1014  5238 3000                 addq.b  #1,($3000).w
//      1018  6104                      bsr.s   sub
//      101A  6000 FFE4                 bra     start
//      101E  48E7 C000         sub:    movem.l d0-d1,-(a7)
//      1022  2038 0010                 move.l  ($0010).w,d0        a long count of the passes,
//      1026  5280                      addq.l  #1,d0               and some arithmetic
//      1028  21C0 0010                 move.l  d0,($0010).w
//      102C  C0FC 0007                 mulu    #7,d0
//      1030  80FC 0003                 divu    #3,d0
//      1034  4CDF 0003                 movem.l (a7)+,d0-d1
//      1038  4E75                      rts
//
static const uint16_t program[] = {
    0x41F8,0x4000,0x303C,0x03E7,0x1238,0x3000,0x10C1,0x5201,0x51C8,0xFFFA,0x5238,0x3000,
    0x6104,0x6000,0xFFE4,0x48E7,0xC000,0x2038,0x0010,0x5280,0x21C0,0x0010,0xC0FC,0x0007,
    0x80FC,0x0003,0x4CDF,0x0003,0x4E75
};

static uint16_t _Read16(uint32_t a) {
    return CPU_READ16(a);
}

/**
 * @brief      Draw the screen bytes that have changed, as coloured blocks.
 */
static void DrawScreen(void) {
    static uint8_t shown[1000];
    static bool first = true;
    int x0 = (DSP_WIDTH - 40 * CELL) / 2,y0 = (DSP_HEIGHT - 25 * CELL) / 2;
    for (int i = 0;i < 1000;i++) {
        uint8_t c = memory[SCREEN + i];
        if (first || c != shown[i]) {
            shown[i] = c;
            uint32_t rgb = ((c & 0xE0) << 16) | ((c & 0x1C) << 11) | ((c & 0x03) << 6);   // RRRGGGBB
            DSPFillRect(x0 + (i % 40) * CELL,y0 + (i / 40) * CELL,CELL,CELL,rgb);
        }
    }
    first = false;
    DSPFlush(y0,25 * CELL);
}

static uint32_t _Long(uint32_t a) {
    return (memory[a] << 24) | (memory[a + 1] << 16) | (memory[a + 2] << 8) | memory[a + 3];
}

/**
 * @brief      Run the program at 7.5MHz, drawing the screen 50 times a second, and log the
 *             speed the CPU could run at (the cycles run for the time spent running them).
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    #ifndef RUNTIME
    memory = heap_caps_calloc(0x10000,1,MALLOC_CAP_INTERNAL);                       // Internal RAM : PSRAM is slower.
    #else
    memory = calloc(0x10000,1);
    #endif
    for (int i = 0;i < (int)(sizeof(program) / 2);i++) {
        memory[PROGRAM + i * 2] = program[i] >> 8;memory[PROGRAM + i * 2 + 1] = program[i] & 0xFF;
    }
    memory[2] = 0x80;                                                               // Reset : SSP $8000, PC $1000.
    memory[6] = PROGRAM >> 8;
    for (uint32_t a = PROGRAM;a < PROGRAM + sizeof(program);) {                     // The program, disassembled.
        char text[64];
        int n = CPUDisassemble(a,_Read16,text);
        LOG("%06X  %s",(unsigned)a,text);
        a += n;
    }
    CPUReset();
    uint64_t t0 = COMClockMicroseconds();                                           // Benchmark : 75 million cycles.
    uint64_t bench = 0;
    for (int i = 0;i < 10000;i++) bench += CPUExecute(7500);
    uint64_t t1 = COMClockMicroseconds();
    LOG("Benchmark : %u cycles in %u ms, %u.%u MHz",(unsigned)bench,(unsigned)((t1 - t0) / 1000),
        (unsigned)(bench / (t1 - t0)),(unsigned)((bench * 10 / (t1 - t0)) % 10));
    CPUReset();
    LOG("68000 running at $%06X, passes $%08X",(unsigned)cpu68k.pc,(unsigned)_Long(PASSES));

    uint32_t start = COMClock(),nextFrame = start,nextReport = start + 1000;
    uint64_t cyclesDone = 0,busyUs = 0,lastCycles = 0;
    while (COMAppRunning()) {
        uint32_t now = COMClock();
        uint64_t target = (uint64_t)(now - start) * (CPU_HZ / 1000);                // Where the CPU should be by now.
        if (target > cyclesDone + CPU_HZ / 10) cyclesDone = target - CPU_HZ / 10;    // (Not more than 1/10s behind.)
        if (cyclesDone < target) {
            uint64_t t0 = COMClockMicroseconds();
            while (cyclesDone < target) cyclesDone += CPUExecute(1000);
            busyUs += COMClockMicroseconds() - t0;
        }
        if (now >= nextFrame) {
            nextFrame = now + 20;
            DrawScreen();
        }
        if (now >= nextReport) {
            nextReport += 1000;
            uint64_t run = cpu68k.totalCycles - lastCycles;lastCycles = cpu68k.totalCycles;
            if (busyUs > 0) LOG("%u cycles a second, %u MHz possible, passes %u",(unsigned)run,
                                (unsigned)(run / busyUs),(unsigned)_Long(PASSES));
            busyUs = 0;
        }
        COMUpdate();
    }
    return 0;
}
