/* Shared stand-ins for hardware, storage and test helpers (included by exactly one translation unit). */
#ifndef SIM_STUBS_H
#define SIM_STUBS_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/ui.h"
#include "../source/gamedata.h"

/* ---------------------------------------------------------------- stubbed hardware */
static u32 k_down, k_held, k_up;
static touchPosition k_touch;
u32 hidKeysDown(void) { return k_down; }
u32 hidKeysDownRepeat(void) { return k_down; }
u32 hidKeysHeld(void) { return k_held; }
u32 hidKeysUp(void) { return k_up; }
void hidTouchRead(touchPosition *t) { *t = k_touch; }
void hidSetRepeatParameters(u32 d, u32 i) { (void)d; (void)i; }

static char kb_text[96];
static int kb_ok;
void swkbdInit(SwkbdState *s, int t, int b, int m) { (void)s; (void)t; (void)b; (void)m; }
void swkbdSetHintText(SwkbdState *s, const char *t) { (void)s; (void)t; }
void swkbdSetInitialText(SwkbdState *s, const char *t) { (void)s; (void)t; }
void swkbdSetValidation(SwkbdState *s, int v, int a, int b) { (void)s; (void)v; (void)a; (void)b; }
void swkbdSetFeatures(SwkbdState *s, int f) { (void)s; (void)f; }
SwkbdButton swkbdInputText(SwkbdState *s, char *buf, size_t n) {
    (void)s;
    snprintf(buf, n, "%s", kb_text);
    return kb_ok ? SWKBD_BUTTON_CONFIRM : SWKBD_BUTTON_LEFT;
}

#ifndef SIM_RECORD_GFX
/* ---------------------------------------------------------------- stubbed graphics */
static double g_time;
float gx_dt(void) { return 1.0f / 60.0f; }
double gx_time(void) { return g_time; }
void gx_begin(void) { g_time += 1.0 / 60.0; }
void gx_end(void) {}
void gx_target_top(void) {}
void gx_target_bottom(void) {}
void gx_rect(float x, float y, float w, float h, u32 c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
void gx_grad_v(float x, float y, float w, float h, u32 a, u32 b) { (void)x; (void)y; (void)w; (void)h; (void)a; (void)b; }
void gx_rrect(float x, float y, float w, float h, int r, u32 c) { (void)x; (void)y; (void)w; (void)h; (void)r; (void)c; }
void gx_rrect_outline(float x, float y, float w, float h, int r, u32 c) { (void)x; (void)y; (void)w; (void)h; (void)r; (void)c; }
void gx_circle(float x, float y, float r, u32 c) { (void)x; (void)y; (void)r; (void)c; }
void gx_line(float a, float b, float c, float d, float th, u32 col) { (void)a; (void)b; (void)c; (void)d; (void)th; (void)col; }
void gx_tri(float a, float b, float c, float d, float e, float f, u32 col) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)col; }
void gx_shadow_rrect(float x, float y, float w, float h, int r, float s) { (void)x; (void)y; (void)w; (void)h; (void)r; (void)s; }
void gx_text(float x, float y, float s, u32 c, int a, const char *t) { (void)x; (void)y; (void)s; (void)c; (void)a; (void)t; }
void gx_textf(float x, float y, float s, u32 c, int a, const char *f, ...) { (void)x; (void)y; (void)s; (void)c; (void)a; (void)f; }
void gx_text_fit(float x, float y, float w, float s, u32 c, int a, const char *t) { (void)x; (void)y; (void)w; (void)s; (void)c; (void)a; (void)t; }
float gx_text_w(const char *s, float scale) { return (float)strlen(s) * 7.0f * scale; }
void gx_img(int s, int i, float x, float y, float w, float h, float a, bool d) { (void)s; (void)i; (void)x; (void)y; (void)w; (void)h; (void)a; (void)d; }
void gx_img_size(int s, int i, float *w, float *h) { (void)s; (void)i; *w = 30; *h = 30; }
void gx_bg_update(float dt) { (void)dt; }
void gx_bg_draw(int w, int h, float p) { (void)w; (void)h; (void)p; }
u32 col_mix(u32 a, u32 b, float t) { (void)b; (void)t; return a; }

