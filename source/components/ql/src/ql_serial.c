// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_serial.c
//      Purpose :   SER1, on the board's UEXT connector or (the PC, -serial) a TCP port.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The QL sends through the ZX8302 and receives through the IPC. Here both go to the
//      hardware layer's UART : 8 bits, no parity (the ROM works out the parity bit itself),
//      at the QL's speed. There are no handshake lines on it : the QL always sees the other
//      end ready.
//
//      What is received waits in the UART (4K on the board, the connection on the PC) until
//      the QL has opened SER1, and has room.
//
//      SER2 is connected to nothing : what is sent to it is lost.
//

#include "ql_module_local.h"

static int baudRate;                                                                // The UART's now, 0 not set up

/**
 * @brief      The QL's speed (the ZX8302's transmit control).
 */
void QLSerialBaud(int baud) {
    if (baud == baudRate) return;
    baudRate = baud;
    COMUartSetup(baud,8,0);
}

/**
 * @brief      A byte sent by the ZX8302.
 *
 * @param[in]  port  0 SER1, 1 SER2
 * @param[in]  byte  The byte
 *
 * @return     false if there is no room for it : it is to be tried again.
 */
bool QLSerialSend(int port,uint8_t byte) {
    return (port == 0) ? COMUartWrite(byte) : true;
}

/**
 * @brief      Each frame : what has been received, to the IPC, while it has room.
 */
void QLSerialUpdate(void) {
    int c;
    while (IPCSerialRoom(0) > 0 && (c = COMUartRead()) >= 0) IPCSerialReceive(0,c);
}
