/* Headless simulation of the editor UI logic (ui.c + views.c + save.c) with stubbed hardware.
 * Drives the real code with simulated button presses / touches and checks the resulting save data. */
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

/* ---------------------------------------------------------------- fake storage */
static unsigned char *g_disk; static unsigned g_disk_len;
static unsigned char *g_bak; static unsigned g_bak_len;
static int n_store, n_backup;

void fsio_init(void) {}
void fsio_exit(void) {}
int fsio_scan(SaveSource *out, int max) {
    (void)max;
    memset(out, 0, sizeof *out);
    out[0].kind = SRC_CONSOLE; strcpy(out[0].label, "Console save - CTR-N-JNUP"); strcpy(out[0].detail, "title 00040000000D7E00 (SD)");
    strcpy(out[0].note, "ok"); out[0].valid = true;
    return 1;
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

int main(void) {
    Save *gs = build_game_save();
    g_disk_len = sv_size(gs);
    g_disk = (unsigned char *)malloc(g_disk_len);
    sv_write(gs, g_disk, g_disk_len);
    unsigned char *original = (unsigned char *)malloc(g_disk_len); memcpy(original, g_disk, g_disk_len);
    unsigned original_len = g_disk_len;

    views_init(); ui_init();

    /* ---- failure path: save cannot be read -> error view with retry ---- */
    g_load_fail = 1;
    views_autoload();
    settle_all();
    CHECK(view_id() == V_SOURCES && !g_loaded, "error view, got %d", view_id());
    CHECK(find_row("Try again") >= 0 && find_row("Quit") >= 0, "retry/quit rows");
    CHECK(strstr(views_status(), "no save") != NULL, "status shows reason: %s", views_status());
    g_load_fail = 0;
    CHECK(goto_row("Try again"), "select retry");
    press(KEY_A);
    settle_all();

    /* ---- normal path: the game's save is opened automatically ---- */
    CHECK(g_loaded, "save auto-loaded");
    CHECK(view_id() == V_HOME, "home after load, got %d", view_id());
    CHECK(!ui_dirty(), "clean after load");

    /* ---- every view builds without overflow ---- */
    int ids[] = { V_PROFILE, V_SUBS, V_CREW, V_PAINT, V_SINGLE, V_MULTI, V_CARDS, V_RAW, V_TOOLS, V_BACKUPS };
    for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++) {
        ui_push(ids[i], 0); settle(30);
        CHECK(view_id() == ids[i] && ui_current_view()->n <= MAX_ROWS, "view %d n=%d", ids[i], ui_current_view()->n);
        ui_pop(); settle(30);
    }
    for (int t = 0; t < GD_NUM_SUBS; t++) { ui_push(V_SUB, t); settle(1); CHECK(ui_current_view()->n > 5, "sub %d", t); ui_pop(); settle(1); }
    for (int p = 0; p < 10; p++) { ui_push(V_PATTERN, p); settle(1); ui_pop(); settle(1); }
    for (int c = 0; c < 4; c++) { ui_push(V_CARD, c); settle(1); CHECK(ui_current_view()->n >= 4, "card %d", c); ui_pop(); settle(1); }
    settle_all();
    CHECK(view_id() == V_HOME, "back on home");

    /* ---- Profile: toggle gyro with A, edit points through the keypad ---- */
    press(KEY_A);                                  /* tile 0 = profile */
    CHECK(view_id() == V_PROFILE, "profile, got %d", view_id());
    CHECK(goto_row("Gyro"), "find gyro");
    CHECK(sv_geti(&g_sv, "save.sub.gyroenabled", -1) == 0, "gyro initially off");
    press(KEY_A);
    CHECK(sv_geti(&g_sv, "save.sub.gyroenabled", -1) == 1, "gyro on");
    CHECK(ui_dirty(), "dirty after toggle");
    press(KEY_RIGHT);
    CHECK(sv_geti(&g_sv, "save.sub.gyroenabled", -1) == 0, "gyro off again by d-pad");

    CHECK(goto_row("Points"), "find points");
    press(KEY_A);
    CHECK(ui_modal_kind() == 1, "numpad open");
    tap(100, 134);                                 /* digit '5' */
    tap(100, 134);
    tap(100, 134);                                 /* 555 */
    tap(250, 208);                                 /* OK */
    CHECK(ui_modal_kind() == 0, "numpad closed");
    CHECK(sv_geti(&g_sv, "save.multi.points", -1) == 555, "points 555, got %ld", (long)sv_geti(&g_sv, "save.multi.points", -1));
    press(KEY_A); press(KEY_Y);                    /* numpad -> MAX */
    press(KEY_A);
    CHECK(sv_geti(&g_sv, "save.multi.points", -1) == 99999999, "points max, got %ld", (long)sv_geti(&g_sv, "save.multi.points", -1));
    press(KEY_A); press(KEY_B);                    /* cancel keeps value */
    CHECK(sv_geti(&g_sv, "save.multi.points", -1) == 99999999, "cancel keeps");

    /* rank action: set rank 10 -> points = XP[9] */
    CHECK(goto_row("Set rank"), "find set rank");
    press(KEY_A);
    CHECK(ui_modal_kind() == 1, "rank numpad");
    press(KEY_X);                                  /* MIN (1) */
    for (int i = 0; i < 9; i++) press(KEY_UP);
    press(KEY_A);
    CHECK(sv_geti(&g_sv, "save.multi.points", -1) == GD_XP[9], "rank 10 -> %ld got %ld", (long)GD_XP[9], (long)sv_geti(&g_sv, "save.multi.points", -1));
    press(KEY_B); settle_all();
    CHECK(view_id() == V_HOME, "home again");

    /* ---- Submarines: open sub 3, toggle unlocked (legacy mirror) ---- */
    press(KEY_RIGHT); press(KEY_A);                /* tile 1 */
    CHECK(view_id() == V_SUBS, "subs view %d", view_id());
    CHECK(goto_row("04  "), "find sub 4");
    press(KEY_A);
    CHECK(view_id() == V_SUB, "sub detail");
    CHECK(goto_row("Unlocked"), "find unlocked");
    CHECK(sv_getai(&g_sv, "save.sub.unlock2", 3, -1) == 0 && sv_getai(&g_sv, "save.sub.unlock", 3, -1) == 0, "sub 3 locked");
    press(KEY_A);
    CHECK(sv_getai(&g_sv, "save.sub.unlock2", 3, -1) == 1, "unlock2[3]");
    CHECK(sv_getai(&g_sv, "save.sub.unlock", 3, -1) == 1, "legacy unlock[3] mirrored");
    CHECK(goto_row("Owned"), "find owned");
    press(KEY_A);
    CHECK(sv_getai(&g_sv, "save.sub.owned", 3, -1) == 1, "owned[3]");
    CHECK(goto_row("Games played"), "games row");
    press(KEY_RIGHT); press(KEY_RIGHT);
    CHECK(sv_geti(&g_sv, "save.sub.type3.games", -1) == 2, "games +2");
    press(KEY_B); press(KEY_B); settle_all();
    CHECK(view_id() == V_HOME, "home after back x2, got %d", view_id());

    /* ---- Tools: Unlock everything (confirm), then save ---- */
    press(KEY_RIGHT); press(KEY_DOWN); press(KEY_DOWN);   /* tile 1 -> 2 -> 5 -> 8 (tools) */
    press(KEY_A);
    CHECK(view_id() == V_TOOLS, "tools %d", view_id());
    CHECK(goto_row("Unlock EVERYTHING"), "find everything");
    press(KEY_A);
    CHECK(ui_modal_kind() == 2, "confirm shown");
    press(KEY_B);
    CHECK(sv_getai(&g_sv, "save.sub.owned", 30, -1) == 0, "declined: nothing changed");
    press(KEY_A);
    CHECK(ui_modal_kind() == 2, "confirm again");
    press(KEY_A);
    CHECK(ui_modal_kind() == 0, "confirm closed");
    int ok = 1;
    for (int t = 0; t < GD_NUM_SUBS; t++) {
        int i; const char *k = t < 36 ? "save.sub.unlock2" : "save.p3.sub.unlock"; i = t < 36 ? t : t - 36;
        const char *o = t < 36 ? "save.sub.owned" : "save.p3.sub.owned";
        if (sv_getai(&g_sv, k, (uint32_t)i, 0) != 1 || sv_getai(&g_sv, o, (uint32_t)i, 0) != 1) ok = 0;
    }
    CHECK(ok, "all subs unlocked + owned");
    ok = 1;
    for (int c = 0; c < 32; c++) if (sv_getai(&g_sv, "save.sub.crew.unlock", (uint32_t)c, 0) != 1) ok = 0;
    for (int c = 0; c < 8; c++) if (sv_getai(&g_sv, "save.p3.sub.crew.unlock", (uint32_t)c, 0) != 1) ok = 0;
    CHECK(ok, "all crew");
    for (int i = 0; i < 10; i++) if (sv_getai(&g_sv, "save.sub.pattern.unlock", (uint32_t)i, 0) != 1) ok = 0;
    CHECK(ok, "all patterns");
    CHECK(sv_geti(&g_sv, "save.single.stage1.medal[2]", -1) == 3, "medals maxed");
    CHECK(sv_geti(&g_sv, "save.single.s1.l2.medal2s", -1) >= 1, "medal counts");
    CHECK(sv_geti(&g_sv, "save.multi.points", -1) == GD_XP[GD_NUM_LEVELS - 1], "top rank");
    CHECK(ui_dirty(), "dirty");

    /* save: START -> confirm -> A */
    press(KEY_START);
    CHECK(ui_modal_kind() == 2, "save confirm");
    press(KEY_A);
    CHECK(n_store == 1 && n_backup == 1, "stored once (%d) backed up once (%d)", n_store, n_backup);
    CHECK(!ui_dirty(), "clean after save");
    CHECK(g_bak_len == original_len && memcmp(g_bak, original, original_len) == 0, "backup holds the original bytes");
    static Save chk;
    CHECK(sv_parse(&chk, g_disk, g_disk_len) == SV_OK, "stored file parses");
    CHECK(chk.nints == g_sv.nints && chk.narrs == g_sv.narrs, "same counts");
    CHECK(sv_getai(&chk, "save.sub.owned", 35, -1) == 1, "stored data has edits");

    /* restore backup -> dirty, original content */
    CHECK(goto_row("Restore a backup"), "find restore");
    press(KEY_A);
    CHECK(view_id() == V_BACKUPS, "backups view");
    press(KEY_A);                                  /* confirm dialog */
    press(KEY_A);
    CHECK(sv_getai(&g_sv, "save.sub.owned", 35, -1) == 0, "backup restored into editor");
    CHECK(ui_dirty(), "restore counts as modified");
    press(KEY_B); press(KEY_B); settle_all();

    /* ---- Raw editor: filter, edit, delete ---- */
    ui_set_root(V_RAW, 0); settle_all();
    CHECK(view_id() == V_RAW, "raw view");
    int all_rows = ui_current_view()->n;
    strcpy(kb_text, "single.stage1"); kb_ok = 1;
    CHECK(goto_row("Filter"), "filter row");
    press(KEY_A);
    CHECK(ui_current_view()->n < all_rows, "filter narrowed list (%d -> %d)", all_rows, ui_current_view()->n);
    int mrow = find_row("single.stage1.medal[2]");
    CHECK(mrow >= 0, "filtered row present");
    if (mrow >= 0) {
        CHECK(goto_row("single.stage1.medal[2]"), "select it");
        press(KEY_X);                              /* delete -> confirm */
        CHECK(ui_modal_kind() == 2, "delete confirm");
        press(KEY_A);
        CHECK(sv_find_int(&g_sv, "save.single.stage1.medal[2]") == NULL, "key deleted");
    }
    /* add a key */
    strcpy(kb_text, "save.test.added"); kb_ok = 1;
    CHECK(goto_row("Add integer key"), "add row");
    press(KEY_A);
    CHECK(ui_modal_kind() == 1, "value prompt");
    press(KEY_Y);                                  /* max */
    press(KEY_A);
    CHECK(sv_geti(&g_sv, "save.test.added", -1) == 2147483647 || sv_geti(&g_sv, "save.test.added", -1) == 999999999, "key added, got %ld", (long)sv_geti(&g_sv, "save.test.added", -1));
    /* array view */
    strcpy(kb_text, "crew.unlock"); kb_ok = 1;
    CHECK(goto_row("Filter"), "filter row 2");
    press(KEY_A);
    int arow = find_row("sub.crew.unlock [32]");
    CHECK(arow >= 0, "array row");
    if (arow >= 0) {
        goto_row("sub.crew.unlock [32]");
        press(KEY_A);
        CHECK(view_id() == V_RAWARR, "array view");
        CHECK(goto_row("[3]"), "element 3");
        press(KEY_RIGHT);
        CHECK(sv_getai(&g_sv, "save.sub.crew.unlock", 3, -1) == 2, "element edited, got %ld", (long)sv_getai(&g_sv, "save.sub.crew.unlock", 3, -1));
        CHECK(goto_row("Delete this array"), "delete row");
        press(KEY_A); press(KEY_A);
        CHECK(sv_find_arr(&g_sv, "save.sub.crew.unlock") == NULL, "array deleted");
        CHECK(view_id() == V_RAW, "back to raw list, got %d", view_id());
    }

    /* ---- single player add flow + touch scrolling smoke ---- */
    ui_set_root(V_SINGLE, 0); settle_all();
    CHECK(goto_row("Add level entry"), "add level row");
    press(KEY_A);
    CHECK(ui_modal_kind() == 1, "stage prompt");
    press(KEY_L); press(KEY_L);                    /* no-op range check */
    press(KEY_A);
    CHECK(ui_modal_kind() == 1, "level prompt after stage");
    press(KEY_X); press(KEY_UP); press(KEY_UP);    /* level 2 */
    press(KEY_A);
    CHECK(ui_modal_kind() == 0, "prompts done");
    CHECK(sv_find_int(&g_sv, "save.single.s0.l2.playcount") != NULL, "level entry created");
    for (int y = 200; y > 60; y -= 6) { k_touch.px = 160; k_touch.py = (u16)y; k_held = KEY_TOUCH; if (y == 200) k_down = KEY_TOUCH; frame(); k_down = 0; }
    k_held = 0; k_up = KEY_TOUCH; frame(); k_up = 0; settle_all();
    CHECK(ui_current_view()->scroll >= 0, "scroll sane");

    /* ---- cards ---- */
    ui_set_root(V_CARDS, 0); settle_all();
    CHECK(find_row("Card 002") >= 0, "card rows listed");

    /* ---- quit flow ---- */
    ui_set_root(V_HOME, 0); settle_all();
    press(KEY_B);
    CHECK(ui_modal_kind() == 2, "quit confirm");
    press(KEY_A);
    CHECK(g_quit, "quit requested");

    printf("%d checks, %d failures\n", checks, fails);
    printf(fails ? "FAILED\n" : "ALL PASS\n");
    return fails ? 1 : 0;
}
