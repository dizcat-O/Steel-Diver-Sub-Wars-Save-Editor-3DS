/* The screens of the editor: what each view lists and what each action does. */
#include "ui.h"
#include "gamedata.h"
#include "net.h"
#include "updater.h"
#include "cia.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _MSC_VER                     /* the PC test build */
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#endif

/* ------------------------------------------------------------------ state */

static SaveSource s_srcs[MAX_SOURCES];
static int s_nsrc;
static BackupEntry s_baks[MAX_BACKUPS];
static int s_nbak;
static Save s_chk;                      /* scratch copy used to verify what we are about to write */
static char s_raw_filter[48];
static int s_raw_page;
static char s_pending_name[SV_NAME_MAX];
static int s_pending_stage;
static const char *s_crew_enum[GD_NUM_CREW + 1];
static char s_status[160] = "Opening the game's save...";
static bool s_pick;            /* V_SOURCES shows the choice of copy (several found / asked) instead of the error page */

#define RAW_PAGE 340

void views_init(void) {
    s_crew_enum[0] = "(empty)";
    for (int i = 0; i < GD_NUM_CREW; i++) s_crew_enum[i + 1] = GD_CREW_NAMES[i];
}

void views_rescan(void) {
    s_nsrc = fsio_scan(s_srcs, MAX_SOURCES);
}

const char *views_status(void) { return s_status; }

/* ------------------------------------------------------------------ helpers */

static const char *kf(const char *fmt, ...) {
    static char bufs[4][SV_NAME_MAX + 32];
    static int n;
    char *b = bufs[n++ & 3];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof bufs[0], fmt, ap);
    va_end(ap);
    return b;
}

static void set_title(View *v, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(v->title, sizeof v->title, fmt, ap);
    va_end(ap);
}

static bool has_int(const char *k) { return sv_find_int(&g_sv, k) != NULL; }

static int level_of(int32_t pts) {
    int lv = 1;
    for (int i = 0; i < GD_NUM_LEVELS; i++) if (pts >= GD_XP[i]) lv = i + 1;
    return lv;
}


/* ------------------------------------------------------------------ submarines and the level lock
 * bxml/reward_data.bxml gives a submarine at some levels. At every start the title screen sets those submarines' unlock flag to
 * "reward level <= your level", so a submarine unlocked here above your level is locked again, unless the Mod Manager mod
 * "Keep Sub Unlocks" (store, or installed from here) is on. 0 = not a level reward (shop, DLC, start). */
static const uint8_t SUB_LEVEL[GD_NUM_SUBS] = {
    0, 0, 0, 4, 7, 10, 13, 16, 19, 22, 25, 28, 31, 34, 37, 39, 40, 41, 0, 0, 0, 0, 0, 59, 79, 99,
};

static int sub_level(int t) { return t >= 0 && t < GD_NUM_SUBS ? SUB_LEVEL[t] : 0; }
static int my_level(void) { return level_of(sv_geti(&g_sv, "save.multi.points", 0)); }

#define KEEP_DIR "sdmc:/3ds/SDSWModManager/mods/keep-sub-unlocks"
/* 0 not installed, 1 installed (not applied yet or off), 2 on in the Mod Manager's last apply */
static int keep_mod_state(void) {
    FILE *f = fopen(KEEP_DIR "/mod.json", "rb");
    if (!f) f = fopen("sdmc:/3ds/SDSWModManager/mods/keep-sub-unlocks.sdmod", "rb");
    if (!f) return 0;
    fclose(f);
    f = fopen("sdmc:/3ds/SDSWModManager/state.json", "rb");
    if (!f) return 1;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    const char *p = strstr(buf, "\"keep-sub-unlocks\"");
    return p && !strncmp(strstr(p, "\"enabled\"") ? strstr(p, "\"enabled\"") : "", "\"enabled\": true", 15) ? 2 : 1;
}

static int s_keep;                                   /* keep_mod_state(), read once per screen build */
static int locked_by_level(int t) { return sub_level(t) > my_level() && s_keep < 2; }

/* the same mod as in the store (tools/gen_unlock_mod.py): 9 code cells of the game's own scripts, nothing of the game shipped */
static int install_keep_mod(char *err, size_t errsz) {
    static const char *mod_json =
        "{\n \"schema\": 1, \"id\": \"keep-sub-unlocks\", \"name\": \"Keep Sub Unlocks\", \"version\": \"1.0.0\", \"author\": \"Dizcat\",\n"
        " \"description\": \"The game re-locks every submarine above your level each time it starts. With this mod a submarine stays unlocked: "
        "unlock it with Dizcat's Save Editor (Submarines) and use it even at level 1. Locks nothing, unlocks nothing by itself.\",\n"
        " \"game\": {\"title_ids\": [\"00040000000D7E00\"]}, \"tags\": [\"subs\", \"unlock\"], \"icon\": 25\n}\n";
    static const char *patch_json =
        "{\"file\": \"amx/mode_*.amx\", \"kind\": \"amx\", \"ops\": [{\"replace_code\": {"
        "\"find\": [3, -392, 36, 3, 16, 84, 43, 55, 524], \"with\": [3, 16, 54, 544, 3, -392, 54, 528, 134]}, \"optional\": true}]}\n";
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/SDSWModManager", 0777);
    mkdir("sdmc:/3ds/SDSWModManager/mods", 0777);
    mkdir(KEEP_DIR, 0777);
    mkdir(KEEP_DIR "/patches", 0777);
    const char *paths[2] = { KEEP_DIR "/mod.json", KEEP_DIR "/patches/keep_unlocks.json" };
    const char *texts[2] = { mod_json, patch_json };
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(paths[i], "wb");
        if (!f || fwrite(texts[i], 1, strlen(texts[i]), f) != strlen(texts[i])) { if (f) fclose(f); snprintf(err, errsz, "cannot write %s", paths[i]); return -1; }
        fclose(f);
    }
    return 0;
}

/* submarine type -> (array name, index) */
static const char *sub_unlock_key(int t, int *idx) {
    if (t < GD_SUB_BASE) { *idx = t; return "save.sub.unlock2"; }
    *idx = t - GD_SUB_BASE; return "save.p3.sub.unlock";
}
static const char *sub_owned_key(int t, int *idx) {
    if (t < GD_SUB_BASE) { *idx = t; return "save.sub.owned"; }
    *idx = t - GD_SUB_BASE; return "save.p3.sub.owned";
}
static const char *crew_key(int c, int *idx) {
    if (c < 32) { *idx = c; return "save.sub.crew.unlock"; }
    *idx = c - 32; return "save.p3.sub.crew.unlock";
}

static bool sub_unlocked(int t) {
    int i; const char *k = sub_unlock_key(t, &i);
    SvArr *a = sv_find_arr(&g_sv, k);
    if (a && (uint32_t)i < a->n) return a->d[i] != 0;
    if (t < GD_SUB_LEGACY) return sv_getai(&g_sv, "save.sub.unlock", (uint32_t)t, 0) != 0;
    return false;
}
static bool sub_owned(int t) {
    int i; const char *k = sub_owned_key(t, &i);
    return sv_getai(&g_sv, k, (uint32_t)i, 0) != 0;
}

static void set_sub(int t, bool unlock, bool own) {
    int i;
    const char *k = sub_unlock_key(t, &i);
    sv_setai(&g_sv, k, (uint32_t)i, unlock ? 1 : 0);
    if (t < GD_SUB_LEGACY) sv_setai(&g_sv, "save.sub.unlock", (uint32_t)t, unlock ? 1 : 0);
    k = sub_owned_key(t, &i);
    sv_setai(&g_sv, k, (uint32_t)i, own ? 1 : 0);
}

/* "a%db%d..." matcher: %d = unsigned integer. Returns number of integers or -1. */
static int match(const char *s, const char *f, int *v) {
    int n = 0;
    while (*f) {
        if (f[0] == '%' && f[1] == 'd') {
            if (*s < '0' || *s > '9') return -1;
            int x = 0;
            while (*s >= '0' && *s <= '9') { x = x * 10 + (*s - '0'); s++; if (x > 100000) return -1; }
            v[n++] = x;
            f += 2;
        } else {
            if (*s != *f) return -1;
            s++; f++;
        }
    }
    return *s == 0 ? n : -1;
}

/* ------------------------------------------------------------------ load / save */

static void sync_snapshot(void);

