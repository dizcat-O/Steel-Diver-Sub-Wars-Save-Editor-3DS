#include "ui.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Save g_sv;
SaveSource g_src;
bool g_loaded;
uint32_t g_saved_rev;
bool g_quit;

/* ------------------------------------------------------------------ geometry */

#define HDR_H   32
#define ROW_H   36
#define LIST_Y  (HDR_H + 4)
#define RIGHT   306

/* ------------------------------------------------------------------ views + history */

static Row s_pool[3][MAX_ROWS];
static Row s_dummy;
static View s_cur, s_prev, s_scr;
typedef struct { int id, arg, sel; float scroll; } Hist;
static Hist s_hist[16];
static int s_nh;
static float s_trans = 1.0f;
static int s_tdir = 1;
static bool s_need_rebuild;
static float s_title_t;            /* title slide-in on view change */
static int s_home_sel;
static float s_tile_hl[9], s_tile_press[9];

/* ------------------------------------------------------------------ modals / toast */

enum { M_NONE = 0, M_NUMPAD, M_CONFIRM };

typedef struct {
    int kind;
    float t;
    bool closing;
    /* numpad */
    char title[48];
    char buf[16];
    bool neg, fresh;
    int32_t min, max;
    int act, arg;
    bool rowmode;
    Row row;
    /* confirm */
    char ctitle[48];
    char cmsg[200];
    int cact, carg;
    float press[20];
} Modal;

static Modal s_m;

static struct {
    char text[96];
    u32 color;
    float t;           /* seconds left */
    float in;          /* slide progress */
} s_toast;

static struct {
    bool down, dragging;
    int sx, sy, lx, ly;
    int row;           /* row under finger at touch down, -1 none */
    int tile;
} s_tc;

/* ------------------------------------------------------------------ small utils */

static bool selectable(const Row *r) { return r->type != RT_HEADER && r->type != RT_INFO; }

static void copy_str(char *dst, size_t n, const char *src) {
    if (!n) return;
    strncpy(dst, src ? src : "", n - 1);
    dst[n - 1] = 0;
}

static void swap_views(View *a, View *b) { View t = *a; *a = *b; *b = t; }

static float content_h(const View *v) { return (float)v->n * ROW_H + 8.0f; }
static float max_scroll(const View *v) {
    float m = content_h(v) - (float)(SCR_H - HDR_H);
    return m > 0 ? m : 0;
}

static int first_sel(const View *v) {
    for (int i = 0; i < v->n; i++) if (selectable(&v->rows[i])) return i;
    return -1;
}

static void ensure_visible(View *v) {
    if (v->sel < 0) return;
    float top = (float)v->sel * ROW_H;
    float bot = top + ROW_H;
    float viewh = (float)(SCR_H - HDR_H - 8);
    if (top - 6 < v->scroll_t) v->scroll_t = top - 6;
    if (bot + 6 > v->scroll_t + viewh) v->scroll_t = bot + 6 - viewh;
    float m = max_scroll(v);
    v->scroll_t = clampf(v->scroll_t, 0, m);
}

/* ------------------------------------------------------------------ rows */

Row *row_new(View *v, RowType t, const char *label) {
    if (v->n >= MAX_ROWS) return &s_dummy;
    Row *r = &v->rows[v->n++];
    memset(r, 0, sizeof *r);
    r->type = (u8)t;
    r->idx = -1;
    r->icon_idx = -1;
    r->big_idx = -1;
    r->min = INT32_MIN;
    r->max = INT32_MAX;
    r->step = 1;
    copy_str(r->label, sizeof r->label, label);
    return r;
}
Row *row_pic(Row *r, int sheet, int idx, int big_sheet, int big_idx, bool dim) {
    r->icon_sheet = (int16_t)sheet; r->icon_idx = (int16_t)idx;
    r->big_sheet = (int16_t)big_sheet; r->big_idx = (int16_t)big_idx;
    if (dim) r->flags |= RF_ICONDIM;
    return r;
}
Row *row_header(View *v, const char *label) { return row_new(v, RT_HEADER, label); }
Row *row_info(View *v, const char *label, const char *hint) {
    Row *r = row_new(v, RT_INFO, label);
    copy_str(r->hint, sizeof r->hint, hint);
    return r;
}
Row *row_int(View *v, const char *label, const char *key, int idx, int32_t min, int32_t max, int32_t step, const char *hint) {
    Row *r = row_new(v, RT_INT, label);
    copy_str(r->key, sizeof r->key, key);
    r->idx = (int16_t)idx; r->min = min; r->max = max; r->step = step ? step : 1;
    copy_str(r->hint, sizeof r->hint, hint);
    return r;
}
Row *row_bool(View *v, const char *label, const char *key, int idx, const char *hint) {
    Row *r = row_new(v, RT_BOOL, label);
    copy_str(r->key, sizeof r->key, key);
    r->idx = (int16_t)idx; r->min = 0; r->max = 1;
    copy_str(r->hint, sizeof r->hint, hint);
    return r;
}
Row *row_enum(View *v, const char *label, const char *key, int idx, const char *const *names, int n, int32_t base, const char *hint) {
    Row *r = row_new(v, RT_ENUM, label);
    copy_str(r->key, sizeof r->key, key);
    r->idx = (int16_t)idx; r->names = names; r->nnames = (int16_t)n; r->base = base;
    r->min = base; r->max = base + n - 1;
    copy_str(r->hint, sizeof r->hint, hint);
    return r;
}
Row *row_action(View *v, const char *label, int act, int arg, const char *hint) {
    Row *r = row_new(v, RT_ACTION, label);
    r->act = (int16_t)act; r->arg = arg;
    copy_str(r->hint, sizeof r->hint, hint);
    return r;
}
Row *row_nav(View *v, const char *label, int vid, int arg, const char *hint) {
    Row *r = row_new(v, RT_NAV, label);
    r->act = (int16_t)vid; r->arg = arg;
    copy_str(r->hint, sizeof r->hint, hint);
    return r;
}

bool ui_row_exists(const Row *r) {
    if (!r->key[0]) return false;
    if (r->idx < 0) return sv_find_int(&g_sv, r->key) != NULL;
    SvArr *a = sv_find_arr(&g_sv, r->key);
    return a && (uint32_t)r->idx < a->n;
}

int32_t ui_row_get(const Row *r) {
    if (!r->key[0]) return 0;
    return r->idx < 0 ? sv_geti(&g_sv, r->key, 0) : sv_getai(&g_sv, r->key, (uint32_t)r->idx, 0);
}

void ui_row_set(Row *r, int32_t v) {
    if (v < r->min) v = r->min;
    if (v > r->max) v = r->max;
    int rc = r->idx < 0 ? sv_seti(&g_sv, r->key, v) : sv_setai(&g_sv, r->key, (uint32_t)r->idx, v);
    if (rc) { ui_toast(COL_BAD, "Cannot set %s: %s", r->key, sv_strerror(rc)); return; }
    r->flash = 1.0f;
    s_need_rebuild = true;
}

static void fmt_value(const Row *r, char *out, size_t n) {
    if (!ui_row_exists(r) && r->type != RT_BOOL) { copy_str(out, n, "-"); return; }
    int32_t v = ui_row_get(r);
    if (r->type == RT_ENUM) {
        int64_t i = (int64_t)v - r->base;
        if (i >= 0 && i < r->nnames) copy_str(out, n, r->names[i]);
        else snprintf(out, n, "? (%ld)", (long)v);
    } else {
        snprintf(out, n, "%ld", (long)v);
    }
}

/* ------------------------------------------------------------------ navigation */

static void build_into(View *v, int id, int arg) {
    v->id = id;
    v->arg = arg;
    v->n = 0;
    v->title[0] = 0;
    v->hero_idx = -1;
    views_build(v);
    v->sel = first_sel(v);
    v->scroll = v->scroll_t = v->vel = 0;
}

