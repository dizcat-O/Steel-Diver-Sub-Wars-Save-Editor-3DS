#include "fsio.h"
#include "save.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define APP_DIR  "sdmc:/3ds/SteelDiverSaveEditor"
#define BAK_DIR  APP_DIR "/backups"
#define MAX_FILE (4u * 1024u * 1024u)

static bool s_am;

void fsio_init(void) {
    s_am = R_SUCCEEDED(amInit());
}
void fsio_exit(void) {
    if (s_am) amExit();
}

/* ------------------------------------------------------------------ small helpers */

static void seterr(char *err, size_t n, const char *fmt, unsigned long a) {
    if (err && n) snprintf(err, n, fmt, a);   /* fmt may ignore a */
}

static int mkdirs(const char *path) {
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s", path);
    char *p = strchr(tmp, ':');
    p = p ? p + 2 : tmp + 1;
    for (; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    mkdir(tmp, 0777);
    struct stat st;
    return (stat(tmp, &st) == 0 && S_ISDIR(st.st_mode)) ? 0 : -1;
}

int fsio_read_path(const char *path, u8 **buf, u32 *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0 || (unsigned long)sz > MAX_FILE) { fclose(f); return -2; }
    u8 *b = (u8 *)malloc(sz ? (size_t)sz : 1);
    if (!b) { fclose(f); return -3; }
    size_t got = fread(b, 1, (size_t)sz, f);
    fclose(f);
    if ((long)got != sz) { free(b); return -4; }
    *buf = b;
    *len = (u32)sz;
    return 0;
}

static bool crc_ok(const u8 *b, u32 n) {
    if (n < 16) return false;
    u32 crc = (u32)b[0] | ((u32)b[1] << 8) | ((u32)b[2] << 16) | ((u32)b[3] << 24);
    return sv_crc32(b + 4, n - 4) == crc;
}

/* ------------------------------------------------------------------ console archive */

static Result open_console(FS_Archive *arch, u64 title, FS_MediaType media) {
    u32 bin[3] = { (u32)media, (u32)(title & 0xFFFFFFFFu), (u32)(title >> 32) };
    FS_Path ap = { PATH_BINARY, sizeof bin, bin };
    return FSUSER_OpenArchive(arch, ARCHIVE_USER_SAVEDATA, ap);
}

static int console_read(u64 title, FS_MediaType media, u8 **buf, u32 *len, char *err, size_t errsz) {
    FS_Archive arch;
    Handle fh;
    Result rc = open_console(&arch, title, media);
    if (R_FAILED(rc)) { seterr(err, errsz, "cannot open save archive (0x%08lX)", (unsigned long)rc); return -1; }
    rc = FSUSER_OpenFile(&fh, arch, fsMakePath(PATH_ASCII, "/save"), FS_OPEN_READ, 0);
    if (R_FAILED(rc)) {
        FSUSER_CloseArchive(arch);
        seterr(err, errsz, "no /save file yet (0x%08lX)", (unsigned long)rc);
        return -2;
    }
    u64 sz = 0;
    FSFILE_GetSize(fh, &sz);
    if (sz == 0 || sz > MAX_FILE) {
        FSFILE_Close(fh); FSUSER_CloseArchive(arch);
        seterr(err, errsz, "bad save size %lu", (unsigned long)sz);
        return -3;
    }
    u8 *b = (u8 *)malloc((size_t)sz);
    u32 got = 0;
    if (!b) { FSFILE_Close(fh); FSUSER_CloseArchive(arch); seterr(err, errsz, "out of memory", 0); return -4; }
    rc = FSFILE_Read(fh, &got, 0, b, (u32)sz);
    FSFILE_Close(fh);
    FSUSER_CloseArchive(arch);
    if (R_FAILED(rc) || got != (u32)sz) { free(b); seterr(err, errsz, "read failed (0x%08lX)", (unsigned long)rc); return -5; }
    *buf = b;
    *len = (u32)sz;
    return 0;
}

