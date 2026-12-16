// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_disassemble.c
//      Purpose :   68000 disassembler, from each handler's format (scripts/generate.py).
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"
#include <stdarg.h>

typedef struct _Disassembly {
    uint32_t start;                                                                 // The instruction's address
    uint32_t next;                                                                  // The next word to read
    uint16_t op;                                                                    // The opcode
    uint16_t mask;                                                                  // MOVEM's register mask
    uint16_t (*read16)(uint32_t);
    char *out;                                                                      // Where the text goes
} DISASSEMBLY;

static uint32_t _Word(DISASSEMBLY *d) {
    uint32_t w = d->read16(d->next & 0xFFFFFF);
    d->next += 2;
    return w;
}

static void _Out(DISASSEMBLY *d,const char *format,...) {
    va_list args;
    va_start(args,format);
    d->out += vsprintf(d->out,format,args);
    va_end(args);
}

static void _Signed(DISASSEMBLY *d,int32_t n) {                                     // -$12 or $12
    if (n < 0) _Out(d,"-$%X",(unsigned)-n); else _Out(d,"$%X",(unsigned)n);
}

static void _Immediate(DISASSEMBLY *d,char size) {
    if (size == 'b') _Out(d,"#$%02X",_Word(d) & 0xFF);
    if (size == 'w') _Out(d,"#$%04X",_Word(d));
    if (size == 'l') { uint32_t h = _Word(d);_Out(d,"#$%08X",(h << 16) | _Word(d)); }
}

//
//      (d8,An,Xn) and (d8,PC,Xn) : the extension word gives the index register, its size,
//      and the displacement.
//
static void _Indexed(DISASSEMBLY *d,int reg) {
    uint32_t base = d->next,ext = _Word(d);
    _Out(d,"(");
    if (reg < 0) _Out(d,"$%06X,PC",(base + (int8_t)ext) & 0xFFFFFF); else { _Signed(d,(int8_t)ext);_Out(d,",A%d",reg); }
    _Out(d,",%c%d.%c)",(ext & 0x8000) ? 'A' : 'D',(ext >> 12) & 7,(ext & 0x0800) ? 'L' : 'W');
}

static void _EffectiveAddress(DISASSEMBLY *d,int mode,int reg,char size) {
    uint32_t base;
    switch (mode) {
        case 0: _Out(d,"D%d",reg);break;
        case 1: _Out(d,"A%d",reg);break;
        case 2: _Out(d,"(A%d)",reg);break;
        case 3: _Out(d,"(A%d)+",reg);break;
        case 4: _Out(d,"-(A%d)",reg);break;
        case 5: _Out(d,"(");_Signed(d,(int16_t)_Word(d));_Out(d,",A%d)",reg);break;
        case 6: _Indexed(d,reg);break;
        case 7:
            switch (reg) {
                case 0: _Out(d,"($%04X).W",_Word(d));break;
                case 1: base = _Word(d);_Out(d,"($%08X).L",(base << 16) | _Word(d));break;
                case 2: base = d->next;_Out(d,"($%06X,PC)",(base + (int16_t)_Word(d)) & 0xFFFFFF);break;
                case 3: _Indexed(d,-1);break;
                case 4: _Immediate(d,size);break;
            }
            break;
    }
}

//
//      MOVEM's registers, as D0-D3/A0/A6. Reversed (-(An)) has bit 0 as A7.
//
static void _RegisterList(DISASSEMBLY *d,bool reversed) {
    uint16_t mask = d->mask;
    if (reversed) {
        uint16_t r = 0;
        for (int i = 0;i < 16;i++) if (mask & (1 << i)) r |= 0x8000 >> i;
        mask = r;
    }
    bool first = true;
    for (int i = 0;i < 16;i++) {
        if (!(mask & (1 << i))) continue;
        int end = i;                                                                // A run, not across D7/A0
        while (end < 15 && end != 7 && (mask & (1 << (end + 1)))) end++;
        _Out(d,"%s%c%d",first ? "" : "/",(i < 8) ? 'D' : 'A',i & 7);
        if (end != i) _Out(d,"-%c%d",(end < 8) ? 'D' : 'A',end & 7);
        first = false;
        i = end;
    }
    if (first) _Out(d,"#0");                                                        // (None.)
}

/**
 * @brief      Disassemble one instruction. Mnemonics are in lower case, registers in upper
 *             case. Branches and PC relative addresses are shown as the address they go to.
 *             An illegal opcode is shown as dc.w.
 *
 * @param[in]  address  Where it is
 * @param[in]  read16   Reads a word of memory (with no side effects)
 * @param      buffer   The text (at least 64 characters)
 *
 * @return     The instruction's length, in bytes.
 */
int CPUDisassemble(uint32_t address,uint16_t (*read16)(uint32_t),char *buffer) {
    CPUInitialiseDecoder();
    DISASSEMBLY d = { .start = address,.next = address,.read16 = read16,.out = buffer };
    d.op = _Word(&d);
    uint16_t handler = cpuDecode[d.op];
    if (handler == 0) {
        sprintf(buffer,"dc.w $%04X",d.op);
        return 2;
    }
    int y = d.op & 7,x = (d.op >> 9) & 7;
    for (const char *f = cpuFormats[cpuHandlerFormats[handler]];*f != '\0';f++) {
        if (*f != '%') { *d.out++ = *f;continue; }
        char kind = f[1],p = f[2];
        f += 2;
        switch (kind) {
            case 'D':   _Out(&d,"D%d",(p == 'y') ? y : x);break;
            case 'A':   _Out(&d,"A%d",(p == 'y') ? y : x);break;
            case '-':   _Out(&d,"-(A%d)",(p == 'y') ? y : x);break;
            case '+':   _Out(&d,"(A%d)+",(p == 'y') ? y : x);break;
            case 'P':   _EffectiveAddress(&d,5,y,'w');break;
            case 'E':   _EffectiveAddress(&d,(d.op >> 3) & 7,y,p);break;
            case 'F':   _EffectiveAddress(&d,(d.op >> 6) & 7,x,p);break;
            case 'I':   _Immediate(&d,p);break;
            case 'q':   _Out(&d,"#%d",(x == 0) ? 8 : x);break;
            case 'Q':   _Out(&d,"#$%02X",d.op & 0xFF);break;
            case 'J':
                if (p == 'b') {
                    _Out(&d,"$%06X",(d.next + (int8_t)d.op) & 0xFFFFFF);
                } else {
                    uint32_t base = d.next;
                    _Out(&d,"$%06X",(base + (int16_t)_Word(&d)) & 0xFFFFFF);
                }
                break;
            case 'T':   _Out(&d,"#%d",d.op & 15);break;
            case 'K':   d.mask = _Word(&d);break;
            case 'L':   _RegisterList(&d,p == 'r');break;
        }
    }
    *d.out = '\0';
    return d.next - d.start;
}
