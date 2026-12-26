// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_device.c
//      Purpose :   The drives' device driver : the driver ROM at $C000, and its traps to C.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      QDOS starts a ROM in the cartridge port ($C000) at start up : it prints its name and
//      calls its initialisation. That links directory device drivers named MDV and WIN, ahead
//      of the ROM's own, so MDV1_ to MDV4_ and WIN1_ are ours. The initialisation writes TRAP_RESET :
//      no files are open. Each of its entries writes a byte to
//      $1C000, which calls QLDeviceTrap() : the work is done here, in C, with the 68008's
//      registers, and the error code put in D0. The ROM sets the flags from D0 and returns.
//
//      The ROM is source/components/ql/rom/driver.asm. Its entries, as the QL Technical Guide's
//      directory device drivers :
//
//          Open        A0 the channel block, A1 the physical definition block (the drive
//                      number at $14), the key at $1C(A0), the name at $32(A0)
//          I/O         A0 the channel block, D0 the operation, D1 D2 A1 its parameters
//          Close       The file closed ; then, in the ROM, the channel unlinked from the
//                      file system's list (UT.UNLNK) and its memory given back (MM.RECHP).
//          Format      D1 the drive, A1 the name ("MDV1_name")
//
//      A channel block holds our file's number at $1E, and CHANNEL_MAGIC at $20.
//
//      At start up the ROM also puts Toolkit II (if there is one : QLSetToolkit()) in the
//      resident procedure area : Toolkit size gives its size in D1 (0 : none), Toolkit
//      copy copies it to A0. Then Started : the start key (F1 / F2) is timed from then.
//
//      MOUNT drive [,name$] (SuperBASIC) : D3 parameters as strings at A1, each a word
//      length then the characters, to an even address.
//

#include <ctype.h>
#include <stdlib.h>
#include <strings.h>
#include "ql_drive.h"

#define CHANNEL_MAGIC   (0x514C4644)                                                // "QLFD"
#define FILES_MAX       (32)                                                        // Open at once, at most

enum { TRAP_RESET = 0,TRAP_OPEN,TRAP_IO,TRAP_CLOSE,TRAP_FORMAT,TRAP_TOOLKIT_SIZE,TRAP_TOOLKIT_COPY,TRAP_STARTED,TRAP_MOUNT,
       TRAP_OPEN_WIN,TRAP_FORMAT_WIN,TRAP_MAKE_DIR };                               // // As driver.asm

static QLFILE files[FILES_MAX];
static int32_t _MountKeyword(void);
static int32_t _MakeDirectoryKeyword(void);
static const uint8_t *toolkit = NULL;                                               // Toolkit II, NULL : none
static uint32_t toolkitSize = 0;
static struct {
    char path[FS_MAXFILENAMESIZE + 1];                                              // "" : nothing in it
    const DRIVEKIND *kind;
    void *image;
} drives[QL_DRIVES];

#define D(n)            (cpu68k.r[n])
#define A(n)            (cpu68k.r[8 + (n)])

// *******************************************************************************************
//
//                                      The QL's memory
//
// *******************************************************************************************

static uint16_t _Word(uint32_t a) { return (QLRead(a) << 8) | QLRead(a + 1); }
static uint32_t _Long(uint32_t a) { return ((uint32_t)_Word(a) << 16) | _Word(a + 2); }
static void _SetWord(uint32_t a,uint16_t w) { QLWrite(a,w >> 8);QLWrite(a + 1,w & 0xFF); }
static void _SetLong(uint32_t a,uint32_t l) { _SetWord(a,l >> 16);_SetWord(a + 2,l & 0xFFFF); }

/**
 * @brief      A QDOS string (a word of length, then the characters) from the QL.
 */
static void _String(uint32_t a,char *text,int max) {
    int n = _Word(a);
    if (n > max) n = max;
    for (int i = 0;i < n;i++) text[i] = QLRead(a + 2 + i);
    text[n] = '\0';
}

// *******************************************************************************************
//
//                                      Helpers
//
// *******************************************************************************************

