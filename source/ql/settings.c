// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   Keeps the menu's settings in a file on the storage.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is ql.cfg : a line for each, its name and a number, or what is in a drive. A line that isn't known,
//      or a number that can't be, is ignored. It is written when the menu closes, if something was
//      changed. The command line's options are used after it is read, and aren't kept.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "ql_module.h"
#include "storage_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/ql.cfg"
#else
#define FILE_NAME       "/software/sinclair-ql/ql.cfg"                              // The rest of the card is for other things.
#endif
#define FILE_SIZE       (1024)                                                      // The most that is read

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "rom",0,1,QLGetRom,QLChooseRom },                                             // 0 Minerva, 1 JS
    { "memory",128,896,QLGetNextMemory,QLSetMemory },                               // K
    { "start",0,2,QLGetStart,QLSetStart },                                          // 0 the QL asks, 1 F1, 2 F2
    { "cpu",7,20,QLGetClock,QLSetClock },                                           // MHz (7 is 7.5)
    { "speed",0,QL_MAX_SPEED,QLGetSpeed,QLSetSpeed }                                // Times real speed, 0 for flat out
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Read the settings, if there are any. The storage must have been started.
 *
 * @return     false if there are none.
 */
bool SETLoad(void) {
    char data[FILE_SIZE+1],name[16];
    int value;
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0) return false;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        int drive = 0;
        while (drive < QL_DRIVES && (strncasecmp(line,QLDriveName(drive),4) != 0 || line[4] != ' ')) drive++;
        if (drive < QL_DRIVES) {
            if (!QLMount(drive,line + 5)) LOG("%s_ : %s isn't there",QLDriveName(drive),line + 5);
            continue;
        }
        if (sscanf(line,"%15s %d",name,&value) != 2) continue;
        for (int i = 0;i < SETTINGS;i++) {
            if (strcmp(name,settings[i].name) == 0 && value >= settings[i].low && value <= settings[i].high) settings[i].set(value);
        }
    }
    return true;
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    for (int d = 0;d < QL_DRIVES;d++) {
        if (QLGetMount(d)[0] != '\0') size += snprintf(data + size,sizeof(data) - size,"%s %s\n",QLDriveName(d),QLGetMount(d));
    }
    #ifndef RUNTIME
    if (STGIsAvailable()) FSCreateDirectory("/software"),FSCreateDirectory("/software/sinclair-ql");
    #endif
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