static bool load_source(const SaveSource *src) {
    u8 *buf = NULL; u32 len = 0;
    char err[96] = "";
    if (fsio_load(src, &buf, &len, err, sizeof err) != 0) {
        snprintf(s_status, sizeof s_status, "Could not read the save: %s", err);
        ui_toast(COL_BAD, "Load failed: %s", err);
        return false;
    }
    int rc = sv_parse(&g_sv, buf, len);
    free(buf);
    if (rc) {
        sv_init(&g_sv);
        g_loaded = false;
        snprintf(s_status, sizeof s_status, "The save is not valid: %s", sv_strerror(rc));
        ui_toast(COL_BAD, "Not a valid save: %s", sv_strerror(rc));
        return false;
    }
    g_src = *src;
    g_loaded = true;
    g_saved_rev = g_sv.rev;
    sync_snapshot();
    if (g_sv.version != SV_GAME_VERSION) ui_toast(COL_BRASS, "Save version %lu (expected %d) - careful", (unsigned long)g_sv.version, SV_GAME_VERSION);
    return true;
}


/* ------------------------------------------------------------------ keep the player's own card and the totals in step
 * The game keeps the player's online stats twice: save.multi.<stat> and save.multi.card000.<stat>. At every start it checks
 * games == wins + losses + ties + quits on card000 (lowering quits if games is too small) and then copies card000's
 * wins / losses / ties / quits back over the totals. So editing only the totals, or raising quits without games,
 * is undone by the game. Before writing, whichever side was edited is copied to the other and games is raised. */
static const char *const SYNC_KEYS[] = { "games", "wins", "losses", "ties", "quits", "kills", "killed", "hits", "shots", "allyhits", "distance", "points", "topconsec" };
#define N_SYNC ((int)(sizeof SYNC_KEYS / sizeof SYNC_KEYS[0]))
#define N_SYNC_CORE 5          /* games..quits: read from card000 by the game, created when missing */
static int32_t s_orig_m[N_SYNC], s_orig_c[N_SYNC];

/* The Combat Record screen does not show a stored value for "Disconnects": it computes
 * Disconnects = games - wins - losses - ties - quits. Editing it therefore means moving games. */
/* save.multi.distance holds an IEEE float (kilometres): the game prints the cell with "%4.2f km". */
static float bits_km(int32_t b) { float f; memcpy(&f, &b, sizeof f); return f; }
static int32_t km_bits(float km) { int32_t b; memcpy(&b, &km, sizeof b); return b; }

static int64_t disc_value(void) {
    int64_t d = (int64_t)sv_geti(&g_sv, "save.multi.games", 0) - sv_geti(&g_sv, "save.multi.wins", 0) - sv_geti(&g_sv, "save.multi.losses", 0) -
                sv_geti(&g_sv, "save.multi.ties", 0) - sv_geti(&g_sv, "save.multi.quits", 0);
    return d < 0 ? 0 : d;
}

static void sync_snapshot(void) {
    for (int i = 0; i < N_SYNC; i++) {
        s_orig_m[i] = sv_geti(&g_sv, kf("save.multi.%s", SYNC_KEYS[i]), 0);
        s_orig_c[i] = sv_geti(&g_sv, kf("save.multi.card000.%s", SYNC_KEYS[i]), 0);
    }
}

static int sync_multi(void) {
    int changed = 0;
    for (int i = 0; i < N_SYNC; i++) {
        char mk[SV_NAME_MAX], ck[SV_NAME_MAX];
        snprintf(mk, sizeof mk, "save.multi.%s", SYNC_KEYS[i]);
        snprintf(ck, sizeof ck, "save.multi.card000.%s", SYNC_KEYS[i]);
        int hm = sv_find_int(&g_sv, mk) != NULL, hc = sv_find_int(&g_sv, ck) != NULL;
        int32_t m = sv_geti(&g_sv, mk, 0), c = sv_geti(&g_sv, ck, 0);
        if (hm && m != s_orig_m[i]) {                         /* the total was edited: the card follows */
            if ((hc || i < N_SYNC_CORE) && c != m) { sv_seti(&g_sv, ck, m); changed++; }
        } else if (hc && c != s_orig_c[i]) {                  /* the card was edited: the total follows */
            if (m != c) { sv_seti(&g_sv, mk, c); changed++; }
        } else if (i < N_SYNC_CORE && !hc) {                  /* the game reads these from the card: give it the totals */
            sv_seti(&g_sv, ck, m); changed++;
        }
    }
    int64_t sum = (int64_t)sv_geti(&g_sv, "save.multi.wins", 0) + sv_geti(&g_sv, "save.multi.losses", 0) +
                  sv_geti(&g_sv, "save.multi.ties", 0) + sv_geti(&g_sv, "save.multi.quits", 0);
    if (sum > INT32_MAX) sum = INT32_MAX;
    if (sv_geti(&g_sv, "save.multi.games", 0) < sum) { sv_seti(&g_sv, "save.multi.games", (int32_t)sum); changed++; }
    if (sv_geti(&g_sv, "save.multi.card000.games", 0) < sum) { sv_seti(&g_sv, "save.multi.card000.games", (int32_t)sum); changed++; }
    return changed;
}


/* ------------------------------------------------------------------ app self update */
static AppUpdate s_upd;
static int s_pending;       /* blocking work waits for the end of the frame: ui_splash draws frames of its own */

static int upd_cb(void *ctx, double got, double total) {
    (void)ctx;
    static u64 last;
    u64 now = svcGetSystemTick();
    if (now - last < 20000000ULL) return 0;                 /* ~75 ms */
    last = now;
    char m[64];
    snprintf(m, sizeof m, "Downloading the update... %.0f%%", total > 0 ? got * 100.0 / total : 0.0);
    ui_splash(m);
    return 0;
}

static void do_update(void);

void views_run_pending(void) {
    int p = s_pending;
    s_pending = 0;
    if (p == A_CHECK_UPDATE) views_update_check(false);
    else if (p == A_UPDATE) do_update();
}

void views_update_check(bool quiet) {
    if (!quiet) { ui_splash("Looking for updates..."); ui_splash("Looking for updates..."); }
    uint8_t *buf; size_t len;
    char err[200] = "";
    if (net_get(APP_MANIFEST_URL, &buf, &len, 64 * 1024, NULL, NULL, err, sizeof err) != 0) {
        if (!quiet) ui_toast(COL_BAD, "Update check failed: %s", err);
        return;
    }
    int rc = updater_parse((const char *)buf, len, &s_upd, err, sizeof err);
    free(buf);
    if (rc != 0) { if (!quiet) ui_toast(COL_BAD, "Update check failed: %s", err); return; }
    if (version_cmp(s_upd.version, APP_VERSION) <= 0) { if (!quiet) ui_toast(COL_GOOD, "Up to date (v%s)", APP_VERSION); return; }
    char msg[300];
    snprintf(msg, sizeof msg, "Version %s is out (you have %s).\n%s\nInstall it now?", s_upd.version, APP_VERSION, s_upd.notes);
    ui_confirm("Update available", msg, A_UPDATE, 0);
}

static void do_update(void) {
    ui_splash("Downloading the update...");
    ui_splash("Downloading the update...");
    uint8_t *buf; size_t len;
    char err[200] = "";
    if (net_get(s_upd.url, &buf, &len, 8 * 1024 * 1024, upd_cb, NULL, err, sizeof err) != 0) { ui_toast(COL_BAD, "Download failed: %s", err); return; }
    if (updater_check_cia(&s_upd, buf, len, err, sizeof err) != 0) { free(buf); ui_toast(COL_BAD, "Update refused: %s", err); return; }
    ui_splash("Installing the update...");
    ui_splash("Installing the update...");
    int rc = cia_install(buf, len, err, sizeof err);
    free(buf);
    if (rc != 0) { ui_toast(COL_BAD, "Install failed: %s", err); return; }
    ui_confirm("Updated!", "The new version is installed. Quit and open the editor again from the HOME menu.", A_NONE, 0);
}

