// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_config.c
//      Purpose :   ql.cfg : the drive menu's choices, kept on the storage.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      ql.cfg is text, a setting a line, written by the drive menu whenever one is changed :
//
//          rom minerva             minerva or js
//          speed 7.5               7.5, 10, 16, 20 (MHz) or unlimited (flat out)
//          memory 896              K of RAM : 128, 384, 640 or 896
//          machine ql              ql or goldcard
//          start ask               ask, monitor (F1) or tv (F2)
//          mdv1 default            What is in each drive : a directory or an MDV image
//          mdv2 games.mdv          (a drive not named is empty)
//
//      Lines it doesn't know are ignored. Without ql.cfg, MDV1_ is "default" (or
//      "boot.mdv") if there is one.
//

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "ql_module_local.h"
#include "storage_module.h"

#define CONFIG_FILE     "ql.cfg"
#define CONFIG_MAX      (2048)                                                      // The file, at most

QLCONFIG qlConfig = { .memory = QL_MEMORY_DEFAULT };                                // The rest 0 : Minerva, 7.5MHz, ask

static const char *startNames[] = { "ask","monitor","tv" };

/**
 * @brief      A line of ql.cfg : "name value".
 */
static void _Line(char *line) {
    while (isspace((unsigned char)*line)) line++;
    char *value = line;
    while (*value != '\0' && !isspace((unsigned char)*value)) value++;
    if (*value != '\0') *value++ = '\0';
    while (isspace((unsigned char)*value)) value++;
    int n = strlen(value);
    while (n > 0 && isspace((unsigned char)value[n-1])) value[--n] = '\0';
    if (strcasecmp(line,"rom") == 0) qlConfig.js = strcasecmp(value,"js") == 0;
    if (strcasecmp(line,"speed") == 0 && QLSpeedFromName(value) >= 0) qlConfig.speed = QLSpeedFromName(value);
    if (strcasecmp(line,"machine") == 0) qlConfig.machine = strcasecmp(value,"goldcard") == 0 ? QL_MACHINE_GOLD : QL_MACHINE_QL;
    if (strcasecmp(line,"memory") == 0 && QLMemoryIsSize(atoi(value))) qlConfig.memory = atoi(value);
    if (strcasecmp(line,"start") == 0) {
        for (int i = 0;i < 3;i++) if (strcasecmp(value,startNames[i]) == 0) qlConfig.start = i;
    }
    if (strncasecmp(line,"mdv",3) == 0 && line[3] >= '1' && line[3] < '1' + QL_DRIVES && line[4] == '\0' &&
                                                    n <= QL_PATH_MAX) {
        strcpy(qlConfig.drives[line[3] - '1'],value);
    }
}

/**
 * @brief      Read ql.cfg into qlConfig.
 *
 * @return     false if there is none (qlConfig is then as it was).
 */
bool QLConfigLoad(void) {
    if (!STGIsAvailable()) return false;
    int32_t h = FSOpen(CONFIG_FILE);
    if (h < 0) return false;
    static char text[CONFIG_MAX + 1];
    int32_t n = FSRead(h,text,CONFIG_MAX);
    FSClose(h);
    if (n < 0) return false;
    text[n] = '\0';
    qlConfig.found = true;
    for (int d = 0;d < QL_DRIVES;d++) qlConfig.drives[d][0] = '\0';
    char *line = text;
    while (*line != '\0') {
        char *end = line + strcspn(line,"\r\n");
        bool last = (*end == '\0');
        *end = '\0';
        if (line[0] != '#') _Line(line);
        line = last ? end : end + 1;
    }
    return true;
}

/**
 * @brief      Write qlConfig, with what is in the drives now, to ql.cfg.
 *
 * @return     false if it couldn't be written.
 */
bool QLConfigSave(void) {
    if (!STGIsAvailable()) return false;
    static char text[CONFIG_MAX + 256];
    int n = snprintf(text,sizeof(text),"machine %s\nrom %s\nspeed %s\nmemory %d\nstart %s\n",
                     qlConfig.machine == QL_MACHINE_GOLD ? "goldcard" : "ql",qlConfig.js ? "js" : "minerva",
                     QLSpeedName(qlConfig.speed),qlConfig.memory,startNames[qlConfig.start]);
    for (int d = 0;d < QL_DRIVES;d++) {
        strcpy(qlConfig.drives[d],QLGetMount(d));
        if (qlConfig.drives[d][0] != '\0' && n < CONFIG_MAX) {
            n += snprintf(text + n,sizeof(text) - n,"mdv%d %s\n",d + 1,qlConfig.drives[d]);
        }
    }
    if (FSCreate(CONFIG_FILE) < 0) return false;
    int32_t h = FSOpen(CONFIG_FILE);
    if (h < 0) return false;
    bool ok = FSWrite(h,text,n) == n;
    FSClose(h);
    qlConfig.found = true;
    return ok;
}
