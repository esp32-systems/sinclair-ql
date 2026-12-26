// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_drive.h
//      Purpose :   The drives MDV1_ to MDV4_ : a directory on the storage, or an MDV image.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      ql_device.c is the driver (the QDOS side : open, I/O, close, format) ; it uses a
//      drive through the functions below, ql_directory.c for a directory and ql_mdv.c for
//      an MDV image. Positions and lengths are of the file's data, not counting the 64
//      byte header QDOS keeps with each file.
//

#pragma once

#include "ql_module_local.h"
#include "storage_module.h"

#define QL_NAME_MAX     (36)                                                        // A QDOS file name, at most

#define ERR_NC          (-1)                                                        // QDOS's errors
#define ERR_OM          (-3)
#define ERR_BO          (-5)
#define ERR_NO          (-6)
#define ERR_NF          (-7)
#define ERR_EX          (-8)
#define ERR_IU          (-9)
#define ERR_EF          (-10)
#define ERR_DF          (-11)
#define ERR_BN          (-12)
#define ERR_BP          (-15)
#define ERR_FE          (-16)
#define ERR_NI          (-19)
#define ERR_RO          (-20)

#define TYPE_DIRECTORY  (255)                                                       // A file's type

#define KEY_OLD         (0)                                                         // Open keys
#define KEY_SHARE       (1)
#define KEY_NEW         (2)
#define KEY_OVERWRITE   (3)
#define KEY_DIRECTORY   (4)

typedef struct _QLFile {
    bool inUse;
    int drive;                                                                      // 0-3 MDV1_ to MDV4_, 4 WIN1_
    char name[QL_NAME_MAX + 1];                                                     // QDOS's name
    uint32_t position,length;                                                       // The data
    uint8_t access,type;                                                            // The header
    uint32_t dataSpace,extra,updated;
    bool changed;                                                                   // Written, or the header set
    bool gone;                                                                      // Its drive was changed
    uint8_t *listing;                                                               // A directory : its entries
    int32_t handle;                                                                 // A directory drive : the file,
    char path[FS_MAXFILENAMESIZE + 1];                                              // and its name on the storage
    int fileNumber;                                                                 // An MDV image : the file,
    uint8_t blocks[256];                                                            // and its blocks' sectors
} QLFILE;

//
//      What each kind of drive does. Open (KEY_OLD ... KEY_OVERWRITE) fills in the length
//      and the header ; Read and Write return the bytes done, or an error.
//
typedef struct _DriveKind {
    int32_t (*open)(QLFILE *f,int key);
    int32_t (*read)(QLFILE *f,uint32_t position,uint8_t *data,uint32_t count);
    int32_t (*write)(QLFILE *f,uint32_t position,const uint8_t *data,uint32_t count);
    int32_t (*close)(QLFILE *f);
    int32_t (*truncate)(QLFILE *f);                                                 // At the position
    int32_t (*rename)(QLFILE *f,const char *name);
    int32_t (*remove)(int drive,const char *name);
    int32_t (*makeDirectory)(int drive,const char *name);                           // (NULL : it has none.)
    int32_t (*list)(int drive,const char *prefix,uint8_t **listing,uint32_t *size); // 64 byte entries
    int32_t (*info)(int drive,char *medium,int *good,int *empty);                   // medium : 10 characters
    int32_t (*format)(int drive,const char *medium,int *good,int *total);
} DRIVEKIND;

extern const DRIVEKIND qlDirectoryDrive,qlImageDrive;

const DRIVEKIND *QLDriveKind(int drive);                                            // NULL : nothing in it
const char *QLDrivePath(int drive);                                                 // Its directory or image
void *QLDriveImage(int drive);                                                      // An image's state (ql_mdv.c)
void QLDriveSetImage(int drive,void *image);
bool QLNamesMatch(const char *a,const char *b);                                     // Ignoring case
void QLMakeHeader(uint8_t *entry,QLFILE *f);                                        // A 64 byte header
void QLDeviceTrap(uint8_t entry);                                                   // A write to $1C000
void QLDeviceReset(void);                                                           // Close everything
void QLImageFlush(int drive);                                                       // Write a changed image back
void QLImageForget(int drive);                                                      // (ql_mdv.c)