static void do_save(void) {
    if (!g_loaded) return;
    int synced = sync_multi();
    char err[96] = "";
    uint32_t need = sv_size(&g_sv);
    u8 *buf = (u8 *)malloc(need);
    if (!buf) { ui_toast(COL_BAD, "Out of memory"); return; }
    uint32_t n = sv_write(&g_sv, buf, need);
    if (n != need) { free(buf); ui_toast(COL_BAD, "Serialize failed"); return; }
    /* round trip check: what we write must parse back to the same thing */
    int rc = sv_parse(&s_chk, buf, n);
    if (rc || s_chk.nints != g_sv.nints || s_chk.narrs != g_sv.narrs) {
        free(buf);
        ui_toast(COL_BAD, "Self-check failed (%s) - NOT written", sv_strerror(rc));
        return;
    }
    /* back up what is currently stored */
    u8 *old = NULL; u32 ol = 0;
    char bpath[256] = "";
    if (fsio_load(&g_src, &old, &ol, err, sizeof err) == 0) {
        int br = fsio_backup(g_src.kind == SRC_CONSOLE ? "console" : "file", old, ol, bpath, sizeof bpath);
        free(old);
        if (br) { free(buf); ui_toast(COL_BAD, "Backup failed (%d) - NOT written", br); return; }
    }
    if (fsio_store(&g_src, buf, n, err, sizeof err) != 0) {
        free(buf);
        ui_toast(COL_BAD, "Write failed: %s", err);
        return;
    }
    free(buf);
    g_saved_rev = g_sv.rev;
    sync_snapshot();
    ui_toast(COL_GOOD, "Saved %lu bytes. Backup kept.%s", (unsigned long)n, synced ? " Own card synced." : "");
}

void views_autoload(void) {
    views_rescan();
    s_pick = false;
    bool tried = false;
    int nvalid = 0;
    for (int i = 0; i < s_nsrc; i++) if (s_srcs[i].valid) nvalid++;
    if (nvalid > 1) {                                            /* e.g. a European and an American copy: never guess */
        u64 rt; FS_MediaType rm;
        if (fsio_recall_source(&rt, &rm))                        /* ...unless the user already told us which one */
            for (int i = 0; i < s_nsrc; i++)
                if (s_srcs[i].valid && s_srcs[i].kind == SRC_CONSOLE && s_srcs[i].title == rt && s_srcs[i].media == rm && load_source(&s_srcs[i])) {
                    ui_set_root(V_HOME, 0);
                    ui_toast(COL_GOOD, "%s (change it in Tools)", s_srcs[i].label);
                    return;
                }
        snprintf(s_status, sizeof s_status, "More than one copy of the game has a save: pick yours.");
        s_pick = true;
        ui_set_root(V_SOURCES, 0);
        return;
    }
    for (int i = 0; i < s_nsrc; i++) {
        if (!s_srcs[i].valid) continue;
        tried = true;
        if (load_source(&s_srcs[i])) {
            ui_set_root(V_HOME, 0);
            ui_toast(COL_GOOD, "Save loaded (%lu keys)", (unsigned long)(g_sv.nints + g_sv.narrs));
            return;
        }
    }
    if (s_nsrc == 0) snprintf(s_status, sizeof s_status, "Steel Diver: Sub Wars was not found on this console.");
    else if (!tried && s_srcs[0].note[0]) snprintf(s_status, sizeof s_status, "%s", s_srcs[0].note);
    ui_set_root(V_SOURCES, 0);
}

int views_home_fleet(int *types, int max) {
    int n = 0;
    if (!g_loaded) return 0;
    for (int t = 0; t < GD_SUB_BASE && n < max; t++) if (sub_owned(t)) types[n++] = t;
    return n;
}

/* ------------------------------------------------------------------ batch edits */

static void all_subs(void) {
    for (int t = 0; t < GD_NUM_SUBS; t++) set_sub(t, true, true);
}
static void all_crew(bool on) {
    for (int c = 0; c < GD_NUM_CREW; c++) { int i; const char *k = crew_key(c, &i); sv_setai(&g_sv, k, (uint32_t)i, on ? 1 : 0); }
}
static void all_patterns(void) {
    SvArr *a = sv_find_arr(&g_sv, "save.sub.pattern.unlock");
    uint32_t n = a ? a->n : 0;
    for (uint32_t i = 0; i < n; i++) sv_setai(&g_sv, "save.sub.pattern.unlock", i, 1);
}

static bool s_lv[32][32];
static void scan_levels(void) {
    memset(s_lv, 0, sizeof s_lv);
    for (uint32_t i = 0; i < g_sv.nints; i++) {
        const char *n = g_sv.ints[i].name;
        if (strncmp(n, "save.single.", 12) != 0) continue;
        int v[3];
        const char *tail = n;
        if (match(tail, "save.single.s%d.l%d.playcount", v) == 2 || match(tail, "save.single.s%d.l%d.1sttry", v) == 2 ||
            match(tail, "save.single.s%d.l%d.medal1s", v) == 2 || match(tail, "save.single.s%d.l%d.medal2s", v) == 2 ||
            match(tail, "save.single.s%d.l%d.medal3s", v) == 2 || match(tail, "save.single.stage%d.level%d.time", v) == 2 ||
            match(tail, "save.single.stage%d.medal[%d]", v) == 2) {
            if (v[0] < 32 && v[1] < 32) s_lv[v[0]][v[1]] = true;
        }
    }
}

static void max_single(void) {
    scan_levels();
    for (int s = 0; s < 32; s++)
        for (int l = 0; l < 32; l++) {
            if (!s_lv[s][l]) continue;
            sv_seti(&g_sv, kf("save.single.stage%d.medal[%d]", s, l), 3);
            for (int m = 1; m <= 3; m++) {
                const char *k = kf("save.single.s%d.l%d.medal%ds", s, l, m);
                if (sv_geti(&g_sv, k, 0) < 1) sv_seti(&g_sv, k, 1);
            }
            const char *pc = kf("save.single.s%d.l%d.playcount", s, l);
            if (sv_geti(&g_sv, pc, 0) < 1) sv_seti(&g_sv, pc, 1);
        }
}

static const struct { const char *key, *label; int32_t big; } MULTI_STATS[] = {
    { "games", "Total battles", 5000 }, { "wins", "Wins", 4000 }, { "losses", "Losses", -1 }, { "ties", "Ties", -1 },
    { "quits", "Drops (quit mid-battle)", -1 }, { "kills", "Kills", 99999 }, { "killed", "Times sunk", -1 }, { "hits", "Torpedo hits", 99999 },
    { "shots", "Torpedoes fired", 99999 }, { "allyhits", "Friendly hits", -1 }, { "distance", "Distance travelled", 99999 },
    { "points", "Points (match)", -1 }, { "topconsec", "Best win streak", 99 },
};
#define N_MULTI_STATS ((int)(sizeof MULTI_STATS / sizeof MULTI_STATS[0]))

static void max_multi(void) {
    for (int i = 0; i < N_MULTI_STATS; i++) {
        if (MULTI_STATS[i].big < 0) continue;
        int32_t big = !strcmp(MULTI_STATS[i].key, "distance") ? km_bits((float)MULTI_STATS[i].big) : MULTI_STATS[i].big;
        sv_seti(&g_sv, kf("save.multi.%s", MULTI_STATS[i].key), big);
    }
    sv_seti(&g_sv, "save.multi.points", GD_XP[GD_NUM_LEVELS - 1]);
}

static const struct { const char *key, *label; } CARD_FIELDS[] = {
    { "id", "Player id" }, { "pid", "Principal id" }, { "mii", "Mii slot" }, { "sub", "Favourite sub (type)" },
    { "team", "Team" }, { "games", "Games" }, { "wins", "Wins" }, { "losses", "Losses" }, { "ties", "Ties" },
    { "quits", "Quits" }, { "kills", "Kills" }, { "killed", "Times sunk" }, { "hits", "Hits" }, { "shots", "Shots" },
    { "allyhits", "Friendly hits" }, { "distance", "Distance (float bits)" }, { "points", "Points" }, { "topconsec", "Best streak" },
    { "block", "Blocked" }, { "favorite", "Favourite" }, { "isguest", "Guest" },
    { "year", "Met: year" }, { "month", "Met: month" }, { "day", "Met: day" }, { "hour", "Met: hour" }, { "minute", "Met: minute" },
};
#define N_CARD_FIELDS ((int)(sizeof CARD_FIELDS / sizeof CARD_FIELDS[0]))

/* ------------------------------------------------------------------ view builders */

