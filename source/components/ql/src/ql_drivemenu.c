// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_drivemenu.c
//      Purpose :   The drive menu (F12), and the MDV1_ / MDV2_ popups (F7 / F8).
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      F12 opens the drive menu over the QL's screen, and the QL stops (and is silent)
//      while it is open :
//
//          MDV1_ ... MDV4_     What is in each drive. ENTER chooses, DELETE empties it.
//          ROM                 Minerva or JS : if changed, the QL is reset with it when the
//                              menu closes.
//          Speed               7.5MHz (the QL's own), 10, 16, 20MHz or unlimited (flat out).
//          Memory              128K (the QL's own), 384K, 640K or 896K : as the ROM, used
//                              when the menu closes.
//          Start               What answers the QL's F1 / F2 question : Ask (it waits for
//                              a key), 1 (F1, monitor) or 2 (F2, TV).
//          Reset               Reset the QL (it runs mdv1_boot, if there is one).
//
//          Up, down            Move
//          Left, right         Change the setting (ROM, speed, memory, start)
//          ENTER               Choose (a drive's contents, or reset)
//          R                   Reset
//          ESC, F12            Close it
//
//      Choosing a drive lists the directories and .mdv images on the storage, from where
//      the drive is : "(this directory)" puts the directory shown in the drive, "(empty)"
//      empties it. Up, down, Page Up, Page Down move, ENTER chooses (or goes into a
//      directory), ESC goes back.
//
//      F7 and F8 open that list for MDV1_ and MDV2_ alone : ESC closes it.
//
//      Each change is kept in ql.cfg (ql_config.c). It is drawn with the ROM's own font.
//      The commit the emulator was built from (commit.cmake) is in the frame, bottom right.
//

#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "ql_module_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

#define COLUMNS         (48)                                                        // Characters across
#define ROWS            (22)                                                        // and down
#define LIST_TOP        (3)                                                         // The list of files : its rows
#define LIST_ROWS       (16)
#define CHAR_W          (6)                                                         // The ROM's font : 6 x 9, below a
#define CHAR_H          (10)                                                        // blank line
#define SCALE           (3)                                                         // Pixel size
#define BOX_WIDTH       ((COLUMNS + 2) * CHAR_W * SCALE)                            // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CHAR_H * SCALE)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define MAX_ENTRIES     (256)

#define COLOUR_BORDER   (0xC00000)                                                  // (The QL's red,
#define COLOUR_PAPER    (0x000000)                                                  // black,
#define COLOUR_INK      (0xFFFFFF)                                                  // white,
#define COLOUR_TITLE    (0x00E000)                                                  // and green.)

#define ITEM_ROM        (QL_DRIVES)                                                 // The menu : the drives, then these
#define ITEM_SPEED      (QL_DRIVES + 1)
#define ITEM_MEMORY     (QL_DRIVES + 2)
#define ITEM_START      (QL_DRIVES + 3)
#define ITEM_RESET      (QL_DRIVES + 4)
#define ITEMS           (QL_DRIVES + 5)

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
} ENTRY;

enum { CLOSED,MENU,FILES };

static int page = CLOSED;                                                           // What is shown
static bool popup = false;                                                          // The files, from F7 / F8
static bool romChanged = false;                                                     // Another ROM chosen : at closing
static bool releasing = false;                                                      // Closed : waiting for the keys to go up
static int item = 0;                                                                // The menu's item
static int drive = 0;                                                               // The drive being chosen for
static char directory[FS_MAXFILENAMESIZE+1];                                        // The directory shown ("/..." )
static ENTRY *entries = NULL;
static int entryCount,selected,top;
static bool wasDown[256];
static bool dirty;                                                                  // A key pressed : draw it again
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static uint8_t inverse[ROWS];                                                       // Rows shown reversed
static const uint8_t *roms[2];                                                      // Minerva, JS (NULL : -rom)
static uint32_t font;                                                               // The ROM's font
static const char *speedNames[QL_SPEEDS] = { "7.5MHz (the QL's)","10MHz","16MHz","20MHz","unlimited (flat out)" };

/**
 * @brief      The ROMs the menu can choose between : NULL if the ROM is -rom's.
 */
void QLDriveMenuSetRoms(const uint8_t *minerva,const uint8_t *js) {
    roms[0] = minerva;roms[1] = js;
}

// *******************************************************************************************
//
//                                      The directory
//
// *******************************************************************************************

static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsImage(const char *name) {
    int n = strlen(name);
    return n > 4 && strcasecmp(name + n - 4,".mdv") == 0;
}

static void _Add(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount++].isDirectory = isDirectory;
}

//
//      Read the directory : "(empty)", "(this directory)", then ".." and the directories,
//      then the images.
//
#define ENTRY_EMPTY     (0)
#define ENTRY_THIS      (1)