static int console_write(u64 title, FS_MediaType media, const u8 *buf, u32 len, char *err, size_t errsz) {
    FS_Archive arch;
    Handle fh;
    Result rc = open_console(&arch, title, media);
    if (R_FAILED(rc)) { seterr(err, errsz, "cannot open save archive (0x%08lX)", (unsigned long)rc); return -1; }
    FS_Path fp = fsMakePath(PATH_ASCII, "/save");
    rc = FSUSER_OpenFile(&fh, arch, fp, FS_OPEN_WRITE | FS_OPEN_CREATE, 0);
    if (R_FAILED(rc)) { FSUSER_CloseArchive(arch); seterr(err, errsz, "cannot open /save for writing (0x%08lX)", (unsigned long)rc); return -2; }
    rc = FSFILE_SetSize(fh, len);
    u32 wr = 0;
    if (R_SUCCEEDED(rc)) rc = FSFILE_Write(fh, &wr, 0, buf, len, FS_WRITE_FLUSH | FS_WRITE_UPDATE_TIME);
    FSFILE_Close(fh);
    if (R_FAILED(rc) || wr != len) {
        FSUSER_CloseArchive(arch);
        seterr(err, errsz, "write failed (0x%08lX)", (unsigned long)rc);
        return -3;
    }
    rc = FSUSER_ControlArchive(arch, ARCHIVE_ACTION_COMMIT_SAVE_DATA, NULL, 0, NULL, 0);
    FSUSER_CloseArchive(arch);
    if (R_FAILED(rc)) { seterr(err, errsz, "commit failed (0x%08lX)", (unsigned long)rc); return -4; }
    return 0;
}

/* ------------------------------------------------------------------ discovery */

static void add_console(SaveSource *out, int *n, int max, u64 title, FS_MediaType media, const char *code) {
    if (*n >= max) return;
    for (int i = 0; i < *n; i++) if (out[i].kind == SRC_CONSOLE && out[i].title == title && out[i].media == media) return;
    SaveSource *s = &out[(*n)++];
    memset(s, 0, sizeof *s);
    s->kind = SRC_CONSOLE;
    s->title = title;
    s->media = media;
    const char *region = "";                                   /* last letter of the product code CTR-N-JNU? */
    if (code && strlen(code) >= 9) {
        switch (code[8]) {
            case 'P': region = "Europe"; break;
            case 'E': region = "USA"; break;
            case 'J': region = "Japan"; break;
            case 'K': region = "Korea"; break;
            default: break;
        }
    }
    if (*region) snprintf(s->label, sizeof s->label, "%s - %s", region, code);       /* short: the list is narrow */
    else snprintf(s->label, sizeof s->label, "Console save%s%s", code && *code ? " - " : "", code ? code : "");
    snprintf(s->detail, sizeof s->detail, "title %08lX%08lX (%s)", (unsigned long)(title >> 32), (unsigned long)title,
             media == MEDIATYPE_SD ? "SD" : "NAND");
    u8 *b = NULL; u32 l = 0;
    char err[64] = "";
    if (console_read(title, media, &b, &l, err, sizeof err) == 0) {
        s->size = l;
        s->valid = crc_ok(b, l);
        snprintf(s->note, sizeof s->note, s->valid ? "%lu bytes, checksum ok" : "%lu bytes, checksum BAD", (unsigned long)l);
        free(b);
    } else {
        snprintf(s->note, sizeof s->note, "%s", err);
    }
}

#define LAST_SRC APP_DIR "/last_source.txt"

void fsio_remember_source(u64 title, FS_MediaType media) {
    mkdir(APP_DIR, 0777);
    FILE *f = fopen(LAST_SRC, "wb");
    if (!f) return;
    fprintf(f, "%08lX%08lX %d\n", (unsigned long)(title >> 32), (unsigned long)title, (int)media);
    fclose(f);
}

bool fsio_recall_source(u64 *title, FS_MediaType *media) {
    FILE *f = fopen(LAST_SRC, "rb");
    if (!f) return false;
    unsigned long hi = 0, lo = 0;
    int m = -1;
    int n = fscanf(f, "%8lX%8lX %d", &hi, &lo, &m);
    fclose(f);
    if (n != 3 || (m != (int)MEDIATYPE_SD && m != (int)MEDIATYPE_NAND)) return false;
    *title = ((u64)hi << 32) | lo;
    *media = (FS_MediaType)m;
    return true;
}

