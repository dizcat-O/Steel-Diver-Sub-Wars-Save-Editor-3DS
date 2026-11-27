#include "save.h"
#include <string.h>

#define H_EMPTY 0xFFFF
#define H_ARR   0x8000

/* ------------------------------------------------------------------ helpers */

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static uint32_t fnv(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
    return h;
}

uint32_t sv_crc32(const uint8_t *p, uint32_t n) {
    static uint32_t table[256];
    static int ready;
    if (!ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : (c >> 1);
            table[i] = c;
        }
        ready = 1;
    }
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return ~c;
}

const char *sv_strerror(int err) {
    switch (err) {
        case SV_OK: return "ok";
        case SV_E_SHORT: return "file too short";
        case SV_E_CRC: return "checksum mismatch (not a Steel Diver save?)";
        case SV_E_FORMAT: return "malformed record";
        case SV_E_FULL: return "save too big for the editor";
        case SV_E_NOTFOUND: return "key not found";
        default: return "bad argument";
    }
}

static void hput(Save *s, const char *name, uint16_t code) {
    uint32_t i = fnv(name) & (SV_HASH_SIZE - 1);
    while (s->hash[i] != H_EMPTY) i = (i + 1) & (SV_HASH_SIZE - 1);
    s->hash[i] = code;
}

static void rehash(Save *s) {
    memset(s->hash, 0xFF, sizeof s->hash);
    for (uint32_t i = 0; i < s->nints; i++) hput(s, s->ints[i].name, (uint16_t)i);
    for (uint32_t i = 0; i < s->narrs; i++) hput(s, s->arrs[i].name, (uint16_t)(H_ARR | i));
}

/* returns index or -1 */
static int lookup(const Save *s, const char *name, int arr) {
    uint32_t i = fnv(name) & (SV_HASH_SIZE - 1);
    for (;;) {
        uint16_t h = s->hash[i];
        if (h == H_EMPTY) return -1;
        if (((h & H_ARR) != 0) == (arr != 0)) {
            uint32_t idx = h & 0x7FFF;
            const char *n = arr ? s->arrs[idx].name : s->ints[idx].name;
            if (strcmp(n, name) == 0) return (int)idx;
        }
        i = (i + 1) & (SV_HASH_SIZE - 1);
    }
}

static const char *intern(Save *s, const char *name, uint32_t len) {
    if (len == 0 || len >= SV_NAME_MAX) return NULL;
    if (s->nameused + len + 1 > SV_NAME_POOL) return NULL;
    char *dst = s->namepool + s->nameused;
    memcpy(dst, name, len);
    dst[len] = 0;
    s->nameused += len + 1;
    return dst;
}

static int32_t *alloc_cells(Save *s, uint32_t n) {
    if (s->cellused + n > SV_CELL_POOL) return NULL;
    int32_t *p = s->cells + s->cellused;
    s->cellused += n;
    return p;
}

/* ------------------------------------------------------------------ public */

void sv_init(Save *s) {
    memset(s, 0, sizeof *s);
    memset(s->hash, 0xFF, sizeof s->hash);
    s->version = SV_GAME_VERSION;
}

static int add_int(Save *s, const char *name, uint32_t len, int32_t v) {
    char tmp[SV_NAME_MAX];
    if (len == 0 || len >= SV_NAME_MAX) return SV_E_FORMAT;
    memcpy(tmp, name, len); tmp[len] = 0;
    int i = lookup(s, tmp, 0);
    if (i >= 0) { s->ints[i].val = v; return SV_OK; }
    if (s->nints >= SV_MAX_INTS) return SV_E_FULL;
    const char *n = intern(s, tmp, len);
    if (!n) return SV_E_FULL;
    s->ints[s->nints].name = n;
    s->ints[s->nints].val = v;
    hput(s, n, (uint16_t)s->nints);
    s->nints++;
    return SV_OK;
}