/**
 * @return     true if two QDOS names are the same, ignoring case.
 */
bool QLNamesMatch(const char *a,const char *b) {
    while (*a != '\0' && toupper((uint8_t)*a) == toupper((uint8_t)*b)) { a++;b++; }
    return *a == '\0' && *b == '\0';
}

/**
 * @brief      A file's 64 byte header, as in a directory : the length counts the header.
 */
void QLMakeHeader(uint8_t *e,QLFILE *f) {
    memset(e,0,64);
    uint32_t length = f->length + 64;
    e[0] = length >> 24;e[1] = length >> 16;e[2] = length >> 8;e[3] = length;
    e[4] = f->access;e[5] = f->type;
    for (int i = 0;i < 4;i++) { e[6+i] = f->dataSpace >> (24 - i * 8);e[10+i] = f->extra >> (24 - i * 8); }
    int n = strlen(f->name);
    e[14] = 0;e[15] = n;
    memcpy(e + 16,f->name,n);
    for (int i = 0;i < 4;i++) e[52+i] = f->updated >> (24 - i * 8);
}

/**
 * @brief      Strip a device from a name : "mdv1_fred" is "fred".
 */
static const char *_StripDevice(const char *name) {
    if (strlen(name) >= 5 && isalpha((uint8_t)name[0]) && isalpha((uint8_t)name[1]) && isalpha((uint8_t)name[2]) &&
                isdigit((uint8_t)name[3]) && name[4] == '_') return name + 5;
    return name;
}

static QLFILE *_Channel(void) {                                                     // The file of the channel at A0
    uint32_t chan = A(0);
    if (_Long(chan + 0x20) != CHANNEL_MAGIC) return NULL;
    int n = _Word(chan + 0x1E);
    return (n < FILES_MAX && files[n].inUse) ? &files[n] : NULL;
}

static void _Free(QLFILE *f) {
    free(f->listing);
    memset(f,0,sizeof(QLFILE));
}

// *******************************************************************************************
//
//                                      Open and close
//
// *******************************************************************************************

static int _DriveOf(int first,int number) {                                         // -1 : it isn't one
    return (number >= 1 && number <= ((first == QL_WIN1) ? 1 : QL_MDVS)) ? first + number - 1 : -1;
}

/**
 * @brief      Open : a file, a directory, or delete one (key -1).
 *
 * @param[in]  first  The device's first drive : 0 for MDV1_, QL_WIN1
 */
static int32_t _Open(int first) {
    uint32_t chan = A(0);
    int drive = _DriveOf(first,QLRead(A(1) + 0x14));                                // MDV1_ is 1.
    int key = (int8_t)QLRead(chan + 0x1C);
    if (drive < 0 || drive >= QL_DRIVES) return ERR_NF;
    const DRIVEKIND *kind = QLDriveKind(drive);
    if (kind == NULL) return ERR_NF;
    char name[QL_NAME_MAX + 1];
    _String(chan + 0x32,name,QL_NAME_MAX);
    if (key < 0) return kind->remove(drive,name);                                   // Delete

    int n = 0;
    while (n < FILES_MAX && files[n].inUse) n++;
    if (n == FILES_MAX) return ERR_NO;                                              // (Channel table full.)
    QLFILE *f = &files[n];
    memset(f,0,sizeof(QLFILE));
    f->drive = drive;f->handle = -1;f->fileNumber = -1;
    strcpy(f->name,name);
    int32_t e;
    if (key == KEY_DIRECTORY || (name[0] == '\0' && key <= KEY_SHARE)) {            // A directory : its entries.
        uint32_t size = 0;
        e = kind->list(drive,name,&f->listing,&size);
        f->length = size;f->type = TYPE_DIRECTORY;
    } else {
        f->updated = ZX8302GetClock();
        e = kind->open(f,key);
    }
    if (e < 0) { _Free(f);return e; }
    f->inUse = true;
    _SetWord(chan + 0x1E,n);
    _SetLong(chan + 0x20,CHANNEL_MAGIC);
    return 0;
}

