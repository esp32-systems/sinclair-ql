// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_directory.c
//      Purpose :   A directory on the storage as a drive.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Names : a QDOS name matches a file on the storage, ignoring case, with each '.' of
//      the storage's name as '_' (so "hello_bas" is hello.bas, or hello_bas). A directory
//      in it is part of the name too : "games_pengi" is games/pengi. A new file is made
//      with the name as QDOS gives it, in the directory it names if there is one.
//
//      MDV1_ to MDV4_ list all the files, in directories or not. WIN1_ lists one directory, as
//      hard drives do : those in it are entries of type 255. "DIR win1_games" lists games.
//
//      Headers : QDOS keeps a file type and data space with an executable file (EXEC). On
//      the storage they are at the end of the file, as QL cross compilers do : "XTcc",
//      then the data space (4 bytes, high byte first). The file's length doesn't count
//      them. Other files are only their data.
//

#include <ctype.h>
#include "ql_drive.h"

#define TRAILER_SIZE    (8)                                                         // "XTcc" and the data space
#define DEPTH_MAX       (8)                                                         // Directories in directories

/**
 * @brief      Join three strings into a path on the storage (FS_MAXFILENAMESIZE at most).
 *
 * @return     false (and an empty path) if it is too long.
 */
static bool _Join(char *out,const char *a,const char *b,const char *c) {
    if (strlen(a) + strlen(b) + strlen(c) > FS_MAXFILENAMESIZE) { out[0] = '\0';return false; }
    strcpy(out,a);strcat(out,b);strcat(out,c);
    return true;
}

/**
 * @brief      A storage name as QDOS sees it : '.' is '_'.
 */
static void _AsQDOS(const char *name,char *out) {
    int n = 0;
    for (;*name != '\0' && n < QL_NAME_MAX;name++) out[n++] = (*name == '.') ? '_' : *name;
    out[n] = '\0';
}

/**
 * @return     true if the QDOS name starts with this storage name, then '_' (a directory)
 *             or ends there (a file) : how much of it was used, 0 if it doesn't.
 */
static int _Prefix(const char *qdos,const char *storage,bool directory) {
    char as[QL_NAME_MAX + 1];
    _AsQDOS(storage,as);
    int n = strlen(as);
    if (n == 0 || strlen(qdos) < (size_t)n) return 0;
    for (int i = 0;i < n;i++) if (toupper((uint8_t)qdos[i]) != toupper((uint8_t)as[i])) return 0;
    if (directory) return (qdos[n] == '_') ? n + 1 : 0;
    return (qdos[n] == '\0') ? n : 0;
}

/**
 * @brief      Find a QDOS name in a directory of the storage.
 *
 * @param      directory  Where to look
 * @param      name       The QDOS name
 * @param      path       Its path, if found ; else where a new file of that name goes
 * @param      size       Its size
 *
 * @return     true if found.
 */
static bool _Find(const char *directory,const char *name,char *path,uint32_t *size,int depth) {
    _Join(path,directory,"/",name);                       // (If not found.)
    int32_t h = FSOpenDirectory((char *)directory);
    if (h < 0) return false;
    FSOBJECTINFO info;
    char inside[FS_MAXFILENAMESIZE + 1] = "";
    int insideAt = 0;
    bool found = false;
    int32_t e;
    while (!found && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.') continue;
        if (!info.isDirectory && _Prefix(name,info.name,false)) {
            _Join(path,directory,"/",info.name);
            *size = info.size;
            found = true;
        } else if (info.isDirectory && depth < DEPTH_MAX && insideAt == 0) {
            int n = _Prefix(name,info.name,true);
            if (n > 0) { _Join(inside,directory,"/",info.name);insideAt = n; }
        }
    }
    FSCloseDirectory(h);
    if (found) return true;
    if (insideAt > 0 && name[insideAt] != '\0') {                                   // In a directory it names.
        return _Find(inside,name + insideAt,path,size,depth + 1);
    }
    return false;
}