static int add_arr(Save *s, const char *name, uint32_t len, uint32_t count, const uint8_t *raw) {
    char tmp[SV_NAME_MAX];
    if (len == 0 || len >= SV_NAME_MAX) return SV_E_FORMAT;
    memcpy(tmp, name, len); tmp[len] = 0;
    int32_t *cells = alloc_cells(s, count ? count : 1);
    if (!cells) return SV_E_FULL;
    for (uint32_t i = 0; i < count; i++) cells[i] = (int32_t)rd32(raw + 4 * i);
    int i = lookup(s, tmp, 1);
    if (i >= 0) { s->arrs[i].n = count; s->arrs[i].d = cells; return SV_OK; }
    if (s->narrs >= SV_MAX_ARRS) return SV_E_FULL;
    const char *n = intern(s, tmp, len);
    if (!n) return SV_E_FULL;
    s->arrs[s->narrs].name = n;
    s->arrs[s->narrs].n = count;
    s->arrs[s->narrs].d = cells;
    hput(s, n, (uint16_t)(H_ARR | s->narrs));
    s->narrs++;
    return SV_OK;
}

int sv_parse(Save *s, const uint8_t *b, uint32_t len) {
    sv_init(s);
    if (len < 16) return SV_E_SHORT;
    if (sv_crc32(b + 4, len - 4) != rd32(b)) return SV_E_CRC;
    s->version = rd32(b + 4);
    uint32_t ni = rd32(b + 8), na = rd32(b + 12);
    if (ni > SV_MAX_INTS || na > SV_MAX_ARRS) return SV_E_FULL;
    const uint8_t *p = b + 16, *e = b + len;
    int rc;
    for (uint32_t i = 0; i < ni; i++) {
        const uint8_t *q = p;
        while (q < e && *q) q++;
        if (q >= e) return SV_E_FORMAT;
        uint32_t nl = (uint32_t)(q - p);
        q++;
        if ((uint32_t)(e - q) < 4) return SV_E_FORMAT;
        rc = add_int(s, (const char *)p, nl, (int32_t)rd32(q));
        if (rc) return rc;
        p = q + 4;
    }
    for (uint32_t i = 0; i < na; i++) {
        const uint8_t *q = p;
        while (q < e && *q) q++;
        if (q >= e) return SV_E_FORMAT;
        uint32_t nl = (uint32_t)(q - p);
        q++;
        if ((uint32_t)(e - q) < 4) return SV_E_FORMAT;
        uint32_t cnt = rd32(q);
        q += 4;
        if (cnt > (uint32_t)(e - q) / 4) return SV_E_FORMAT;
        rc = add_arr(s, (const char *)p, nl, cnt, q);
        if (rc) return rc;
        p = q + 4 * cnt;
    }
    s->rev = 0;
    return SV_OK;
}

uint32_t sv_size(const Save *s) {
    uint32_t n = 16;
    for (uint32_t i = 0; i < s->nints; i++) n += (uint32_t)strlen(s->ints[i].name) + 1 + 4;
    for (uint32_t i = 0; i < s->narrs; i++) n += (uint32_t)strlen(s->arrs[i].name) + 1 + 4 + 4 * s->arrs[i].n;
    return n;
}

uint32_t sv_write(const Save *s, uint8_t *out, uint32_t cap) {
    uint32_t need = sv_size(s);
    if (cap < need) return 0;
    uint8_t *p = out + 4;
    wr32(p, s->version); p += 4;
    wr32(p, s->nints); p += 4;
    wr32(p, s->narrs); p += 4;
    for (uint32_t i = 0; i < s->nints; i++) {
        uint32_t l = (uint32_t)strlen(s->ints[i].name) + 1;
        memcpy(p, s->ints[i].name, l); p += l;
        wr32(p, (uint32_t)s->ints[i].val); p += 4;
    }
    for (uint32_t i = 0; i < s->narrs; i++) {
        uint32_t l = (uint32_t)strlen(s->arrs[i].name) + 1;
        memcpy(p, s->arrs[i].name, l); p += l;
        wr32(p, s->arrs[i].n); p += 4;
        for (uint32_t k = 0; k < s->arrs[i].n; k++) { wr32(p, (uint32_t)s->arrs[i].d[k]); p += 4; }
    }
    wr32(out, sv_crc32(out + 4, need - 4));
    return need;
}