/**
 * @brief      Close : the file, and the drive's count of open files ($22 of its physical
 *             definition block). The ROM does the rest.
 */
static int32_t _Close(void) {
    QLFILE *f = _Channel();
    if (f == NULL) return 0;
    if (f->listing == NULL && !f->gone && QLDriveKind(f->drive) != NULL) QLDriveKind(f->drive)->close(f);
    _SetLong(A(0) + 0x20,0);
    uint32_t pdb = _Long(A(6) + 0x100 + QLRead(A(0) + 0x1D) * 4);                  // sv.fsdef
    if (pdb != 0) QLWrite(pdb + 0x22,QLRead(pdb + 0x22) - 1);
    _Free(f);
    return 0;
}

// *******************************************************************************************
//
//                                          I/O
//
// *******************************************************************************************

static int32_t _ReadBytes(QLFILE *f,uint32_t position,uint8_t *data,uint32_t count) {
    if (position >= f->length) return 0;
    if (count > f->length - position) count = f->length - position;
    if (f->listing != NULL) { memcpy(data,f->listing + position,count);return count; }
    return QLDriveKind(f->drive)->read(f,position,data,count);
}

static int32_t _WriteBytes(QLFILE *f,const uint8_t *data,uint32_t count) {
    if (f->listing != NULL) return ERR_RO;
    int32_t done = QLDriveKind(f->drive)->write(f,f->position,data,count);
    if (done < 0) return done;
    f->position += done;
    if (f->position > f->length) f->length = f->position;
    f->changed = true;
    return (done < (int32_t)count) ? ERR_DF : 0;
}

/**
 * @brief      Read into the QL's memory at A1 : up to count bytes, to an LF (included) if
 *             line. D1 (the word) is the count, A1 moves on.
 */
static int32_t _Fetch(QLFILE *f,uint32_t count,bool line) {
    static uint8_t buffer[512];
    uint32_t done = 0;
    int32_t e = 0;
    bool found = false;
    while (done < count && !found) {
        uint32_t want = count - done;
        if (want > sizeof(buffer)) want = sizeof(buffer);
        int32_t got = _ReadBytes(f,f->position,buffer,want);
        if (got < 0) { e = got;break; }
        if (got == 0) { e = (done == 0) ? ERR_EF : 0;break; }
        for (int32_t i = 0;i < got && !found;i++) {
            QLWrite(A(1)++,buffer[i]);
            done++;f->position++;
            found = line && buffer[i] == 0x0A;
        }
    }
    if (line && !found && e == 0 && done == count) e = ERR_BO;                      // A line too long for the buffer
    D(1) = (D(1) & 0xFFFF0000) | (done & 0xFFFF);
    return e;
}

/**
 * @brief      Write count bytes from the QL's memory at A1. D1 is the count, A1 moves on.
 */
static int32_t _Send(QLFILE *f,uint32_t count,bool word) {
    static uint8_t buffer[512];
    uint32_t done = 0;
    int32_t e = 0;
    while (done < count && e == 0) {
        uint32_t n = count - done;
        if (n > sizeof(buffer)) n = sizeof(buffer);
        for (uint32_t i = 0;i < n;i++) buffer[i] = QLRead(A(1) + i);
        e = _WriteBytes(f,buffer,n);
        if (e == 0) { A(1) += n;done += n; }
    }
    D(1) = word ? (D(1) & 0xFFFF0000) | (done & 0xFFFF) : done;
    return e;
}

/**
 * @brief      FS.HEADR : the header, up to D2 bytes, to A1.
 */
static int32_t _ReadHeader(QLFILE *f) {
    uint8_t header[64];
    QLMakeHeader(header,f);
    uint32_t length = f->length;                                                    // (Without the header, here.)
    header[0] = length >> 24;header[1] = length >> 16;header[2] = length >> 8;header[3] = length;
    uint32_t count = D(2) & 0xFFFF;
    if (count > 64) count = 64;
    if (count < 14) return ERR_BO;
    for (uint32_t i = 0;i < count;i++) QLWrite(A(1)++,header[i]);
    D(1) = (D(1) & 0xFFFF0000) | count;
    return 0;
}

