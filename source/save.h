/*
 * Steel Diver: Sub Wars save container (see docs/SAVE_FORMAT.md).
 *
 *   u32 crc32(rest) | u32 version | u32 nInts | u32 nArrays
 *   nInts   x { char name[]\0 ; i32 value }
 *   nArrays x { char name[]\0 ; u32 count ; i32 data[count] }
 *
 * Pure C, no libc beyond memcpy/memset/memcmp/strlen/strcmp, static storage only.
 * It is used unchanged by the 3DS app and by the host/emulator tests.
 */
#ifndef SAVE_H
#define SAVE_H

#include <stdint.h>
#include <stddef.h>

#define SV_NAME_MAX   64        /* the game keeps names in 64 byte buffers: 63 chars + NUL */
#define SV_MAX_INTS   16384
#define SV_MAX_ARRS   1024
#define SV_NAME_POOL  (384 * 1024)
#define SV_CELL_POOL  (96 * 1024)
#define SV_HASH_SIZE  65536     /* power of two, > 2 * (ints + arrays) */
#define SV_GAME_VERSION 27      /* sysSaveDataSave("save", 27) */

enum {
    SV_OK = 0,
    SV_E_SHORT = 1,   /* file smaller than the 16 byte header */
    SV_E_CRC = 2,     /* checksum mismatch */
    SV_E_FORMAT = 3,  /* truncated / malformed record */
    SV_E_FULL = 4,    /* static pool exhausted */
    SV_E_NOTFOUND = 5,
    SV_E_ARG = 6
};

typedef struct { const char *name; int32_t val; } SvInt;
typedef struct { const char *name; uint32_t n; int32_t *d; } SvArr;

typedef struct {
    uint32_t version;
    uint32_t nints, narrs;
    uint32_t rev;                       /* bumped on every mutation */
    uint32_t nameused, cellused;
    SvInt ints[SV_MAX_INTS];
    SvArr arrs[SV_MAX_ARRS];
    char namepool[SV_NAME_POOL];
    int32_t cells[SV_CELL_POOL];
    uint16_t hash[SV_HASH_SIZE];        /* 0xFFFF empty, 0x8000|i = array i, else int i */
} Save;

uint32_t sv_crc32(const uint8_t *p, uint32_t n);
const char *sv_strerror(int err);

void     sv_init(Save *s);
int      sv_parse(Save *s, const uint8_t *buf, uint32_t len);
uint32_t sv_size(const Save *s);                                   /* serialized size incl. crc */
uint32_t sv_write(const Save *s, uint8_t *out, uint32_t cap);      /* returns bytes written, 0 on error */

SvInt   *sv_find_int(const Save *s, const char *name);
SvArr   *sv_find_arr(const Save *s, const char *name);
int32_t  sv_geti(const Save *s, const char *name, int32_t def);
int      sv_seti(Save *s, const char *name, int32_t v);            /* creates if missing */
int32_t  sv_getai(const Save *s, const char *name, uint32_t idx, int32_t def);
int      sv_setai(Save *s, const char *name, uint32_t idx, int32_t v);   /* creates / grows (zero fill) */
int      sv_resize_arr(Save *s, const char *name, uint32_t n);
int      sv_del_int(Save *s, const char *name);
int      sv_del_arr(Save *s, const char *name);

#endif
