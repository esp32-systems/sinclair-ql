// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, and the emulator's settings.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen opens it, over the QL's display, and the QL stops (and is
//      silent) while it is open.
//
//          Up, down                        Move
//          Enter                           Do what is chosen, or change it
//          Left, right                     Change it
//          Delete                          Take out what is in a drive
//          Print Screen, or Escape         Close it
//
//      F7 and F8 open only the list for MDV1_ and MDV2_. Another ROM, or size of memory, is used when it closes,
//      with a reset.
//
//      Keys come from the keyboard's handler, and the QL doesn't see one that closed it until it
//      has gone up. F12 is the same as Print Screen. Its font is common's.
//      The commit the emulator was built from (commit.cmake) is in the frame, bottom right.
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "ql_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

#define COLUMNS         (MEN_COLUMNS)                                               // Characters across
#define ROWS            (MEN_ROWS)                                                  // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (22)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 2)                                      // Of the list of files
#define MAX_ENTRIES     (256)
#define SCALE           (3)                                                         // Pixel size
#define CELL_W          (6 * SCALE)                                                 // A character's size : 5 x 7, and gaps
#define CELL_H          (9 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_W)                                    // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_H)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)

#define COLOUR_BORDER   (0xC00000)                                                  // (The QL's red)
#define COLOUR_PAPER    (0x222222)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFFF11)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Enter, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;

static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static bool redraw = false;                                                         // The QL's display does too.
static int selected = 0;
static bool browsing = false;                                                       // Choosing a file
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "/";
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is

/**
 * @brief      A list that would start at the top of the storage starts in the computer's own directory, if there is one.
 */
static void _StartAtHome(void) {
    FSOBJECTINFO info;
    if (strcmp(directory,"/") == 0 && FSStatus("/software/sinclair-ql",&info) >= 0 && info.isDirectory) strcpy(directory,"/software/sinclair-ql");
}

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

static void _Say(const char *format,...) {
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
}

static void _Reset(void) { MENClose();QLReset(); }

/**
 * @return     The next of some values, round from the last to the first. (The command line can give others.)
 */
static int _Next(const int *values,int count,int now,int direction) {
    int n = 0;
    while (n < count && values[n] != now) n++;
    return values[(n >= count) ? 0 : (n + direction + count) % count];
}
#define NEXT(v,now,d)   _Next(v,(int)(sizeof(v) / sizeof(v[0])),now,d)

static void _Rom(char *buffer,int size) { snprintf(buffer,size,"%s",QLGetRom() == QL_ROM_JS ? "JS" : "Minerva"); }

static void _ChangeRom(int direction) {
    (void)direction;
    if (!QLSetRom(1 - QLGetRom())) _Say("%s isn't in /systems/roms/sinclair-ql",QLGetRom() == QL_ROM_JS ? "minerva.rom" : "js.rom");
}

static void _Memory(char *buffer,int size) { snprintf(buffer,size,"%dK%s",QLGetNextMemory(),QLGetNextMemory() == 128 ? " (the QL's)" : ""); }

static void _ChangeMemory(int direction) {
    static const int sizes[] = { 128,384,640,896 };
    QLSetMemory(NEXT(sizes,QLGetNextMemory(),direction));
}

static void _Start(char *buffer,int size) {
    static const char *names[] = { "Ask F1 or F2","F1, monitor","F2, television" };
    snprintf(buffer,size,"%s",names[QLGetStart()]);
}

static void _ChangeStart(int direction) { QLSetStart((QLGetStart() + direction + 3) % 3); }

static void _Clock(char *buffer,int size) {
    if (QLGetClock() == 7) snprintf(buffer,size,"7.5MHz (the QL's)"); else snprintf(buffer,size,"%dMHz",QLGetClock());
}

static void _ChangeClock(int direction) {
    static const int speeds[] = { 7,10,16,20 };
    QLSetClock(NEXT(speeds,QLGetClock(),direction));
}

static void _Speed(char *buffer,int size) {
    if (QLGetSpeed() == 0) snprintf(buffer,size,"Turbo"); else snprintf(buffer,size,"%d times",QLGetSpeed());
    if (QLGetSpeed() == 1) snprintf(buffer,size,"Normal");
}

static void _ChangeSpeed(int direction) {
    static const int speeds[] = { 1,2,4,8,0 };                                      // Times ; 0 is flat out
    QLSetSpeed(NEXT(speeds,QLGetSpeed(),direction));
}

//
//      The drives. What is chosen from the storage is a directory, or a microdrive's image.
//
#define THIS_DIRECTORY  "(this directory)"
#define NONE            "(none)"
#define SPECIALS        (2)                                                         // Those : how many of the list aren't files

static int drive = 0;                                                               // The one being chosen for
static bool popup = false;                                                          // From F7 or F8, without the menu

static void _Drive(int d,char *buffer,int size) {
    const char *name = QLGetMount(d);
    snprintf(buffer,size,"%s",name[0] == '\0' ? "-" : name);
}

