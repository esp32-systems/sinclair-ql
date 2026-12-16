// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_decode.c
//      Purpose :   68000 decoder : the table from opcode to handler.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"

uint16_t cpuDecode[65536];
static bool decoderBuilt = false;

/**
 * @brief      Build the decoder from the patterns : every opcode each one matches (the
 *             fixed bits, with the free bits all their values) is given its handler.
 */
void CPUInitialiseDecoder(void) {
    if (decoderBuilt) return;
    memset(cpuDecode,0,sizeof(cpuDecode));
    for (int i = 0;i < cpuPatternCount;i++) {
        const CPUPATTERN *p = &cpuPatterns[i];
        uint32_t sub = p->free;
        while (true) {                                                              // Each value of the free bits
            cpuDecode[p->match | sub] = p->handler;
            if (sub == 0) break;
            sub = (sub - 1) & p->free;
        }
    }
    decoderBuilt = true;
}

/**
 * @brief      The name of an opcode's instruction, as the 68000 opcode map has it.
 *
 * @param[in]  opcode  The opcode
 *
 * @return     The name (e.g. "ADD.w"), or NULL if it is illegal.
 */
const char *CPUInstructionName(uint16_t opcode) {
    CPUInitialiseDecoder();
    uint16_t h = cpuDecode[opcode];
    return (h == 0) ? NULL : cpuNames[cpuHandlerNames[h]];
}