static void _ReadDirectory(void) {
    entryCount = 0;
    _Add("(empty)",false);
    _Add("(this directory)",false);
    if (strcmp(directory,"/") != 0) _Add("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h >= 0) {
        FSOBJECTINFO info;
        int32_t e;
        while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
            if (e != 0 || info.name[0] == '.') continue;
            if (!info.isDirectory && !_IsImage(info.name)) continue;
            _Add(info.name,info.isDirectory);
        }
        FSCloseDirectory(h);
    }
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
    selected = top = 0;
}

//
//      The full name of an entry : false if it is too long.
//
static bool _FullName(char *buffer,const char *name) {
    if (strlen(directory) + strlen(name) + 1 > FS_MAXFILENAMESIZE) return false;
    strcpy(buffer,directory);
    if (buffer[strlen(buffer)-1] != '/') strcat(buffer,"/");
    strcat(buffer,name);
    return true;
}

//
//      Start where the drive is : in the directory holding its directory or image, with
//      that selected. (QLGetMount() gives "default", "games/arcade.mdv" ...)
//
static void _StartAt(void) {
    const char *mount = QLGetMount(drive);
    const char *slash = strrchr(mount,'/');
    int n = (slash == NULL) ? 0 : slash - mount;
    if (n == 0 || n + 1 > FS_MAXFILENAMESIZE) strcpy(directory,"/");
    else { directory[0] = '/';memcpy(directory + 1,mount,n);directory[n + 1] = '\0'; }
    _ReadDirectory();
    const char *name = (slash == NULL) ? mount : slash + 1;
    if (name[0] == '\0') return;
    for (int i = ENTRY_THIS + 1;i < entryCount;i++) {
        if (strcasecmp(entries[i].name,name) == 0) selected = i;
    }
}

// *******************************************************************************************
//
//                                          Drawing
//
// *******************************************************************************************

static void _Print(int row,const char *s) {
    memset(text[row],' ',COLUMNS);text[row][COLUMNS] = '\0';
    int n = strlen(s);
    memcpy(text[row],s,n > COLUMNS ? COLUMNS : n);
}

//
//      A character, from the ROM's font : 9 bytes, 6 pixels in bits 7-2. col and row
//      count from inside the border (-1 is the border).
//
static void _DrawCharacter(uint8_t *fb,int col,int row,char c,uint32_t ink,uint32_t paper) {
    if (c < 0x20 || c > 0x7E) c = '?';
    uint32_t glyph = font + 2 + (c - 0x1F) * 9;
    int x = BOX_X + (col + 1) * CHAR_W * SCALE,y = BOX_Y + (row + 1) * CHAR_H * SCALE;
    uint8_t inkBytes[3] = { ink & 0xFF,(ink >> 8) & 0xFF,ink >> 16 };
    uint8_t paperBytes[3] = { paper & 0xFF,(paper >> 8) & 0xFF,paper >> 16 };
    for (int line = 0;line < CHAR_H * SCALE;line++) {
        int r = line / SCALE;
        uint8_t bits = (r > 0) ? QLRead(glyph + r - 1) : 0;                         // (The blank line is at the top.)
        uint8_t *p = fb + (y + line) * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL;
        for (int i = 0;i < CHAR_W * SCALE;i++) {
            const uint8_t *b = (bits & (0x80 >> (i / SCALE))) ? inkBytes : paperBytes;
            *p++ = b[0];*p++ = b[1];*p++ = b[2];
        }
    }
}

static const char *_Mount(int d) {
    const char *m = QLGetMount(d);
    return m[0] == '\0' ? "-" : m;
}

static void _MenuText(void) {
    char line[FS_MAXFILENAMESIZE + 32];                                             // (_Print() cuts it to fit.)
    static const char *starts[] = { "Ask (the QL waits for F1 or F2)","1 (F1, monitor)","2 (F2, TV)" };
    _Print(0,"Sinclair QL : drives and settings");
    _Print(1,"");
    for (int i = 0;i < ITEMS;i++) {
        int row = 2 + i + (i >= QL_DRIVES ? 1 : 0);                                 // (A line between.)
        if (i < QL_DRIVES) snprintf(line,sizeof(line)," MDV%d_  %s",i + 1,_Mount(i));
        if (i == ITEM_ROM) snprintf(line,sizeof(line)," ROM    %s",roms[0] == NULL ? "(-rom)" : (qlConfig.js ? "JS" : "Minerva"));
        if (i == ITEM_SPEED) snprintf(line,sizeof(line)," Speed  %s",speedNames[QLGetSpeed()]);
        if (i == ITEM_MEMORY) snprintf(line,sizeof(line)," Memory %dK%s",qlConfig.memory,qlConfig.memory == 128 ? " (the QL's)" : "");
        if (i == ITEM_START) snprintf(line,sizeof(line)," Start  %s",starts[qlConfig.start]);
        if (i == ITEM_RESET) snprintf(line,sizeof(line)," Reset");
        _Print(row,line);
        inverse[row] = (i == item);
    }
    _Print(2 + QL_DRIVES,"");
    for (int row = 3 + ITEMS;row < ROWS - 3;row++) _Print(row,"");
    _Print(ROWS - 3,"LEFT RIGHT change the setting");
    _Print(ROWS - 2,"ENTER choose  DELETE empty the drive  R reset");
    _Print(ROWS - 1,"ESC or F12 close");
}

