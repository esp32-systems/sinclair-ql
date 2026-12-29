// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   68000 debugger : keys, running, stopping, stepping and breakpoints.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Running, the CPU runs at full speed. The breakpoint and the step over address are in
//      the CPU's breakAddress[] : it stops before running either. Scroll Lock is checked between
//      calls of DBGExecute() (a line's worth, at most). Stopped, it waits here
//      (keeping the display, USB and keys going) until it is told to step or run.
//
//          Scroll Lock Stop (running), and show the debugger ; stopped, run
//          F5, ESC     Run
//          F7          Step one instruction
//          F8          Step over a BSR, JSR or TRAP
//          F9          Breakpoint at the top of the disassembly (again : none)
//          F2          The disassembly back to the PC
//          F1          Reset the machine
//          0-9 A-F     The disassembly's address ; with SHIFT or CTRL, the memory's
//          TAB         Held, shows the machine's display
//

#include "common_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "cpu_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

#define REDRAW          (100)                                                       // Milliseconds, while stopped
#define KEY_CALLS   (64)                                                            // Running, the keys are checked every so many
                                                                                    // calls : a few times a frame.

static int callsLeft = 0;

DEBUGGERSTATE dbg = {
    .running = true,
    .breakpoint = -1,
    .stepBreakpoint = -1
};

uint8_t (*dbgPeek)(uint32_t address) = NULL;
DBGINFOFUNCTION dbgInfo = NULL;
static void (*machineReset)(void) = NULL;
static void (*idle)(void) = NULL;

static bool startStopped = false,started = false;
static bool stepRequest = false,resetRequest = false,runRequest = false;
static bool runOnRelease = false;                                                   // Run when the key that asked is up.
static uint32_t lastKeyCheck,lastDraw;
static volatile bool pressed[256];                                                  // Since they were last looked at : DBGKeyPressed()
static bool hit[256];                                                               // Those that were, at this look

/**
 * @brief      The machine's part : reading memory, its own lines, and resetting it.
 */
void DBGSetMachine(uint8_t (*peek)(uint32_t address),DBGINFOFUNCTION info,void (*reset)(void)) {
    dbgPeek = peek;dbgInfo = info;machineReset = reset;
}

void DBGSetIdle(void (*function)(void)) { idle = function; }

void DBGStartStopped(void) {
    startStopped = true;
}

bool DBGIsShowing(void) {
    return dbg.showing;
}

bool DBGIsStopped(void) {
    return !dbg.running;
}

// *******************************************************************************************
//
//                                  Running and stopping
//
// *******************************************************************************************

static void _SetBreaks(bool on) {
    cpu68k.breakAddress[0] = on ? dbg.breakpoint : -1;
    cpu68k.breakAddress[1] = on ? dbg.stepBreakpoint : -1;
}

static void _Redraw(void) {
    DBGDrawScreen();
    DBGPlatformShow();
    lastDraw = COMClock();
}

/**
 * @brief      Stop : sound off, the screen showing the PC.
 */
static void _Stop(void) {
    _SetBreaks(false);
    dbg.running = false;
    dbg.stepBreakpoint = -1;
    dbg.codeAddress = cpu68k.pc;
    DBGPlatformSound(false);
    dbg.showing = true;
    for (int i = 0;i < 256;i++) pressed[i] = false;                                 // (Those were for the machine.)
    _Redraw();
    lastDraw = COMClock() - REDRAW;                                                 // (The machine's time isn't known until
                                                                                    // this returns, so it is drawn again then.)
}

/**
 * @brief      One instruction (and an interrupt before it, if there is one).
 *
 * @return     Cycles
 */
static int _StepOne(void) {
    _SetBreaks(false);
    return CPUExecuteInstructions(1);
}

/**
 * @brief      Run (F5, or stepping over). If the PC is on a breakpoint, that instruction is
 *             run first.
 *
 * @return     Cycles run getting off it.
 */
static int _Run(void) {
    int cycles = 0;
    if ((int32_t)cpu68k.pc == dbg.breakpoint || (int32_t)cpu68k.pc == dbg.stepBreakpoint) cycles = _StepOne();
    _SetBreaks(true);
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformShow();
    DBGPlatformSound(true);
    return cycles;
}

// *******************************************************************************************
//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};

/**
 * @brief      A key has been pressed. (This is in the keyboard's task.) It is kept until the debugger looks, so one that is
 *             let go again before that isn't missed.
 *
 * @param[in]  code  Its USB code
 */
void DBGKeyPressed(uint8_t code) { pressed[code] = true; }

/**
 * @brief      Take the keys pressed since last time, into hit[].
 */
