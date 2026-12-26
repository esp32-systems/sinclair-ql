// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_mdv.c
//      Purpose :   An MDV image as a drive.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      An MDV image is a cartridge's tape : records of 686 bytes (255 of them, 174930
//      bytes), each a sector or unformatted tape. A sector :
//
//          0-11    Preamble : 10 x $00, 2 x $FF
//          12      $FF (a sector header)
//          13      Its number, 0-254
//          14-23   The medium's name, padded with spaces
//          24-25   A random number (the medium's)
//          26-27   Checksum of 12-25 (see below)
//          28-39   Preamble
//          40-41   The file and block in it ($80 in the map's, $FD 0 if free)
//          42-43   Checksum of 40-41
//          44-51   Preamble : 6 x $00, 2 x $FF
//          52-563  The block : 512 bytes
//          564-565 Its checksum
//          566-685 Padding ($5A)
//
//      A checksum is the sum of the bytes plus $0F0F, low byte first. Records with $FF at
//      12 and a good header checksum are sectors ; so are those with a good block header
//      checksum, as some images (made by other tools) have every header checksum wrong.
//      An image with its bytes swapped in pairs is read, and written back, as it is.
//
//      Sector 0's block is the map : for each sector, its file and block ($F8 0 the map,
//      $FD free). File 0 is the directory : 64 bytes for each file, file n's at n * 64,
//      its length counting the 64 bytes (0 if deleted). Each file's block 0 starts with
//      its header too, the same 64 bytes, so its data starts at 64 in its blocks.
//
//      The image is read whole into memory when first used, changed there, and written
//      back to the storage when a file written is closed, or one is deleted or renamed.
//

#include "storage_module.h"
#include "ql_drive.h"

#define RECORD_SIZE     (686)
#define RECORDS         (255)
#define SECTORS         (255)                                                       // Numbers 0-254 (the map's size)
#define AT_HEADER       (12)
#define AT_SECTOR       (13)
#define AT_NAME         (14)
#define AT_RANDOM       (24)
#define AT_HCHECK       (26)
#define AT_FILE         (40)
#define AT_BLOCK        (41)
#define AT_BCHECK       (42)
#define AT_DATA         (52)
#define AT_DCHECK       (564)
#define BLOCK_SIZE      (512)
#define FILE_FREE       (0xFD)
#define FILE_MAP        (0xF8)
#define NONE            (0xFF)                                                      // No sector (in blocks[])

typedef struct _Image {
    uint8_t *data;                                                                  // The records
    uint32_t size;
    int16_t record[SECTORS];                                                        // Each sector's record, -1 none
    bool changed;
    bool swapped;                                                                   // Its bytes swapped in pairs
} IMAGE;

// *******************************************************************************************
//
//                                      Sectors
//
// *******************************************************************************************

static uint8_t *_Record(IMAGE *m,int sector) { return m->data + m->record[sector] * RECORD_SIZE; }
static uint8_t *_Block(IMAGE *m,int sector) { return _Record(m,sector) + AT_DATA; }
static uint8_t *_Map(IMAGE *m) { return _Block(m,0); }

static void _Checksum(uint8_t *r,int from,int count) {
    uint32_t sum = 0x0F0F;
    for (int i = 0;i < count;i++) sum += r[from + i];
    r[from + count] = sum & 0xFF;r[from + count + 1] = (sum >> 8) & 0xFF;
}

static bool _Checks(const uint8_t *r,int from,int count) {
    uint32_t sum = 0x0F0F;
    for (int i = 0;i < count;i++) sum += r[from + i];
    return r[from + count] == (sum & 0xFF) && r[from + count + 1] == ((sum >> 8) & 0xFF);
}

/**
 * @brief      Set a sector's file and block, in its block header and the map.
 */