static void build_sources(View *v) {
    int valid = 0;
    for (int i = 0; i < s_nsrc; i++) if (s_srcs[i].valid) valid++;
    if (s_pick && valid > 0) {                                   /* several copies, or the user asked to switch */
        set_title(v, "Choose your save");
        row_info(v, "Pick the copy of the game you play:", "");
        for (int i = 0; i < s_nsrc; i++) {
            char hint[120];
            snprintf(hint, sizeof hint, "%s. %s", s_srcs[i].detail, s_srcs[i].note);
            if (s_srcs[i].valid) row_action(v, s_srcs[i].label, A_PICK_SOURCE, i, hint);
            else {                                                  /* found but unusable: say why instead of hiding it */
                char lab[60];
                snprintf(lab, sizeof lab, "%s: no save", s_srcs[i].label);
                row_info(v, lab, hint);
            }
        }
        row_action(v, "Scan again", A_RESCAN_ALL, 0, "Look for the game's saves again.");
        row_action(v, "Quit", A_QUIT, 0, "Leave the editor");
        return;
    }
    set_title(v, "Save not found");
    row_info(v, "The game's save could not be opened.", "");
    row_info(v, "Is Steel Diver: Sub Wars installed and launched once?", "");
    row_action(v, "Try again", A_RESCAN, 0, s_status);
    row_action(v, "Quit", A_QUIT, 0, "Leave the editor");
}

static void build_profile(View *v) {
    set_title(v, "Profile & options");
    int32_t pts = sv_geti(&g_sv, "save.multi.points", 0);
    int lv = level_of(pts);
    row_header(v, "ONLINE RANK");
    row_int(v, "Points", "save.multi.points", -1, 0, 99999999, 100, "Total online points. The rank is derived from this number.");
    char b[64];
    if (lv < GD_NUM_LEVELS) snprintf(b, sizeof b, "Rank %d   next at %ld pts", lv, (long)GD_XP[lv]);
    else snprintf(b, sizeof b, "Rank %d   (maximum)", lv);
    row_info(v, b, "");
    row_action(v, "Set rank...", A_SET_RANK, 0, "Pick a rank; points are set to its threshold.");
    row_header(v, "OPTIONS");
    row_bool(v, "Gyro aiming", "save.sub.gyroenabled", -1, "Motion controls in battle.");
    row_bool(v, "Invert Y axis", "save.sub.yinverted", -1, "Inverted vertical aiming.");
    row_bool(v, "Extra stick (CPP / New 3DS)", "save.sub.extraenabled", -1, "Use the second stick.");
    row_bool(v, "Disable Morse chat", "save.sub.morsechatdisable", -1, "Hide Morse messages from other players.");
    row_bool(v, "Play report", "save.sub.playreportenable", -1, "Share play activity with the console.");
    row_header(v, "PLAY RECORD");
    int32_t pt = sv_geti(&g_sv, "save.sub.play.time", 0);
    char h[100];
    snprintf(h, sizeof h, "Raw counter. If it counts seconds this is %ldh %02ldm.", (long)(pt / 3600), (long)((pt / 60) % 60));
    row_int(v, "Play time (raw)", "save.sub.play.time", -1, 0, INT32_MAX, 60, h);
    row_int(v, "Times launched", "save.sub.play.count", -1, 0, 999999, 1, "How many sessions were played.");
    row_int(v, "First played (day no.)", "save.sub.play.datefirst", -1, 0, INT32_MAX, 1, "Game day number of the first session.");
    row_int(v, "Last played (day no.)", "save.sub.play.datelast", -1, 0, INT32_MAX, 1, "Game day number of the last session.");
    if (has_int("save.sub.play.span")) row_int(v, "Play span", "save.sub.play.span", -1, 0, INT32_MAX, 1, "Days between first and last session.");
    if (has_int("save.sub.play.interval")) row_int(v, "Play interval", "save.sub.play.interval", -1, 0, INT32_MAX, 1, "");
    if (has_int("save.sub.erasecount")) row_int(v, "Save erase count", "save.sub.erasecount", -1, 0, 999, 1, "");
    row_header(v, "SHOP & SALE");
    if (has_int("save.sub.shop.count")) row_int(v, "Shop visits", "save.sub.shop.count", -1, 0, INT32_MAX, 1, "");
    if (has_int("save.sub.shop.topups")) row_int(v, "Shop top-ups", "save.sub.shop.topups", -1, 0, INT32_MAX, 1, "");
    if (has_int("save.sub.sale.level")) row_int(v, "Sale level", "save.sub.sale.level", -1, 0, INT32_MAX, 1, "");
    if (has_int("save.sub.sale.dialog")) row_int(v, "Sale dialog shown", "save.sub.sale.dialog", -1, 0, 1, 1, "");
    if (has_int("save.sub.sale.trialtime")) row_int(v, "Trial time", "save.sub.sale.trialtime", -1, 0, INT32_MAX, 1, "");
    if (has_int("save.sub.sale.trialspan")) row_int(v, "Trial span", "save.sub.sale.trialspan", -1, 0, INT32_MAX, 1, "");
    if (has_int("save.sub.trialshopnotified")) row_int(v, "Trial shop notified", "save.sub.trialshopnotified", -1, 0, 1, 1, "");
}

static void build_subs(View *v) {
    set_title(v, "Submarines");
    int unl = 0, own = 0;
    for (int t = 0; t < GD_NUM_SUBS; t++) { unl += sub_unlocked(t); own += sub_owned(t); }
    char b[64];
    snprintf(b, sizeof b, "%d unlocked, %d owned of %d", unl, own, GD_NUM_SUBS);
    row_info(v, b, "");
    {
        int lv = my_level(), ks = keep_mod_state();
        s_keep = ks;
        char lb[64];
        snprintf(lb, sizeof lb, "Your level: %d", lv);
        row_info(v, lb, ks == 2 ? "Keep Sub Unlocks is on: every submarine you unlock here stays usable."
                                : "Submarines marked Lv N are locked again by the game while your level is lower.");
        if (ks < 2) {
            row_action(v, ks ? "Keep Sub Unlocks: switch it on" : "Use subs above your level", A_KEEP_UNLOCKS, 0,
                                "Adds the mod 'Keep Sub Unlocks' to the Mod Manager. Then turn it on there and press START.");
        }
    }
    Row *r = row_action(v, "Unlock + own all", A_SUBS_ALL, 0, "Unlock and own every submarine type.");
    r->flags |= RF_DANGER;
    for (int t = 0; t < GD_NUM_SUBS; t++) {
        char lab[44];
        if (sub_level(t)) snprintf(lab, sizeof lab, "%02d  %s  Lv%d", t + 1, GD_SUB_NAMES[t], sub_level(t));
        else snprintf(lab, sizeof lab, "%02d  %s", t + 1, GD_SUB_NAMES[t]);
        Row *n = row_nav(v, lab, V_SUB, t, locked_by_level(t) && sub_unlocked(t) ? "The game will lock it again (your level is lower): use Keep Sub Unlocks." : "Open to edit unlock/owned state, record and crew.");
        n->flags |= RF_CHIPS;
        n->chips = (u8)((sub_unlocked(t) ? 1 : 0) | (sub_owned(t) ? 2 : 0));
        if (t < GD_SUB_BASE) row_pic(n, SH_ICONS, IC_SUB(t), SH_ICONS, IC_SUB(t), !sub_unlocked(t));
    }
}

