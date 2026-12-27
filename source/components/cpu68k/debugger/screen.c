// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      screen.c
//      Purpose :   68000 debugger : the screen, as a grid of characters.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A grid of GRID_WIDTH x GRID_HEIGHT characters (a 5 x 7 font in 6 x 8 cells), which platform.c shows. The rows and columns below are from 0, after a
//      blank row at the top and a blank column on the left (and there is a blank row at
//      the bottom, and a blank column on the right) :
//
//          Rows 0-17, columns 0-41     Disassembly from the code address : the address,
//                                      then the instruction from column 8 (34 characters
//                                      at most)
//          Rows 0-7, columns 43-65     D0-D7 and A0-A7
//          Rows 9-14, columns 43-65    PC and SR, USP, SSP ; the flags (T S, the
//                                      interrupt mask, X N Z V C) ; the cycles and the
//                                      breakpoint ; STOP or HALTED
//          Rows 15-17                  The machine's own
//          Rows 19-26                  Memory from the data address : the address, 8
//                                      words, 16 characters
//

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "cpu_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

#define CODE_LINES      (18)                                                        // Disassembly lines
#define CODE_WIDTH      (34)                                                        // Its text, at most
#define MEMORY_TOP      (19)                                                        // Memory rows
#define MEMORY_LINES    (8)
#define LEFT_MARGIN     (1)                                                         // A blank column each side,
#define TOP_MARGIN      (1)                                                         // and a blank row above and below.
#define REGISTERS       (43)                                                        // Where the registers start

DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];                                           // What is shown,
uint8_t dbgRowShift[GRID_HEIGHT];
static DBGCELL work[GRID_HEIGHT][GRID_WIDTH];                                       // and where the screen is drawn first : only
static uint8_t workShift[GRID_HEIGHT];                                              // the changes are copied.
const uint16_t dbgColours[5] = { 0x004,0x0F0,0x0FF,0xFF0,0xF00 };

/**
 * @brief      Put text in the grid. (Not inlined : GCC's array bounds check, -O2, then
 *             wrongly thinks it runs past the end of the strings.)
 */
static __attribute__((noinline)) void _Text(int col,int row,const char *text,int colour,int background) {
    row += TOP_MARGIN;
    for (col += LEFT_MARGIN;*text != '\0' && col < GRID_WIDTH - LEFT_MARGIN;text++,col++) {
        int c = (uint8_t)*text;
        if (c < 0x20 || c > 0x7F) c = '?';
        work[row][col].character = c;
        work[row][col].colours = (colour << 4) | background;
    }
}

/**
 * @brief      Put a hex number in the grid.
 */
static void _Hex(int col,int row,uint32_t value,int digits,int colour,int background) {
    char buffer[12];
    snprintf(buffer,sizeof(buffer),"%0*X",digits,(unsigned)value);
    _Text(col,row,buffer,colour,background);
}

/**
 * @brief      A register : its name, then its value.
 */
static void _Register(int col,int row,const char *name,uint32_t value,int digits) {
    _Text(col,row,name,DBG_ADDRESS,DBG_BACKGROUND);
    _Hex(col + strlen(name) + 1,row,value,digits,DBG_DATA,DBG_BACKGROUND);
}

/**
 * @brief      Lower case, but for hex numbers : after $ or &, or ending in h, or a segment before a colon.
 */
static void _LowerCase(char *p) {
    while (*p != '\0') {
        if (!isalnum((unsigned char)*p)) {
            const bool isHex = *p == '$' || *p == '&';
            p++;
            while (isHex && isxdigit((unsigned char)*p)) p++;
            continue;
        }
        char *end = p,*digits = p;
        while (isalnum((unsigned char)*end)) end++;
        while (isxdigit((unsigned char)*digits)) digits++;
        const bool isHex = (digits == end - 1 && *digits == 'h' && end - p > 2) || (digits == end && end - p == 4 && *end == ':');
        for (;p < end;p++) if (!isHex) *p = tolower((unsigned char)*p);
    }
}

static uint64_t frameStart = 0;                                                     // The cycle count when this frame began

/**
 * @brief      The machine calls this when each frame begins.
 */
void DBGNewFrame(void) { frameStart = cpu68k.totalCycles; }

static void _Cycles(int col,int row) {                                              // Since then (a reset can put the count back)
    char buffer[12];
    const uint64_t now = cpu68k.totalCycles;
    snprintf(buffer,sizeof(buffer),"%u",(unsigned)(now < frameStart ? now : now - frameStart));
    _Text(col,row,buffer,DBG_DATA,DBG_BACKGROUND);
}

/**
 * @brief      Fill the grid with the debugger screen.
 */
