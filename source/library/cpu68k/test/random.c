// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      random.c
//      Purpose :   Tests the 68000 core against Musashi's, with random instructions.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      random [runs] [seed]
//
//      TRACERUN=<run> in the environment shows each step of that run.
//
//      For what the SingleStepTests don't cover : instructions one after another, the
//      exceptions they cause, trace, interrupts, STOP, RTE. Each run starts from random
//      registers and SR (the trace bit sometimes set) at a block of random instructions
//      (mostly legal ones), in 16MB of random memory both cores share. The vectors go to
//      handlers that return (those whose PC is the instruction's skip it). The interrupt
//      level changes at random ; the interrupt handlers answer (a write to $FFFFF0), which
//      takes it back to 0. After each instruction the registers and every byte either
//      core wrote must be the same, and at the end of a run every byte written in it.
//
//      Except :
//
//      -   ASR Dx,Dy by more than the size : X and C aren't compared. The tests have them
//          0, Musashi (and the 68000 manual) the last bit shifted out, the sign. Ours is as
//          the tests (which are from an emulator, Clock Signal, not a 68000).
//      -   Flags the 68000 leaves undefined (CHK : N Z V C ; DIVU DIVS overflow : N Z, and C,
//          which Musashi leaves as it was ; by zero, all four) aren't compared, nor the SR's
//          low byte pushed after them.
//      -   ABCD SBCD NBCD aren't compared : Musashi's results differ from a 68000's for
//          digits over 9, which random memory is full of (ours are checked by the tests).
//      -   Musashi doesn't make address errors as a 68000 does (ours is checked against the
//          tests) : when ours takes one, the run ends (its handler can't usefully return).
//      -   With trace on, a 68000 traces TRAP, TRAPV, CHK and DIVU/DIVS by zero after their
//          exception, as ours does : Musashi doesn't, so they aren't compared then.
//      -   Musashi's cycles are less exact than ours (which the tests check), so different
//          cycles are only counted, by instruction.
//
//      -   Line F opcodes ($Fxxx) are all line F exceptions on a 68000, as ours has them :
//          Musashi runs some as later CPUs' instructions (MOVE16), so they aren't compared.
//      -   Steps that write to the vectors ($000-$3FF) aren't compared : when the stack is
//          there, a 68000 writes an exception's frame before reading its vector (as ours
//          does), Musashi after.
//      -   Musashi takes an interrupt at the end of an instruction that lowers the mask
//          (RTE ...) ; ours, as a 68000, before the next one. That step isn't compared : the
//          next one (ours : the interrupt, and the handler's first instruction ; Musashi :
//          that instruction) brings them together, the interrupt level not changing. With
//          trace on, a 68000 takes the trace first, then the interrupt, as ours does : Musashi
//          loses the trace, so then it's set to our state.
//
//      After those not compared, and after a failure, Musashi is set to our state.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "cpu_module.h"
#include "cpu_module_local.h"
#include "musashi.h"

static uint8_t *memory;                                                             // Ours, 16MB
static uint32_t written[MUS_MAXWRITTEN];
static int writtenCount;

#define RUNWRITTEN  (65536)
static uint32_t runWritten[RUNWRITTEN];                                             // By ours, in this run
static int runWrittenCount;

static void _Write8(uint32_t a,uint32_t d) {
    memory[a] = d;
    if (writtenCount < MUS_MAXWRITTEN) written[writtenCount++] = a;
    if (runWrittenCount < RUNWRITTEN) runWritten[runWrittenCount++] = a;
}

#define CPU_READ8(a)        (memory[a])
#define CPU_READ16(a)       ((memory[a] << 8) | memory[((a)+1) & 0xFFFFFF])
#define CPU_WRITE8(a,d)     _Write8((a),(d) & 0xFF)
#define CPU_WRITE16(a,d)    { _Write8((a),((d) >> 8) & 0xFF);_Write8(((a)+1) & 0xFFFFFF,(d) & 0xFF); }
#define CPU_READ32(a)       _Read32(a)
#define CPU_RESET_DEVICES() {}

static bool addressError,interrupt;                                                 // Ours took one : its vector read

static uint32_t _Read32(uint32_t a) {
    if (a == 3 * 4) addressError = true;
    if (a >= 25 * 4 && a <= 31 * 4) interrupt = true;
    return (CPU_READ16(a) << 16) | CPU_READ16((a + 2) & 0xFFFFFF);
}
#include "cpu_execute.h"

