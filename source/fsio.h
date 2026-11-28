/* Save access: the console's own save archive (needs the FS permissions of app.rsf) and exported save files on the SD card. */
#ifndef FSIO_H
#define FSIO_H

#include <3ds.h>
#include <time.h>

#define MAX_SOURCES 24
#define MAX_BACKUPS 48

typedef enum { SRC_CONSOLE = 0, SRC_FILE = 1 } SrcKind;

typedef struct {
    SrcKind kind;
    char label[48];       /* shown in the list */
    char detail[96];      /* path or title id */
    char path[256];       /* SRC_FILE: absolute sdmc path */
    u64 title;            /* SRC_CONSOLE */
    FS_MediaType media;
    u32 size;
    time_t mtime;
    bool valid;           /* parsed and checksum ok */
    char note[48];
} SaveSource;

typedef struct {
    char name[64];        /* file name */
    char path[256];
    u32 size;
    time_t mtime;
} BackupEntry;

void fsio_init(void);
void fsio_exit(void);

/* discover sources, console first. Returns count. */
int fsio_scan(SaveSource *out, int max);

/* malloc'ed buffer, caller frees. 0 on success. */
int fsio_load(const SaveSource *src, u8 **buf, u32 *len, char *err, size_t errsz);
int fsio_store(const SaveSource *src, const u8 *buf, u32 len, char *err, size_t errsz);

/* the copy of the game the user picked last (title id + media), so the picker is only needed once */
void fsio_remember_source(u64 title, FS_MediaType media);
bool fsio_recall_source(u64 *title, FS_MediaType *media);

/* backups under sdmc:/3ds/SteelDiverSaveEditor/backups */
int fsio_backup(const char *tag, const u8 *buf, u32 len, char *path_out, size_t path_sz);
int fsio_list_backups(BackupEntry *out, int max);
int fsio_read_path(const char *path, u8 **buf, u32 *len);

#endif
