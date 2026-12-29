// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_debugger.h
//      Purpose :   68000 debugger, on the board and in the runtime.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined. cpu_execute.h then calls its run loop CPUExecuteInstructions(), which
//      stops before an instruction at a break address (cpu68k.breakAddress[]), and defines CPUExecute() to call
//      DBGExecute(). Nothing is written into memory. Scroll Lock stops it and shows the debugger's screen ; the
//      runtime's -debug option starts it stopped.
//
//      The screen is drawn in the middle of the display's frame buffer, over what is there,
//      which is put back when it goes. While it shows, the machine should not draw
//      (DBGIsShowing()).
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef void (*DBGINFOFUNCTION)(int item,const char **name,char *value);            // Some of the machine's own, 0-5

void DBGSetMachine(uint8_t (*peek)(uint32_t address),DBGINFOFUNCTION info,void (*reset)(void));
void DBGSetIdle(void (*function)(void));                                            // Called all the time while stopped
void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
int DBGExecute(int cycles);                                                         // CPUExecute(), under the debugger
void DBGNewFrame(void);                                                             // The machine : a frame begins (CY counts from it)
bool DBGIsShowing(void);                                                            // The debugger's screen is on the display.
void DBGKeyPressed(uint8_t code);                                                   // For every key, as it goes down, that isn't the menu's
bool DBGIsStopped(void);
void DBGAfterReset(void);                                                           // Call it when the CPU has been reset.
int DBGDisassemble(uint32_t address,char *buffer);                                  // One instruction, returns its length.
int32_t DBGStepOverAddress(uint32_t address);                                       // After a call or TRAP there, else -1.

//
//      Defined in cpu_execute.h, with the application's memory macros.
//
int CPUExecuteInstructions(int cycles);                                             // The emulator's run loop.
uint8_t CPUPeek(uint32_t address);                                                  // Read memory, no I/O side effects (CPU_PEEK8).