static uint16_t _Read16(uint32_t a) {
    return (memory[a & 0xFFFFFF] << 8) | memory[(a + 1) & 0xFFFFFF];
}

// *******************************************************************************************
//
//                                      Setting up
//
// *******************************************************************************************

static uint64_t seed;

static uint32_t _Random(void) {                                                     // xorshift64*
    seed ^= seed >> 12;seed ^= seed << 25;seed ^= seed >> 27;
    return (uint32_t)((seed * 0x2545F4914F6CDD1DULL) >> 32);
}

static bool _Chance(int percent) {
    return (int)(_Random() % 100) < percent;
}

#define HANDLERS    (0x400)                                                         // 8 bytes for each vector
#define CODE        (0x10000)                                                       // The random instructions
#define CODESIZE    (0x800)
#define ACKNOWLEDGE (0xFFFFF0)                                                      // The interrupt answered

static void _Poke16(uint32_t a,uint32_t d) {                                        // Both memories
    memory[a] = musMemory[a] = d >> 8;
    memory[a + 1] = musMemory[a + 1] = d & 0xFF;
}

//
//      The vectors and their handlers : RTE, but the exceptions that push the instruction's
//      own address (illegal, privilege, line A and F) skip a word first, and interrupts are
//      answered first.
//
static void _Handlers(void) {
    for (int v = 0;v < 256;v++) {
        uint32_t h = HANDLERS + v * 8;
        _Poke16(v * 4,h >> 16);_Poke16(v * 4 + 2,h & 0xFFFF);
        if (v >= 25 && v <= 31) {
            _Poke16(h,0x11C0);_Poke16(h + 2,0xFFF0);_Poke16(h + 4,0x4E73);         // move.b d0,($FFF0).w ; rte
        } else if (v == 4 || v == 8 || v == 10 || v == 11) {
            _Poke16(h,0x54AF);_Poke16(h + 2,0x0002);_Poke16(h + 4,0x4E73);         // addq.l #2,2(a7) ; rte
        } else {
            _Poke16(h,0x4E73);                                                      // rte
        }
    }
}

static uint16_t _Opcode(void) {                                                     // Mostly legal
    if (_Chance(5)) return _Random() & 0xFFFF;
    while (true) {                                                                  // (As extension words, mostly
        uint16_t op = _Random() & 0xFFFF;                                           // even, for fewer odd addresses.)
        if (_Chance(75) && cpuDecode[op & ~1] != 0) op &= ~1;
        if (cpuDecode[op] != 0) return op;
    }
}

static uint32_t _Address(void) {                                                    // Mostly even, sometimes near the code
    uint32_t a = _Chance(30) ? CODE + (_Random() & 0xFFFF) : (_Random() & 0xFFFFFF);
    if (!_Chance(1)) a &= ~1u;
    return a;
}

static void _NewRun(MUSSTATE *s) {
    _Handlers();
    for (int i = 0;i < CODESIZE;i += 2) _Poke16(CODE + i,_Opcode());
    for (int i = 0;i < 8;i++) s->r[i] = (_Chance(50) ? _Random() : (_Random() & 0xFF)) & (_Chance(75) ? ~1u : ~0u);
    for (int i = 8;i < 15;i++) s->r[i] = _Address();
    s->usp = _Address() & ~1u;
    s->ssp = (0x800000 + (_Random() & 0x7FFFFE));                                   // Room for the frames
    s->sr = (_Chance(70) ? 0x2000 : 0) | (_Chance(5) ? 0x8000 : 0) | ((_Random() & 7) << 8) | (_Random() & 0x1F);
    s->pc = CODE;
    s->stopped = false;
}

static void _SetOurs(const MUSSTATE *s) {
    for (int i = 0;i < 15;i++) cpu68k.r[i] = s->r[i];
    cpu68k.s = 1;
    CPUSetSR(s->sr);
    CPUSetStackPointers(s->usp,s->ssp);
    cpu68k.pc = s->pc;
    cpu68k.irqLevel = 0;cpu68k.nmiTaken = false;
    cpu68k.stopped = cpu68k.halted = false;
}

static void _GetOurs(MUSSTATE *s) {
    for (int i = 0;i < 15;i++) s->r[i] = cpu68k.r[i];
    s->usp = CPUGetUSP();s->ssp = CPUGetSSP();s->sr = CPUGetSR();s->pc = cpu68k.pc;
    s->stopped = cpu68k.stopped;
}

// *******************************************************************************************
//
//                                      Comparing
//
// *******************************************************************************************

