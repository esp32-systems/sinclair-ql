// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys that aren't the QL's.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen            The menu
//      Ctrl-Escape             Reset
//      Ctrl-F12                Turbo, on or off : as fast as it will go
//
//      The keyboard gives each key here as it goes down. The QL's keys are read by the
//      machine (ql_keyboard.c), and it only has F1 to F5. Scroll Lock is the debugger's.
//

#include "qlpc.h"
#include "input.h"
#include "menu.h"
#include "ql_module.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

#define ANY_CTRL        (0x11)                                                      // Modifiers' bits

static volatile bool resetWanted = false,turboWanted = false;

/**
 * @brief      A key has gone down, or up. (This is in the keyboard's handler.)
 */
static void _KeyHandler(uint8_t code,uint8_t modifiers,bool isDown) {
    const bool ctrl = (modifiers & ANY_CTRL) != 0;
    if (!isDown) return;
    #ifdef CPU_DEBUGGER
    if (DBGIsStopped()) { DBGKeyPressed(code);return; }                             // They are the debugger's.
    #endif
    if (ctrl && code == KEY_F12) { turboWanted = true;return; }
    if (MENKey(code)) return;
    #ifdef CPU_DEBUGGER
    DBGKeyPressed(code);
    #endif
    if (ctrl && code == KEY_ESC) resetWanted = true;
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyHandler); }

void INPUpdate(void) {
    if (resetWanted) { resetWanted = false;QLKeyboardWait();QLReset(); }
    if (turboWanted) { turboWanted = false;QLSetSpeed(QLGetSpeed() == 0 ? 1 : 0); }
}
