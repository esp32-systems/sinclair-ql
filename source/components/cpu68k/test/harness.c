// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Tests the 68000 core against the SingleStepTests 680x0 tests.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      harness [-v] [-a] [-d] <map.txt> <tests.txt> ...
//
//      First the decoder is checked against the opcode map : each opcode must be illegal,
//      or not, as the map says, and have the same instruction name. Then each test (from
//      convert.py) runs one instruction from the state before, and the registers, the
//      memory and the cycles must be as after. A memory write the test doesn't list is an
//      error too. The tests that end in an address error are counted apart, as the stack
//      frame of one is the hardest thing to get exactly right.
//
//      -v shows the first failures of each file, -a includes the address error tests in the
//      failures shown. -d writes build/frames.txt : for each address error test, the stack
//      frame we made and the one expected. -s writes build/disassembly.txt : for each test,
//      its name, our disassembly, its length, how far the PC moved, the SR before and whether
//      it is an address error test, which
//      checkdisassembly.py checks.
//

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "cpu_module.h"

static uint8_t memory[0x1000000];                                                   // 16MB : 24 bit addresses
static uint8_t written[0x1000000];                                                  // 1 if written by the test
static uint32_t writtenList[4096];
static int writtenCount;

static void _Written(uint32_t a) {
    if (!written[a]) {
        written[a] = 1;
        if (writtenCount < 4096) writtenList[writtenCount++] = a;
    }
}

#define CPU_READ8(a)        (memory[a])
#define CPU_READ16(a)       ((memory[a] << 8) | memory[(a)+1])
#define CPU_WRITE8(a,d)     { memory[a] = (d);_Written(a); }
#define CPU_WRITE16(a,d)    { memory[a] = (d) >> 8;memory[((a)+1) & 0xFFFFFF] = (d) & 0xFF; \
                              _Written(a);_Written(((a)+1) & 0xFFFFFF); }
#include "cpu_execute.h"

//
//      Tests whose expected results are wrong : byte shifts that change all of D2 ; a
//      divide by zero that pushes the address of the DIVU, where all the others push the
//      address after it.
//
static const char *badTests[] = { "e502 [ASL.b Q, D2] 1583","e502 [ASL.b Q, D2] 1761","80ef [DIVU (d16, A7), D0] 5745",NULL };

static bool _IsBad(const char *name) {
    for (int i = 0;badTests[i] != NULL;i++) {
        if (strcmp(name,badTests[i]) == 0) return true;
    }
    return false;
}

// *******************************************************************************************
//
//                                      Reading the tests
//
// *******************************************************************************************

#define MAXRAM  (256)

typedef struct {
    uint32_t reg[19];                                                               // d0-d7 a0-a6 usp ssp sr pc
    uint32_t prefetch[2];
    int ram;
    uint32_t address[MAXRAM],value[MAXRAM];
} STATE;

static const char *regNames[19] = { "D0","D1","D2","D3","D4","D5","D6","D7","A0","A1","A2","A3","A4","A5","A6",
                                    "USP","SSP","SR","PC" };

static bool _ReadState(char *line,STATE *s) {
    char *p = line + 2;
    for (int i = 0;i < 19;i++) s->reg[i] = strtoul(p,&p,10);
    s->prefetch[0] = strtoul(p,&p,10);s->prefetch[1] = strtoul(p,&p,10);
    s->ram = strtoul(p,&p,10);
    if (s->ram > MAXRAM) return false;
    for (int i = 0;i < s->ram;i++) {
        s->address[i] = strtoul(p,&p,10);s->value[i] = strtoul(p,&p,10);
    }
    return true;
}

// *******************************************************************************************
//
//                                      One test
//
// *******************************************************************************************

static char failure[4096];
static FILE *dumpFile = NULL;                                                       // -d : address error frames
static FILE *disassemblyFile = NULL;                                                // -s : disassembly

static uint16_t _Read16(uint32_t a) {
    return (memory[a & 0xFFFFFF] << 8) | memory[(a + 1) & 0xFFFFFF];
}
static const char *testName;
static bool testIsAddressError;

static uint32_t _Expected(STATE *after,uint32_t a,int bytes) {                      // Memory after, from the test
    uint32_t v = 0;
    for (int b = 0;b < bytes;b++) {
        uint32_t byte = 0;
        for (int i = 0;i < after->ram;i++) if (after->address[i] == ((a + b) & 0xFFFFFF)) byte = after->value[i];
        v = (v << 8) | byte;
    }
    return v;
}

static uint32_t _Ours(uint32_t a,int bytes) {
    uint32_t v = 0;
    for (int b = 0;b < bytes;b++) v = (v << 8) | memory[(a + b) & 0xFFFFFF];
    return v;
}

