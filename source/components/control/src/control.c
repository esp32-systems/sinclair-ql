// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the QL from the PC, over the serial link.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the QL's frames.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK QLCONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames to run> <frame count> <characters left to type> <SuperBASIC ready>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      MOUNT <drive> [<name>]      Drive 0-3 (MDV1_-MDV4_) : a directory or microdrive image on the storage,
//                                  or nothing
//      DRIVE <drive>               OK <name> : what is in it (nothing : OK and no name)
//      SCREEN                      OK <text> : the screen as text, lines ending with $0A
//      REGS                        OK <d0>..<d7> <a0>..<a7> <pc> <sr> <usp> <ssp>
//      SETREG <reg> <value>        D0-D7, A0-A7, PC, SR, USP, SSP (A7 is the stack in use)
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, as the 68008 sees them (I/O too)
//      POKE <address> <data>       As if the 68008 did
//      BEEP                        OK <playing> <data> : the last sound's 8 bytes
//      TYPE [text]                 Type it, 250 characters at most (ql_type.c). OK <characters left to type>
//      RUN <frames>                Run that many frames, then pause
//      RESET                       Reset it, clearing the memory
//      PAUSE, RESUME               Stop and start it
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      MENU                        OK, and if the menu is open the row chosen and its text, 40 x 20
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//      SPEED [n]                   Speed : 1-16 times, 0 flat out. OK <speed>
//      STATS                       OK <us> <cycles> <us busy> <frames> <drawn> <free memory>
//      PROFILE                     OK <counts a second> <cpu> <video> <others>, totals
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//

#include <string.h>
#include <ctype.h>
#include "control_module.h"
#include "ql_module.h"
#include "cpu_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define TYPING_SIZE     (250)                                                       // Characters waiting to be typed
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // The line going out
static uint8_t data[MAX_DATA];
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

#define CTL_OWN_Zero
#define CTL_OWN_Report
#define CTL_OWN_Profile
#define CTL_OWN_Network
#define CTL_NO_Zero
#define CTL_NO_Report
#define CTL_NO_Network
static bool waiting = false;                                                        // For the ROMs : there is no machine
static const CTLMENU *menu = NULL;
#include "control_shared.h"

// *******************************************************************************************
//
//                                      QL commands
//
// *******************************************************************************************

static void _Mount(void) {
    uint32_t drive;
    char name[FS_MAXFILENAMESIZE+1] = "";
    if (!_Number(1,&drive) || drive >= QL_DRIVES || (argumentCount > 2 && !_Name(2,name))) { _Error("arguments",0);return; }
    if (!QLMount(drive,name)) { _Error("not a directory or MDV image",0);return; }
    _Reply("OK");
}

static void _Drive(void) {
    uint32_t drive;
    if (!_Number(1,&drive) || drive >= QL_DRIVES) { _Error("drive",0);return; }
    const char *name = QLGetMount(drive);
    _Reply("OK ");
    _AddHex((const uint8_t *)name,strlen(name));
}

static void _Screen(void) {
    static char text[MAX_DATA];
    int n = QLScreenText(text,sizeof(text));
    if (n < 0) { _Error("no font in the ROM",0);return; }
    _Reply("OK ");
    _AddHex((const uint8_t *)text,n);
}

static void _Registers(void) {
    _Reply("OK");
    for (int i = 0;i < 16;i++) _AddText(" %08X",cpu68k.r[i]);
    _AddText(" %06X",cpu68k.pc);_AddText(" %04X",CPUGetSR());
    _AddText(" %08X",CPUGetUSP());_AddText(" %08X",CPUGetSSP());
}

static void _SetRegister(void) {
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    if ((r[0] == 'D' || r[0] == 'A') && r[1] >= '0' && r[1] <= '7' && r[2] == '\0') {
        cpu68k.r[(r[0] == 'A' ? 8 : 0) + r[1] - '0'] = value;
    }
    else if (strcmp(r,"PC") == 0) cpu68k.pc = value & 0xFFFFFF;
    else if (strcmp(r,"SR") == 0) CPUSetSR(value & 0xFFFF);
    else if (strcmp(r,"USP") == 0) CPUSetStackPointers(value,CPUGetSSP());
    else if (strcmp(r,"SSP") == 0) CPUSetStackPointers(CPUGetUSP(),value);
    else { _Error("register",0);return; }
    _Reply("OK");
}

static void _Peek(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = QLRead((address + i) & 0xFFFFF);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) QLWrite((address + i) & 0xFFFFF,data[i]);
    _Reply("OK");
}

static void _Type(void) {
    int count = (argumentCount > 1) ? _Bytes(1,data,TYPING_SIZE) : 0;
    if (count < 0) { _Error("arguments",0);return; }
    if (QLTypingLeft() + count > TYPING_SIZE) { _Error("no room",0);return; }
    if (count > 0 && !QLTypeText(data,count)) { _Error("it can't type that",0);return; }
    _Reply("OK");_AddText(" %X",QLTypingLeft());
}

static void _Beep(void) {
    IPCSoundGet(data);
    _Reply("OK");_AddText(" %d ",IPCSoundPlaying());
    _AddHex(data,8);
}

static void _Speed(void) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > QL_MAX_SPEED) { _Error("arguments",0);return; }
        QLSetSpeed(n);
    }
    _Reply("OK");_AddText(" %X",QLGetSpeed());
}

static void _AddHex64(int64_t v) {                                                  // " <hex>", or " -1"
    int n = strlen(reply);
    if (v < 0) snprintf(reply + n,LINE_SIZE - n," -1");
    else snprintf(reply + n,LINE_SIZE - n," %llX",(unsigned long long)v);
}

static void _Statistics(void) {
    _Reply("OK");
    _AddHex64(COMClockMicroseconds());_AddHex64(cpu68k.totalCycles);_AddHex64(qlTimeCPU + qlTimeVideo + qlTimeOther);
    _AddText(" %X",QLGetFrameCount());_AddText(" %X",QLGetFramesDrawn());_AddText(" %X",COMGetFreeSystemMemory());
}

static void _Profile(void) {
    _Reply("OK");
    _AddText(" %X",1000000);
    _AddHex64(qlTimeCPU);_AddHex64(qlTimeVideo);_AddHex64(qlTimeOther);
}

void CTLSetMenu(const CTLMENU *m) { menu = m; }

static void _Menu(void) {
    _Reply("OK");
    if (menu == NULL || !menu->isOpen()) return;
    _AddText(" %X ",menu->selected());
    for (int row = 0;row < menu->rows;row++) _AddHex((const uint8_t *)menu->text(row),menu->columns);
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    QLRunFrames(frames);
    QLDrawNextFrame();                                                             // (So a picture is of now.)
    _Reply("OK");
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK QLCONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0");         // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it isn't ready",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",QLIsPaused());_AddText(" %X",QLFramesLeft());_AddText(" %X",QLGetFrameCount());_AddText(" %X",QLTypingLeft());_AddText(" %d",QLIsReady()); }
    else if (strcmp(word,"MOUNT") == 0) _Mount();
    else if (strcmp(word,"DRIVE") == 0) _Drive();
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"MENU") == 0) _Menu();
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek();
    else if (strcmp(word,"POKE") == 0) _Poke();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"BEEP") == 0) _Beep();
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (strcmp(word,"PROFILE") == 0) _Profile();
    else if (strcmp(word,"RESET") == 0) { QLReset();_Reply("OK"); }
    else if (strcmp(word,"PAUSE") == 0) { QLPause(true);QLDrawNextFrame();_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { QLPause(false);_Reply("OK"); }
    else if (_SharedCommand(word)) { }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}