#endif

/* ---------------------------------------------------------------- fake network / installer */
int net_get(const char *url, uint8_t **buf, size_t *len, size_t max_len, int (*cb)(void *, double, double), void *ctx, char *err, size_t errsz) {
    (void)url; (void)buf; (void)len; (void)max_len; (void)cb; (void)ctx; snprintf(err, errsz, "offline"); return -1;
}
int cia_install(const uint8_t *buf, size_t len, char *err, size_t errsz) { (void)buf; (void)len; snprintf(err, errsz, "no AM"); return -1; }

/* ---------------------------------------------------------------- fake storage */
static unsigned char *g_disk; static unsigned g_disk_len;
static unsigned char *g_bak; static unsigned g_bak_len;
static int n_store, n_backup;

void fsio_remember_source(u64 title, FS_MediaType media) { (void)title; (void)media; }
bool fsio_recall_source(u64 *title, FS_MediaType *media) { (void)title; (void)media; return false; }
void fsio_init(void) {}
void fsio_exit(void) {}
static int g_two_src;
int fsio_scan(SaveSource *out, int max) {
    (void)max;
    memset(out, 0, sizeof *out * 2);
    out[0].kind = SRC_CONSOLE; strcpy(out[0].label, "Europe - CTR-N-JNUP"); strcpy(out[0].detail, "title 00040000000D7E00 (SD)");
    strcpy(out[0].note, "ok"); out[0].valid = true;
    if (!g_two_src) return 1;
    out[1].kind = SRC_CONSOLE; strcpy(out[1].label, "USA - CTR-N-JNUE"); strcpy(out[1].detail, "title 00040000000D7D00 (SD)");
    strcpy(out[1].note, "ok"); out[1].valid = true; out[1].title = 0x00040000000D7D00ULL;
    return 2;
}
static int g_load_fail;
int fsio_load(const SaveSource *s, u8 **buf, u32 *len, char *err, size_t n) {
    (void)s;
    if (g_load_fail) { snprintf(err, n, "no save"); return -2; }
    *buf = (u8 *)malloc(g_disk_len); memcpy(*buf, g_disk, g_disk_len); *len = g_disk_len; return 0;
}
int fsio_store(const SaveSource *s, const u8 *buf, u32 len, char *err, size_t n) {
    (void)s; (void)err; (void)n;
    free(g_disk); g_disk = (unsigned char *)malloc(len); memcpy(g_disk, buf, len); g_disk_len = len; n_store++; return 0;
}
int fsio_backup(const char *tag, const u8 *buf, u32 len, char *po, size_t ps) {
    (void)tag;
    free(g_bak); g_bak = (unsigned char *)malloc(len); memcpy(g_bak, buf, len); g_bak_len = len; n_backup++;
    if (po) snprintf(po, ps, "sdmc:/bak/1.sav");
    return 0;
}
int fsio_list_backups(BackupEntry *out, int max) {
    (void)max;
    if (!g_bak) return 0;
    memset(out, 0, sizeof *out); strcpy(out[0].name, "20261127-120000_console.sav"); strcpy(out[0].path, "sdmc:/bak/1.sav"); out[0].size = g_bak_len;
    return 1;
}
int fsio_read_path(const char *p, u8 **buf, u32 *len) {
    (void)p;
    if (!g_bak) return -1;
    *buf = (u8 *)malloc(g_bak_len); memcpy(*buf, g_bak, g_bak_len); *len = g_bak_len; return 0;
}