static void _Assign(IMAGE *m,int sector,uint8_t file,uint8_t block) {
    uint8_t *r = _Record(m,sector);
    r[AT_FILE] = (file == FILE_MAP) ? 0x80 : file;r[AT_BLOCK] = block;
    _Checksum(r,AT_FILE,2);
    uint8_t *map = _Map(m);
    map[sector * 2] = file;map[sector * 2 + 1] = block;
    _Checksum(_Record(m,0),AT_DATA,BLOCK_SIZE);
    m->changed = true;
}

/**
 * @brief      A file's blocks' sectors, from the map.
 */
static void _Blocks(IMAGE *m,int file,uint8_t *blocks) {
    memset(blocks,NONE,256);
    uint8_t *map = _Map(m);
    for (int s = 1;s < SECTORS;s++) {
        if (m->record[s] >= 0 && map[s * 2] == file) blocks[map[s * 2 + 1]] = s;
    }
}

static void _FreeBlocks(IMAGE *m,int file,int from) {                              // Its blocks from one on
    uint8_t blocks[256];
    _Blocks(m,file,blocks);
    for (int b = from;b < 256;b++) if (blocks[b] != NONE) _Assign(m,blocks[b],FILE_FREE,0);
}

// *******************************************************************************************
//
//                                      A file's bytes
//
// *******************************************************************************************

/**
 * @brief      Read from a file : its header and data, from the start of block 0.
 */
static uint32_t _ReadStream(IMAGE *m,const uint8_t *blocks,uint32_t at,uint8_t *data,uint32_t count) {
    uint32_t done = 0;
    while (done < count) {
        int b = at / BLOCK_SIZE,offset = at % BLOCK_SIZE;
        uint32_t n = BLOCK_SIZE - offset;
        if (n > count - done) n = count - done;
        if (b > 255 || blocks[b] == NONE) memset(data + done,0,n);                 // (Not there : zeros.)
        else memcpy(data + done,_Block(m,blocks[b]) + offset,n);
        done += n;at += n;
    }
    return done;
}

/**
 * @brief      Write to a file, taking free sectors for new blocks.
 *
 * @return     The bytes written : fewer if the medium is full.
 */
static uint32_t _WriteStream(IMAGE *m,int file,uint8_t *blocks,uint32_t at,const uint8_t *data,uint32_t count) {
    uint32_t done = 0;
    uint8_t *map = _Map(m);
    while (done < count) {
        int b = at / BLOCK_SIZE,offset = at % BLOCK_SIZE;
        if (b > 255) break;
        if (blocks[b] == NONE) {                                                    // A new block : a free sector.
            int s = 1;
            while (s < SECTORS && !(m->record[s] >= 0 && map[s * 2] == FILE_FREE)) s++;
            if (s == SECTORS) break;
            blocks[b] = s;
            _Assign(m,s,file,b);
            memset(_Block(m,s),0,BLOCK_SIZE);
        }
        uint32_t n = BLOCK_SIZE - offset;
        if (n > count - done) n = count - done;
        memcpy(_Block(m,blocks[b]) + offset,data + done,n);
        _Checksum(_Record(m,blocks[b]),AT_DATA,BLOCK_SIZE);
        done += n;at += n;
    }
    m->changed = true;
    return done;
}

// *******************************************************************************************
//
//                                  The image and its directory
//
// *******************************************************************************************

/**
 * @brief      Find the sectors : a header ($FF at 12), and a good header or block header
 *             checksum.
 *
 * @return     false if there is no sector 0 (the map).
 */
static bool _FindSectors(IMAGE *m) {
    for (int s = 0;s < SECTORS;s++) m->record[s] = -1;
    for (uint32_t r = 0;r < m->size / RECORD_SIZE;r++) {
        uint8_t *p = m->data + r * RECORD_SIZE;
        if (p[AT_HEADER] != 0xFF || p[AT_SECTOR] >= SECTORS) continue;
        if (!_Checks(p,AT_HEADER,14) && !_Checks(p,AT_FILE,2)) continue;
        if (m->record[p[AT_SECTOR]] < 0) m->record[p[AT_SECTOR]] = r;
    }
    return m->record[0] >= 0;
}