static void build_sub(View *v) {
    int t = v->arg;
    if (t < 0 || t >= GD_NUM_SUBS) t = 0;
    set_title(v, "%s", GD_SUB_NAMES[t]);
    if (t < GD_SUB_BASE) { v->hero_sheet = SH_ICONS; v->hero_idx = IC_SUB(t); }
    int i;
    const char *k;
    row_header(v, "STATUS");
    s_keep = keep_mod_state();
    if (sub_level(t)) {
        char lb[64];
        snprintf(lb, sizeof lb, "Game unlock: level %d (yours: %d)", sub_level(t), my_level());
        row_info(v, lb, locked_by_level(t) ? "Below that level the game locks it again at start: turn on Keep Sub Unlocks (Submarines screen)."
                                           : "Unlocked here, it stays usable.");
    }
    k = sub_unlock_key(t, &i);
    Row *r = row_bool(v, "Unlocked", k, i, "Available in the customization screen.");
    r->act = A_HOOK_SUBUNLOCK; r->arg = t;
    k = sub_owned_key(t, &i);
    row_bool(v, "Owned", k, i, "Bought / usable by the player.");
    row_header(v, "RECORD");
    row_int(v, "Games played", kf("save.sub.type%d.games", t), -1, 0, 999999, 1, "Battles fought with this submarine.");
    row_int(v, "Wins", kf("save.sub.type%d.wins", t), -1, 0, 999999, 1, "Battles won with this submarine.");
    row_int(v, "Unlock days", kf("save.sub.type%d.unlockdays", t), -1, 0, INT32_MAX, 1, "Day number at which it was unlocked.");
    row_bool(v, "Expanded", kf("save.sub.type%d.expanded", t), -1, "Expansion upgrade flag.");
    row_int(v, "Paint pattern", kf("save.sub.type%d.pattern", t), -1, -1, 9999, 1, "Pattern index applied to this submarine (-1 = none).");
    row_header(v, "CREW SLOTS");
    int shown = 0;
    for (int s = 0; s < 10; s++) {
        const char *ck = t < GD_SUB_BASE ? kf("save.sub.type%d.crew%d", t, s) : kf("save.p3.sub.type%d.crew%d", t, s);
        if (!has_int(ck)) continue;
        char lab[44];
        snprintf(lab, sizeof lab, "Slot %d", s + 1);
        row_enum(v, lab, ck, -1, s_crew_enum, GD_NUM_CREW + 1, -1, "Crew member assigned to this slot. Left/Right to change.");
        shown++;
    }
    if (!shown) {
        for (int s = 0; s < 4; s++) {
            const char *ck = t < GD_SUB_BASE ? kf("save.sub.type%d.crew%d", t, s) : kf("save.p3.sub.type%d.crew%d", t, s);
            char lab[44];
            snprintf(lab, sizeof lab, "Slot %d", s + 1);
            row_enum(v, lab, ck, -1, s_crew_enum, GD_NUM_CREW + 1, -1, "Not stored in this save yet; changing it creates the key.");
        }
    }
}

static void build_crew(View *v) {
    set_title(v, "Crew");
    int n = 0;
    for (int c = 0; c < GD_NUM_CREW; c++) { int i; const char *k = crew_key(c, &i); n += sv_getai(&g_sv, k, (uint32_t)i, 0) != 0; }
    char b[48];
    snprintf(b, sizeof b, "%d of %d crew members rescued", n, GD_NUM_CREW);
    row_info(v, b, "");
    row_action(v, "Rescue everyone", A_CREW_ALL, 0, "Mark all 40 crew members as rescued.");
    Row *r = row_action(v, "Reset crew roster", A_CREW_NONE, 0, "Mark every crew member as not rescued.");
    r->flags |= RF_DANGER;
    for (int c = 0; c < GD_NUM_CREW; c++) {
        int i; const char *k = crew_key(c, &i);
        bool got = sv_getai(&g_sv, k, (uint32_t)i, 0) != 0;
        row_pic(row_bool(v, GD_CREW_NAMES[c], k, i, "Rescued crew members can be assigned to submarines."),
                SH_ICONS, IC_CREW(c), SH_PORT, got ? PT_CREW(c) : PT_LOCKED, !got);
    }
}

static void build_paint(View *v) {
    set_title(v, "Paint patterns");
    SvArr *a = sv_find_arr(&g_sv, "save.sub.pattern.unlock");
    uint32_t n = a ? a->n : 0;
    char b[64];
    snprintf(b, sizeof b, "%lu patterns in this save", (unsigned long)n);
    row_info(v, b, "");
    row_action(v, "Unlock all patterns", A_PATTERNS_ALL, 0, "Unlock every pattern stored in this save.");
    for (uint32_t i = 0; i < n && v->n < MAX_ROWS - 2; i++) {
        char lab[44];
        snprintf(lab, sizeof lab, "Pattern %02lu", (unsigned long)i);
        Row *r = row_nav(v, lab, V_PATTERN, (int)i, "Open to edit the unlock flag and the three colors.");
        r->flags |= RF_CHIPS | RF_ONECHIP;
        r->chips = (u8)(a->d[i] ? 1 : 0);
        if (i < 31) row_pic(r, SH_ICONS, IC_PATTERN((int)i), SH_ICONS, IC_PATTERN((int)i), !a->d[i]);
    }
}

static void build_pattern(View *v) {
    int p = v->arg;
    set_title(v, "Pattern %02d", p);
    if (p >= 0 && p < 31) { v->hero_sheet = SH_ICONS; v->hero_idx = IC_PATTERN(p); }
    row_bool(v, "Unlocked", "save.sub.pattern.unlock", p, "Can be chosen in the paint screen.");
    row_bool(v, "New marker", "save.sub.pattern.new", p, "Shows the NEW badge until it is viewed.");
    for (int c = 0; c < 3; c++) {
        char lab[44];
        snprintf(lab, sizeof lab, "Color %d", c);
        row_int(v, lab, kf("save.sub.pattern%d.color%d", p, c), -1, INT32_MIN, INT32_MAX, 1, "Color value saved for this pattern slot.");
    }
}

static void build_single(View *v) {
    set_title(v, "Single player");
    scan_levels();
    row_int(v, "Missions played", "save.single.playcount", -1, 0, 999999, 1, "Total number of single player missions started.");
    row_action(v, "Max all medals", A_SINGLE_MAX, 0, "Best medal 3 on every level that has data.");
    row_action(v, "Add level entry...", A_SINGLE_ADD, 0, "Create the keys for a stage / level pair.");
    for (int s = 0; s < 32; s++)
        for (int l = 0; l < 32; l++) {
            if (!s_lv[s][l] || v->n > MAX_ROWS - 9) continue;
            char hd[44];
            snprintf(hd, sizeof hd, "STAGE %d  -  LEVEL %d", s, l);
            row_header(v, hd);
            row_int(v, "Best medal", kf("save.single.stage%d.medal[%d]", s, l), -1, 0, 3, 1, "Highest medal won here (0 = none, 3 = best).");
            row_int(v, "Best time (raw)", kf("save.single.stage%d.level%d.time", s, l), -1, 0, INT32_MAX, 10, "Raw time counter of the best run.");
            row_int(v, "Times played", kf("save.single.s%d.l%d.playcount", s, l), -1, 0, 99999, 1, "");
            row_bool(v, "Cleared on first try", kf("save.single.s%d.l%d.1sttry", s, l), -1, "");
            row_int(v, "Medal 1 count", kf("save.single.s%d.l%d.medal1s", s, l), -1, 0, 99999, 1, "How many times medal 1 was earned.");
            row_int(v, "Medal 2 count", kf("save.single.s%d.l%d.medal2s", s, l), -1, 0, 99999, 1, "How many times medal 2 was earned.");
            row_int(v, "Medal 3 count", kf("save.single.s%d.l%d.medal3s", s, l), -1, 0, 99999, 1, "How many times medal 3 was earned.");
        }
}