static void _TakeKeys(void) {
    for (int i = 0;i < 256;i++) {
        hit[i] = pressed[i];
        if (hit[i]) pressed[i] = false;
    }
}

/**
 * @brief      Check the keys (at most once a millisecond), acting on those that have gone
 *             down.
 */
static void _Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256];
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    _TakeKeys();
    #define PRESSED(k)  (hit[k])
    bool changed = false;
    if (dbg.running) {
        if (PRESSED(KEY_SCROLLLOCK)) _Stop();
    } else {
        if (PRESSED(KEY_F1)) resetRequest = true;
        for (int i = 0;i < 16;i++) {                                                // Hex digits into the code address,
            if (PRESSED(hexKeys[i])) {                                              // with SHIFT or CTRL the data address.
                bool data = KBDIsKeyDown(KBD_MODIFIER);
                uint32_t *a = data ? &dbg.dataAddress : &dbg.codeAddress;
                *a = ((*a << 4) | i) & 0xFFFFFF;
                changed = true;
            }
        }
        if (PRESSED(KEY_F2)) { dbg.codeAddress = cpu68k.pc;changed = true; }
        if (PRESSED(KEY_F5) || PRESSED(KEY_ESC) || PRESSED(KEY_SCROLLLOCK)) runOnRelease = true;
        if (runOnRelease && !keys[KEY_F5] && !keys[KEY_ESC] && !keys[KEY_SCROLLLOCK]) {
            runOnRelease = false;runRequest = true;                                 // Run once the key is up, so the
        }                                                                           // program doesn't see it.
        if (PRESSED(KEY_F7)) stepRequest = true;
        if (PRESSED(KEY_F8)) {
            dbg.stepBreakpoint = DBGStepOverAddress(cpu68k.pc);
            if (dbg.stepBreakpoint < 0) stepRequest = true; else runRequest = true;
        }
        if (PRESSED(KEY_F9)) {
            dbg.breakpoint = (dbg.breakpoint == (int32_t)dbg.codeAddress) ? -1 : (int32_t)dbg.codeAddress;
            changed = true;
        }
        if (PRESSED(KEY_UP) || PRESSED(KEY_DOWN)) {                                 // The memory, a screen up or down.
            dbg.dataAddress = (dbg.dataAddress + (PRESSED(KEY_UP) ? -0x80 : 0x80)) & 0xFFFFFF;
            changed = true;
        }
        bool showing = !keys[KEY_TAB];                                              // TAB held : the display.
        if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    }
    if (changed) _Redraw();
}

// *******************************************************************************************
//
//                                      DBGExecute()
//
// *******************************************************************************************

/**
 * @brief      Run the CPU, under the debugger.
 *
 * @param[in]  cycles  Cycles to run
 *
 * @return     Cycles run : stopped, it waits here, returning 0 only if the application
 *             is being closed.
 */
static int __attribute__((noinline)) _Execute(int cycles) {
    if (!started) {
        started = true;
        DBGPlatformStart();
        _SetBreaks(true);
        if (startStopped) _Stop();
    }
    if (callsLeft < 0 || pressed[KEY_SCROLLLOCK] || !dbg.running) { callsLeft = KEY_CALLS;_Keys(); }
    int done = 0;
    while (true) {
        if (resetRequest) {                                                         // F1
            resetRequest = false;
            if (machineReset != NULL) machineReset();
            dbg.codeAddress = cpu68k.pc;
            _Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {
            runRequest = false;
            done += _Run();
            break;
        }
        if (stepRequest) {
            stepRequest = false;
            done += _StepOne();
            dbg.codeAddress = cpu68k.pc;
            lastDraw = COMClock() - REDRAW;                                         // Drawn next time, as in _Stop().
            return done;
        }
        if (!COMAppRunning()) return done;                                          // Closed : let the application end.
        COMUpdate();
        if (idle != NULL) idle();
        _Keys();
        if (COMClock() - lastDraw >= REDRAW) _Redraw();
    }
    done += CPUExecuteInstructions(cycles);
    if (cpu68k.breakHit) {
        cpu68k.breakHit = false;
        _Stop();
    }
    return done;
}

/**
 * @brief      Run the CPU, under the debugger. Nearly always there is nothing for it to do : it is
 *             running, and it isn't time to look at the keys (all of them, so not at each line).
 */
int DBGExecute(int cycles) {
    if (--callsLeft < 0 || pressed[KEY_SCROLLLOCK] || !dbg.running) return _Execute(cycles);
    return CPUExecuteInstructions(cycles);
}

/**
 * @brief      The CPU has been reset, which forgets the breakpoints.
 */
void DBGAfterReset(void) { _SetBreaks(dbg.running); }