/**
 * @brief      Position : absolute or relative. Past the end is the end, and ERR_EF.
 */
static int32_t _Position(QLFILE *f,int32_t to) {
    int32_t e = 0;
    if (to < 0) { to = 0;e = ERR_EF; }
    if ((uint32_t)to > f->length) { to = f->length;e = ERR_EF; }
    f->position = to;
    D(1) = to;
    return e;
}

static int32_t _IO(void) {
    QLFILE *f = _Channel();
    if (f == NULL) return ERR_NO;
    if (f->gone) return ERR_NF;                                                     // (Taken out of the drive.)
    const DRIVEKIND *kind = QLDriveKind(f->drive);
    if (kind == NULL) return ERR_NF;                                                // (Taken out of the drive.)
    uint8_t b;
    int32_t e;
    switch (D(0) & 0xFF) {
        case 0x00:                                                                  // IO.PEND
            return (f->position < f->length) ? 0 : ERR_EF;
        case 0x01:                                                                  // IO.FBYTE
            e = _ReadBytes(f,f->position,&b,1);
            if (e <= 0) return (e < 0) ? e : ERR_EF;
            f->position++;
            D(1) = (D(1) & 0xFFFFFF00) | b;
            return 0;
        case 0x02:                                                                  // IO.FLINE
            return _Fetch(f,D(2) & 0xFFFF,true);
        case 0x03:                                                                  // IO.FSTRG
            return _Fetch(f,D(2) & 0xFFFF,false);
        case 0x05:                                                                  // IO.SBYTE
            b = D(1) & 0xFF;
            return _WriteBytes(f,&b,1);
        case 0x07:                                                                  // IO.SSTRG
            return _Send(f,D(2) & 0xFFFF,true);
        case 0x40:case 0x41:                                                        // FS.CHECK, FS.FLUSH
            return 0;
        case 0x42:                                                                  // FS.POSAB
            return _Position(f,(int32_t)D(1));
        case 0x43:                                                                  // FS.POSRE
            return _Position(f,(int32_t)f->position + (int32_t)D(1));
        case 0x45: {                                                                // FS.MDINF
            char medium[11];
            int good = 0,empty = 0;
            e = kind->info(f->drive,medium,&good,&empty);
            if (e < 0) return e;
            for (int i = 0;i < 10;i++) QLWrite(A(1) + i,medium[i]);
            D(1) = ((uint32_t)empty << 16) | (good & 0xFFFF);
            return 0;
        }
        case 0x46:                                                                  // FS.HEADS
            if (f->listing != NULL) return ERR_RO;
            f->access = QLRead(A(1) + 4);f->type = QLRead(A(1) + 5);
            f->dataSpace = _Long(A(1) + 6);f->extra = _Long(A(1) + 10);
            f->changed = true;
            D(1) = (D(1) & 0xFFFF0000) | 14;
            return 0;
        case 0x47:                                                                  // FS.HEADR
            return _ReadHeader(f);
        case 0x48: {                                                                // FS.LOAD
            uint32_t want = D(2);
            e = _Fetch(f,want,false);
            D(1) = 0;
            return (e == ERR_EF) ? 0 : e;
        }
        case 0x49:                                                                  // FS.SAVE
            return _Send(f,D(2),false);
        case 0x4A: {                                                                // FS.RENAM
            if (f->listing != NULL) return ERR_RO;
            char name[QL_NAME_MAX + 6];
            _String(A(1),name,QL_NAME_MAX + 5);
            e = kind->rename(f,_StripDevice(name));
            if (e == 0) strcpy(f->name,_StripDevice(name));
            return e;
        }
        case 0x4D:                                                                  // IOF.MKDR : an empty file becomes one
            if (f->listing != NULL || kind->makeDirectory == NULL) return ERR_BP;
            if (f->length != 0) return ERR_IU;
            kind->close(f);
            e = kind->remove(f->drive,f->name);
            if (e == 0) e = kind->makeDirectory(f->drive,f->name);
            f->listing = malloc(1);f->type = TYPE_DIRECTORY;                        // (Nothing in it. Its file has gone.)
            if (f->listing == NULL) { f->gone = true;return ERR_OM; }
            return e;
        case 0x4B:                                                                  // FS.TRUNC
            if (f->listing != NULL) return ERR_RO;
            e = kind->truncate(f);
            if (e == 0) { f->length = f->position;f->changed = true; }
            return e;
    }
    return ERR_BP;
}

