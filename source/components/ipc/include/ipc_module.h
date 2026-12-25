// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ipc_module.h
//      Purpose :   The QL's IPC (the 8049), emulated at a high level, interface.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The 8049 runs the keyboard, the sound and serial receive. The 68008 talks to it a
//      bit at a time, through the ZX8302 : each bit the 68008 sends, the 8049 sends one
//      back. Its commands are worked out here, not by running its ROM. See
//      documents/components/ipc.md
//
//      Keys are the QL's key codes : (7 - row) * 8 + column of its 8 x 8 matrix. SHIFT, CTRL
//      and ALT are codes 0, 1 and 2.
//

#pragma once

#include "common_module.h"

#define IPC_SHIFT       (0x04)                                                      // The modifiers of a key
#define IPC_CTRL        (0x02)
#define IPC_ALT         (0x01)

void IPCReset(void);
uint8_t IPCLink(uint8_t bit);                                                       // One bit each way (0 or 1)
void IPCSetKeyboard(const uint8_t rows[8],bool held);                               // The matrix (KEYROW), a key held
bool IPCPressKey(uint8_t code,uint8_t modifiers);                                   // A key pressed (false : buffer full)
void IPCSetStartKey(int code);                                                      // Pressed after starting (-1 none)
void IPCRestartStartKey(void);                                                      // The ROM has started : time it from now
void IPCSetStartPolls(int polls);                                                   // How many polls (frames) it waits
int IPCKeysWaiting(void);                                                           // Keys not yet read by the QL
uint32_t IPCKeysRead(void);                                                         // Keys read since the reset
int IPCSerialRoom(int port);                                                        // Room to receive on SER1, SER2 (0, 1) :
void IPCSerialReceive(int port,uint8_t byte);                                       // none if the QL hasn't opened it
void IPCSoundInitialise(void);                                                      // The beeper to the sound part (ipc_sound.c)
void IPCSoundStart(const uint8_t *parameters);                                      // Command 10's 8 bytes
void IPCSoundStop(void);
void IPCSoundFrame(void);                                                           // Each frame
bool IPCSoundPlaying(void);
void IPCSoundGet(uint8_t p[8]);                                                     // The last sound started, as it was asked for
