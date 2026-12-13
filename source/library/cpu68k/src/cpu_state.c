// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_state.c
//      Purpose :   68000 state : the status register, the stack pointers, interrupts.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"

CPU68KSTATE cpu68k;

/**
 * @return     The status register, from the flags held separately.
 */
uint32_t CPUGetSR(void) {
    return (cpu68k.t << 15) | (cpu68k.s << 13) | (cpu68k.intMask << 8) | (cpu68k.x << 4) |
           (cpu68k.n << 3) | (cpu68k.z << 2) | (cpu68k.v << 1) | cpu68k.c;
}

/**
 * @brief      Set the status register. Changing S swaps A7 with the other stack pointer.
 *
 * @param[in]  sr    The new value (the bits the 68000 doesn't have are ignored)
 */
void CPUSetSR(uint32_t sr) {
    uint32_t s = (sr >> 13) & 1;
    if (s != cpu68k.s) {
        if (s) {
            cpu68k.usp = cpu68k.r[15];cpu68k.r[15] = cpu68k.ssp;
        } else {
            cpu68k.ssp = cpu68k.r[15];cpu68k.r[15] = cpu68k.usp;
        }
        cpu68k.s = s;
    }
    cpu68k.t = (sr >> 15) & 1;
    cpu68k.intMask = (sr >> 8) & 7;
    cpu68k.x = (sr >> 4) & 1;cpu68k.n = (sr >> 3) & 1;cpu68k.z = (sr >> 2) & 1;
    cpu68k.v = (sr >> 1) & 1;cpu68k.c = sr & 1;
}

/**
 * @return     The supervisor stack pointer, whether in use or not.
 */
uint32_t CPUGetSSP(void) {
    return cpu68k.s ? cpu68k.r[15] : cpu68k.ssp;
}

/**
 * @return     The user stack pointer, whether in use or not.
 */
uint32_t CPUGetUSP(void) {
    return cpu68k.s ? cpu68k.usp : cpu68k.r[15];
}

/**
 * @brief      Set both stack pointers : A7 is the one the S bit selects.
 */
void CPUSetStackPointers(uint32_t usp,uint32_t ssp) {
    cpu68k.usp = usp;cpu68k.ssp = ssp;
    cpu68k.r[15] = cpu68k.s ? ssp : usp;
}

/**
 * @brief      Set the interrupt level asserted (IPL0-2) : 0 is none. It is a level : an
 *             interrupt is taken while it is above the mask (level 7 once).
 *
 * @param[in]  level  0-7
 */
void CPUSetIRQ(int level) {
    cpu68k.irqLevel = level & 7;
}

/**
 * @brief      End CPUExecute() after the instruction running now.
 */
void CPUStopExecution(void) {
    cpu68k.stopExecution = true;
}
