// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      musashi.c
//      Purpose :   Musashi's 68000 core (MIT licence, downloaded at a fixed version) behind
//                  a few functions, for random.c to compare ours with. Apart from random.c,
//                  as Musashi's names and ours would clash.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include "m68kcpu.h"
#include "musashi.h"

uint8_t *musMemory;                                                                 // 16MB
uint32_t musWritten[MUS_MAXWRITTEN];                                                // Bytes written, by an instruction
int musWrittenCount;

static void _Write8(unsigned int a,unsigned int d) {
    a &= 0xFFFFFF;
    musMemory[a] = d & 0xFF;
    if (musWrittenCount < MUS_MAXWRITTEN) musWritten[musWrittenCount++] = a;
}

unsigned int m68k_read_memory_8(unsigned int a) { return musMemory[a & 0xFFFFFF]; }
unsigned int m68k_read_memory_16(unsigned int a) { return (m68k_read_memory_8(a) << 8) | m68k_read_memory_8(a + 1); }
unsigned int m68k_read_memory_32(unsigned int a) { return (m68k_read_memory_16(a) << 16) | m68k_read_memory_16(a + 2); }
unsigned int m68k_read_disassembler_8(unsigned int a) { return m68k_read_memory_8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }
void m68k_write_memory_8(unsigned int a,unsigned int d) { _Write8(a,d); }
void m68k_write_memory_16(unsigned int a,unsigned int d) { _Write8(a,d >> 8);_Write8(a + 1,d); }
void m68k_write_memory_32(unsigned int a,unsigned int d) { m68k_write_memory_16(a,d >> 16);m68k_write_memory_16(a + 2,d); }

//
//      Interrupts are autovectored, and stay asserted until they're changed (Musashi's own
//      acknowledge takes the level back to 0).
//
static bool acknowledged;

static int _Acknowledge(int level) {
    acknowledged = true;
    return M68K_INT_ACK_AUTOVECTOR;
}

bool musLateInterrupt;

void MUSInitialise(void) {
    musMemory = calloc(0x1000000,1);
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_set_int_ack_callback(_Acknowledge);
    m68k_pulse_reset();
    m68ki_cpu.reset_cycles = 0;
}

void MUSSetState(const MUSSTATE *s) {
    m68k_set_irq(0);
    m68ki_cpu.nmi_pending = false;
    m68k_set_reg(M68K_REG_SR,s->sr);                                                // (Chooses the stack pointer.)
    for (int i = 0;i < 15;i++) m68k_set_reg(M68K_REG_D0 + i,s->r[i]);
    m68k_set_reg(M68K_REG_USP,s->usp);
    m68k_set_reg(M68K_REG_ISP,s->ssp);
    m68k_set_reg(M68K_REG_PC,s->pc);
    m68ki_cpu.stopped = s->stopped ? STOP_LEVEL_STOP : 0;
    musLateInterrupt = false;
}

void MUSGetState(MUSSTATE *s) {
    for (int i = 0;i < 15;i++) s->r[i] = m68k_get_reg(NULL,M68K_REG_D0 + i);
    s->usp = m68k_get_reg(NULL,M68K_REG_USP);
    s->ssp = m68k_get_reg(NULL,M68K_REG_ISP);
    s->sr = m68k_get_reg(NULL,M68K_REG_SR);
    s->pc = m68k_get_reg(NULL,M68K_REG_PC);
    s->stopped = (m68ki_cpu.stopped != 0);
}

void MUSKeepIRQ(int irqLevel) {                                                     // (Not a change : no NMI.)
    m68ki_cpu.int_level = irqLevel << 8;
}

uint32_t MUSPC(void) {
    return m68k_get_reg(NULL,M68K_REG_PC);
}

//
//      An interrupt is taken first, as ours does. Musashi also takes one when an instruction
//      lowers the mask (RTE, MOVE to SR ...) at its end, where ours (as a 68000) takes it
//      before the next one : musLateInterrupt says so.
//
int MUSStep(int irqLevel) {
    if ((int)(m68ki_cpu.int_level >> 8) != irqLevel) m68k_set_irq(irqLevel);
    musWrittenCount = 0;
    SET_CYCLES(0);
    m68ki_check_interrupts();
    int cycles = -GET_CYCLES();
    acknowledged = false;
    cycles += m68k_execute(1);
    musLateInterrupt = acknowledged;
    return cycles;
}