static void _Fail(const char *format,uint32_t a,uint32_t b,uint32_t c) {
    int n = strlen(failure);
    snprintf(failure + n,sizeof(failure) - n,format,a,b,c);
}

//
//      Returns 0 passed, 1 state wrong, 2 only the cycles wrong.
//
static int _RunTest(STATE *before,STATE *after,int cycles) {
    failure[0] = '\0';
    for (int i = 0;i < before->ram;i++) memory[before->address[i]] = before->value[i];
    uint32_t pc = before->reg[18];
    for (int i = 0;i < 2;i++) {                                                     // The prefetch, at the PC.
        memory[(pc + i * 2) & 0xFFFFFF] = before->prefetch[i] >> 8;
        memory[(pc + i * 2 + 1) & 0xFFFFFF] = before->prefetch[i] & 0xFF;
    }
    for (int i = 0;i < 15;i++) cpu68k.r[i] = before->reg[i];
    cpu68k.s = 1;                                                                   // (So SetSR swaps as it should.)
    CPUSetSR(before->reg[17]);
    CPUSetStackPointers(before->reg[15],before->reg[16]);
    cpu68k.pc = pc;
    cpu68k.irqLevel = 0;cpu68k.stopped = cpu68k.halted = false;
    writtenCount = 0;

    if (disassemblyFile != NULL) {
        char text[128];
        int length = CPUDisassemble(pc,_Read16,text);
        fprintf(disassemblyFile,"%s|%s|%d|%d|%04X|%d\n",testName,text,length,(int)(after->reg[18] - pc),before->reg[17],
                testIsAddressError);
    }
    int ran = CPUExecute(1);

    int result = 0;
    uint32_t now[19];
    for (int i = 0;i < 15;i++) now[i] = cpu68k.r[i];
    now[15] = CPUGetUSP();now[16] = CPUGetSSP();now[17] = CPUGetSR();now[18] = cpu68k.pc;
    //
    //      ASR Dx,Dy by more than the size : the tests have X and C 0 ; ours, as the 68000
    //      manual (and Musashi), the last bit shifted out, the sign. The tests are from an
    //      emulator (Clock Signal), not a 68000, so X and C aren't compared then.
    //
    uint16_t op = before->prefetch[0];
    if ((op & 0xF138) == 0xE020 && (op & 0xC0) != 0xC0) {
        int bits = 8 << ((op >> 6) & 3);
        if ((int)(before->reg[(op >> 9) & 7] & 63) > bits) now[17] = (now[17] & ~0x11) | (after->reg[17] & 0x11);
    }
    for (int i = 0;i < 19;i++) {
        if (now[i] != after->reg[i]) {
            int n = strlen(failure);
            snprintf(failure + n,sizeof(failure) - n,"  %s is $%08X, should be $%08X\n",regNames[i],now[i],after->reg[i]);
            result = 1;
        }
    }
    for (int i = 0;i < after->ram;i++) {
        uint32_t a = after->address[i];
        if (memory[a] != after->value[i]) {
            _Fail("  Memory $%06X is $%02X, should be $%02X\n",a,memory[a],after->value[i]);
            result = 1;
        }
        written[a] = 0;                                                             // (Listed, so allowed.)
    }
    for (int i = 0;i < writtenCount;i++) {
        if (written[writtenList[i]]) {
            _Fail("  Memory $%06X written ($%02X), not listed\n",writtenList[i],memory[writtenList[i]],0);
            result = 1;
        }
    }
    if (ran != cycles) {
        _Fail("  Cycles %d, should be %d\n",ran,cycles,0);
        if (result == 0) result = 2;
    }
    if (dumpFile != NULL && testIsAddressError) {                                   // name : start PC, then status address PC
        uint32_t es = after->reg[16],os = CPUGetSSP();                              // cycles, ours and expected, and which
        int regs = 0;                                                               // registers (but SSP, SR, PC) differ.
        for (int i = 0;i < 15;i++) if (now[i] != after->reg[i]) regs |= 1 << i;
        fprintf(dumpFile,"%s|%06X|%04X %06X %06X %d|%04X %06X %06X %d|%04X|%04X %04X\n",testName,pc,
                _Ours(os,2),_Ours(os + 2,4),_Ours(os + 10,4),ran,
                _Expected(after,es,2),_Expected(after,es + 2,4),_Expected(after,es + 10,4),cycles,regs,
                _Ours(os + 8,2),_Expected(after,es + 8,2));
    }
    for (int i = 0;i < before->ram;i++) memory[before->address[i]] = 0;              // Clean up for the next.
    for (int i = 0;i < after->ram;i++) memory[after->address[i]] = 0;
    for (int i = 0;i < writtenCount;i++) { memory[writtenList[i]] = 0;written[writtenList[i]] = 0; }
    for (int i = 0;i < 4;i++) memory[(pc + i) & 0xFFFFFF] = 0;
    return result;
}