/**
 * @brief      Read an executable's trailer, if it has one : the type, the data space, the
 *             length without it.
 */
static void _ReadTrailer(QLFILE *f,uint32_t size) {
    f->length = size;
    if (size < TRAILER_SIZE) return;
    uint8_t t[TRAILER_SIZE];
    if (FSSeek(f->handle,size - TRAILER_SIZE) < 0 || FSRead(f->handle,t,TRAILER_SIZE) != TRAILER_SIZE) return;
    if (memcmp(t,"XTcc",4) != 0) return;
    f->type = 1;
    f->dataSpace = ((uint32_t)t[4] << 24) | (t[5] << 16) | (t[6] << 8) | t[7];
    f->length = size - TRAILER_SIZE;
}

static int32_t _Open(QLFILE *f,int key) {
    const char *root = QLDrivePath(f->drive);
    uint32_t size = 0;
    bool exists = _Find(root,f->name,f->path,&size,0);
    if (exists && key == KEY_NEW) return ERR_EX;
    if (!exists && key <= KEY_SHARE) return ERR_NF;
    if (key >= KEY_NEW) {                                                           // New, or overwritten
        if (FSCreate(f->path) < 0) return ERR_BN;
        size = 0;
    }
    f->handle = FSOpen(f->path);
    if (f->handle < 0) return ERR_NF;
    _ReadTrailer(f,size);
    if (key >= KEY_NEW) f->changed = true;
    return 0;
}

static int32_t _Read(QLFILE *f,uint32_t position,uint8_t *data,uint32_t count) {
    if (FSSeek(f->handle,position) < 0) return ERR_FE;
    int32_t n = FSRead(f->handle,data,count);
    return (n < 0) ? ERR_FE : n;
}

static int32_t _Write(QLFILE *f,uint32_t position,const uint8_t *data,uint32_t count) {
    if (FSSeek(f->handle,position) < 0) return ERR_FE;
    int32_t n = FSWrite(f->handle,(void *)data,count);
    return (n < 0) ? ERR_DF : n;
}

static int32_t _Close(QLFILE *f) {
    if (f->handle < 0) return 0;
    if (f->changed && f->type == 1) {                                               // An executable : its trailer.
        uint8_t t[TRAILER_SIZE] = { 'X','T','c','c',f->dataSpace >> 24,f->dataSpace >> 16,f->dataSpace >> 8,f->dataSpace };
        _Write(f,f->length,t,TRAILER_SIZE);
    }
    FSClose(f->handle);
    f->handle = -1;
    return 0;
}

/**
 * @brief      Truncate at the position : copied to a new file (the storage can't
 *             truncate), which then replaces it.
 */
static int32_t _Truncate(QLFILE *f) {
    char temporary[FS_MAXFILENAMESIZE + 1];
    if (!_Join(temporary,f->path,".tmp","")) return ERR_BN;
    if (FSCreate(temporary) < 0) return ERR_DF;
    int32_t out = FSOpen(temporary);
    if (out < 0) return ERR_DF;
    static uint8_t buffer[512];
    int32_t e = 0;
    for (uint32_t at = 0;at < f->position && e == 0;at += sizeof(buffer)) {
        uint32_t n = f->position - at;
        if (n > sizeof(buffer)) n = sizeof(buffer);
        if (_Read(f,at,buffer,n) != (int32_t)n || FSWrite(out,buffer,n) != (int32_t)n) e = ERR_DF;
    }
    FSClose(out);
    FSClose(f->handle);
    if (e == 0 && (FSDelete(f->path) < 0 || FSRename(temporary,f->path) < 0)) e = ERR_DF;
    if (e != 0) FSDelete(temporary);
    f->handle = FSOpen(f->path);
    return (f->handle < 0) ? ERR_FE : e;
}