static void _Browse(int d);
static void _Drive1(char *buffer,int size) { _Drive(0,buffer,size); }
static void _Drive2(char *buffer,int size) { _Drive(1,buffer,size); }
static void _Drive3(char *buffer,int size) { _Drive(2,buffer,size); }
static void _Drive4(char *buffer,int size) { _Drive(3,buffer,size); }
static void _DriveWin(char *buffer,int size) { _Drive(QL_WIN1,buffer,size); }
static void _BrowseWin(void) { _Browse(QL_WIN1); }
static void _Browse1(void) { _Browse(0); }
static void _Browse2(void) { _Browse(1); }
static void _Browse3(void) { _Browse(2); }
static void _Browse4(void) { _Browse(3); }

static const ITEM items[] = {
    { "Reset",NULL,NULL,_Reset },
    { NULL,NULL,NULL,NULL },
    { "MDV1_",_Drive1,NULL,_Browse1 },
    { "MDV2_",_Drive2,NULL,_Browse2 },
    { "MDV3_",_Drive3,NULL,_Browse3 },
    { "MDV4_",_Drive4,NULL,_Browse4 },
    { "WIN1_",_DriveWin,NULL,_BrowseWin },
    { NULL,NULL,NULL,NULL },
    { "ROM",_Rom,_ChangeRom,NULL },
    { "Memory",_Memory,_ChangeMemory,NULL },
    { "Start",_Start,_ChangeStart,NULL },
    { "Processor",_Clock,_ChangeClock,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { NULL,NULL,NULL,NULL },
    { "Close",NULL,NULL,MENClose }
};
#define FIRST_DRIVE     (2)                                                         // Of the items

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

// *******************************************************************************************
//
//                                      Choosing a file
//
// *******************************************************************************************

//
//      It lists "(none)", the directory itself, the directories in it, then the images.
//
static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    if (ea->isOther != eb->isOther) return ea->isOther ? 1 : -1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsImage(const char *name) {
    const int n = strlen(name);
    return n > 4 && strcasecmp(name + n - 4,".mdv") == 0;
}

static void _AddEntry(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount].isOther = false;entries[entryCount++].isDirectory = isDirectory;
}

/**
 * @brief      Add what is in the directory. All of it is shown, so that one with nothing for this in it doesn't look
 *             empty. What can't be used is grey, after the rest, and doesn't take the last quarter of the room.
 */
static void _AddFound(const char *name,bool isDirectory,bool isWanted) {
    if (!isDirectory && !isWanted && entryCount >= MAX_ENTRIES * 3 / 4) return;
    _AddEntry(name,isDirectory);
    entries[entryCount - 1].isOther = !isDirectory && !isWanted;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    _AddEntry(NONE,false);
    _AddEntry(THIS_DIRECTORY,false);
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,(drive != QL_WIN1 && _IsImage(info.name)));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

/**
 * @brief      Start where the drive is : in the directory that what is in it is in, with that chosen.
 */
static void _StartAt(void) {
    const char *name = QLGetMount(drive),*slash = strrchr(name,'/');
    const int n = (slash == NULL) ? 0 : slash - name;
    strcpy(directory,"/");
    if (n > 0 && n < FS_MAXFILENAMESIZE) snprintf(directory,sizeof(directory),"/%.*s",n,name);
    _StartAtHome();
    _ReadDirectory();
    if (slash != NULL) name = slash + 1;
    for (int i = SPECIALS;i < entryCount && name[0] != '\0';i++) if (strcasecmp(entries[i].name,name) == 0) entry = i;
}

static void _Browse(int d) {
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) { _Say("There is no memory for it");return; }
    browsing = true;drive = d;
    _StartAt();
}

/**
 * @brief      Enter, on the list.
 */
static void _ChooseEntry(void) {
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    if (!QLMount(drive,(entry >= SPECIALS) ? name : (entry == 0) ? "" : directory)) { _Say("It can't be used");return; }
    settingsChanged = true;                                                         // (What is in the drives is one.)
    browsing = false;
    if (popup) MENClose();
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++) text[row][column] = *s++;
}

/**
 * @brief      Draw a character on the frame buffer.
 */