static void build_multi(View *v) {
    set_title(v, "Multiplayer");
    row_action(v, "Max out totals", A_MULTI_MAX, 0, "Raise the main totals and set the top rank. Losses stay untouched.");
    row_header(v, "TOTALS");
    row_int(v, "Online points", "save.multi.points", -1, 0, 99999999, 100, "Rank is derived from this value.");
    for (int i = 0; i < N_MULTI_STATS; i++) {
        if (!strcmp(MULTI_STATS[i].key, "distance")) {
            char dl[48];
            snprintf(dl, sizeof dl, "Distance: %.2f km", (double)bits_km(sv_geti(&g_sv, "save.multi.distance", 0)));
            row_action(v, dl, A_SET_DIST, 0, "Edit the distance sailed, in whole kilometres (stored as a float, like the game does).");
            continue;
        }
        row_int(v, MULTI_STATS[i].label, kf("save.multi.%s", MULTI_STATS[i].key), -1, 0, !strcmp(MULTI_STATS[i].key, "topconsec") ? 99 : INT32_MAX, 1,
                !strcmp(MULTI_STATS[i].key, "topconsec") ? "0 to 99. Above 99 the game hides the number (and any Hull Emblem) on the hull." :
                !strcmp(MULTI_STATS[i].key, "quits") ? "Counted apart from the 'Disconnects' of the Combat Record screen." :
                !strcmp(MULTI_STATS[i].key, "games") ? "The Combat Record shows Disconnects = battles - wins - losses - draws - drops." : "");
        if (!strcmp(MULTI_STATS[i].key, "quits")) {
            char dl[48];
            snprintf(dl, sizeof dl, "Disconnects shown: %lld", (long long)disc_value());
            row_action(v, dl, A_SET_DISC, 0, "Edit the 'Disconnects' number of the game's Combat Record (changes Total battles).");
        }
    }
    static const struct { const char *k, *l; } extra[] = {
        { "save.multi.topconsecsub", "Best streak: sub" }, { "save.multi.totalplayers", "Players met" },
        { "save.multi.sessionplaycount", "Sessions" }, { "save.multi.gamesv3", "Games (v3 counter)" },
        { "save.multi.local.games", "Local games" }, { "save.multi.local.games3", "Local games (v3)" },
        { "save.multi.local.totalplayers", "Local players met" }, { "save.multi.friend.games", "Friend games" },
        { "save.multi.friend.totalplayers", "Friend players met" },
        { "save.multi.world.random3", "World: random" }, { "save.multi.world.skill3", "World: skill" },
        { "save.multi.continent.random3", "Continent: random" }, { "save.multi.continent.skill3", "Continent: skill" },
    };
    for (size_t i = 0; i < sizeof extra / sizeof extra[0]; i++)
        if (has_int(extra[i].k)) row_int(v, extra[i].l, extra[i].k, -1, 0, !strcmp(extra[i].k, "save.multi.topconsecsub") ? GD_NUM_SUBS - 1 : INT32_MAX, 1,
                                         !strcmp(extra[i].k, "save.multi.topconsecsub") ? "Submarine type of the best streak (0 to the last type)." : "");
    row_header(v, "GAMES PER STAGE");
    static const char *pats[] = { "save.multi.stage%d.games", "save.multi.local.stage%d.games", "save.multi.friend.stage%d.games" };
    static const char *pl[] = { "Online stage %d", "Local stage %d", "Friend stage %d" };
    for (int p = 0; p < 3; p++)
        for (int s = 0; s < 64; s++) {
            const char *k = kf(pats[p], s);
            if (!has_int(k) || v->n >= MAX_ROWS - 1) continue;
            char lab[44];
            snprintf(lab, sizeof lab, pl[p], s);
            row_int(v, lab, k, -1, 0, INT32_MAX, 1, "Matches played on this stage.");
        }
    if (has_int("save.multi.battlerecord.count")) {
        row_header(v, "BATTLE RECORDS");
        row_int(v, "Records stored", "save.multi.battlerecord.count", -1, 0, 999, 1, "Edit single records in the raw editor (filter 'battlerecord').");
        if (has_int("save.multi.battlerecord.index")) row_int(v, "Next record slot", "save.multi.battlerecord.index", -1, 0, 999, 1, "");
    }
}

static void build_cards(View *v) {
    set_title(v, "Friend cards");
    row_int(v, "Cards stored", "save.multi.numcards", -1, 0, 999, 1, "Number of friend cards the game believes it has.");
    int count = 0;
    for (int n = 0; n < 1000 && v->n < MAX_ROWS - 1; n++) {
        if (!has_int(kf("save.multi.card%03d.id", n))) continue;
        char lab[44];
        snprintf(lab, sizeof lab, "Card %03d", n);
        char h[100];
        snprintf(h, sizeof h, "id %ld   games %ld   wins %ld   points %ld",
                 (long)sv_geti(&g_sv, kf("save.multi.card%03d.id", n), 0), (long)sv_geti(&g_sv, kf("save.multi.card%03d.games", n), 0),
                 (long)sv_geti(&g_sv, kf("save.multi.card%03d.wins", n), 0), (long)sv_geti(&g_sv, kf("save.multi.card%03d.points", n), 0));
        row_nav(v, lab, V_CARD, n, h);
        count++;
    }
    if (!count) row_info(v, "No friend cards in this save.", "");
}

static void build_card(View *v) {
    int n = v->arg;
    set_title(v, "Card %03d", n);
    row_action(v, "Max out stats", A_CARD_MAX, n, "Raise games, wins, kills, hits and points of this card.");
    for (int i = 0; i < N_CARD_FIELDS; i++) {
        const char *k = kf("save.multi.card%03d.%s", n, CARD_FIELDS[i].key);
        if (!has_int(k)) continue;
        bool isbool = strcmp(CARD_FIELDS[i].key, "block") == 0 || strcmp(CARD_FIELDS[i].key, "favorite") == 0 || strcmp(CARD_FIELDS[i].key, "isguest") == 0;
        if (isbool) row_bool(v, CARD_FIELDS[i].label, k, -1, "");
        else row_int(v, CARD_FIELDS[i].label, k, -1, INT32_MIN, INT32_MAX, 1, "");
    }
}

/* raw browser: sorted list of matching keys */
typedef struct { const char *name; bool arr; int idx; } RawEnt;
static RawEnt s_ent[SV_MAX_INTS + SV_MAX_ARRS];

static int ent_cmp(const void *a, const void *b) {
    return strcmp(((const RawEnt *)a)->name, ((const RawEnt *)b)->name);
}

static bool contains_ci(const char *hay, const char *needle) {
    if (!*needle) return true;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < nl && hay[i]) {
            char a = hay[i], b = needle[i];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) break;
            i++;
        }
        if (i == nl) return true;
    }
    return false;
}

static void build_raw(View *v) {
    set_title(v, "Raw editor");
    int n = 0;
    for (uint32_t i = 0; i < g_sv.nints; i++)
        if (contains_ci(g_sv.ints[i].name, s_raw_filter)) { s_ent[n].name = g_sv.ints[i].name; s_ent[n].arr = false; s_ent[n].idx = (int)i; n++; }
    for (uint32_t i = 0; i < g_sv.narrs; i++)
        if (contains_ci(g_sv.arrs[i].name, s_raw_filter)) { s_ent[n].name = g_sv.arrs[i].name; s_ent[n].arr = true; s_ent[n].idx = (int)i; n++; }
    qsort(s_ent, (size_t)n, sizeof(RawEnt), ent_cmp);
    int pages = (n + RAW_PAGE - 1) / RAW_PAGE;
    if (pages < 1) pages = 1;
    if (s_raw_page >= pages) s_raw_page = pages - 1;
    char lab[44];
    snprintf(lab, sizeof lab, "Filter: %s", s_raw_filter[0] ? s_raw_filter : "(none)");
    row_action(v, lab, A_RAW_FILTER, 0, "Type part of a key name to narrow the list. Empty text clears the filter.");
    row_action(v, "Add integer key...", A_RAW_ADD, 0, "Create a new integer entry. The game ignores keys it does not know.");
    char info[48];
    snprintf(info, sizeof info, "%d keys   (%lu ints, %lu arrays in file)", n, (unsigned long)g_sv.nints, (unsigned long)g_sv.narrs);
    row_info(v, info, "");
    if (pages > 1) {
        snprintf(lab, sizeof lab, "Page %d / %d  (tap for next)", s_raw_page + 1, pages);
        row_action(v, lab, A_RAW_PAGE, 0, "Show the next block of keys.");
    }
    int from = s_raw_page * RAW_PAGE, to = from + RAW_PAGE;
    if (to > n) to = n;
    for (int e = from; e < to; e++) {
        const char *name = s_ent[e].name;
        const char *shown = strncmp(name, "save.", 5) == 0 ? name + 5 : name;
        if (!s_ent[e].arr) {
            Row *r = row_int(v, shown, name, -1, INT32_MIN, INT32_MAX, 1, "Integer key. X deletes it.");
            r->flags |= RF_DELETE;
        } else {
            char l2[44];
            snprintf(l2, sizeof l2, "%s [%lu]", shown, (unsigned long)g_sv.arrs[s_ent[e].idx].n);
            Row *r = row_nav(v, l2, V_RAWARR, s_ent[e].idx, "Array key. A opens it, X deletes the whole array.");
            snprintf(r->key, sizeof r->key, "%s", name);
            r->flags |= RF_DELETE;
        }
    }
}