SvInt *sv_find_int(const Save *s, const char *name) {
    int i = lookup(s, name, 0);
    return i < 0 ? NULL : (SvInt *)&s->ints[i];
}
SvArr *sv_find_arr(const Save *s, const char *name) {
    int i = lookup(s, name, 1);
    return i < 0 ? NULL : (SvArr *)&s->arrs[i];
}

int32_t sv_geti(const Save *s, const char *name, int32_t def) {
    SvInt *v = sv_find_int(s, name);
    return v ? v->val : def;
}

int sv_seti(Save *s, const char *name, int32_t v) {
    uint32_t len = (uint32_t)strlen(name);
    SvInt *e = sv_find_int(s, name);
    if (e) { if (e->val != v) { e->val = v; s->rev++; } return SV_OK; }
    int rc = add_int(s, name, len, v);
    if (rc == SV_OK) s->rev++;
    return rc;
}

int32_t sv_getai(const Save *s, const char *name, uint32_t idx, int32_t def) {
    SvArr *a = sv_find_arr(s, name);
    return (a && idx < a->n) ? a->d[idx] : def;
}

int sv_resize_arr(Save *s, const char *name, uint32_t n) {
    SvArr *a = sv_find_arr(s, name);
    uint32_t len = (uint32_t)strlen(name);
    if (!a) {
        if (len == 0 || len >= SV_NAME_MAX || s->narrs >= SV_MAX_ARRS) return SV_E_FULL;
        const char *nm = intern(s, name, len);
        int32_t *c = alloc_cells(s, n ? n : 1);
        if (!nm || !c) return SV_E_FULL;
        memset(c, 0, 4u * (n ? n : 1));
        s->arrs[s->narrs].name = nm; s->arrs[s->narrs].n = n; s->arrs[s->narrs].d = c;
        hput(s, nm, (uint16_t)(H_ARR | s->narrs));
        s->narrs++; s->rev++;
        return SV_OK;
    }
    if (n == a->n) return SV_OK;
    int32_t *c = alloc_cells(s, n ? n : 1);
    if (!c) return SV_E_FULL;
    memset(c, 0, 4u * (n ? n : 1));
    memcpy(c, a->d, 4u * (n < a->n ? n : a->n));
    a->d = c; a->n = n; s->rev++;
    return SV_OK;
}

int sv_setai(Save *s, const char *name, uint32_t idx, int32_t v) {
    SvArr *a = sv_find_arr(s, name);
    if (!a || idx >= a->n) {
        if (idx >= 65536) return SV_E_ARG;
        int rc = sv_resize_arr(s, name, idx + 1);
        if (rc) return rc;
        a = sv_find_arr(s, name);
    }
    if (a->d[idx] != v) { a->d[idx] = v; s->rev++; }
    return SV_OK;
}

int sv_del_int(Save *s, const char *name) {
    int i = lookup(s, name, 0);
    if (i < 0) return SV_E_NOTFOUND;
    memmove(&s->ints[i], &s->ints[i + 1], (s->nints - (uint32_t)i - 1) * sizeof(SvInt));
    s->nints--; s->rev++;
    rehash(s);
    return SV_OK;
}

int sv_del_arr(Save *s, const char *name) {
    int i = lookup(s, name, 1);
    if (i < 0) return SV_E_NOTFOUND;
    memmove(&s->arrs[i], &s->arrs[i + 1], (s->narrs - (uint32_t)i - 1) * sizeof(SvArr));
    s->narrs--; s->rev++;
    rehash(s);
    return SV_OK;
}
