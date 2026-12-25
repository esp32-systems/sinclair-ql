// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.h
//      Purpose :   The menu, and the settings that are kept, interface.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"

#define MEN_COLUMNS     (40)
#define MEN_ROWS        (20)

void MENOpen(void);
void MENOpenDrive(int drive);                                                       // The list for one drive alone
void MENClose(void);
bool MENIsOpen(void);                                                               // The QL is stopped.
bool MENUpdate(void);                                                               // Call it all the time : true if it is open
bool MENKey(uint8_t code);                                                          // One has gone down : true if it is the menu's
const char *MENGetText(int row);                                                    // What it shows (control.py)
int MENGetSelected(void);                                                           // The row chosen

bool SETLoad(void);                                                                 // false : there are none
bool SETSave(void);                                                                 // false : they can't be