// *******************************************************************************************
//
//                                          Format
//
// *******************************************************************************************

static int32_t _Format(int first) {
    int drive = _DriveOf(first,D(1) & 0xFF);
    if (drive < 0 || drive >= QL_DRIVES || QLDriveKind(drive) == NULL) return ERR_NF;
    for (int i = 0;i < FILES_MAX;i++) if (files[i].inUse && files[i].drive == drive) return ERR_IU;
    char name[QL_NAME_MAX + 6];
    _String(A(1),name,QL_NAME_MAX + 5);
    int good = 0,total = 0;
    int32_t e = QLDriveKind(drive)->format(drive,_StripDevice(name),&good,&total);
    D(1) = good;D(2) = total;
    return e;
}

// *******************************************************************************************
//
//                                      The trap
//
// *******************************************************************************************

/**
 * @brief      The driver ROM wrote to $1C000 : do that entry's work.
 *
 * @param[in]  entry  TRAP_RESET ...
 */
void QLDeviceTrap(uint8_t entry) {
    int32_t e = 0;
    switch (entry) {
        case TRAP_RESET:                                                            // Starting : no files open.
            QLDeviceReset();
            return;
        case TRAP_OPEN:     e = _Open(0);break;
        case TRAP_OPEN_WIN: e = _Open(QL_WIN1);break;
        case TRAP_IO:       e = _IO();break;
        case TRAP_CLOSE:    e = _Close();break;
        case TRAP_FORMAT:   e = _Format(0);break;
        case TRAP_FORMAT_WIN: e = _Format(QL_WIN1);break;
        case TRAP_MAKE_DIR: e = _MakeDirectoryKeyword();break;
        case TRAP_TOOLKIT_SIZE:
            D(1) = (toolkit != NULL) ? toolkitSize : 0;
            break;
        case TRAP_TOOLKIT_COPY:
            for (uint32_t i = 0;i < toolkitSize;i++) QLWrite(A(0) + i,toolkit[i]);
            break;
        case TRAP_MOUNT:    e = _MountKeyword();break;
        case TRAP_STARTED:                                                          // The F1 / F2 timed from now.
            IPCRestartStartKey();
            break;
        default:            e = ERR_BP;break;
    }
    D(0) = e;
}

/**
 * @brief      Reset : every file closed (the QL has forgotten them), images written back.
 */
void QLDeviceReset(void) {
    for (int i = 0;i < FILES_MAX;i++) {
        if (files[i].inUse && files[i].listing == NULL && !files[i].gone && QLDriveKind(files[i].drive) != NULL) {
            QLDriveKind(files[i].drive)->close(&files[i]);
        }
        if (files[i].inUse) _Free(&files[i]);
    }
    for (int d = 0;d < QL_DRIVES;d++) QLImageFlush(d);
}

/**
 * @brief      MOUNT drive [,name$] : the drive (1-4), and a directory or MDV image on the
 *             storage ("" or none empties it).
 */
static int32_t _MountKeyword(void) {
    uint32_t a = A(1);
    char text[2][FS_MAXFILENAMESIZE + 1];
    if (D(3) < 1 || D(3) > 2) return ERR_BP;
    for (uint32_t p = 0;p < 2;p++) {
        text[p][0] = '\0';
        if (p >= D(3)) continue;
        uint32_t n = (QLRead(a) << 8) | QLRead(a + 1);
        if (n > FS_MAXFILENAMESIZE) return ERR_BN;
        for (uint32_t i = 0;i < n;i++) text[p][i] = QLRead(a + 2 + i);
        text[p][n] = '\0';
        a += 2 + ((n + 1) & ~1);
    }
    int drive = atoi(text[0]);
    if (drive < 1 || drive > QL_DRIVES) return ERR_BP;
    return QLMount(drive - 1,text[1]) ? 0 : ERR_NF;
}

