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

uint8_t QLIORead(uint32_t address);                                                 // Not memory (ql_io.c)
void QLIOWrite(uint32_t address,uint8_t data);
void QLGoldCardInitialise(uint8_t *memory);                                         // ql_goldcard.c : memory the 2MB
void QLGoldCardReset(void);
uint8_t QLGoldCardRead(uint32_t address);                                           // $1C000-$1FFFF
void QLGoldCardWrite(uint32_t address,uint8_t data);
void QLGoldCardMap(bool running);                                                   // ql_machine.c : its two maps
void QLRestarting(void);                                                            // Flat out until the next frame
void QLStarted(void);                                                                // The ROM has taken a frame interrupt
void QLKeyboardReset(void);                                                         // ql_keyboard.c
void QLKeyboardUpdate(void);
void QLSerialBaud(int baud);                                                        // ql_serial.c
bool QLSerialSend(int port,uint8_t byte);
void QLSerialUpdate(void);                                                          // Each frame
void QLTypeReset(void);                                                             // ql_type.c
void QLTypeUpdate(void);                                                            // Each frame
uint32_t QLFontAddress(void);                                                       // The ROM's font (ql_screen.c), 0 none