static const char *regNames[] = { "D0","D1","D2","D3","D4","D5","D6","D7","A0","A1","A2","A3","A4","A5","A6",
                                  "USP","SSP","SR","PC" };

static char report[8192];

static void _Report(const char *format,uint32_t a,uint32_t b,uint32_t c) {
    int n = strlen(report);
    snprintf(report + n,sizeof(report) - n,format,a,b,c);
}

//
//      The SR bits the instruction (by its name) leaves undefined, given our SR after it.
//
static uint32_t _Undefined(const char *name,uint32_t sr,uint16_t op,const MUSSTATE *before) {
    if (name == NULL) return 0;
    if (strncmp(name,"ASR",3) == 0 && (op & 0x38) == 0x20) {                        // ASR Dx,Dy past the size
        int bits = 8 << ((op >> 6) & 3);
        if ((int)(before->r[(op >> 9) & 7] & 63) > bits) return 0x11;
    }
    if (strcmp(name,"CHK") == 0) return 0x0F;
    if (strcmp(name,"DIVU") == 0 || strcmp(name,"DIVS") == 0) {
        if (cpu68k.pc == HANDLERS + 5 * 8) return 0x0F;                             // By zero
        if (sr & 2) return 0x0D;                                                    // Overflow
    }
    return 0;
}

static bool _Compare(const MUSSTATE *o,const MUSSTATE *m,uint32_t undefined) {
    report[0] = '\0';
    bool ok = true;
    const uint32_t *ov = o->r,*mv = m->r;
    for (int i = 0;i < 19;i++) {
        uint32_t a = (i < 15) ? ov[i] : (&o->usp)[i - 15];
        uint32_t b = (i < 15) ? mv[i] : (&m->usp)[i - 15];
        if (i == 17) { a &= ~undefined;b &= ~undefined; }
        if (a != b) {
            int n = strlen(report);
            snprintf(report + n,sizeof(report) - n,"  %s is $%08X, Musashi $%08X\n",regNames[i],a,b);
            ok = false;
        }
    }
    if (o->stopped != m->stopped) { _Report("  Stopped %d, Musashi %d\n",o->stopped,m->stopped,0);ok = false; }
    for (int pass = 0;pass < 2;pass++) {                                            // Each byte either wrote
        int count = pass ? musWrittenCount : writtenCount;
        uint32_t *list = pass ? musWritten : written;
        for (int i = 0;i < count;i++) {
            uint32_t a = list[i];
            if (undefined != 0 && a == ((o->ssp + 1) & 0xFFFFFF)) continue;         // A pushed SR's flags
            if (memory[a] != musMemory[a]) {
                _Report("  Memory $%06X is $%02X, Musashi $%02X\n",a,memory[a],musMemory[a]);
                ok = false;
            }
        }
    }
    return ok;
}

static void _Resync(const MUSSTATE *o) {                                            // Musashi to our state
    for (int i = 0;i < writtenCount;i++) musMemory[written[i]] = memory[written[i]];
    for (int i = 0;i < musWrittenCount;i++) musMemory[musWritten[i]] = memory[musWritten[i]];
    MUSSetState(o);
    MUSKeepIRQ(cpu68k.irqLevel);
}

// *******************************************************************************************
//
//                                          Main
//
// *******************************************************************************************

#define STEPS   (200)                                                               // Instructions a run
#define NAMES   (256)