static void _DrawCharacter(uint8_t *fb,int column,int row,uint8_t c,uint32_t ink,uint32_t paper) {
    const uint8_t *glyph = commonFont + ((c < 0x20 || c > 0x7E) ? '?' - 0x20 : c - 0x20) * 5;
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL_H) * DSP_STRIDE + (BOX_X + (column + 1) * CELL_W) * DSP_BYTES_PER_PIXEL;
    for (int line = 0;line < CELL_H;line++) {
        const int y = line / SCALE - 1;                                             // (A gap above it)
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL_W;i++) {
            const int x = i / SCALE;
            const uint32_t colour = (y >= 0 && y < 7 && x < 5 && (glyph[x] & (1 << y))) ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Is a row of the list a file that can't be used ?
 */
static bool _IsOther(int row) {
    const int i = top + row - FIRST_ROW;
    return browsing && row >= FIRST_ROW && row < FIRST_ROW + LIST_ROWS && i < entryCount && entries[i].isOther;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    if (browsing) {
        char title[COLUMNS+1];
        snprintf(title,sizeof(title),"%s_",QLDriveName(drive));
        _Print(0,(COLUMNS - 5) / 2,title);
        _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            _Print(FIRST_ROW + i,1,entries[top + i].name);
            int length = strlen(entries[top + i].name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,length + 1,"/");
        }
    } else {
        _Print(0,(COLUMNS - 11) / 2,"Sinclair QL");
    }
    for (int i = 0;i < ITEMS && !browsing;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(FIRST_ROW + i,column < first ? first : column,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    _Print(ROWS - 1,0,browsing ? popup ? "ENTER chooses, ESC closes" : "ENTER chooses, ESC goes back" : "ENTER or arrows change, ESC closes");

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == MENGetSelected();
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t colour = isOther ? COLOUR_OTHER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,ink = lit ? COLOUR_PAPER : colour,paper = lit ? colour : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_H,CELL_H);
    }
    if (!drawBox) return;
    const char *commit = QLBuildCommit();                                          // In the frame's bottom edge, on the right
    int start = COLUMNS + 1 - (int)strlen(commit);
    for (int i = 0;commit[i] != '\0';i++) _DrawCharacter(fb,start + i,ROWS,commit[i],COLOUR_PAPER,COLOUR_BORDER);
    DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

bool MENIsOpen(void) { return open; }

/**
 * @brief      Open it, if the debugger isn't showing.
 */
void MENOpen(void) {
    #ifdef CPU_DEBUGGER
    if (DBGIsShowing()) return;
    #endif
    if (open) return;
    open = changed = drawBox = true;browsing = popup = false;selected = 0;message[0] = '\0';
    SNDMute(true);
}

/**
 * @brief      Only the list for a drive, opened by F7 or F8.
 */
void MENOpenDrive(int d) {
    MENOpen();
    if (!open) return;
    _Browse(d);
    popup = browsing;
}

void MENClose(void) {
    if (!open) return;
    open = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    QLKeyboardWait();
    QLStartClock();                                                               // (Which makes sound again.)
    ZX8301RedrawAll();
    if (DSPGetFrameBuffer() != NULL) { DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,0);DSPFlush(BOX_Y,BOX_HEIGHT); }
    if (QLIsResetNeeded()) QLReset();
    if (QLIsPaused()) QLRunFrames(1);                                            // (Or it would stay black.)
}

/**
 * @brief      Draw it if it has changed. Call it all the time.
 *
 * @return     true if it is open, so the QL is stopped.
 */
bool MENUpdate(void) {
    if (!open || !changed) return open;
    changed = false;
    _Draw();
    return true;
}

/**
 * @brief      What it is showing, for control.py.
 *
 * @return     A row of COLUMNS characters.
 */
const char *MENGetText(int row) {
    MENUpdate();
    return text[row];
}

int MENGetSelected(void) { return FIRST_ROW + (browsing ? entry - top : selected); }

/**
 * @brief      A key, when a list of files is shown.
 */
static void _BrowseKey(uint8_t code) {
    switch (code) {
        case KEY_UP:        entry--;break;
        case KEY_DOWN:      entry++;break;
        case KEY_PAGEUP:    entry -= LIST_ROWS;break;
        case KEY_PAGEDOWN:  entry += LIST_ROWS;break;
        case KEY_ENTER: case KEY_KPENTER: _ChooseEntry();break;
        case KEY_ESC:       browsing = false;if (popup) MENClose();return;
        default:
            if (code >= KEY_A && code <= KEY_Z) for (int i = 1;i <= entryCount;i++) { // The first name with that letter, or the next
                const int e = (entry + i) % entryCount;
                if ((entries[e].name[0] | 0x20) == code - KEY_A + 'a') { entry = e;break; }
            }
    }
    if (entry >= entryCount) entry = entryCount - 1;
    if (entry < 0) entry = 0;
}

/**
 * @brief      A key has been pressed.
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it was for the menu.
 */
bool MENKey(uint8_t code) {
    if (code == KEY_SYSRQ || code == KEY_F12) {
        if (open) MENClose(); else MENOpen();
        return true;
    }
    if (!open) return false;
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    changed = true;message[0] = '\0';
    if (browsing) { _BrowseKey(code);return true; }
    switch (code) {
        case KEY_UP: case KEY_DOWN:                                                 // Past any gap, and round
            direction = (code == KEY_UP) ? ITEMS - 1 : 1;
            do { selected = (selected + direction) % ITEMS; } while (items[selected].name == NULL);
            break;
        case KEY_ENTER: case KEY_KPENTER:
            if (item->choose != NULL) { item->choose();break; }
            // Fall through : the same as right
            __attribute__((fallthrough));
        case KEY_LEFT: case KEY_RIGHT:
            if (item->change != NULL) { item->change(direction);settingsChanged = true; }
            break;
        case KEY_DELETE:                                                            // A drive's
            if (selected < FIRST_DRIVE || selected >= FIRST_DRIVE + QL_DRIVES) break;
            QLMount(selected - FIRST_DRIVE,"");settingsChanged = true;
            break;
        case KEY_ESC:
            MENClose();break;
    }
    return true;
}