static int32_t _Rename(QLFILE *f,const char *name) {
    char path[FS_MAXFILENAMESIZE + 1];
    uint32_t size;
    if (_Find(QLDrivePath(f->drive),name,path,&size,0)) return ERR_EX;
    FSClose(f->handle);
    int32_t e = FSRename(f->path,path);
    if (e == 0) strcpy(f->path,path);
    f->handle = FSOpen(f->path);
    return (e < 0) ? ERR_BN : 0;
}

static const char *_FindDirectory(int drive,const char *name,char *path,char *prefix);

static int32_t _Remove(int drive,const char *name) {
    char path[FS_MAXFILENAMESIZE + 1];
    uint32_t size;
    if (!_Find(QLDrivePath(drive),name,path,&size,0)) {
        char prefix[QL_NAME_MAX + 2];                                               // An empty directory of WIN1_'s ?
        if (drive != QL_WIN1 || *_FindDirectory(drive,name,path,prefix) != '\0' || prefix[0] == '\0') return ERR_NF;
        return (FSRemove(path) < 0) ? ERR_IU : 0;
    }
    return (FSDelete(path) < 0) ? ERR_IU : 0;
}

/**
 * @brief      Find the last directory that a QDOS name names. "games_old_x" is in games/old, or games, or the drive's.
 *
 * @param      path    It
 * @param      prefix  How much of the name it was, with a "_" after each
 *
 * @return     What is left of the name.
 */
static const char *_FindDirectory(int drive,const char *name,char *path,char *prefix) {
    strcpy(path,QLDrivePath(drive));prefix[0] = '\0';
    char all[QL_NAME_MAX + 2];
    const int n = strlen(name);
    snprintf(all,sizeof(all),"%s%s",name,(n > 0 && name[n - 1] != '_') ? "_" : "");
    int at = 0;
    for (int depth = 0;depth < DEPTH_MAX && all[at] != '\0';depth++) {
        int32_t h = FSOpenDirectory(path);
        if (h < 0) break;
        FSOBJECTINFO info;
        int32_t e;
        int used = 0;
        while (used == 0 && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
            if (e == 0 && info.isDirectory && info.name[0] != '.') used = _Prefix(all + at,info.name,true);
        }
        FSCloseDirectory(h);
        if (used == 0 || strlen(path) + strlen(info.name) + 1 > FS_MAXFILENAMESIZE) break;
        strcat(path,"/");strcat(path,info.name);
        at += used;
    }
    memcpy(prefix,all,at);prefix[at] = '\0';
    return name + ((at < n) ? at : n);
}

static int32_t _MakeDirectory(int drive,const char *name) {
    char path[FS_MAXFILENAMESIZE + 1],prefix[QL_NAME_MAX + 2],leaf[QL_NAME_MAX + 1];
    uint32_t size;
    if (_Find(QLDrivePath(drive),name,path,&size,0)) return ERR_EX;
    strcpy(leaf,_FindDirectory(drive,name,path,prefix));
    int n = strlen(leaf);
    if (n > 0 && leaf[n - 1] == '_') leaf[--n] = '\0';
    if (n == 0) return ERR_EX;
    if (strlen(path) + n + 1 > FS_MAXFILENAMESIZE) return ERR_BN;
    strcat(path,"/");strcat(path,leaf);
    return (FSCreateDirectory(path) < 0) ? ERR_BN : 0;
}

// *******************************************************************************************
//
//                                      The directory
//
// *******************************************************************************************

typedef struct _Listing {
    uint8_t *data;
    uint32_t size,capacity;
} LISTING;

/**
 * @brief      Add a directory's files to the listing, their names after a prefix.
 *
 * @param      isAll  true to go into the directories in it, false to list them
 */