void DBGDrawScreen(void) {
    for (int row = 0;row < GRID_HEIGHT;row++) {
        workShift[row] = 0;
        for (int col = 0;col < GRID_WIDTH;col++) {
            work[row][col].character = ' ';
            work[row][col].colours = DBG_BACKGROUND;
        }
    }

    char buffer[96];
    uint32_t a = dbg.codeAddress;                                                   // Disassembly
    for (int row = 0;row < CODE_LINES;row++) {
        bool isPC = (a == cpu68k.pc);
        _Hex(0,row,a,6,isPC ? DBG_HIGHLIGHT : DBG_ADDRESS,((int32_t)a == dbg.breakpoint) ? DBG_BREAKPOINT : DBG_BACKGROUND);
        int size = DBGDisassemble(a,buffer);
        _LowerCase(buffer);
        buffer[CODE_WIDTH] = '\0';
        _Text(8,row,buffer,isPC ? DBG_HIGHLIGHT : DBG_DATA,DBG_BACKGROUND);
        a = (a + size) & 0xFFFFFF;
    }

    for (int i = 0;i < 8;i++) {                                                     // D0-D7, A0-A7
        char name[3] = { 'D',(char)('0' + i),'\0' };
        _Register(REGISTERS,i,name,cpu68k.r[i],8);
        name[0] = 'A';
        _Register(REGISTERS + 12,i,name,cpu68k.r[8 + i],8);
    }
    _Register(REGISTERS,9,"PC",cpu68k.pc,6);
    _Register(REGISTERS + 12,9,"SR",CPUGetSR(),4);
    _Register(REGISTERS,10,"USP",CPUGetUSP(),8);
    _Register(REGISTERS,11,"SSP",CPUGetSSP(),8);
    uint32_t sr = CPUGetSR();                                                       // The flags : a letter if set.
    snprintf(buffer,sizeof(buffer),"%c %c I%d %c %c %c %c %c",(sr & CPU_SR_T) ? 'T' : '-',(sr & CPU_SR_S) ? 'S' : '-',
             (int)((sr >> 8) & 7),(sr & CPU_SR_X) ? 'X' : '-',(sr & CPU_SR_N) ? 'N' : '-',(sr & CPU_SR_Z) ? 'Z' : '-',
             (sr & CPU_SR_V) ? 'V' : '-',(sr & CPU_SR_C) ? 'C' : '-');
    _Text(REGISTERS,12,"F",DBG_ADDRESS,DBG_BACKGROUND);
    _Text(REGISTERS + 3,12,buffer,DBG_DATA,DBG_BACKGROUND);
    _Text(REGISTERS,13,"CY",DBG_ADDRESS,DBG_BACKGROUND);
    _Cycles(REGISTERS + 3,13);
    _Text(REGISTERS + 12,13,"BP",DBG_ADDRESS,DBG_BACKGROUND);                        // The breakpoint, if there is one.
    if (dbg.breakpoint >= 0) _Hex(REGISTERS + 15,13,dbg.breakpoint,6,DBG_DATA,DBG_BACKGROUND);
    else _Text(REGISTERS + 15,13,"------",DBG_DATA,DBG_BACKGROUND);
    if (cpu68k.halted) _Text(REGISTERS,14,"HALTED",DBG_BREAKPOINT,DBG_BACKGROUND);
    else if (cpu68k.stopped) _Text(REGISTERS,14,"STOP",DBG_HIGHLIGHT,DBG_BACKGROUND);

    for (int i = 0;i < 6 && dbgInfo != NULL;i++) {                                  // The machine's own : 2 columns of 3
        const char *name = "";
        buffer[0] = '\0';
        dbgInfo(i,&name,buffer);
        const int column = REGISTERS + (i / 3) * 12;
        _Text(column,15 + i % 3,name,DBG_ADDRESS,DBG_BACKGROUND);
        _Text(column + 4,15 + i % 3,buffer,DBG_DATA,DBG_BACKGROUND);
    }

    a = dbg.dataAddress;                                                            // Memory : 8 words, then as text.
    for (int row = MEMORY_TOP;row < MEMORY_TOP + MEMORY_LINES;row++) {
        _Hex(0,row,a,6,DBG_ADDRESS,DBG_BACKGROUND);
        for (int i = 0;i < 16;i++) {
            uint8_t c = dbgPeek((a + i) & 0xFFFFFF);
            _Hex(8 + (i >> 1) * 5 + (i & 1) * 2,row,c,2,DBG_DATA,DBG_BACKGROUND);
            char ch[2] = { (char)((c >= 0x20 && c < 0x7F) ? c : '.'),'\0' };
            _Text(49 + i,row,ch,DBG_DATA,DBG_BACKGROUND);
        }
        a = (a + 16) & 0xFFFFFF;
    }

    for (int row = 0;row < GRID_HEIGHT;row++) {                                     // Copy the changes to the screen.
        dbgRowShift[row] = workShift[row];
        for (int col = 0;col < GRID_WIDTH;col++) {
            if (work[row][col].character != dbgGrid[row][col].character ||
                        work[row][col].colours != dbgGrid[row][col].colours) dbgGrid[row][col] = work[row][col];
        }
    }
}