static void _FilesText(void) {
    char line[FS_MAXFILENAMESIZE + 32];
    snprintf(line,sizeof(line),"MDV%d_ : %s",drive + 1,_Mount(drive));
    _Print(0,line);
    _Print(1,directory);
    _Print(2,"");
    if (selected < top) top = selected;
    if (selected >= top + LIST_ROWS) top = selected - LIST_ROWS + 1;
    for (int i = 0;i < LIST_ROWS;i++) {
        int n = top + i;
        line[0] = '\0';
        if (n < entryCount) snprintf(line,sizeof(line)," %s%s",entries[n].name,entries[n].isDirectory ? "/" : "");
        _Print(LIST_TOP + i,line);
        inverse[LIST_TOP + i] = (n == selected && n < entryCount);
    }
    _Print(ROWS - 3,"");
    _Print(ROWS - 2,"ENTER choose (or go into a directory)");
    _Print(ROWS - 1,popup ? "ESC close" : "ESC back");
}

//
//      The frame, with the commit the emulator was built from in its bottom edge, right
//      justified : drawn when it is opened, and then all the rows are.
//
static void _DrawFrame(uint8_t *fb) {
    DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    const char *commit = BUILD_COMMIT;
    int start = COLUMNS + 1 - (int)strlen(commit);
    for (int i = 0;commit[i] != '\0';i++) _DrawCharacter(fb,start + i,ROWS,commit[i],COLOUR_PAPER,COLOUR_BORDER);
    DSPFlush(BOX_Y,BOX_HEIGHT);
}

//
//      Draw what has changed. The display shows the frame buffer as it is written, so only
//      the rows that are different are drawn, each over the old one : nothing is cleared
//      first, which would flash.
//
static void _Draw(bool all) {
    static char shownText[ROWS][COLUMNS+1];                                         // What is on the display
    static uint8_t shownInverse[ROWS];
    memset(inverse,0,sizeof(inverse));
    if (page == MENU) _MenuText(); else _FilesText();
    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (all) _DrawFrame(fb);
    for (int row = 0;row < ROWS;row++) {
        if (!all && inverse[row] == shownInverse[row] && strcmp(text[row],shownText[row]) == 0) continue;
        uint32_t ink = (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = COLOUR_PAPER;
        if (inverse[row]) { uint32_t t = ink;ink = paper;paper = t; }
        for (int col = 0;col < COLUMNS;col++) _DrawCharacter(fb,col,row,text[row][col],ink,paper);
        DSPFlush(BOX_Y + (row + 1) * CHAR_H * SCALE,CHAR_H * SCALE);
        strcpy(shownText[row],text[row]);shownInverse[row] = inverse[row];
    }
}

// *******************************************************************************************
//
//                                      Keys and choosing
//
// *******************************************************************************************

static bool _Pressed(uint8_t key) {                                                 // Newly down
    bool down = KBDIsUSBKeyDown(key);
    bool pressed = down && !wasDown[key];
    wasDown[key] = down;
    dirty |= pressed;
    return pressed;
}

static bool _AnyKeyDown(void) {
    for (int i = 4;i < 256;i++) if (KBDIsUSBKeyDown(i)) return true;                // (0-3 : none, errors.)
    return false;
}

static void _Close(void) {
    page = CLOSED;releasing = true;
    if (romChanged) QLSetRom(roms[qlConfig.js ? 1 : 0]);                            // Another ROM : this resets the QL.
    else if (qlConfig.memory != QLGetMemory()) QLReset();                           // (Either has the new memory.)
    romChanged = false;
    SNDMute(false);
    ZX8301RedrawAll();                                                              // Draw the whole QL screen again.
}

static void _Open(int what,int d) {
    page = what;drive = d;popup = (what == FILES);
    SNDMute(true);
    for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);                    // Only keys pressed from now.
    if (what == FILES) _StartAt();
    _Draw(true);
}

static void _Put(const char *path) {                                                // Into the drive, kept in ql.cfg.
    if (!QLMount(drive,path)) return;
    QLConfigSave();
    if (popup) _Close(); else page = MENU;
}