static void build_rawarr(View *v) {
    int ai = v->arg;
    if (ai < 0 || (uint32_t)ai >= g_sv.narrs) { set_title(v, "Array"); row_info(v, "Array no longer exists.", ""); return; }
    SvArr *a = &g_sv.arrs[ai];
    const char *name = a->name;
    set_title(v, "%.30s", strncmp(name, "save.", 5) == 0 ? name + 5 : name);
    char b[64];
    snprintf(b, sizeof b, "%lu elements", (unsigned long)a->n);
    row_info(v, b, "");
    row_action(v, "Resize array...", A_ARR_RESIZE, ai, "New elements are zero filled.");
    Row *d = row_action(v, "Delete this array", A_DEL_ARR, 100000 + ai, "Remove the whole array from the save?");
    d->flags |= RF_DANGER;
    for (uint32_t i = 0; i < a->n && v->n < MAX_ROWS - 1; i++) {
        char lab[44];
        snprintf(lab, sizeof lab, "[%lu]", (unsigned long)i);
        row_int(v, lab, name, (int)i, INT32_MIN, INT32_MAX, 1, "Array element.");
    }
}

static void build_tools(View *v) {
    set_title(v, "Tools");
    row_header(v, "SAVE");
    row_action(v, "Save changes", A_SAVE, 0, "Write the edited save back to its source.")->flags |= RF_DANGER;
    row_action(v, "Reload from source", A_RELOAD, 0, "Discard all edits and read the save again?")->flags |= RF_DANGER;
    row_header(v, "BACKUPS");
    row_action(v, "Create backup now", A_BACKUP_NOW, 0, "Copy the stored save to sdmc:/3ds/SteelDiverSaveEditor/backups.");
    row_nav(v, "Restore a backup...", V_BACKUPS, 0, "Load an earlier backup into the editor (not written until you save).");
    row_header(v, "BATCH");
    row_action(v, "Unlock EVERYTHING", A_EVERYTHING, 0, "Unlock all subs, crew and patterns, max the medals and totals. Continue?")->flags |= RF_DANGER;
    row_header(v, "SESSION");
    row_action(v, "Choose save source...", A_GOTO_SOURCES, 0, "Switch between the copies of the game found on this console (shown: the one now open).");
    row_action(v, "Check for updates", A_CHECK_UPDATE, 0, "Look for a newer version of this editor (v" APP_VERSION " installed). It also checks at startup.");
    row_action(v, "About", A_ABOUT, 0, "");
    row_action(v, "Quit", A_QUIT, 0, "Leave the editor");
}

static void build_backups(View *v) {
    set_title(v, "Backups");
    s_nbak = fsio_list_backups(s_baks, MAX_BACKUPS);
    if (!s_nbak) row_info(v, "No backups yet.", "");
    for (int i = 0; i < s_nbak; i++) {
        char lab[44];
        snprintf(lab, sizeof lab, "%.43s", s_baks[i].name);
        Row *r = row_action(v, lab, A_RESTORE, i, "");
        snprintf(r->hint, sizeof r->hint, "Load this backup (%lu bytes) into the editor? Nothing is written until you save.", (unsigned long)s_baks[i].size);
        r->flags |= RF_DANGER;
    }
}

void views_build(View *v) {
    switch (v->id) {
        case V_SOURCES: build_sources(v); break;
        case V_HOME: set_title(v, "Home"); break;
        case V_PROFILE: build_profile(v); break;
        case V_SUBS: build_subs(v); break;
        case V_SUB: build_sub(v); break;
        case V_CREW: build_crew(v); break;
        case V_PAINT: build_paint(v); break;
        case V_PATTERN: build_pattern(v); break;
        case V_SINGLE: build_single(v); break;
        case V_MULTI: build_multi(v); break;
        case V_CARDS: build_cards(v); break;
        case V_CARD: build_card(v); break;
        case V_RAW: build_raw(v); break;
        case V_RAWARR: build_rawarr(v); break;
        case V_TOOLS: build_tools(v); break;
        case V_BACKUPS: build_backups(v); break;
        default: set_title(v, "?"); break;
    }
}

/* ------------------------------------------------------------------ home summary */

int views_home_stats(char lines[][64], int max) {
    int n = 0;
    if (!g_loaded || max < 6) return 0;
    int32_t pts = sv_geti(&g_sv, "save.multi.points", 0);
    snprintf(lines[n++], 64, "Rank %d   (%ld pts)", level_of(pts), (long)pts);
    int32_t pt = sv_geti(&g_sv, "save.sub.play.time", 0);
    snprintf(lines[n++], 64, "Play time counter: %ldh %02ldm if seconds", (long)(pt / 3600), (long)((pt / 60) % 60));
    int own = 0, unl = 0, crew = 0;
    for (int t = 0; t < GD_NUM_SUBS; t++) { own += sub_owned(t); unl += sub_unlocked(t); }
    for (int c = 0; c < GD_NUM_CREW; c++) { int i; const char *k = crew_key(c, &i); crew += sv_getai(&g_sv, k, (uint32_t)i, 0) != 0; }
    snprintf(lines[n++], 64, "Submarines: %d owned / %d unlocked of %d", own, unl, GD_NUM_SUBS);
    snprintf(lines[n++], 64, "Crew rescued: %d of %d", crew, GD_NUM_CREW);
    snprintf(lines[n++], 64, "Wins %ld / games %ld", (long)sv_geti(&g_sv, "save.multi.wins", 0), (long)sv_geti(&g_sv, "save.multi.games", 0));
    snprintf(lines[n++], 64, "%lu keys, %lu bytes, format v%lu", (unsigned long)(g_sv.nints + g_sv.narrs), (unsigned long)sv_size(&g_sv), (unsigned long)g_sv.version);
    return n;
}

/* ------------------------------------------------------------------ actions */

static void prompt_text_action(int act, int arg) {
    char out[SV_NAME_MAX];
    if (act == A_RAW_FILTER) {
        if (ui_prompt_text("Filter (empty clears)", s_raw_filter, out, sizeof out)) snprintf(s_raw_filter, sizeof s_raw_filter, "%.47s", out);
        else s_raw_filter[0] = 0;
        s_raw_page = 0;
        ui_rebuild();
    } else if (act == A_RAW_ADD) {
        if (!ui_prompt_text("Key name, e.g. save.single.playcount", "save.", out, sizeof out)) return;
        if (strlen(out) >= SV_NAME_MAX) { ui_toast(COL_BAD, "Name too long (max %d)", SV_NAME_MAX - 1); return; }
        snprintf(s_pending_name, sizeof s_pending_name, "%s", out);
        ui_prompt_number(s_pending_name, sv_geti(&g_sv, s_pending_name, 0), INT32_MIN, INT32_MAX, A_RAW_ADD, 1);
    }
    (void)arg;
}