int main(int argc,char *argv[]) {
    long runs = (argc > 1) ? atol(argv[1]) : 20000;
    seed = (argc > 2) ? strtoull(argv[2],NULL,0) : 0x5EED68000ULL;
    if (seed == 0) seed = 1;
    printf("Random : %ld runs of %d instructions, seed %llu\n",runs,STEPS,(unsigned long long)seed);

    CPUInitialiseDecoder();
    memory = malloc(0x1000000);
    MUSInitialise();
    for (uint32_t a = 0;a < 0x1000000;a++) memory[a] = musMemory[a] = _Random() & 0xFF;

    long traceRun = getenv("TRACERUN") ? atol(getenv("TRACERUN")) : -1;               // Each step of a run, shown
    long lateInterrupts = 0,instructions = 0,failures = 0,addressErrors = 0,interrupts = 0,cycleDiffs = 0;
    static long cycleByName[NAMES];
    for (long run = 0;run < runs && failures < 10;run++) {
        MUSSTATE start;
        _NewRun(&start);
        _SetOurs(&start);
        MUSSetState(&start);
        int irq = 0;
        runWrittenCount = 0;
        for (int step = 0;step < STEPS;step++) {
            if (!musLateInterrupt && _Chance(3)) irq = _Chance(40) ? 0 : (_Random() & 7);                // The interrupt level changes
            MUSSTATE before,ours,theirs;
            _GetOurs(&before);
            uint16_t op = _Read16(before.pc);
            cpu68k.irqLevel = irq;
            writtenCount = 0;addressError = interrupt = false;
            int ourCycles = CPUExecute(1);
            int theirCycles = MUSStep(irq);
            instructions++;
            if (interrupt) interrupts++;
            for (int i = 0;i < writtenCount;i++) if (written[i] == ACKNOWLEDGE) irq = 0;
            if (traceRun == run) {
                char text[128];
                CPUDisassemble(before.pc,_Read16,text);
                printf("  %d : PC $%06X %-30s SR $%04X IRQ %d : ours PC $%06X%s, Musashi PC $%06X\n",step,before.pc,text,
                       before.sr,irq,cpu68k.pc,interrupt ? " (interrupt)" : "",(unsigned)MUSPC());
            }
            _GetOurs(&ours);MUSGetState(&theirs);
            if (cpu68k.halted) { _Resync(&ours);musLateInterrupt = false;break; }       // A double fault
            if (addressError) {                                                     // An address error, ours.
                addressErrors++;
                _Resync(&ours);                                                     // (The memory, for the next run.)
                musLateInterrupt = false;
                break;
            }
            if (musLateInterrupt) {                                                 // Ours takes it next step.
                lateInterrupts++;
                if (before.sr & 0x8000) { _Resync(&ours);musLateInterrupt = false; }  // (Musashi loses the trace.)
                continue;
            }
            bool vectors = false;                                                   // A write to the vectors
            for (int i = 0;i < writtenCount;i++) if (written[i] < 0x400) vectors = true;
            if (vectors) {
                _Resync(&ours);
                continue;
            }
            if ((op >> 12) == 0xF) {                                                // Line F : Musashi's MOVE16 ...
                _Resync(&ours);
                continue;
            }
            const char *name = before.stopped ? NULL : CPUInstructionName(op);    // (Stopped : not run.)
            bool traced = (before.sr & 0x8000) && name != NULL &&
                          (strcmp(name,"TRAP") == 0 || strcmp(name,"TRAPV") == 0 || strcmp(name,"CHK") == 0 ||
                           strcmp(name,"DIVU") == 0 || strcmp(name,"DIVS") == 0);
            if (traced || (name != NULL && (strcmp(name,"ABCD") == 0 || strcmp(name,"SBCD") == 0 || strcmp(name,"NBCD") == 0))) {
                _Resync(&ours);
                continue;
            }
            uint32_t undefined = _Undefined(name,ours.sr,op,&before);
            if (!_Compare(&ours,&theirs,undefined)) {
                char text[128];
                CPUDisassemble(before.pc,_Read16,text);
                printf("Run %ld, instruction %d, at $%06X : %s ($%04X) %s, IRQ %d, SR was $%04X\n%s",run,step,
                       before.pc,text,op,before.stopped ? "(stopped)" : "",irq,before.sr,report);
                failures++;
                _Resync(&ours);
                continue;
            }
            if (undefined != 0) _Resync(&ours);
            if (ourCycles != theirCycles && !before.stopped) {
                cycleDiffs++;
                if (name != NULL) cycleByName[cpuHandlerNames[cpuDecode[op]] % NAMES]++;
            }
        }
        if (musLateInterrupt) {                                                     // Its frame, in our memory
            MUSSTATE ours;
            _GetOurs(&ours);
            _Resync(&ours);
        }
        for (int i = 0;i < runWrittenCount;i++) {                                   // (Everything written agrees.)
            uint32_t a = runWritten[i];
            if (memory[a] != musMemory[a]) {
                printf("Run %ld : memory $%06X differs at its end\n",run,a);
                musMemory[a] = memory[a];
                failures++;
            }
        }
    }
    printf("%ld instructions, %ld interrupts, %ld address errors (ending the run), %ld failures\n",
           instructions,interrupts,addressErrors,failures);
    printf("%ld interrupts Musashi took at the end of an instruction, ours before the next\n",lateInterrupts);
    printf("%ld with different cycles (Musashi's are less exact) :",cycleDiffs);
    for (int i = 0;i < NAMES;i++) if (cycleByName[i] > cycleDiffs / 100) printf(" %s %ld",cpuNames[i],cycleByName[i]);
    printf("\n");
    return failures != 0;
}
