// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_module_local.h
//      Purpose :   The Sinclair QL : shared between the part's own files.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "ql_module.h"
#include "cpu_module.h"

extern const uint8_t qlDriverRom[];                                                 // source/rom/driver.asm (ql_driverrom.c)
extern const uint32_t qlDriverRomSize;

uint8_t QLIORead(uint32_t address);                                                 // $10000-$1FFFF (ql_io.c)
void QLIOWrite(uint32_t address,uint8_t data);
void QLStarted(void);                                                               // The ROM has taken a frame interrupt
void QLKeyboardReset(void);                                                         // ql_keyboard.c
void QLKeyboardUpdate(void);
void QLSerialBaud(int baud);                                                        // ql_serial.c
bool QLSerialSend(int port,uint8_t byte);
void QLSerialUpdate(void);                                                          // Each frame
void QLTypeReset(void);                                                             // ql_type.c
void QLTypeUpdate(void);                                                            // Each frame
uint32_t QLFontAddress(void);                                                       // The ROM's font (ql_screen.c), 0 none