/* ---------------------------------------------------------------- test harness */
static int fails, checks;
#define CHECK(cond, ...) do { checks++; if (getenv("SIM_VERBOSE")) { printf("[%d] ", __LINE__); fflush(stdout); } if (!(cond)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void frame(void) { ui_frame(); }
static void settle(int n) { for (int i = 0; i < n; i++) frame(); }
static void press(u32 keys) { k_down = keys; k_held = keys; frame(); k_down = 0; k_held = 0; k_up = keys & KEY_TOUCH; frame(); k_up = 0; settle(2); }
static void tap(int x, int y) {
    k_touch.px = (u16)x; k_touch.py = (u16)y;
    k_down = KEY_TOUCH; k_held = KEY_TOUCH; frame();
    k_down = 0; frame();
    k_held = 0; k_up = KEY_TOUCH; frame();
    k_up = 0; settle(2);
}
static int view_id(void) { return ui_current_view()->id; }
static const Row *sel_row(void) { const View *v = ui_current_view(); return (v->sel >= 0 && v->sel < v->n) ? &v->rows[v->sel] : NULL; }
static int find_row(const char *label) {
    const View *v = ui_current_view();
    for (int i = 0; i < v->n; i++) if (strstr(v->rows[i].label, label)) return i;
    return -1;
}
/* move the selection with the d-pad until the row with this label is selected */
static bool goto_row(const char *label) {
    int target = find_row(label);
    if (target < 0) return false;
    for (int guard = 0; guard < 700; guard++) {
        const View *v = ui_current_view();
        if (v->sel == target) return true;
        press(v->sel < target ? KEY_DOWN : KEY_UP);
    }
    return false;
}
static void settle_all(void) { settle(40); }

static Save *build_game_save(void) {
    static Save s;
    sv_init(&s);
    sv_seti(&s, "save.multi.points", 5000);
    sv_seti(&s, "save.multi.wins", 3); sv_seti(&s, "save.multi.games", 9);
    sv_seti(&s, "save.sub.gyroenabled", 0);
    sv_seti(&s, "save.single.playcount", 4);
    for (int st = 0; st < 2; st++) for (int l = 0; l < 3; l++) {
        char k[64];
        snprintf(k, sizeof k, "save.single.s%d.l%d.playcount", st, l); sv_seti(&s, k, 2);
        snprintf(k, sizeof k, "save.single.stage%d.level%d.time", st, l); sv_seti(&s, k, 12345);
        snprintf(k, sizeof k, "save.single.stage%d.medal[%d]", st, l); sv_seti(&s, k, 1);
    }
    for (int c = 0; c < 4; c++) {
        char k[64];
        snprintf(k, sizeof k, "save.multi.card%03d.id", c); sv_seti(&s, k, 100 + c);
        snprintf(k, sizeof k, "save.multi.card%03d.wins", c); sv_seti(&s, k, c);
        snprintf(k, sizeof k, "save.multi.card%03d.games", c); sv_seti(&s, k, c * 2);
        snprintf(k, sizeof k, "save.multi.card%03d.favorite", c); sv_seti(&s, k, 0);
    }
    sv_seti(&s, "save.multi.numcards", 4);
    sv_seti(&s, "save.sub.type0.games", 7);
    sv_seti(&s, "save.sub.type0.crew0", 3);
    for (int i = 0; i < 36; i++) { sv_setai(&s, "save.sub.unlock2", (uint32_t)i, i < 3); sv_setai(&s, "save.sub.owned", (uint32_t)i, i < 2); }
    for (int i = 0; i < 23; i++) sv_setai(&s, "save.sub.unlock", (uint32_t)i, i < 3);
    for (int i = 0; i < 3; i++) { sv_setai(&s, "save.p3.sub.unlock", (uint32_t)i, 0); sv_setai(&s, "save.p3.sub.owned", (uint32_t)i, 0); }
    for (int i = 0; i < 32; i++) sv_setai(&s, "save.sub.crew.unlock", (uint32_t)i, i < 4);
    for (int i = 0; i < 8; i++) sv_setai(&s, "save.p3.sub.crew.unlock", (uint32_t)i, 0);
    for (int i = 0; i < 10; i++) sv_setai(&s, "save.sub.pattern.unlock", (uint32_t)i, i < 2);
    return &s;
}


#endif