static void _Swap(IMAGE *m) {                                                       // Swap the bytes in pairs.
    for (uint32_t i = 0;i + 1 < m->size;i += 2) { uint8_t t = m->data[i];m->data[i] = m->data[i+1];m->data[i+1] = t; }
}

/**
 * @brief      The drive's image, read from the storage when first used.
 *
 * @return     NULL if it can't be read, or isn't an MDV image.
 */
static IMAGE *_Image(int drive) {
    IMAGE *m = QLDriveImage(drive);
    if (m != NULL) return m;
    const char *path = QLDrivePath(drive);
    uint32_t size = 0;
    int32_t h = FSOpen((char *)path);
    if (h < 0) return NULL;
    m = calloc(1,sizeof(IMAGE));
    if (m != NULL) m->data = malloc(RECORDS * RECORD_SIZE);
    if (m == NULL || m->data == NULL) { FSClose(h);free(m);return NULL; }
    int32_t n;
    while (size < RECORDS * RECORD_SIZE && (n = FSRead(h,m->data + size,RECORDS * RECORD_SIZE - size)) > 0) size += n;
    FSClose(h);
    m->size = size - size % RECORD_SIZE;
    if (!_FindSectors(m)) {                                                         // Its bytes swapped ?
        _Swap(m);
        m->swapped = true;
        if (!_FindSectors(m)) { free(m->data);free(m);return NULL; }               // No map : not formatted.
    }
    QLDriveSetImage(drive,m);
    return m;
}

/**
 * @brief      Write the drive's image back to the storage, if it has changed.
 */
void QLImageFlush(int drive) {
    IMAGE *m = QLDriveImage(drive);
    if (m == NULL || !m->changed) return;
    const char *path = QLDrivePath(drive);
    int32_t h = FSOpen((char *)path);
    if (h < 0 && FSCreate((char *)path) >= 0) h = FSOpen((char *)path);
    if (h < 0) return;
    if (m->swapped) _Swap(m);                                                       // (As it was.)
    if (FSWrite(h,m->data,m->size) == (int32_t)m->size) m->changed = false;
    if (m->swapped) _Swap(m);
    FSClose(h);
}

/**
 * @brief      Forget the drive's image (written back first) : it is changing.
 */
void QLImageForget(int drive) {
    IMAGE *m = QLDriveImage(drive);
    if (m == NULL) return;
    QLImageFlush(drive);
    free(m->data);free(m);
    QLDriveSetImage(drive,NULL);
}