int fsio_scan(SaveSource *out, int max) {
    int n = 0;
    /* 1. installed copies of the game on the SD card and on the console's own memory (FBI can install to NAND),
     *    found through their product code (CTR-N-JNU?) */
    if (s_am) {
        static const FS_MediaType medias[2] = { MEDIATYPE_SD, MEDIATYPE_NAND };
        for (int m = 0; m < 2; m++) {
            u32 count = 0;
            if (R_SUCCEEDED(AM_GetTitleCount(medias[m], &count)) && count > 0 && count < 4096) {
                u64 *ids = (u64 *)malloc(count * sizeof(u64));
                u32 got = 0;
                if (ids && R_SUCCEEDED(AM_GetTitleList(&got, medias[m], count, ids))) {
                    for (u32 i = 0; i < got; i++) {
                        if ((ids[i] >> 32) != 0x00040000u) continue;
                        char code[16] = {0};
                        if (R_SUCCEEDED(AM_GetTitleProductCode(medias[m], ids[i], code)) && strncmp(code, "CTR-N-JNU", 9) == 0)
                            add_console(out, &n, max, ids[i], medias[m], code);
                    }
                }
                free(ids);
            }
        }
    }
    /* 2. the title id of the EU release even if the lookup above failed */
    add_console(out, &n, max, 0x00040000000D7E00ULL, MEDIATYPE_SD, "EU");
    return n;
}

/* ------------------------------------------------------------------ load / store */

int fsio_load(const SaveSource *src, u8 **buf, u32 *len, char *err, size_t errsz) {
    if (src->kind == SRC_CONSOLE) return console_read(src->title, src->media, buf, len, err, errsz);
    int rc = fsio_read_path(src->path, buf, len);
    if (rc) seterr(err, errsz, "cannot read file (%ld)", (unsigned long)(long)rc);
    return rc;
}

int fsio_store(const SaveSource *src, const u8 *buf, u32 len, char *err, size_t errsz) {
    if (src->kind == SRC_CONSOLE) {
        int rc = console_write(src->title, src->media, buf, len, err, errsz);
        if (rc) return rc;
        /* read back and verify */
        u8 *chk = NULL; u32 cl = 0;
        if (console_read(src->title, src->media, &chk, &cl, err, errsz) != 0) return -10;
        bool same = (cl == len && memcmp(chk, buf, len) == 0);
        free(chk);
        if (!same) { seterr(err, errsz, "verify failed after write", 0); return -11; }
        return 0;
    }
    FILE *f = fopen(src->path, "wb");
    if (!f) { seterr(err, errsz, "cannot open file for writing (%lu)", (unsigned long)errno); return -1; }
    size_t w = fwrite(buf, 1, len, f);
    int cr = fclose(f);
    if (w != len || cr != 0) { seterr(err, errsz, "short write", 0); return -2; }
    u8 *chk = NULL; u32 cl = 0;
    if (fsio_read_path(src->path, &chk, &cl) != 0) { seterr(err, errsz, "verify read failed", 0); return -3; }
    bool same = (cl == len && memcmp(chk, buf, len) == 0);
    free(chk);
    if (!same) { seterr(err, errsz, "verify failed after write", 0); return -4; }
    return 0;
}

/* ------------------------------------------------------------------ backups */

int fsio_backup(const char *tag, const u8 *buf, u32 len, char *path_out, size_t path_sz) {
    if (mkdirs(BAK_DIR) != 0) return -1;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char p[256];
    snprintf(p, sizeof p, BAK_DIR "/%04d%02d%02d-%02d%02d%02d_%s.sav", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
             tm->tm_hour, tm->tm_min, tm->tm_sec, tag);
    FILE *f = fopen(p, "wb");
    if (!f) return -2;
    size_t w = fwrite(buf, 1, len, f);
    fclose(f);
    if (w != len) return -3;
    if (path_out) snprintf(path_out, path_sz, "%s", p);
    return 0;
}

static int cmp_name_desc(const void *a, const void *b) {
    return strcmp(((const BackupEntry *)b)->name, ((const BackupEntry *)a)->name);
}

int fsio_list_backups(BackupEntry *out, int max) {
    int n = 0;
    DIR *d = opendir(BAK_DIR);
    if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < max) {
        size_t l = strlen(e->d_name);
        if (l < 5 || strcmp(e->d_name + l - 4, ".sav") != 0) continue;
        BackupEntry *b = &out[n];
        memset(b, 0, sizeof *b);
        snprintf(b->name, sizeof b->name, "%s", e->d_name);
        snprintf(b->path, sizeof b->path, BAK_DIR "/%s", e->d_name);
        struct stat st;
        if (stat(b->path, &st) == 0) { b->size = (u32)st.st_size; b->mtime = st.st_mtime; }
        n++;
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof(BackupEntry), cmp_name_desc);
    return n;
}
