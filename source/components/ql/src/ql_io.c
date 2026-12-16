// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_io.c
//      Purpose :   The Sinclair QL : $10000-$1FFFF, the I/O, to the chips.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The QL ($10000-$1FFFF, repeated every 1MB) :
//
//          $10000-$17FFF       Nothing (reads 0)
//          $18000-$18003       ZX8302 : the clock, transmit control, the IPC link
//          $18020-$18023       ZX8302 : status, interrupts, microdrive and serial data
//          $18063              ZX8301 : the display control register (write only)
//          $1BF00              A write is the driver ROM's trap (ql_device.c)
//          $1C000-$1FFFF       Nothing
//
//      The Gold Card : the same from $18000-$1BFFF, its registers and RAM from $1C000
//      (ql_goldcard.c). Its other RAM is memory, not here.
//
//      Only those addresses are decoded : anything else reads 0 and writes are ignored.
//

#include "ql_drive.h"

#define IS_ZX8302(a)    (((a) >= 0x18000 && (a) <= 0x18003) || ((a) >= 0x18020 && (a) <= 0x18023))

static inline bool _IsGold(void) { return QLGetMachine() == QL_MACHINE_GOLD; }

/**
 * @brief      Read what isn't memory.
 *
 * @param[in]  address  24 bits
 */
uint8_t QLIORead(uint32_t address) {
    if (_IsGold()) {
        if (address >= 0x1C000 && address < 0x20000) return QLGoldCardRead(address);
    } else {
        address &= 0xFFFFF;
    }
    if (IS_ZX8302(address)) return ZX8302Read(address);
    return 0x00;
}

/**
 * @brief      Write what isn't memory.
 *
 * @param[in]  address  24 bits
 * @param[in]  data     The byte
 */
void QLIOWrite(uint32_t address,uint8_t data) {
    if (_IsGold()) {
        if (address >= 0x1C000 && address < 0x20000) { QLGoldCardWrite(address,data);return; }
    } else {
        address &= 0xFFFFF;
    }
    if (address == 0x18021 && (data & ZX8302_INT_FRAME)) QLStarted();
    if (IS_ZX8302(address)) ZX8302Write(address,data);
    else if (address == 0x18063) ZX8301Write(data);
    else if (address == QL_TRAP_ADDRESS) QLDeviceTrap(data);
}
