/* UI engine: list views, modals, transitions. The screens themselves live in views.c. */
#ifndef UI_H
#define UI_H

#include "gfx.h"
#include "save.h"
#include "fsio.h"

typedef enum { RT_HEADER = 0, RT_INT, RT_BOOL, RT_ENUM, RT_ACTION, RT_NAV, RT_INFO } RowType;

enum {
    RF_CHIPS = 1,      /* draw "unlocked / owned" chips on a NAV row (Row.chips) */
    RF_DELETE = 2,     /* X deletes this key (after confirmation) */
    RF_DANGER = 4,     /* ACTION asks for confirmation (hint is the message) */
    RF_DIM = 8,        /* draw label dimmed */
    RF_ONECHIP = 16,   /* with RF_CHIPS: only the first chip */
    RF_ICONDIM = 32    /* draw the row icon darkened (locked / not owned) */
};

typedef struct {
    u8 type, flags, chips;
    int16_t idx;                 /* -1 = scalar int, >= 0 = array element */
    int16_t act;                 /* ACTION / NAV: action or view id */
    int16_t nnames;
    int16_t icon_sheet, icon_idx;   /* small picture on the row, icon_idx < 0 = none */
    int16_t big_sheet, big_idx;     /* large picture on the top screen while selected */
    int32_t min, max, step, base, arg;
    const char *const *names;    /* ENUM: names[value - base] */
    char label[44];
    char key[SV_NAME_MAX];
    char hint[112];
    /* runtime (preserved across in-place rebuilds) */
    float flash, disp, hl, press;
    bool seen;
} Row;

#define MAX_ROWS 560

typedef struct {
    int id, arg;
    char title[40];
    Row *rows;
    int n;
    float scroll, scroll_t, vel;
    int sel;
    int16_t hero_sheet, hero_idx;   /* picture shown on the top screen for the whole view */
} View;

enum {
    V_NONE = 0, V_SOURCES, V_HOME, V_PROFILE, V_SUBS, V_SUB, V_CREW, V_PAINT, V_PATTERN, V_SINGLE, V_MULTI,
    V_CARDS, V_CARD, V_RAW, V_RAWARR, V_TOOLS, V_BACKUPS, V_COUNT
};

enum {
    A_NONE = 0, A_PICK_SOURCE, A_RESCAN, A_QUIT, A_SAVE, A_RELOAD, A_SET_RANK, A_SUBS_ALL, A_SUBS_RESET,
    A_CREW_ALL, A_CREW_NONE, A_PATTERNS_ALL, A_SINGLE_MAX, A_SINGLE_ADD, A_MULTI_MAX, A_EVERYTHING,
    A_BACKUP_NOW, A_RESTORE, A_RAW_FILTER, A_RAW_ADD, A_RAW_PAGE, A_DEL_KEY, A_DEL_ARR, A_ABOUT,
    A_CARD_MAX, A_GOTO_SOURCES, A_HOOK_SUBUNLOCK, A_HOOK_SUBOWNED, A_HOOK_CREW, A_ARR_RESIZE, A_UPDATE, A_CHECK_UPDATE, A_SET_DISC, A_SET_DIST, A_RESCAN_ALL, A_KEEP_UNLOCKS
};

/* ---- shared application state ---- */
extern Save g_sv;
extern SaveSource g_src;
extern bool g_loaded;
extern uint32_t g_saved_rev;       /* sv.rev at last load/save */
extern bool g_quit;
static inline bool ui_dirty(void) { return g_loaded && g_sv.rev != g_saved_rev; }

/* ---- engine API (ui.c) ---- */
void ui_init(void);
void ui_splash(const char *msg);                       /* draw one intro frame with a status line */
void ui_frame(void);                                   /* update + draw one frame */
void ui_set_root(int vid, int arg);                    /* clear history, show view */
void ui_push(int vid, int arg);
void ui_pop(void);
void ui_rebuild(void);                                 /* rebuild current view in place */
void ui_toast(u32 color, const char *fmt, ...);
void ui_confirm(const char *title, const char *msg, int act, int arg);
void ui_prompt_number(const char *title, int32_t cur, int32_t min, int32_t max, int act, int arg);
bool ui_prompt_text(const char *hint, const char *init, char *out, size_t n);
int32_t ui_row_get(const Row *r);
void ui_row_set(Row *r, int32_t v);
bool ui_row_exists(const Row *r);
Row *ui_row_at(int idx);
const View *ui_current_view(void);                    /* for tests / diagnostics */
int ui_modal_kind(void);                               /* 0 none, 1 numpad, 2 confirm */                               /* row of the current view, NULL if out of range */

/* ---- row construction helpers (views.c uses them) ---- */
Row *row_new(View *v, RowType t, const char *label);
Row *row_header(View *v, const char *label);
Row *row_info(View *v, const char *label, const char *hint);
Row *row_int(View *v, const char *label, const char *key, int idx, int32_t min, int32_t max, int32_t step, const char *hint);
Row *row_bool(View *v, const char *label, const char *key, int idx, const char *hint);
Row *row_enum(View *v, const char *label, const char *key, int idx, const char *const *names, int n, int32_t base, const char *hint);
Row *row_action(View *v, const char *label, int act, int arg, const char *hint);
Row *row_nav(View *v, const char *label, int vid, int arg, const char *hint);
Row *row_pic(Row *r, int sheet, int idx, int big_sheet, int big_idx, bool dim);   /* attach pictures, returns r */

/* ---- implemented by views.c ---- */
void views_build(View *v);                             /* fill v->rows according to v->id / v->arg */
void views_action(int act, int arg, Row *r);
void views_number(int act, int arg, int32_t value);
void views_confirmed(int act, int arg);
void views_init(void);
void views_rescan(void);                               /* re-scan save sources (V_SOURCES) */
int  views_home_stats(char lines[][64], int max);
int  views_home_fleet(int *types, int max);            /* owned submarine types, for the home banner */
const char *views_status(void);                        /* last load problem, for the top screen */
void views_run_pending(void);                         /* after ui_frame(): runs the update check / install asked for during the frame */
void views_update_check(bool quiet);                  /* ask the update manifest, offer the install */
void views_autoload(void);                             /* open the game's own save, or show the error view */      /* summary lines for the home screen (top) */

#endif