static void run(int act, int arg, Row *r) {
    switch (act) {
        case A_PICK_SOURCE:
            if (arg >= 0 && arg < s_nsrc && load_source(&s_srcs[arg])) {
                if (s_srcs[arg].kind == SRC_CONSOLE) fsio_remember_source(s_srcs[arg].title, s_srcs[arg].media);
                ui_set_root(V_HOME, 0);
                ui_toast(COL_GOOD, "Loaded %s", g_src.label);
            }
            break;
        case A_RESCAN:
            views_autoload();
            break;
        case A_RESCAN_ALL:
            views_rescan();
            ui_rebuild();
            break;
        case A_GOTO_SOURCES:
            views_rescan();
            s_pick = true;
            ui_push(V_SOURCES, 0);
            break;
        case A_QUIT: g_quit = true; break;
        case A_SET_DIST:
            ui_prompt_number("Distance sailed (km)", (int32_t)bits_km(sv_geti(&g_sv, "save.multi.distance", 0)), 0, 99999999, A_SET_DIST, 0);
            break;
        case A_SET_DISC:
            ui_prompt_number("Disconnects (as shown in game)", (int32_t)(disc_value() > INT32_MAX ? INT32_MAX : disc_value()), 0, INT32_MAX, A_SET_DISC, 0);
            break;
        case A_CHECK_UPDATE: s_pending = A_CHECK_UPDATE; break;
        case A_UPDATE: s_pending = A_UPDATE; break;
        case A_SAVE: do_save(); break;
        case A_RELOAD:
            if (g_loaded && load_source(&g_src)) { ui_rebuild(); ui_toast(COL_GOOD, "Reloaded"); }
            break;
        case A_SET_RANK:
            ui_prompt_number("Rank (level)", level_of(sv_geti(&g_sv, "save.multi.points", 0)), 1, GD_NUM_LEVELS, A_SET_RANK, 0);
            break;
        case A_SUBS_ALL: all_subs(); ui_rebuild(); ui_toast(COL_GOOD, "All submarines unlocked + owned"); break;
        case A_KEEP_UNLOCKS: {
            char e2[160];
            if (install_keep_mod(e2, sizeof e2) != 0) { ui_toast(COL_BAD, "%s", e2); break; }
            ui_rebuild();
            ui_confirm("Keep Sub Unlocks added",
                       "The mod is now in the Mod Manager.\nOpen the Mod Manager, switch on 'Keep Sub Unlocks' and press START.\n"
                       "Then the submarines you unlock here stay usable at any level. Save your changes here first.", A_NONE, 0);
            break;
        }
        case A_CREW_ALL: all_crew(true); ui_rebuild(); ui_toast(COL_GOOD, "All crew rescued"); break;
        case A_CREW_NONE: all_crew(false); ui_rebuild(); ui_toast(COL_DIM, "Crew roster reset"); break;
        case A_PATTERNS_ALL: all_patterns(); ui_rebuild(); ui_toast(COL_GOOD, "All patterns unlocked"); break;
        case A_SINGLE_MAX: max_single(); ui_rebuild(); ui_toast(COL_GOOD, "Medals maxed"); break;
        case A_MULTI_MAX: max_multi(); ui_rebuild(); ui_toast(COL_GOOD, "Multiplayer totals raised"); break;
        case A_CARD_MAX:
            for (int i = 0; i < N_CARD_FIELDS; i++) {
                const char *f = CARD_FIELDS[i].key;
                int32_t big = 0;
                if (!strcmp(f, "games") || !strcmp(f, "wins")) big = 999;
                else if (!strcmp(f, "kills") || !strcmp(f, "hits") || !strcmp(f, "shots")) big = 9999;
                else if (!strcmp(f, "points")) big = 999999;
                else if (!strcmp(f, "topconsec")) big = 99;
                const char *k = kf("save.multi.card%03d.%s", arg, f);
                if (big && has_int(k)) sv_seti(&g_sv, k, big);
            }
            ui_rebuild();
            ui_toast(COL_GOOD, "Card %03d maxed", arg);
            break;
        case A_EVERYTHING:
            all_subs(); all_crew(true); all_patterns(); max_single(); max_multi();
            ui_rebuild();
            ui_toast(COL_GOOD, "Everything unlocked");
            break;
        case A_BACKUP_NOW: {
            u8 *b = NULL; u32 l = 0;
            char err[96] = "", path[256] = "";
            if (g_loaded && fsio_load(&g_src, &b, &l, err, sizeof err) == 0) {
                int rc = fsio_backup(g_src.kind == SRC_CONSOLE ? "console" : "file", b, l, path, sizeof path);
                free(b);
                if (rc) ui_toast(COL_BAD, "Backup failed (%d)", rc);
                else ui_toast(COL_GOOD, "Backup saved");
            } else ui_toast(COL_BAD, "Cannot read source: %s", err);
            break;
        }
        case A_RESTORE:
            if (arg >= 0 && arg < s_nbak) {
                u8 *b = NULL; u32 l = 0;
                if (fsio_read_path(s_baks[arg].path, &b, &l) != 0) { ui_toast(COL_BAD, "Cannot read backup"); break; }
                int rc = sv_parse(&g_sv, b, l);
                free(b);
                if (rc) { ui_toast(COL_BAD, "Backup invalid: %s", sv_strerror(rc)); sv_init(&g_sv); g_loaded = false; break; }
                g_loaded = true;
                g_saved_rev = 0xFFFFFFFFu;       /* different from rev: counts as modified */
                ui_toast(COL_GOOD, "Backup loaded. Save to write it.");
            }
            break;
        case A_RAW_FILTER: case A_RAW_ADD: prompt_text_action(act, arg); break;
        case A_RAW_PAGE: s_raw_page++; ui_rebuild(); break;
        case A_DEL_KEY: {
            Row *d = ui_row_at(arg);
            if (d && sv_del_int(&g_sv, d->key) == SV_OK) { ui_rebuild(); ui_toast(COL_DIM, "Key deleted"); }
            break;
        }
        case A_DEL_ARR: {
            char tmp[SV_NAME_MAX];
            bool inside = arg >= 100000;            /* confirmed from inside the array view */
            if (inside) {
                int ai = arg - 100000;
                if (ai < 0 || (uint32_t)ai >= g_sv.narrs) break;
                snprintf(tmp, sizeof tmp, "%s", g_sv.arrs[ai].name);
            } else {
                Row *d = ui_row_at(arg);
                if (!d) break;
                snprintf(tmp, sizeof tmp, "%s", d->key);
            }
            if (sv_del_arr(&g_sv, tmp) == SV_OK) {
                ui_toast(COL_DIM, "Array deleted");
                if (inside) ui_pop();
                else ui_rebuild();
            }
            break;
        }
        case A_ARR_RESIZE:
            if (arg >= 0 && (uint32_t)arg < g_sv.narrs)
                ui_prompt_number("New array size", (int32_t)g_sv.arrs[arg].n, 0, 2048, A_ARR_RESIZE, arg);
            break;
        case A_SINGLE_ADD:
            ui_prompt_number("Stage number", 0, 0, 31, A_SINGLE_ADD, 0);
            break;
        case A_ABOUT:
            ui_confirm("Dizcat's SDSW Save Editor",
                       "Edits the save of Steel Diver: Sub Wars. The save format (CRC32 + key/value tables) was reverse engineered from the game code. Backups are written before every save.",
                       A_NONE, 0);
            break;
        case A_HOOK_SUBUNLOCK:
            if (r && arg >= 0 && arg < GD_SUB_LEGACY && r->idx >= 0) sv_setai(&g_sv, "save.sub.unlock", (uint32_t)arg, ui_row_get(r) ? 1 : 0);
            break;
        default: break;
    }
}

void views_action(int act, int arg, Row *r) { run(act, arg, r); }
void views_confirmed(int act, int arg) { run(act, arg, NULL); }

void views_number(int act, int arg, int32_t value) {
    switch (act) {
        case A_SET_DIST:
            if (value >= 0 && value <= 99999999) {
                sv_seti(&g_sv, "save.multi.distance", km_bits((float)value));
                sv_seti(&g_sv, "save.multi.card000.distance", km_bits((float)value));
                ui_rebuild();
                ui_toast(COL_GOOD, "Distance %ld km", (long)value);
            }
            break;
        case A_SET_DISC: {
            int64_t g = (int64_t)sv_geti(&g_sv, "save.multi.wins", 0) + sv_geti(&g_sv, "save.multi.losses", 0) + sv_geti(&g_sv, "save.multi.ties", 0) +
                        sv_geti(&g_sv, "save.multi.quits", 0) + value;
            if (g > INT32_MAX) { ui_toast(COL_BAD, "Too big: wins+losses+draws+drops+disconnects must stay under 2147483647"); break; }
            sv_seti(&g_sv, "save.multi.games", (int32_t)g);
            sv_seti(&g_sv, "save.multi.card000.games", (int32_t)g);
            ui_rebuild();
            ui_toast(COL_GOOD, "Disconnects %ld (Total battles %ld)", (long)value, (long)g);
            break;
        }
        case A_SET_RANK:
            if (value >= 1 && value <= GD_NUM_LEVELS) {
                sv_seti(&g_sv, "save.multi.points", GD_XP[value - 1]);
                ui_rebuild();
                ui_toast(COL_GOOD, "Rank %ld set", (long)value);
            }
            break;
        case A_RAW_ADD:
            if (sv_seti(&g_sv, s_pending_name, value) == SV_OK) { ui_rebuild(); ui_toast(COL_GOOD, "Key written"); }
            else ui_toast(COL_BAD, "Cannot add key");
            break;
        case A_ARR_RESIZE:
            if (sv_resize_arr(&g_sv, g_sv.arrs[arg].name, (uint32_t)value) == SV_OK) ui_rebuild();
            break;
        case A_SINGLE_ADD:
            if (arg == 0) {
                s_pending_stage = value;
                ui_prompt_number("Level number", 0, 0, 31, A_SINGLE_ADD, 1);
            } else {
                int s = s_pending_stage, l = value;
                sv_seti(&g_sv, kf("save.single.stage%d.medal[%d]", s, l), 0);
                sv_seti(&g_sv, kf("save.single.stage%d.level%d.time", s, l), 0);
                sv_seti(&g_sv, kf("save.single.s%d.l%d.playcount", s, l), 0);
                ui_rebuild();
                ui_toast(COL_GOOD, "Stage %d level %d added", s, l);
            }
            break;
        default: break;
    }
}
