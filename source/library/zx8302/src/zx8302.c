// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      zx8302.c
//      Purpose :   The ZX8302 : the QL's clock, interrupts, IPC link, serial and
//                  microdrive control.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "zx8302_module.h"

static void (*interruptLine)(bool on);
static uint8_t (*ipcLink)(uint8_t bit);
static uint8_t comdata;                                                             // The IPC's last bit
static uint8_t pending;                                                             // Interrupts waiting ($18021, bits 0-4)
static uint8_t mask;                                                                // and the mask (bits 5-7)
static uint8_t transmitControl;                                                     // $18002
static uint32_t clockBase;                                                          // The clock : clockBase seconds at
static uint64_t clockAt;                                                            // clockAt microseconds.

/**
 * @brief      Set up the ZX8302.
 *
 * @param[in]  interrupt  Called when the interrupt line to the CPU (IPL1, level 2) changes.
 * @param[in]  link       A transfer on the IPC link : the 68008's bit to the IPC, its bit
 *                        back.
 */
void ZX8302Initialise(void (*interrupt)(bool on),uint8_t (*link)(uint8_t bit)) {
    interruptLine = interrupt;
    ipcLink = link;
    ZX8302Reset();
}

/**
 * @brief      Reset : no interrupts waiting. The clock carries on.
 */
void ZX8302Reset(void) {
    pending = mask = 0;
    transmitControl = 0;
    comdata = 1;
    interruptLine(false);
}

/**
 * @brief      Raise interrupts : the line to the CPU is on while any is waiting.
 *
 * @param[in]  bits  ZX8302_INT_... bits
 */
void ZX8302Interrupt(uint8_t bits) {
    pending |= bits & 0x1F;
    if (pending != 0) interruptLine(true);
}

/**
 * @brief      Set the clock.
 *
 * @param[in]  seconds  Seconds since the start of 1961.
 */
void ZX8302SetClock(uint32_t seconds) {
    clockBase = seconds;
    clockAt = COMClockMicroseconds();
}

uint32_t ZX8302GetClock(void) {
    return clockBase + (uint32_t)((COMClockMicroseconds() - clockAt) / 1000000);
}

/**
 * @brief      Read a register.
 *
 * @param[in]  address  $18000-$18003 (the clock, high byte first), $18020 (status),
 *                      $18021 (interrupts), $18022-$18023 (microdrive data)
 *
 * @return     The register.
 */
uint8_t ZX8302Read(uint32_t address) {
    switch (address) {
        case 0x18000:case 0x18001:case 0x18002:case 0x18003:
            return ZX8302GetClock() >> ((3 - (address & 3)) * 8);
        case 0x18020:                                                               // Bit 7 the IPC's bit. Never busy
            return (comdata << 7) | 0x08;                                           // (bit 6) : the transfer is done at
                                                                                    // once. Bit 3 : the microdrive gap.
        case 0x18021:
            return pending;
    }
    return 0x00;
}

/**
 * @brief      Write a register.
 *
 * @param[in]  address  $18000 (clears the clock), $18001 (steps a byte of the clock),
 *                      $18002 (transmit control), $18003 (the IPC link), $18020
 *                      (microdrive control), $18021 (the interrupt mask, and clears
 *                      interrupts), $18022 (transmit data)
 * @param[in]  data     The byte
 */
void ZX8302Write(uint32_t address,uint8_t data) {
    switch (address) {
        case 0x18000:                                                               // The clock to 0.
            ZX8302SetClock(0);
            break;
        case 0x18001:                                                               // Bits 4-1 clear : add 1 to byte
            for (int bit = 4;bit >= 1;bit--) {                                      // 0-3 of the clock (byte 0 the high).
                if ((data & (1 << bit)) == 0) clockBase += 1u << ((bit - 1) * 8);
            }
            break;
        case 0x18002:
            transmitControl = data;
            break;
        case 0x18003:                                                               // A transfer on the IPC link : bit 0
            if ((data & 1) == 0) comdata = ipcLink((data >> 1) & 1);                // (start) 0, bit 1 the data.
            break;
        case 0x18021:                                                               // With no cartridge the gap is always
            mask = data & 0xE0;                                                     // there : while its interrupt is
            pending &= ~(data & 0x1F);                                              // enabled, it comes again at once. So
            if (mask & 0x20) pending |= ZX8302_INT_GAP;                             // the ROM finds no cartridge.
            interruptLine(pending != 0);
            break;
    }
}