/**
 * @brief      MAKE_DIR name$ : "win1_games", or "games", which is WIN1_'s too.
 */
static int32_t _MakeDirectoryKeyword(void) {
    char name[QL_NAME_MAX + 6];
    if (D(3) != 1) return ERR_BP;
    _String(A(1),name,QL_NAME_MAX + 5);
    const char *leaf = _StripDevice(name);
    if (leaf != name && strncasecmp(name,"win1_",5) != 0) return ERR_BP;
    const DRIVEKIND *kind = QLDriveKind(QL_WIN1);
    return (kind == NULL) ? ERR_NF : (leaf[0] == '\0' || strlen(leaf) > QL_NAME_MAX) ? ERR_BN : kind->makeDirectory(QL_WIN1,leaf);
}

/**
 * @brief      Toolkit II (a 16K ROM image), put in the resident procedure area by the
 *             driver ROM at the next start up. NULL : none.
 */
void QLSetToolkit(const uint8_t *data,uint32_t size) {
    toolkit = data;toolkitSize = (data != NULL) ? size : 0;
}

bool QLHasToolkit(void) { return toolkit != NULL; }

/**
 * @return     true if a file is open on the drive.
 */
bool QLDriveInUse(int drive) {
    for (int i = 0;i < FILES_MAX;i++) if (files[i].inUse && files[i].drive == drive) return true;
    return false;
}

// *******************************************************************************************
//
//                                      The drives
//
// *******************************************************************************************

/**
 * @brief      Put a directory or an MDV image (a name ending .mdv) in a drive.
 *
 * @param[in]  drive  0-3 (MDV1_ to MDV4_), or QL_WIN1 (only a directory)
 * @param[in]  path   On the storage : NULL or "" empties it
 *
 * @return     false if it isn't there.
 */
bool QLMount(int drive,const char *path) {
    if (drive < 0 || drive >= QL_DRIVES) return false;
    for (int i = 0;i < FILES_MAX;i++) {                                             // Files open on it : closed, gone.
        if (files[i].inUse && files[i].drive == drive && !files[i].gone) {
            if (files[i].listing == NULL && drives[drive].kind != NULL) drives[drive].kind->close(&files[i]);
            files[i].gone = true;
        }
    }
    QLImageForget(drive);
    drives[drive].path[0] = '\0';drives[drive].kind = NULL;
    if (path == NULL || path[0] == '\0') return true;
    while (path[0] == '/' && path[1] != '\0') path++;
    int n = strlen(path);
    bool image = n > 4 && QLNamesMatch(path + n - 4,".mdv");
    if (image && drive == QL_WIN1) return false;
    if (!image) {                                                                   // (An image needn't be there yet :
                                                                                    // FORMAT makes it.)
        int32_t h = FSOpenDirectory((char *)path);
        if (h < 0) return false;
        FSCloseDirectory(h);
    }
    if (strlen(path) >= sizeof(drives[drive].path)) return false;
    strcpy(drives[drive].path,path);
    drives[drive].kind = image ? &qlImageDrive : &qlDirectoryDrive;
    return true;
}

/**
 * @return     What is in a drive : its directory or image, "" if nothing.
 */
const char *QLGetMount(int drive) {
    return (drive >= 0 && drive < QL_DRIVES) ? drives[drive].path : "";
}

const char *QLDriveName(int drive) {
    static const char *names[QL_DRIVES] = { "MDV1","MDV2","MDV3","MDV4","WIN1" };
    return names[drive];
}

const DRIVEKIND *QLDriveKind(int drive) { return drives[drive].kind; }
const char *QLDrivePath(int drive) { return drives[drive].path; }
void *QLDriveImage(int drive) { return drives[drive].image; }
void QLDriveSetImage(int drive,void *image) { drives[drive].image = image; }