static void _ChooseFile(void) {
    ENTRY *e = &entries[selected];
    char name[FS_MAXFILENAMESIZE+1];
    if (selected == ENTRY_EMPTY) {
        _Put("");
    } else if (selected == ENTRY_THIS) {
        _Put(directory);
    } else if (strcmp(e->name,"..") == 0) {                                         // Up a directory
        char *slash = strrchr(directory,'/');
        if (slash == directory) slash[1] = '\0'; else *slash = '\0';
        _ReadDirectory();
    } else if (_FullName(name,e->name)) {
        if (e->isDirectory) {                                                       // Into a directory
            strcpy(directory,name);
            _ReadDirectory();
        } else {                                                                    // An image
            _Put(name);
        }
    }
}

static void _ChooseItem(void) {
    if (item < QL_DRIVES) {
        drive = item;page = FILES;
        _StartAt();
    } else if (item == ITEM_RESET) {
        QLReset();
        _Close();
    }
}

//
//      Change the setting selected, to the one before (-1) or after (1), round and round.
//
static void _ChangeItem(int step) {
    if (item == ITEM_ROM) {                                                         // Used when the menu closes : the
        if (roms[0] == NULL) return;                                                // font is the ROM's in use.
        qlConfig.js = !qlConfig.js;
        romChanged = !romChanged;
    } else if (item == ITEM_SPEED) {
        QLSetSpeed((QLGetSpeed() + QL_SPEEDS + step) % QL_SPEEDS);
        qlConfig.speed = QLGetSpeed();
    } else if (item == ITEM_MEMORY) {                                               // Used when the menu closes
        qlConfig.memory = QLMemoryStep(qlConfig.memory,step);
        QLSetMemory(qlConfig.memory);
    } else if (item == ITEM_START) {
        qlConfig.start = (qlConfig.start + 3 + step) % 3;
        IPCSetStartKey(qlConfig.start == QL_START_MONITOR ? QL_KEY_F1 : (qlConfig.start == QL_START_TV ? QL_KEY_F2 : -1));
    } else {
        return;
    }
    QLConfigSave();
}

static void _MenuKeys(void) {
    if (_Pressed(KEY_UP) && item > 0) item--;
    if (_Pressed(KEY_DOWN) && item < ITEMS - 1) item++;
    if (_Pressed(KEY_DELETE) && item < QL_DRIVES) { QLMount(item,"");QLConfigSave(); }
    if (_Pressed(KEY_LEFT)) _ChangeItem(-1);
    if (_Pressed(KEY_RIGHT)) _ChangeItem(1);
    if (_Pressed(KEY_ENTER) || _Pressed(KEY_KPENTER)) _ChooseItem();
    if (page == MENU && _Pressed(KEY_R)) { QLReset();_Close(); }
    if (page == MENU && (_Pressed(KEY_ESC) || _Pressed(KEY_F12))) _Close();
}

static void _FileKeys(void) {
    if (_Pressed(KEY_UP) && selected > 0) selected--;
    if (_Pressed(KEY_DOWN) && selected < entryCount - 1) selected++;
    if (_Pressed(KEY_PAGEUP)) selected = (selected > LIST_ROWS) ? selected - LIST_ROWS : 0;
    if (_Pressed(KEY_PAGEDOWN)) selected = (selected + LIST_ROWS < entryCount) ? selected + LIST_ROWS : entryCount - 1;
    if (_Pressed(KEY_ENTER) || _Pressed(KEY_KPENTER)) _ChooseFile();
    if (page == FILES && _Pressed(KEY_ESC)) { if (popup) _Close(); else page = MENU; }
    if (page == FILES && popup && (_Pressed(KEY_F7) || _Pressed(KEY_F8))) _Close();
}

/**
 * @brief      The drive menu (F12) and the MDV1_ / MDV2_ popups (F7, F8). Call it each
 *             time round the main loop.
 *
 * @return     true if one is open : the QL should not run.
 */
bool QLDriveMenuUpdate(void) {
    if (releasing) {                                                                // So the QL doesn't get them.
        releasing = _AnyKeyDown();
        if (releasing) return true;
        for (int i = 0;i < 256;i++) wasDown[i] = false;
    }
    if (page == CLOSED) {
        bool f12 = _Pressed(KEY_F12),f7 = _Pressed(KEY_F7),f8 = _Pressed(KEY_F8);
        #ifdef CPU_DEBUGGER
        if (DBGIsShowing()) return false;                                           // (F7, F8 are its own there.)
        #endif
        if (!(f12 || f7 || f8) || !STGIsAvailable()) return false;
        if ((font = QLFontAddress()) == 0) return false;
        if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
        if (entries == NULL) return false;
        _Open(f12 ? MENU : FILES,f8 ? 1 : 0);
        return true;
    }
    dirty = false;
    if (page == MENU) _MenuKeys(); else _FileKeys();
    if (page != CLOSED && dirty) _Draw(false);
    return true;
}