static void goto_view(int id, int arg, int dir) {
    build_into(&s_scr, id, arg);
    swap_views(&s_cur, &s_scr);     /* cur = new, scr = old cur */
    swap_views(&s_prev, &s_scr);    /* prev = old cur, scr = older prev (free) */
    s_trans = 0;
    s_tdir = dir;
    s_title_t = 0;
    s_tc.down = false;
    s_tc.dragging = false;
}

void ui_set_root(int vid, int arg) {
    s_nh = 0;
    goto_view(vid, arg, 1);
}

void ui_push(int vid, int arg) {
    if (s_nh < 16) {
        s_hist[s_nh].id = s_cur.id; s_hist[s_nh].arg = s_cur.arg;
        s_hist[s_nh].sel = s_cur.sel; s_hist[s_nh].scroll = s_cur.scroll_t;
        s_nh++;
    }
    goto_view(vid, arg, 1);
}

void ui_pop(void) {
    if (s_nh <= 0) return;
    Hist h = s_hist[--s_nh];
    goto_view(h.id, h.arg, -1);
    s_cur.sel = h.sel < s_cur.n ? h.sel : first_sel(&s_cur);
    s_cur.scroll_t = s_cur.scroll = clampf(h.scroll, 0, max_scroll(&s_cur));
}

void ui_rebuild(void) {
    int id = s_cur.id, arg = s_cur.arg;
    float sc = s_cur.scroll, sct = s_cur.scroll_t, vel = s_cur.vel;
    int sel = s_cur.sel;
    build_into(&s_scr, id, arg);
    if (s_scr.n == s_cur.n) {
        for (int i = 0; i < s_scr.n; i++) {
            Row *a = &s_scr.rows[i], *b = &s_cur.rows[i];
            a->flash = b->flash; a->disp = b->disp; a->hl = b->hl; a->press = b->press; a->seen = b->seen;
        }
    }
    s_scr.scroll = sc; s_scr.scroll_t = sct; s_scr.vel = vel;
    s_scr.sel = (sel >= 0 && sel < s_scr.n) ? sel : first_sel(&s_scr);
    swap_views(&s_cur, &s_scr);
    s_cur.scroll_t = clampf(s_cur.scroll_t, 0, max_scroll(&s_cur));
    s_need_rebuild = false;
}

/* ------------------------------------------------------------------ toast / modals */

void ui_toast(u32 color, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_toast.text, sizeof s_toast.text, fmt, ap);
    va_end(ap);
    s_toast.color = color;
    s_toast.t = 3.2f;
    s_toast.in = 0;
}

static void modal_open(int kind) {
    s_m.kind = kind;
    s_m.t = 0;
    s_m.closing = false;
    memset(s_m.press, 0, sizeof s_m.press);
}
static void modal_close(void) { s_m.closing = true; }

void ui_confirm(const char *title, const char *msg, int act, int arg) {
    copy_str(s_m.ctitle, sizeof s_m.ctitle, title);
    copy_str(s_m.cmsg, sizeof s_m.cmsg, msg);
    s_m.cact = act; s_m.carg = arg;
    modal_open(M_CONFIRM);
}

static void np_set_buf(int64_t v) {
    s_m.neg = v < 0;
    if (v < 0) v = -v;
    snprintf(s_m.buf, sizeof s_m.buf, "%lld", (long long)v);
}
static int64_t np_value(void) {
    int64_t v = strtoll(s_m.buf, NULL, 10);
    return s_m.neg ? -v : v;
}

void ui_prompt_number(const char *title, int32_t cur, int32_t min, int32_t max, int act, int arg) {
    copy_str(s_m.title, sizeof s_m.title, title);
    s_m.min = min; s_m.max = max; s_m.act = act; s_m.arg = arg;
    s_m.rowmode = false;
    np_set_buf(cur);
    s_m.fresh = true;
    modal_open(M_NUMPAD);
}

static void open_row_numpad(const Row *r) {
    s_m.row = *r;
    ui_prompt_number(r->label, ui_row_get(r), r->min, r->max, 0, 0);
    s_m.rowmode = true;
}

bool ui_prompt_text(const char *hint, const char *init, char *out, size_t n) {
    SwkbdState st;
    swkbdInit(&st, SWKBD_TYPE_WESTERN, 2, (int)n - 1);
    swkbdSetHintText(&st, hint);
    if (init && *init) swkbdSetInitialText(&st, init);
    swkbdSetValidation(&st, SWKBD_NOTBLANK, 0, 0);
    swkbdSetFeatures(&st, SWKBD_ALLOW_HOME | SWKBD_ALLOW_RESET | SWKBD_ALLOW_POWER);
    out[0] = 0;
    SwkbdButton b = swkbdInputText(&st, out, n);
    return b == SWKBD_BUTTON_CONFIRM && out[0];
}

/* ------------------------------------------------------------------ value changes */

static void after_change(Row *r) {
    if (r->act) views_action(r->act, r->arg, r);
}

static void adjust(Row *r, int dir, u32 held) {
    if (r->type == RT_BOOL) {
        ui_row_set(r, ui_row_get(r) ? 0 : 1);
        after_change(r);
    } else if (r->type == RT_ENUM) {
        int64_t cur = ui_row_exists(r) ? (int64_t)ui_row_get(r) : (int64_t)r->base;
        int64_t i = cur - r->base + dir;
        if (r->nnames <= 0) return;
        if (i < 0) i = r->nnames - 1;
        if (i >= r->nnames) i = 0;
        ui_row_set(r, (int32_t)(i + r->base));
        after_change(r);
    } else if (r->type == RT_INT) {
        int64_t mult = 1;
        if (held & KEY_R) mult = 10;
        if (held & KEY_L) mult = (held & KEY_R) ? 1000 : 100;
        int64_t v = (int64_t)ui_row_get(r) + (int64_t)dir * r->step * mult;
        if (v > INT32_MAX) v = INT32_MAX;
        if (v < INT32_MIN) v = INT32_MIN;
        ui_row_set(r, (int32_t)v);
        after_change(r);
    }
}

static void activate(Row *r) {
    switch (r->type) {
        case RT_INT: open_row_numpad(r); break;
        case RT_BOOL: case RT_ENUM: adjust(r, +1, 0); break;
        case RT_ACTION:
            r->flash = 1.0f;
            if (r->flags & RF_DANGER) ui_confirm(r->label, r->hint, r->act, r->arg);
            else views_action(r->act, r->arg, r);
            break;
        case RT_NAV: ui_push(r->act, r->arg); break;
        default: break;
    }
}

static void move_sel(int dir) {
    int i = s_cur.sel;
    for (;;) {
        i += dir;
        if (i < 0 || i >= s_cur.n) return;
        if (selectable(&s_cur.rows[i])) break;
    }
    s_cur.sel = i;
    ensure_visible(&s_cur);
}

static void confirm_delete(Row *r) {
    char msg[160];
    snprintf(msg, sizeof msg, "Delete key %s%s from the save?", r->key, r->idx >= 0 ? " (whole array)" : "");
    ui_confirm("Delete key", msg, (r->type == RT_NAV || r->idx >= 0) ? A_DEL_ARR : A_DEL_KEY, (int)(r - s_cur.rows));
}

/* ------------------------------------------------------------------ home tiles */

typedef struct { const char *title, *sub; int view; } Tile;
static const Tile s_tiles[9] = {
    { "Profile", "rank, options", V_PROFILE },
    { "Submarines", "unlock, owned, crew", V_SUBS },
    { "Crew", "40 crew members", V_CREW },
    { "Paint", "patterns, colors", V_PAINT },
    { "Single player", "medals, times", V_SINGLE },
    { "Multiplayer", "totals, stages", V_MULTI },
    { "Friend cards", "stats per card", V_CARDS },
    { "Raw editor", "every key", V_RAW },
    { "Tools", "save, backup, batch", V_TOOLS },
};
#define TILE_W 96
#define TILE_H 62

