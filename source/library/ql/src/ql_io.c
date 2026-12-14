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
//      $10000-$17FFF       Nothing (reads 0)
//      $18000-$18003       ZX8302 : the clock, transmit control, the IPC link
//      $18020-$18023       ZX8302 : status, interrupts, microdrive and serial data
//      $18063              ZX8301 : the display control register (write only)
//      $1C000-$1FFFF       Expansion I/O : a write is the driver ROM's trap (ql_device.c)
//
//      Only those addresses are decoded : anything else in $18000-$1BFFF reads 0 and
//      writes are ignored.
//

#include "ql_drive.h"

#define IS_ZX8302(a)    (((a) >= 0x18000 && (a) <= 0x18003) || ((a) >= 0x18020 && (a) <= 0x18023))

/**
 * @brief      Read the I/O.
 *
 * @param[in]  address  $10000-$1FFFF
 */
uint8_t QLIORead(uint32_t address) {
    if (IS_ZX8302(address)) return ZX8302Read(address);
    return 0x00;
}

/**
 * @brief      Write the I/O.
 *
 * @param[in]  address  $10000-$1FFFF
 * @param[in]  data     The byte
 */
void QLIOWrite(uint32_t address,uint8_t data) {
    if (address == 0x18021 && (data & ZX8302_INT_FRAME)) QLStarted();
    if (IS_ZX8302(address)) ZX8302Write(address,data);
    else if (address == 0x18063) ZX8301Write(data);
    else if (address >= 0x1C000) QLDeviceTrap(data);
}