static void _List(const char *directory,const char *prefix,LISTING *l,int depth,bool isAll) {
    int32_t h = FSOpenDirectory((char *)directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0 || info.name[0] == '.') continue;
        char name[FS_MAXFILENAMESIZE + 1],as[QL_NAME_MAX + 1];
        _AsQDOS(info.name,as);
        if (!_Join(name,prefix,as,"")) continue;
        if (info.isDirectory && isAll) {
            if (depth >= DEPTH_MAX || strlen(name) >= QL_NAME_MAX) continue;
            char path[FS_MAXFILENAMESIZE + 1],inside[FS_MAXFILENAMESIZE + 1];
            _Join(path,directory,"/",info.name);
            _Join(inside,name,"_","");
            FSCloseDirectory(h);                                                    // (One open at a time : the
            _List(path,inside,l,depth + 1,true);                                         // storage may allow no more.)
            h = FSOpenDirectory((char *)directory);                                 // Then back, past it.
            if (h < 0) return;
            FSOBJECTINFO skip;
            while ((e = FSReadDirectory(h,&skip)) == 0 || e == FSERR_BADNAME) {
                if (e == 0 && strcmp(skip.name,info.name) == 0) break;
            }
            continue;
        }
        if (strlen(name) > QL_NAME_MAX) continue;
        if (l->size + 64 > l->capacity) {
            l->capacity = l->capacity * 2 + 64 * 16;
            uint8_t *more = realloc(l->data,l->capacity);
            if (more == NULL) break;
            l->data = more;
        }
        QLFILE f;
        memset(&f,0,sizeof(f));
        strcpy(f.name,name);
        f.length = info.size;
        if (info.isDirectory) { f.type = TYPE_DIRECTORY;f.length = 0; }
        else if (info.size >= TRAILER_SIZE) {                                            // An executable ?
            char path[FS_MAXFILENAMESIZE + 1];
            _Join(path,directory,"/",info.name);
            f.handle = FSOpen(path);
            if (f.handle >= 0) { _ReadTrailer(&f,info.size);FSClose(f.handle); }
        }
        QLMakeHeader(l->data + l->size,&f);
        l->size += 64;
    }
    FSCloseDirectory(h);
}

static int32_t _Directory(int drive,const char *prefix,uint8_t **listing,uint32_t *size) {
    LISTING l = { NULL,0,0 };
    char path[FS_MAXFILENAMESIZE + 1],inside[QL_NAME_MAX + 2];
    _FindDirectory(drive,prefix,path,inside);
    _List(path,inside,&l,0,drive != QL_WIN1);
    *listing = (l.data != NULL) ? l.data : malloc(1);
    *size = l.size;
    return 0;
}

/**
 * @brief      The medium : the directory's name ; the sectors, as a microdrive's (512
 *             bytes), the files used and plenty empty.
 */
static int32_t _Info(int drive,char *medium,int *good,int *empty) {
    const char *path = QLDrivePath(drive);
    const char *leaf = strrchr(path,'/');
    leaf = (leaf != NULL) ? leaf + 1 : path;
    memset(medium,' ',10);
    for (int i = 0;i < 10 && leaf[i] != '\0';i++) medium[i] = leaf[i];
    *good = *empty = 0x7FFF;                                                        // (Shown as signed numbers.)
    if (drive == QL_WIN1) return 0;                                                 // It may have thousands.
    uint8_t *listing = NULL;
    uint32_t size = 0,used = 0;
    _Directory(drive,"",&listing,&size);
    for (uint32_t i = 0;i < size;i += 64) {
        uint32_t length = ((uint32_t)listing[i] << 24) | (listing[i+1] << 16) | (listing[i+2] << 8) | listing[i+3];
        used += (length + 511) / 512;
    }
    free(listing);
    *empty = 0x7FFF - (used > 0x7FFF ? 0x7FFF : used);
    return 0;
}

static int32_t _Format(int drive,const char *medium,int *good,int *total) {
    int empty;                                                                      // A directory isn't emptied.
    char name[11];
    _Info(drive,name,total,&empty);
    *good = empty;
    return 0;
}

const DRIVEKIND qlDirectoryDrive = {
    _Open,_Read,_Write,_Close,_Truncate,_Rename,_Remove,_MakeDirectory,_Directory,_Info,_Format
};