static uint32_t _Long(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

/**
 * @brief      The directory : its length (counting its own 64 byte header).
 */
static uint32_t _DirectoryLength(IMAGE *m,uint8_t *blocks) {
    uint8_t e[4];
    _Blocks(m,0,blocks);
    _ReadStream(m,blocks,0,e,4);
    return _Long(e);
}

/**
 * @return     The file number of a name, -1 if none.
 */
static int _FindFile(IMAGE *m,const char *name,uint8_t *entry) {
    uint8_t blocks[256];
    uint32_t length = _DirectoryLength(m,blocks);
    for (uint32_t n = 1;n * 64 < length;n++) {
        _ReadStream(m,blocks,n * 64,entry,64);
        int l = (entry[14] << 8) | entry[15];
        if (_Long(entry) == 0 || l > QL_NAME_MAX) continue;
        char found[QL_NAME_MAX + 1];
        memcpy(found,entry + 16,l);found[l] = '\0';
        if (QLNamesMatch(found,name)) return n;
    }
    return -1;
}

/**
 * @brief      Write a file's header : in the directory, and at the start of its block 0.
 */
static void _WriteHeader(IMAGE *m,QLFILE *f) {
    uint8_t entry[64],blocks[256];
    QLMakeHeader(entry,f);
    uint32_t length = _DirectoryLength(m,blocks);
    if ((uint32_t)(f->fileNumber + 1) * 64 > length) {                              // The directory grows.
        uint32_t grown = (f->fileNumber + 1) * 64;
        uint8_t l[4] = { grown >> 24,grown >> 16,grown >> 8,grown };
        _WriteStream(m,0,blocks,0,l,4);
    }
    _WriteStream(m,0,blocks,f->fileNumber * 64,entry,64);
    _WriteStream(m,f->fileNumber,f->blocks,0,entry,64);
}

// *******************************************************************************************
//
//                                      The drive
//
// *******************************************************************************************

static int32_t _Open(QLFILE *f,int key) {
    IMAGE *m = _Image(f->drive);
    if (m == NULL) return ERR_NF;
    uint8_t entry[64];
    int n = _FindFile(m,f->name,entry);
    if (n >= 0 && key == KEY_NEW) return ERR_EX;
    if (n < 0 && key <= KEY_SHARE) return ERR_NF;
    if (n >= 0 && key != KEY_OVERWRITE) {                                           // Old
        f->fileNumber = n;
        _Blocks(m,n,f->blocks);
        if (f->blocks[0] != NONE) _ReadStream(m,f->blocks,0,entry,64);             // Its own header, as QDOS's
        if (_Long(entry) < 64) _FindFile(m,f->name,entry);                          // driver reads : the directory's
        f->length = _Long(entry) - 64;                                              // copy can differ (type 0).
        f->access = entry[4];f->type = entry[5];
        f->dataSpace = _Long(entry + 6);f->extra = _Long(entry + 10);
        f->updated = _Long(entry + 52);
        return 0;
    }
    if (n < 0) {                                                                    // New : a free file number.
        uint8_t blocks[256];
        uint32_t length = _DirectoryLength(m,blocks);
        for (n = 1;(uint32_t)n * 64 < length;n++) {
            _ReadStream(m,blocks,n * 64,entry,64);
            if (_Long(entry) == 0) break;
        }
        if (n >= FILE_MAP) return ERR_DF;
    } else {
        _FreeBlocks(m,n,0);                                                         // Overwritten : emptied.
    }
    f->fileNumber = n;
    memset(f->blocks,NONE,256);
    f->length = 0;f->type = 0;f->dataSpace = 0;
    _WriteHeader(m,f);
    if (f->blocks[0] == NONE) return ERR_DF;
    f->changed = true;
    return 0;
}

static int32_t _Read(QLFILE *f,uint32_t position,uint8_t *data,uint32_t count) {
    STGLoading();
    IMAGE *m = _Image(f->drive);
    if (m == NULL) return ERR_NF;
    return _ReadStream(m,f->blocks,position + 64,data,count);
}

static int32_t _Write(QLFILE *f,uint32_t position,const uint8_t *data,uint32_t count) {
    IMAGE *m = _Image(f->drive);
    if (m == NULL) return ERR_NF;
    return _WriteStream(m,f->fileNumber,f->blocks,position + 64,data,count);
}

static int32_t _Close(QLFILE *f) {
    IMAGE *m = _Image(f->drive);
    if (m == NULL || !f->changed) return 0;
    _WriteHeader(m,f);
    QLImageFlush(f->drive);
    return 0;
}

static int32_t _Truncate(QLFILE *f) {
    IMAGE *m = _Image(f->drive);
    if (m == NULL) return ERR_NF;
    int keep = (f->position + 64 + BLOCK_SIZE - 1) / BLOCK_SIZE;
    _FreeBlocks(m,f->fileNumber,keep);
    _Blocks(m,f->fileNumber,f->blocks);
    return 0;
}

static int32_t _Rename(QLFILE *f,const char *name) {
    IMAGE *m = _Image(f->drive);
    uint8_t entry[64];
    if (m == NULL) return ERR_NF;
    if (strlen(name) > QL_NAME_MAX) return ERR_BN;
    if (_FindFile(m,name,entry) >= 0) return ERR_EX;
    strcpy(f->name,name);
    _WriteHeader(m,f);
    QLImageFlush(f->drive);
    return 0;
}

static int32_t _Remove(int drive,const char *name) {
    IMAGE *m = _Image(drive);
    uint8_t entry[64],blocks[256];
    if (m == NULL) return ERR_NF;
    int n = _FindFile(m,name,entry);
    if (n < 0) return ERR_NF;
    _FreeBlocks(m,n,0);
    memset(entry,0,64);
    _DirectoryLength(m,blocks);
    _WriteStream(m,0,blocks,n * 64,entry,64);
    QLImageFlush(drive);
    return 0;
}

static int32_t _Directory(int drive,const char *prefix,uint8_t **listing,uint32_t *size) {
    IMAGE *m = _Image(drive);
    uint8_t blocks[256];
    if (m == NULL) return ERR_NF;
    uint32_t length = _DirectoryLength(m,blocks);
    *listing = malloc(length + 1);
    if (*listing == NULL) return ERR_OM;
    *size = (length >= 64) ? length - 64 : 0;                                      // After its own header.
    _ReadStream(m,blocks,64,*listing,*size);
    return 0;
}

static int32_t _Info(int drive,char *medium,int *good,int *empty) {
    IMAGE *m = _Image(drive);
    if (m == NULL) return ERR_NF;
    memcpy(medium,_Record(m,0) + AT_NAME,10);
    uint8_t *map = _Map(m);
    *good = *empty = 0;
    for (int s = 0;s < SECTORS;s++) {
        if (m->record[s] < 0) continue;
        (*good)++;
        if (map[s * 2] == FILE_FREE) (*empty)++;
    }
    return 0;
}

/**
 * @brief      Format : a new image, every record a sector, all free but the map and an
 *             empty directory.
 */
static int32_t _Format(int drive,const char *medium,int *good,int *total) {
    QLImageForget(drive);
    IMAGE *m = calloc(1,sizeof(IMAGE));
    if (m != NULL) m->data = malloc(RECORDS * RECORD_SIZE);
    if (m == NULL || m->data == NULL) { if (m) free(m);return ERR_OM; }
    m->size = RECORDS * RECORD_SIZE;
    uint16_t random = rand();
    for (int r = 0;r < RECORDS;r++) {
        uint8_t *p = m->data + r * RECORD_SIZE;
        int s = (SECTORS - r) % SECTORS;                                            // 0, 254, 253 ... 1
        memset(p,0,RECORD_SIZE);
        p[10] = p[11] = 0xFF;
        p[AT_HEADER] = 0xFF;p[AT_SECTOR] = s;
        memset(p + AT_NAME,' ',10);
        for (int i = 0;i < 10 && medium[i] != '\0';i++) p[AT_NAME + i] = medium[i];
        p[AT_RANDOM] = random >> 8;p[AT_RANDOM + 1] = random & 0xFF;
        _Checksum(p,AT_HEADER,14);
        p[38] = p[39] = 0xFF;
        p[50] = p[51] = 0xFF;
        _Checksum(p,AT_DATA,BLOCK_SIZE);                                            // (An empty block.)
        memset(p + AT_DCHECK + 2,0x5A,RECORD_SIZE - AT_DCHECK - 2);
        m->record[s] = r;
    }
    memset(_Map(m),0,BLOCK_SIZE);
    for (int s = 0;s < SECTORS;s++) _Assign(m,s,FILE_FREE,0);
    _Assign(m,0,FILE_MAP,0);
    QLDriveSetImage(drive,m);
    uint8_t blocks[256];                                                            // The directory : its header.
    memset(blocks,NONE,256);
    uint8_t header[64] = { 0,0,0,64 };
    _WriteStream(m,0,blocks,0,header,64);
    m->changed = true;
    QLImageFlush(drive);
    int empty;
    char name[10];
    _Info(drive,name,total,&empty);
    *good = empty;
    return 0;
}

const DRIVEKIND qlImageDrive = {
    _Open,_Read,_Write,_Close,_Truncate,_Rename,_Remove,NULL,_Directory,_Info,_Format
};