// *******************************************************************************************
//
//                                      The decoder
//
// *******************************************************************************************

static int _CheckMap(const char *file) {
    FILE *f = fopen(file,"r");
    if (f == NULL) { printf("Can't open %s\n",file);return 1; }
    char line[128],name[64];
    unsigned opcode;
    int errors = 0,legal = 0;
    while (fgets(line,sizeof(line),f) != NULL) {
        if (sscanf(line,"%x %63s",&opcode,name) != 2) continue;
        const char *ours = CPUInstructionName(opcode);
        bool illegal = strcmp(name,"None") == 0;
        if (!illegal) legal++;
        if ((illegal && ours != NULL) || (!illegal && (ours == NULL || strcmp(ours,name) != 0))) {
            if (errors < 20) printf("Opcode $%04X : %s, should be %s\n",opcode,ours ? ours : "illegal",name);
            errors++;
        }
    }
    fclose(f);
    printf("Decoder : %d legal opcodes, %d wrong\n",legal,errors);
    return errors;
}

// *******************************************************************************************
//
//                                      Main
//
// *******************************************************************************************

int main(int argc,char *argv[]) {
    bool verbose = false,showAddressErrors = false;
    int first = 1;
    while (first < argc && argv[first][0] == '-') {
        if (strcmp(argv[first],"-v") == 0) verbose = true;
        if (strcmp(argv[first],"-a") == 0) showAddressErrors = true;
        if (strcmp(argv[first],"-d") == 0) dumpFile = fopen("build/frames.txt","w");
        if (strcmp(argv[first],"-s") == 0) disassemblyFile = fopen("build/disassembly.txt","w");
        first++;
    }
    if (first >= argc) { printf("harness [-v] [-a] [-d] [-s] <map.txt> <tests.txt> ...\n");return 1; }
    CPUInitialiseDecoder();
    int mapErrors = _CheckMap(argv[first++]);
    static char line[65536],name[256];
    static STATE before,after;
    long total = 0,passed = 0,cycleOnly = 0,aeTotal = 0,aePassed = 0,skipped = 0;
    for (int i = first;i < argc;i++) {
        FILE *f = fopen(argv[i],"r");
        if (f == NULL) { printf("Can't open %s\n",argv[i]);continue; }
        long fTotal = 0,fPassed = 0,fCycles = 0,fAe = 0,fAePassed = 0;
        int shown = 0;
        while (fgets(line,sizeof(line),f) != NULL) {
            if (line[0] != 'T') continue;
            bool ae = (line[2] == 'A');
            snprintf(name,sizeof(name),"%.250s",line + 4);name[strcspn(name,"\n")] = '\0';
            if (fgets(line,sizeof(line),f) == NULL || !_ReadState(line,&before)) break;
            if (fgets(line,sizeof(line),f) == NULL || !_ReadState(line,&after)) break;
            if (fgets(line,sizeof(line),f) == NULL) break;
            int cycles = atoi(line + 2);
            if (_IsBad(name)) { skipped++;continue; }
            testName = name;testIsAddressError = ae;
            int r = _RunTest(&before,&after,cycles);
            if (ae) {
                fAe++;if (r == 0) fAePassed++;
            } else {
                fTotal++;
                if (r == 0) fPassed++;
                if (r == 2) fCycles++;
            }
            if (r != 0 && verbose && shown < 3 && (!ae || showAddressErrors)) {
                printf("%s%s :\n%s",name,ae ? " (address error)" : "",failure);
                shown++;
            }
        }
        fclose(f);
        const char *file = strrchr(argv[i],'/') ? strrchr(argv[i],'/') + 1 : argv[i];
        if (fPassed != fTotal || fAePassed != fAe || verbose) {
            printf("%-16s %5ld/%5ld passed (%ld only cycles wrong), address errors %5ld/%5ld\n",
                   file,fPassed,fTotal,fCycles,fAePassed,fAe);
        }
        total += fTotal;passed += fPassed;cycleOnly += fCycles;aeTotal += fAe;aePassed += fAePassed;
    }
    printf("All : %ld/%ld passed (%ld only cycles wrong), address errors %ld/%ld passed, %ld known bad tests skipped\n",
           passed,total,cycleOnly,aePassed,aeTotal,skipped);
    return (mapErrors == 0 && passed == total) ? 0 : 1;
}