static void tile_rect(int i, float *x, float *y) {
    *x = 8 + (float)(i % 3) * (TILE_W + 8);
    *y = 34 + (float)(i / 3) * (TILE_H + 6);
}

/* ------------------------------------------------------------------ input */

static bool in_rect(int px, int py, float x, float y, float w, float h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

static void do_quit_request(void) {
    if (ui_dirty()) ui_confirm("Quit", "You have unsaved changes.\nQuit and lose them?", A_QUIT, 0);
    else ui_confirm("Quit", "Leave the save editor?", A_QUIT, 0);
}

static void do_save_request(void) {
    if (!g_loaded) return;
    if (!ui_dirty()) { ui_toast(COL_DIM, "No changes to save"); return; }
    char msg[200];
    snprintf(msg, sizeof msg, "Write changes to:\n%s\nA backup of the current file is made first.", g_src.label);
    ui_confirm("Save", msg, A_SAVE, 0);
}

static int row_at(int py) {
    int i = (int)((py - LIST_Y + s_cur.scroll) / ROW_H);
    if (py < HDR_H || i < 0 || i >= s_cur.n) return -1;
    return i;
}

static void list_tap(int px, int py) {
    if (py < HDR_H) {
        if (px < 78 && s_nh > 0) ui_pop();
        else if (px > 246 && g_loaded) do_save_request();
        return;
    }
    int i = row_at(py);
    if (i < 0) return;
    Row *r = &s_cur.rows[i];
    if (!selectable(r)) return;
    s_cur.sel = i;
    r->press = 1.0f;
    switch (r->type) {
        case RT_INT: {
            float xm = RIGHT - 26 - 4 - 72 - 4 - 26;
            if (px >= xm && px < xm + 26) adjust(r, -1, 0);
            else if (px >= RIGHT - 26) adjust(r, +1, 0);
            else if (px >= xm + 26) open_row_numpad(r);
            break;
        }
        case RT_BOOL: adjust(r, +1, 0); break;
        case RT_ENUM: adjust(r, px < 160 ? -1 : +1, 0); break;
        default: activate(r); break;
    }
}

static void list_input(float dt, u32 kd, u32 kr, u32 kh, u32 ku, touchPosition tp) {
    View *v = &s_cur;
    if (kr & KEY_DOWN) move_sel(+1);
    if (kr & KEY_UP) move_sel(-1);
    Row *r = (v->sel >= 0 && v->sel < v->n) ? &v->rows[v->sel] : NULL;
    if (r) {
        if (kr & KEY_LEFT) adjust(r, -1, kh);
        if (kr & KEY_RIGHT) adjust(r, +1, kh);
        if (kd & KEY_A) { r->press = 1.0f; activate(r); }
        if (kd & KEY_X) {
            if (r->flags & RF_DELETE) confirm_delete(r);
            else if (r->type == RT_INT) { ui_row_set(r, r->min == INT32_MIN ? 0 : r->min); after_change(r); }
        }
        if ((kd & KEY_Y) && r->type == RT_INT) { ui_row_set(r, r->max == INT32_MAX ? 999999999 : r->max); after_change(r); }
    }
    if (kd & KEY_B) {
        if (s_nh > 0) ui_pop();
        else do_quit_request();
    }
    /* touch scrolling with inertia */
    if (kd & KEY_TOUCH) {
        s_tc.down = true; s_tc.dragging = false;
        s_tc.sx = s_tc.lx = tp.px; s_tc.sy = s_tc.ly = tp.py;
        v->vel = 0;
    }
    if ((kh & KEY_TOUCH) && s_tc.down) {
        int dy = tp.py - s_tc.ly;
        if (!s_tc.dragging && abs(tp.py - s_tc.sy) > 8 && s_tc.sy >= HDR_H) s_tc.dragging = true;
        if (s_tc.dragging) {
            v->scroll_t -= (float)dy;
            v->scroll = v->scroll_t;
            v->vel = v->vel * 0.5f + (-(float)dy / dt) * 0.5f;
        }
        s_tc.lx = tp.px; s_tc.ly = tp.py;
    }
    if ((ku & KEY_TOUCH) && s_tc.down) {
        if (!s_tc.dragging) list_tap(s_tc.sx, s_tc.sy);
        s_tc.down = false;
    }
    if (!(kh & KEY_TOUCH)) {
        /* inertia + rubber band */
        v->scroll_t += v->vel * dt;
        v->vel *= expf(-5.0f * dt);
        if (fabsf(v->vel) < 4.0f) v->vel = 0;
        float m = max_scroll(v);
        if (v->scroll_t < 0 || v->scroll_t > m) {
            v->scroll_t = approach(v->scroll_t, clampf(v->scroll_t, 0, m), dt, 14.0f);
            v->vel *= 0.6f;
        }
    }
    v->scroll = approach(v->scroll, v->scroll_t, dt, (kh & KEY_TOUCH) ? 60.0f : 18.0f);
}

static void home_input(float dt, u32 kd, u32 kr, u32 kh, u32 ku, touchPosition tp) {
    (void)dt; (void)kh;
    if (kr & KEY_RIGHT) s_home_sel = (s_home_sel % 3 == 2) ? s_home_sel - 2 : s_home_sel + 1;
    if (kr & KEY_LEFT) s_home_sel = (s_home_sel % 3 == 0) ? s_home_sel + 2 : s_home_sel - 1;
    if (kr & KEY_DOWN) s_home_sel = (s_home_sel + 3) % 9;
    if (kr & KEY_UP) s_home_sel = (s_home_sel + 6) % 9;
    if (kd & KEY_A) { s_tile_press[s_home_sel] = 1; ui_push(s_tiles[s_home_sel].view, 0); }
    if (kd & KEY_B) do_quit_request();
    if (kd & KEY_TOUCH) {
        s_tc.tile = -1;
        for (int i = 0; i < 9; i++) {
            float x, y; tile_rect(i, &x, &y);
            if (in_rect(tp.px, tp.py, x, y, TILE_W, TILE_H)) s_tc.tile = i;
        }
        if (s_tc.tile >= 0) { s_home_sel = s_tc.tile; s_tile_press[s_tc.tile] = 1; }
    }
    if ((ku & KEY_TOUCH) && s_tc.tile >= 0) {
        float x, y; tile_rect(s_tc.tile, &x, &y);
        if (in_rect(s_tc.lx, s_tc.ly, x, y, TILE_W, TILE_H)) ui_push(s_tiles[s_tc.tile].view, 0);
        s_tc.tile = -1;
    }
    if (kd & KEY_TOUCH) { s_tc.lx = tp.px; s_tc.ly = tp.py; }
    if (kh & KEY_TOUCH) { s_tc.lx = tp.px; s_tc.ly = tp.py; }
}

/* numpad geometry (absolute bottom-screen coordinates) */
enum { NB_MIN = 12, NB_MAX, NB_BACK, NB_CANCEL, NB_OK, NB_NEG = 10, NB_CLR = 11 };
static void np_button_rect(int id, float *x, float *y, float *w, float *h) {
    if (id < 12) {      /* digit grid: 0-9, 10 = +/-, 11 = clear */
        int slot = id < 10 ? (id == 0 ? 10 : id - 1) : (id == NB_NEG ? 9 : 11);
        int c = slot % 3, r = slot / 3;
        *x = 20 + c * 62; *y = 84 + r * 36; *w = 58; *h = 32;
    } else {
        *x = 214; *w = 86; *h = 32;
        switch (id) {
            case NB_MIN: *y = 34; break;
            case NB_MAX: *y = 72; break;
            case NB_BACK: *y = 110; break;
            case NB_CANCEL: *y = 156; break;
            default: *y = 192; break;
        }
    }
}

static void np_apply_and_close(void) {
    int64_t v = np_value();
    if (v < s_m.min) v = s_m.min;
    if (v > s_m.max) v = s_m.max;
    modal_close();
    if (s_m.rowmode) {
        Row *real = (s_cur.sel >= 0 && s_cur.sel < s_cur.n) ? &s_cur.rows[s_cur.sel] : NULL;
        ui_row_set(&s_m.row, (int32_t)v);
        if (real) real->flash = 1.0f;
        after_change(&s_m.row);
    } else {
        views_number(s_m.act, s_m.arg, (int32_t)v);
    }
}

static void np_press(int id) {
    s_m.press[id] = 1.0f;
    if (id <= 9) {
        if (s_m.fresh) { s_m.buf[0] = 0; s_m.neg = false; s_m.fresh = false; }
        size_t l = strlen(s_m.buf);
        if (l == 1 && s_m.buf[0] == '0') l = 0;
        if (l < 10) { s_m.buf[l] = (char)('0' + id); s_m.buf[l + 1] = 0; }
    } else if (id == NB_NEG) {
        s_m.neg = !s_m.neg; s_m.fresh = false;
        if (!s_m.buf[0]) copy_str(s_m.buf, sizeof s_m.buf, "0");
    } else if (id == NB_CLR) {
        copy_str(s_m.buf, sizeof s_m.buf, "0"); s_m.neg = false; s_m.fresh = false;
    } else if (id == NB_BACK) {
        size_t l = strlen(s_m.buf);
        s_m.fresh = false;
        if (l > 0) s_m.buf[l - 1] = 0;
        if (!s_m.buf[0]) { copy_str(s_m.buf, sizeof s_m.buf, "0"); s_m.neg = false; }
    } else if (id == NB_MIN) {
        np_set_buf(s_m.min == INT32_MIN ? 0 : s_m.min); s_m.fresh = false;
    } else if (id == NB_MAX) {
        np_set_buf(s_m.max == INT32_MAX ? 999999999 : s_m.max); s_m.fresh = false;
    } else if (id == NB_CANCEL) {
        modal_close();
    } else if (id == NB_OK) {
        np_apply_and_close();
    }
}

static void modal_input(u32 kd, u32 kr, touchPosition tp) {
    if (s_m.closing) return;
    if (s_m.kind == M_NUMPAD) {
        if (kd & KEY_A) np_press(NB_OK);
        else if (kd & KEY_B) np_press(NB_CANCEL);
        else {
            int64_t v = np_value();
            int64_t d = 0;
            if (kr & KEY_UP) d = 1;
            if (kr & KEY_DOWN) d = -1;
            if (kr & KEY_RIGHT) d = 10;
            if (kr & KEY_LEFT) d = -10;
            if (kr & KEY_R) d = 100;
            if (kr & KEY_L) d = -100;
            if (d) { v += d; if (v < s_m.min) v = s_m.min; if (v > s_m.max) v = s_m.max; np_set_buf(v); s_m.fresh = false; }
            if (kd & KEY_X) np_press(NB_MIN);
            if (kd & KEY_Y) np_press(NB_MAX);
        }
        if (kd & KEY_TOUCH) {
            for (int id = 0; id <= NB_OK; id++) {
                float x, y, w, h; np_button_rect(id, &x, &y, &w, &h);
                if (in_rect(tp.px, tp.py, x, y, w, h)) { np_press(id); break; }
            }
        }
    } else if (s_m.kind == M_CONFIRM) {
        bool yes = (kd & KEY_A) != 0, no = (kd & KEY_B) != 0;
        if (kd & KEY_TOUCH) {
            if (in_rect(tp.px, tp.py, 170, 164, 124, 34)) yes = true;
            if (in_rect(tp.px, tp.py, 26, 164, 124, 34)) no = true;
        }
        if (yes) { s_m.press[1] = 1; modal_close(); views_confirmed(s_m.cact, s_m.carg); }
        else if (no) { s_m.press[0] = 1; modal_close(); }
    }
}

/* ------------------------------------------------------------------ update */

static void update(float dt) {
    u32 kd = hidKeysDown(), kr = hidKeysDownRepeat(), kh = hidKeysHeld(), ku = hidKeysUp();
    touchPosition tp;
    hidTouchRead(&tp);

    if (s_trans < 1.0f) s_trans = clampf(s_trans + dt / 0.28f, 0, 1);
    s_title_t = clampf(s_title_t + dt / 0.45f, 0, 1);
    gx_bg_update(dt);
    if (s_toast.t > 0) { s_toast.t -= dt; s_toast.in = clampf(s_toast.in + dt / 0.35f, 0, 1); }

    if (s_m.kind != M_NONE) {
        float target = s_m.closing ? 0.0f : 1.0f;
        s_m.t = approach(s_m.t, target, dt, 16.0f);
        if (s_m.closing && s_m.t < 0.03f) { s_m.kind = M_NONE; s_m.t = 0; s_m.closing = false; }
        for (int i = 0; i < 20; i++) s_m.press[i] = approach(s_m.press[i], 0, dt, 12.0f);
        if (s_m.kind != M_NONE && !s_m.closing) {     /* a closing dialog no longer eats input */
            modal_input(kd, kr, tp);
            return;
        }
    }

    if (kd & KEY_START) do_save_request();

    if (s_cur.id == V_HOME) home_input(dt, kd, kr, kh, ku, tp);
    else list_input(dt, kd, kr, kh, ku, tp);

    if (s_need_rebuild) ui_rebuild();

    /* row animation state */
    View *v = &s_cur;
    for (int i = 0; i < v->n; i++) {
        Row *r = &v->rows[i];
        float th = (i == v->sel) ? 1.0f : 0.0f;
        r->hl = approach(r->hl, th, dt, 20.0f);
        r->flash = approach(r->flash, 0, dt, 5.0f);
        r->press = approach(r->press, 0, dt, 12.0f);
        if (r->type == RT_INT) {
            float target = (float)ui_row_get(r);
            if (!r->seen) { r->disp = target; r->seen = true; }
            else if (fabsf(target - r->disp) < 0.6f) r->disp = target;
            else r->disp = approach(r->disp, target, dt, 14.0f);
        } else if (r->type == RT_BOOL) {
            float target = ui_row_get(r) ? 1.0f : 0.0f;
            if (!r->seen) { r->disp = target; r->seen = true; }
            r->disp = approach(r->disp, target, dt, 20.0f);
        }
    }
    for (int i = 0; i < 9; i++) {
        s_tile_hl[i] = approach(s_tile_hl[i], i == s_home_sel ? 1.0f : 0.0f, dt, 18.0f);
        s_tile_press[i] = approach(s_tile_press[i], 0, dt, 10.0f);
    }
}

/* ------------------------------------------------------------------ drawing: helpers */

static float s_alpha = 1.0f;
static inline u32 A(u32 c) { return col_alpha(c, s_alpha); }

static int wrap_text(const char *s, float scale, float maxw, char out[][96], int maxl) {
    int nl = 0;
    char line[96] = "";
    const char *p = s;
    while (*p && nl < maxl) {
        while (*p == ' ') p++;
        if (*p == '\n') { copy_str(out[nl++], 96, line); line[0] = 0; p++; continue; }
        char word[64];
        int wl = 0;
        while (*p && *p != ' ' && *p != '\n' && wl < 63) word[wl++] = *p++;
        word[wl] = 0;
        if (!wl) break;
        char trial[160];
        snprintf(trial, sizeof trial, "%s%s%s", line, line[0] ? " " : "", word);
        if (line[0] && gx_text_w(trial, scale) > maxw) {
            copy_str(out[nl++], 96, line);
            copy_str(line, sizeof line, word);
        } else {
            copy_str(line, sizeof line, trial);
        }
    }
    if (line[0] && nl < maxl) copy_str(out[nl++], 96, line);
    return nl;
}

static void draw_button(float x, float y, float w, float h, const char *label, u32 col, float press, bool enabled) {
    float grow = press * 2.0f;
    u32 base = enabled ? col : RGBA(78, 60, 92, 255);
    gx_rrect(x - grow, y - grow + 1, w + 2 * grow, h + 2 * grow, 5, A(col_mix(base, RGBA(255, 255, 255, 255), press * 0.5f)));
    gx_text(x + w / 2, y + h / 2 - 8, 0.52f, A(enabled ? RGBA(19, 4, 30, 255) : COL_DIM), TX_CENTER, label);
}

static void draw_toggle(float x, float y, float k, bool dim) {
    u32 off = RGBA(74, 50, 92, 255), on = COL_ACCENT;
    gx_rrect(x, y, 44, 22, 11, A(col_mix(off, on, k)));
    gx_circle(x + 11 + 22 * k, y + 11, 8.5f, A(dim ? COL_DIM : RGBA(245, 252, 255, 255)));
}

static void draw_arrow(float cx, float cy, float s, int dir, u32 c) {
    if (dir > 0) gx_tri(cx - s * 0.5f, cy - s, cx - s * 0.5f, cy + s, cx + s * 0.7f, cy, c);
    else gx_tri(cx + s * 0.5f, cy - s, cx + s * 0.5f, cy + s, cx - s * 0.7f, cy, c);
}

/* ------------------------------------------------------------------ drawing: list rows */

static void draw_row(const Row *r, int i, float y, bool selected_view) {
    float x = 8, w = 304, h = ROW_H - 4;
    if (r->type == RT_HEADER) {
        gx_text(x + 6, y + 9, 0.46f, A(COL_ACCENT), TX_LEFT, r->label);
        float tw = gx_text_w(r->label, 0.46f);
        gx_rect(x + 12 + tw, y + 17, w - 18 - tw, 1, A(RGBA(122, 46, 230, 90)));
        return;
    }
    if (r->type == RT_INFO) {
        gx_text_fit(x + 8, y + 9, w - 16, 0.46f, A(COL_DIM), TX_LEFT, r->label);
        return;
    }
    float hl = selected_view ? r->hl : 0.0f;
    float ox = hl * 3.0f;
    u32 body = col_mix(COL_PANEL, COL_PANEL2, hl);
    body = col_mix(body, RGBA(190, 120, 240, 255), r->press * 0.25f + r->flash * 0.3f);
    gx_shadow_rrect(x + ox, y, w - ox, h, 6, 3);
    gx_rrect(x + ox, y, w - ox, h, 6, A(body));
    if (hl > 0.02f) {
        gx_rrect_outline(x + ox, y, w - ox, h, 6, A(col_alpha(COL_ACCENT, hl)));
        gx_rect(x + ox + 1, y + 6, 3, h - 12, A(col_alpha(COL_ACCENT, hl)));
    }
    u32 lc = (r->flags & RF_DIM) ? COL_DIM : COL_TEXT;
    if (r->type == RT_ACTION) lc = (r->flags & RF_DANGER) ? COL_BAD : COL_BRASS;
    float iw = 0, lx = x + 12 + ox;
    if (r->icon_idx >= 0) {
        float nw, nh;
        gx_img_size(r->icon_sheet, r->icon_idx, &nw, &nh);
        if (nw > 0) {
            float s = fminf(56.0f / nw, 26.0f / nh);
            iw = nw * s;
            float ih = nh * s;
            gx_img(r->icon_sheet, r->icon_idx, x + 9 + ox, y + (h - ih) / 2, iw, ih, s_alpha, (r->flags & RF_ICONDIM) != 0);
            lx = x + 9 + ox + iw + 8;
        }
    }
    float lw = 150;
    if (r->type == RT_INT) lw = 146;
    else if (r->type == RT_ENUM) lw = 110;
    else if (r->type == RT_NAV) lw = (r->flags & RF_CHIPS) ? 170 : 250;
    else if (r->type == RT_ACTION) lw = 270;
    lw -= iw > 0 ? iw + 6 : 0;
    gx_text_fit(lx, y + 9, lw, 0.52f, A(lc), TX_LEFT, r->label);

    switch (r->type) {
        case RT_INT: {
            float xp = RIGHT - 26, xv = xp - 4 - 72, xm = xv - 4 - 26;
            u32 bc = RGBA(70, 30, 108, 255);
            gx_rrect(xm, y + 5, 26, 24, 5, A(bc));
            gx_rrect(xp, y + 5, 26, 24, 5, A(bc));
            gx_rect(xm + 8, y + 16, 10, 2, A(COL_TEXT));
            gx_rect(xp + 8, y + 16, 10, 2, A(COL_TEXT));
            gx_rect(xp + 12, y + 12, 2, 10, A(COL_TEXT));
            gx_rrect(xv, y + 5, 72, 24, 5, A(RGBA(21, 6, 32, 255)));
            char b[24];
            if (ui_row_exists(r)) snprintf(b, sizeof b, "%ld", (long)lroundf(r->disp));
            else copy_str(b, sizeof b, "-");
            gx_text_fit(xv + 36, y + 9, 66, 0.5f, A(ui_row_exists(r) ? COL_ACCENT : COL_DIM), TX_CENTER, b);
            break;
        }
        case RT_BOOL:
            draw_toggle(RIGHT - 44, y + 6, r->disp, !ui_row_exists(r));
            break;
        case RT_ENUM: {
            char b[48];
            fmt_value(r, b, sizeof b);
            draw_arrow(190, y + 17, 5, -1, A(COL_DIM));
            draw_arrow(RIGHT - 3, y + 17, 5, +1, A(COL_DIM));
            gx_text_fit(248, y + 9, 100, 0.5f, A(COL_ACCENT), TX_CENTER, b);
            break;
        }
        case RT_NAV:
            if (r->flags & RF_CHIPS) {
                float c0 = (r->flags & RF_ONECHIP) ? RIGHT - 46 : RIGHT - 84;
                gx_rrect(c0, y + 8, 34, 18, 5, A((r->chips & 1) ? COL_GOOD : RGBA(68, 46, 84, 255)));
                gx_text(c0 + 17, y + 10, 0.4f, A(RGBA(19, 4, 30, 255)), TX_CENTER, "UNL");
                if (!(r->flags & RF_ONECHIP)) {
                    gx_rrect(RIGHT - 46, y + 8, 34, 18, 5, A((r->chips & 2) ? COL_BRASS : RGBA(68, 46, 84, 255)));
                    gx_text(RIGHT - 29, y + 10, 0.4f, A(RGBA(19, 4, 30, 255)), TX_CENTER, "OWN");
                }
            }
            draw_arrow(RIGHT - 3, y + 17, 5, +1, A(COL_DIM));
            break;
        case RT_ACTION:
            draw_arrow(RIGHT - 3, y + 17, 5, +1, A(lc));
            break;
        default: break;
    }
    (void)i;
}

static void draw_view(const View *v, float xoff, float alpha, bool active) {
    float save_a = s_alpha;
    s_alpha = alpha;
    float base = LIST_Y - v->scroll;
    for (int i = 0; i < v->n; i++) {
        float y = base + i * ROW_H;
        if (y > SCR_H || y + ROW_H < HDR_H) continue;
        float ox = xoff;
        /* tiny stagger on entry */
        (void)ox;
        draw_row(&v->rows[i], i, y, active);
    }
    s_alpha = save_a;
}

static void draw_header_bar(const View *v, float title_t, bool can_back) {
    gx_grad_v(0, 0, SCR_BW, HDR_H, RGBA(32, 8, 50, 252), RGBA(42, 10, 68, 245));
    gx_rect(0, HDR_H - 1, SCR_BW, 1, RGBA(112, 60, 170, 160));
    if (can_back) {
        gx_rrect(6, 5, 62, 22, 6, RGBA(63, 24, 98, 255));
        draw_arrow(18, 16, 5, -1, COL_TEXT);
        gx_text(28, 8, 0.48f, COL_TEXT, TX_LEFT, "Back");
    }
    float e = ease_out_cubic(title_t);
    gx_text_fit(SCR_BW / 2 + (1.0f - e) * 30, 7, 130, 0.58f, col_alpha(COL_TEXT, e), TX_CENTER, v->title);
    bool dirty = ui_dirty();
    gx_rrect(250, 5, 64, 22, 6, dirty ? col_mix(RGBA(120, 70, 10, 255), COL_BRASS, 0.5f + 0.5f * sinf((float)gx_time() * 5.0f)) : RGBA(53, 24, 78, 255));
    gx_text(282, 8, 0.48f, dirty ? RGBA(19, 4, 30, 255) : COL_DIM, TX_CENTER, "Save");
}

/* ------------------------------------------------------------------ drawing: home tiles + icons */

static void draw_icon(int id, float cx, float cy, float t, u32 c) {
    u32 d = RGBA(19, 4, 30, 255);
    switch (id) {
        case 0:   /* profile */
            gx_circle(cx, cy - 7, 7, c);
            gx_rrect(cx - 12, cy + 2, 24, 14, 7, c);
            break;
        case 1:   /* submarine */
            gx_rrect(cx - 18, cy - 4, 36, 14, 7, c);
            gx_rrect(cx - 6, cy - 12, 12, 10, 3, c);
            gx_rect(cx + 2, cy - 17, 2, 6, c);
            gx_rect(cx + 2, cy - 17, 6, 2, c);
            gx_tri(cx - 18, cy + 3, cx - 25, cy - 3, cx - 25, cy + 9, c);
            gx_circle(cx + 6, cy + 3, 2.2f, d);
            gx_circle(cx - 3, cy + 3, 2.2f, d);
            break;
        case 2:   /* crew */
            gx_circle(cx - 8, cy - 6, 5, c);
            gx_rrect(cx - 15, cy, 14, 13, 6, c);
            gx_circle(cx + 8, cy - 6, 5, c);
            gx_rrect(cx + 1, cy, 14, 13, 6, c);
            break;
        case 3:   /* paint */
            gx_circle(cx, cy, 15, c);
            gx_circle(cx - 6, cy - 5, 3, RGBA(255, 98, 92, 255));
            gx_circle(cx + 3, cy - 8, 3, RGBA(255, 220, 80, 255));
            gx_circle(cx + 9, cy - 1, 3, RGBA(88, 220, 130, 255));
            gx_circle(cx - 8, cy + 5, 3, RGBA(229, 90, 255, 255));
            gx_circle(cx + 5, cy + 7, 4, d);
            break;
        case 4:   /* medal */
            gx_tri(cx - 10, cy - 16, cx - 2, cy - 16, cx + 2, cy, c);
            gx_tri(cx + 10, cy - 16, cx + 2, cy - 16, cx - 2, cy, c);
            gx_circle(cx, cy + 5, 10, c);
            gx_circle(cx, cy + 5, 6, d);
            gx_circle(cx, cy + 5, 3, c);
            break;
        case 5: { /* radar */
            gx_circle(cx, cy, 16, c);
            gx_circle(cx, cy, 13, d);
            float a = t * 3.0f;
            gx_line(cx, cy, cx + cosf(a) * 12, cy + sinf(a) * 12, 2, c);
            gx_circle(cx + 6, cy - 4, 2, c);
            gx_circle(cx - 5, cy + 5, 2, c);
            break;
        }
        case 6:   /* cards */
            gx_rrect(cx - 16, cy - 10, 26, 18, 3, col_alpha(c, 0.55f));
            gx_rrect(cx - 9, cy - 5, 26, 18, 3, c);
            gx_circle(cx - 1, cy + 1, 3, d);
            gx_rect(cx + 4, cy - 1, 9, 2, d);
            gx_rect(cx + 4, cy + 4, 9, 2, d);
            break;
        case 7:   /* raw */
            gx_text(cx, cy - 15, 0.95f, c, TX_CENTER, "{ }");
            break;
        default: { /* tools: gear */
            gx_circle(cx, cy, 11, c);
            for (int k = 0; k < 8; k++) {
                float a = k * 0.785398f + t * 0.5f;
                gx_circle(cx + cosf(a) * 13, cy + sinf(a) * 13, 3.2f, c);
            }
            gx_circle(cx, cy, 5, d);
            break;
        }
    }
}

static void draw_home_bottom(float xoff, float alpha) {
    float sa = s_alpha;
    s_alpha = alpha;
    gx_text(SCR_BW / 2 + xoff, 8, 0.56f, A(COL_TEXT), TX_CENTER, "Choose a category");
    for (int i = 0; i < 9; i++) {
        float x, y;
        tile_rect(i, &x, &y);
        x += xoff;
        float hl = s_tile_hl[i], pr = s_tile_press[i];
        float grow = hl * 3.0f - pr * 2.0f;
        float tx = x - grow, ty = y - grow, tw = TILE_W + 2 * grow, th = TILE_H + 2 * grow;
        gx_shadow_rrect(tx, ty, tw, th, 8, 4);
        u32 body = col_mix(COL_PANEL, RGBA(65, 24, 108, 245), hl);
        gx_rrect(tx, ty, tw, th, 8, A(body));
        if (hl > 0.03f) gx_rrect_outline(tx, ty, tw, th, 8, A(col_alpha(COL_ACCENT, hl)));
        float bob = sinf((float)gx_time() * 2.4f + i) * 1.5f * hl;
        float tt = (float)gx_time();
        if (i == 1) {
            int k = ((int)(tt * 0.7f)) % 36;
            gx_img(SH_ICONS, IC_SUB(k), x + TILE_W / 2 - 34, y + 12 + bob, 68, 23, s_alpha, false);
        } else if (i == 2) {
            int k = ((int)(tt * 0.8f)) % 40;
            gx_img(SH_ICONS, IC_CREW(k), x + TILE_W / 2 - 17, y + 7 + bob, 34, 34, s_alpha, false);
        } else if (i == 3) {
            int k = ((int)(tt * 0.9f)) % 31;
            gx_img(SH_ICONS, IC_PATTERN(k), x + TILE_W / 2 - 17, y + 7 + bob, 34, 34, s_alpha, false);
        } else {
            draw_icon(i, x + TILE_W / 2, y + 24 + bob, tt, A(col_mix(COL_DIM, COL_ACCENT, hl)));
        }
        gx_text_fit(x + TILE_W / 2, y + TILE_H - 20, TILE_W - 8, 0.48f, A(COL_TEXT), TX_CENTER, s_tiles[i].title);
    }
    s_alpha = sa;
}

/* ------------------------------------------------------------------ drawing: top screen */

static void draw_sub(float cx, float cy, float t) {
    float bob = sinf(t * 1.4f) * 3.0f;
    cy += bob;
    /* sonar pings */
    for (int k = 0; k < 3; k++) {
        float p = fmodf(t * 0.5f + k / 3.0f, 1.0f);
        gx_circle(cx + 10, cy + 4, 20 + p * 90, RGBA(46, 230, 214, (u8)(34 * (1.0f - p))));
    }
    u32 hull = RGBA(255, 176, 46, 255), hull2 = RGBA(214, 132, 20, 255);
    gx_rrect(cx - 60, cy - 14, 120, 40, 20, hull2);
    gx_rrect(cx - 60, cy - 14, 120, 34, 17, hull);
    gx_rrect(cx - 16, cy - 36, 38, 26, 8, hull);
    gx_rect(cx + 10, cy - 52, 4, 18, hull2);
    gx_rect(cx + 10, cy - 52, 16, 4, hull2);
    gx_tri(cx - 60, cy + 6, cx - 82, cy - 12, cx - 82, cy + 26, hull2);
    float pr = (float)fmod(t * 14.0, 6.28);
    gx_rect(cx - 86, cy + 6 - 14 * fabsf(cosf(pr)), 3, 28 * fabsf(cosf(pr)) + 1, RGBA(255, 232, 160, 255));
    for (int k = 0; k < 4; k++) gx_circle(cx - 30 + k * 22, cy + 4, 5.5f, RGBA(25, 5, 38, 255)), gx_circle(cx - 30 + k * 22, cy + 4, 3.8f, RGBA(164, 120, 240, 255));
}

static void draw_top_header(void) {
    gx_grad_v(0, 0, SCR_TW, 26, RGBA(30, 6, 46, 240), RGBA(36, 8, 58, 200));
    gx_rect(0, 25, SCR_TW, 1, RGBA(112, 60, 170, 140));
    gx_text(10, 4, 0.52f, COL_ACCENT, TX_LEFT, "DIZCAT'S SDSW SAVE EDITOR");
    if (g_loaded) {
        bool dirty = ui_dirty();
        if (dirty) {
            float p = 0.5f + 0.5f * sinf((float)gx_time() * 5.0f);
            gx_circle(300, 13, 4.0f, col_alpha(COL_BRASS, 0.5f + 0.5f * p));
            gx_text(308, 4, 0.5f, COL_BRASS, TX_LEFT, "UNSAVED");
        } else {
            gx_circle(300, 13, 4.0f, COL_GOOD);
            gx_text(308, 4, 0.5f, COL_GOOD, TX_LEFT, "SAVED");
        }
        gx_text(392, 4, 0.46f, COL_DIM, TX_RIGHT, "");
    }
}

static void draw_footer(const char *s) {
    gx_grad_v(0, 214, SCR_TW, 26, RGBA(30, 6, 46, 180), RGBA(19, 4, 30, 240));
    gx_rect(0, 214, SCR_TW, 1, RGBA(112, 60, 170, 120));
    gx_text(SCR_TW / 2, 219, 0.46f, COL_DIM, TX_CENTER, s);
}

static void draw_top_toast(void) {
    if (s_toast.t <= 0) return;
    float in = ease_out_back(s_toast.in);
    float out = s_toast.t < 0.4f ? s_toast.t / 0.4f : 1.0f;
    float w = 340, h = 28, x = (SCR_TW - w) / 2, y = 214 - 6 - h * in + (1.0f - out) * 20;
    gx_shadow_rrect(x, y, w, h, 8, 4);
    gx_rrect(x, y, w, h, 8, col_alpha(RGBA(24, 6, 36, 250), out));
    gx_rrect(x, y, 5, h, 3, col_alpha(s_toast.color, out));
    gx_text_fit(x + 16, y + 6, w - 28, 0.5f, col_alpha(COL_TEXT, out), TX_LEFT, s_toast.text);
}

static void draw_top_home_like(void) {
    float t = (float)gx_time();
    gx_img(SH_ICONS, IC_LOGO, 10, 30 + sinf(t * 1.2f) * 2.0f, 200, 84, 1.0f, false);
    gx_text(16, 118, 0.5f, COL_BRASS, TX_LEFT, "SAVE EDITOR");
    if (!g_loaded) {
        char lines[4][96];
        int n = wrap_text(views_status(), 0.5f, 360, lines, 4);
        for (int i = 0; i < n; i++) gx_text(16, 146 + i * 17, 0.5f, i == 0 ? COL_BRASS : COL_TEXT, TX_LEFT, lines[i]);
        return;
    }
    char lines[8][64];
    int n = views_home_stats(lines, 8);
    for (int i = 0; i < n; i++) gx_text_fit(222, 34 + i * 17, 170, 0.44f, i == 0 ? COL_ACCENT : COL_TEXT, TX_LEFT, lines[i]);
    int fleet[10];
    int nf = views_home_fleet(fleet, 10);
    if (nf > 0) {
        gx_rrect(8, 132, 384, 74, 8, RGBA(22, 4, 32, 170));
        for (int k = 0; k < nf; k++) {
            float bob = sinf(t * 1.6f + k * 0.8f) * 1.5f;
            gx_img(SH_ICONS, IC_SUB(fleet[k]), 16 + (k % 5) * 75, 138 + (k / 5) * 32 + bob, 64, 22, 1.0f, false);
        }
    }
}

static void draw_top_context(void) {
    const View *v = &s_cur;
    float e = ease_out_cubic(s_title_t);
    gx_text(20 + (1.0f - e) * 40, 36, 0.8f, col_alpha(COL_TEXT, e), TX_LEFT, v->title);
    gx_rect(20, 70, 360.0f * e, 2, col_alpha(COL_ACCENT, 0.8f));
    if (v->sel < 0 || v->sel >= v->n) return;
    const Row *r = &v->rows[v->sel];
    float y = 82;
    int bs = r->big_idx >= 0 ? r->big_sheet : v->hero_sheet;
    int bi = r->big_idx >= 0 ? r->big_idx : v->hero_idx;
    float tw = bi >= 0 ? 244.0f : 352.0f;
    gx_rrect(14, y - 4, 372, 124, 8, RGBA(32, 8, 48, 200));
    if (bi >= 0) {
        float nw, nh;
        gx_img_size(bs, bi, &nw, &nh);
        if (nw > 0) {
            float s = fminf(fminf(100.0f / nw, 100.0f / nh), 3.5f);
            float iw = nw * s, ih = nh * s;
            gx_rrect(272, y + 2, 108, 108, 8, RGBA(19, 4, 28, 220));
            gx_rrect_outline(272, y + 2, 108, 108, 8, RGBA(112, 60, 170, 200));
            gx_img(bs, bi, 272 + (108 - iw) / 2, y + 2 + (108 - ih) / 2, iw, ih, 1.0f, (r->flags & RF_ICONDIM) != 0);
        }
    }
    gx_text_fit(24, y + 2, tw, 0.62f, COL_ACCENT, TX_LEFT, r->label);
    y += 26;
    if (r->key[0]) {
        char k[120];
        if (r->idx >= 0) snprintf(k, sizeof k, "%s[%d]", r->key, (int)r->idx);
        else snprintf(k, sizeof k, "%s", r->key);
        gx_text_fit(24, y, tw, 0.42f, COL_DIM, TX_LEFT, k);
        y += 16;
    }
    if (r->type == RT_INT || r->type == RT_BOOL || r->type == RT_ENUM) {
        int32_t val = ui_row_get(r);
        char b[96];
        if (!ui_row_exists(r)) snprintf(b, sizeof b, "not in this save yet (editing creates it)");
        else if (r->type == RT_INT) snprintf(b, sizeof b, "%ld   (0x%lX)", (long)val, (unsigned long)(uint32_t)val);
        else { char t[48]; fmt_value(r, t, sizeof t); snprintf(b, sizeof b, "%s   (%ld)", t, (long)val); }
        gx_text_fit(24, y, tw, 0.56f, COL_TEXT, TX_LEFT, b);
        y += 22;
        if (r->type == RT_INT && (r->min != INT32_MIN || r->max != INT32_MAX)) {
            gx_textf(24, y, 0.42f, COL_DIM, TX_LEFT, "range %ld .. %ld   step %ld", (long)r->min, (long)r->max, (long)r->step);
            y += 14;
        }
    }
    char lines[4][96];
    int n = wrap_text(r->hint, 0.46f, tw - 2, lines, 4);
    for (int i = 0; i < n; i++) gx_text(24, y + i * 15, 0.46f, COL_TEXT, TX_LEFT, lines[i]);
}

/* ------------------------------------------------------------------ drawing: modals */

static void draw_modal(void) {
    if (s_m.kind == M_NONE) return;
    float t = s_m.t;
    gx_rect(0, 0, SCR_BW, SCR_H, RGBA(0, 8, 14, (u8)(170 * clampf(t, 0, 1))));
    float slide = (1.0f - ease_out_back(t)) * 36.0f;
    float sa = s_alpha;
    s_alpha = clampf(t * 1.4f, 0, 1);
    if (s_m.kind == M_NUMPAD) {
        float py = 6 + slide;
        gx_shadow_rrect(10, py, 300, 228, 10, 6);
        gx_rrect(10, py, 300, 228, 10, A(RGBA(38, 10, 58, 255)));
        gx_rrect_outline(10, py, 300, 228, 10, A(COL_EDGE));
        gx_text_fit(22, py + 5, 270, 0.55f, A(COL_ACCENT), TX_LEFT, s_m.title);
        gx_rrect(20, py + 28, 186, 46, 6, A(RGBA(16, 4, 24, 255)));
        char b[20];
        snprintf(b, sizeof b, "%s%s", s_m.neg && s_m.buf[0] && strcmp(s_m.buf, "0") ? "-" : "", s_m.buf[0] ? s_m.buf : "0");
        int64_t cur = np_value();
        bool bad = cur < s_m.min || cur > s_m.max;
        gx_text_fit(198, py + 33, 170, 0.72f, A(bad ? COL_BRASS : COL_TEXT), TX_RIGHT, b);
        char rg[48];
        snprintf(rg, sizeof rg, "%ld .. %ld", (long)(s_m.min == INT32_MIN ? -2147483647 - 1 : s_m.min), (long)s_m.max);
        gx_text_fit(198, py + 56, 170, 0.38f, A(bad ? COL_BRASS : COL_DIM), TX_RIGHT, rg);
        static const char *dl[10] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
        for (int id = 0; id <= NB_OK; id++) {
            float x, y, w, h;
            np_button_rect(id, &x, &y, &w, &h);
            y += slide;
            const char *lab; u32 col = RGBA(88, 40, 138, 255);
            if (id <= 9) lab = dl[id];
            else switch (id) {
                case NB_NEG: lab = "+/-"; break;
                case NB_CLR: lab = "C"; col = RGBA(110, 80, 40, 255); break;
                case NB_MIN: lab = "MIN"; col = RGBA(114, 60, 130, 255); break;
                case NB_MAX: lab = "MAX"; col = RGBA(114, 60, 130, 255); break;
                case NB_BACK: lab = "DEL"; col = RGBA(110, 80, 40, 255); break;
                case NB_CANCEL: lab = "Cancel"; col = RGBA(130, 60, 60, 255); break;
                default: lab = "OK"; col = COL_ACCENT; break;
            }
            float gr = s_m.press[id] * 2.0f;
            gx_rrect(x - gr, y - gr, w + 2 * gr, h + 2 * gr, 6, A(col_mix(col, RGBA(255, 255, 255, 255), s_m.press[id] * 0.5f)));
            u32 tc = (id == NB_OK) ? RGBA(19, 4, 30, 255) : COL_TEXT;
            gx_text(x + w / 2, y + 7, 0.6f, A(tc), TX_CENTER, lab);
        }
    } else if (s_m.kind == M_CONFIRM) {
        float py = 34 + slide;
        gx_shadow_rrect(14, py, 292, 172, 10, 6);
        gx_rrect(14, py, 292, 172, 10, A(RGBA(38, 10, 58, 255)));
        gx_rrect_outline(14, py, 292, 172, 10, A(COL_EDGE));
        gx_text_fit(28, py + 8, 264, 0.62f, A(COL_BRASS), TX_LEFT, s_m.ctitle);
        char lines[7][96];
        int n = wrap_text(s_m.cmsg, 0.48f, 262, lines, 7);
        for (int i = 0; i < n; i++) gx_text(28, py + 38 + i * 16, 0.48f, A(COL_TEXT), TX_LEFT, lines[i]);
        draw_button(26, 164 + slide, 124, 34, "No (B)", RGBA(97, 70, 116, 255), s_m.press[0], true);
        draw_button(170, 164 + slide, 124, 34, "Yes (A)", COL_ACCENT, s_m.press[1], true);
    }
    s_alpha = sa;
}

/* ------------------------------------------------------------------ frame */

static const char *footer_text(void) {
    if (s_m.kind != M_NONE) return "";
    if (s_cur.id == V_HOME) return "D-pad / touch: choose    A: open    START: save    B: quit";
    if (s_cur.id == V_SOURCES) return "A / tap: select    B: quit";
    if (s_cur.sel >= 0 && s_cur.sel < s_cur.n) {
        const Row *r = &s_cur.rows[s_cur.sel];
        if (r->type == RT_INT) return "<> +/-   L/R x10 x100   A keypad   X min   Y max   B back";
        if (r->type == RT_BOOL || r->type == RT_ENUM) return "A / <>: change    B back    START: save";
        if (r->flags & RF_DELETE) return "A edit    X delete key    B back    START: save";
        return "A: select    B back    START: save";
    }
    return "B back    START: save";
}

const View *ui_current_view(void) { return &s_cur; }
int ui_modal_kind(void) { return s_m.closing ? 0 : s_m.kind; }

Row *ui_row_at(int idx) { return (idx >= 0 && idx < s_cur.n) ? &s_cur.rows[idx] : NULL; }

void ui_init(void) {
    s_cur.rows = s_pool[0];
    s_prev.rows = s_pool[1];
    s_scr.rows = s_pool[2];
    hidSetRepeatParameters(18, 4);
    sv_init(&g_sv);
}

void ui_splash(const char *msg) {
    gx_begin();
    gx_bg_update(gx_dt());
    gx_target_top();
    gx_bg_draw(SCR_TW, SCR_H, 0);
    draw_top_header();
    gx_img(SH_ICONS, IC_LOGO, 60, 40, 280, 117, 1.0f, false);
    gx_text(SCR_TW / 2, 172, 0.5f, COL_DIM, TX_CENTER, msg);
    gx_target_bottom();
    gx_bg_draw(SCR_BW, SCR_H, 0);
    gx_end();
}

void ui_frame(void) {
    gx_begin();
    float dt = gx_dt();
    update(dt);

    /* ----- top screen ----- */
    gx_target_top();
    gx_bg_draw(SCR_TW, SCR_H, 0);
    draw_top_header();
    if (s_cur.id == V_HOME || s_cur.id == V_SOURCES) draw_top_home_like();
    else draw_top_context();
    draw_footer(footer_text());
    draw_top_toast();

    /* ----- bottom screen ----- */
    gx_target_bottom();
    gx_bg_draw(SCR_BW, SCR_H, s_cur.scroll * 0.4f);
    float e = ease_out_cubic(s_trans);
    float off_new = (1.0f - e) * 90.0f * s_tdir;
    if (s_trans < 1.0f) {
        /* outgoing view fades and drifts, incoming slides in */
        float off_old = -e * 70.0f * s_tdir;
        if (s_prev.id == V_HOME) draw_home_bottom(off_old, 1.0f - e);
        else { draw_view(&s_prev, off_old, 1.0f - e, false); draw_header_bar(&s_prev, 1, true); }
        if (s_cur.id == V_HOME) draw_home_bottom(off_new, e);
        else { draw_view(&s_cur, off_new, e, true); draw_header_bar(&s_cur, s_title_t, s_nh > 0); }
    } else {
        if (s_cur.id == V_HOME) draw_home_bottom(0, 1.0f);
        else { draw_view(&s_cur, 0, 1.0f, true); draw_header_bar(&s_cur, s_title_t, s_nh > 0); }
    }
    draw_modal();
    gx_end();
}
