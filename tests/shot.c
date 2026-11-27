/* Records the draw calls of the real UI code for a few scenes (shot_<name>.txt); tests/render_shots.py turns them
 * into PNG screenshots for the README. Same stubs as ui_sim.c, but the graphics layer records instead of ignoring. */
#define SIM_RECORD_GFX
#include "sim_stubs.h"

#include <math.h>
#include <stdarg.h>

static char *rec;
static size_t rec_len;
#define REC_CAP (6u * 1024u * 1024u)
static double g_time_rec;

static void R(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (rec_len + 512 < REC_CAP) rec_len += (size_t)vsnprintf(rec + rec_len, 512, fmt, ap);
    va_end(ap);
}

float gx_dt(void) { return 1.0f / 60.0f; }
double gx_time(void) { return g_time_rec; }
void gx_begin(void) { g_time_rec += 1.0 / 60.0; rec_len = 0; rec[0] = 0; }
void gx_end(void) {}
void gx_target_top(void) { R("SCREEN\ttop\n"); }
void gx_target_bottom(void) { R("SCREEN\tbottom\n"); }
void gx_rect(float x, float y, float w, float h, u32 c) { R("RECT\t%g\t%g\t%g\t%g\t%u\n", x, y, w, h, c); }
void gx_grad_v(float x, float y, float w, float h, u32 a, u32 b) { R("GRAD\t%g\t%g\t%g\t%g\t%u\t%u\n", x, y, w, h, a, b); }
void gx_rrect(float x, float y, float w, float h, int r, u32 c) { R("RRECT\t%g\t%g\t%g\t%g\t%d\t%u\n", x, y, w, h, r, c); }
void gx_rrect_outline(float x, float y, float w, float h, int r, u32 c) { R("ROUT\t%g\t%g\t%g\t%g\t%d\t%u\n", x, y, w, h, r, c); }
void gx_circle(float x, float y, float r, u32 c) { R("CIRCLE\t%g\t%g\t%g\t%u\n", x, y, r, c); }
void gx_line(float a, float b, float c, float d, float th, u32 col) { R("LINE\t%g\t%g\t%g\t%g\t%g\t%u\n", a, b, c, d, th, col); }
void gx_tri(float a, float b, float c, float d, float e, float f, u32 col) { R("TRI\t%g\t%g\t%g\t%g\t%g\t%g\t%u\n", a, b, c, d, e, f, col); }
void gx_shadow_rrect(float x, float y, float w, float h, int r, float s) { R("SHADOW\t%g\t%g\t%g\t%g\t%d\t%g\n", x, y, w, h, r, s); }
void gx_text(float x, float y, float s, u32 c, int a, const char *t) { if (t && *t) R("TEXT\t%g\t%g\t%g\t%u\t%d\t%s\n", x, y, s, c, a, t); }
void gx_textf(float x, float y, float s, u32 c, int a, const char *f, ...) {
    char tmp[200]; va_list ap; va_start(ap, f); vsnprintf(tmp, sizeof tmp, f, ap); va_end(ap);
    gx_text(x, y, s, c, a, tmp);
}
void gx_text_fit(float x, float y, float w, float s, u32 c, int a, const char *t) { if (t && *t) R("FIT\t%g\t%g\t%g\t%g\t%u\t%d\t%s\n", x, y, w, s, c, a, t); }
float gx_text_w(const char *s, float scale) { return (float)strlen(s) * 13.0f * scale; }
void gx_img(int s, int i, float x, float y, float w, float h, float a, bool d) { R("IMG\t%d\t%d\t%g\t%g\t%g\t%g\t%g\t%d\n", s, i, x, y, w, h, a, d ? 1 : 0); }
void gx_img_size(int s, int i, float *w, float *h) {
    if (s == SH_ICONS) { if (i < 36) { *w = 64; *h = 22; } else if (i == 108) { *w = 286; *h = 120; } else { *w = 30; *h = 30; } }
    else if (s == SH_BG) { *w = i == 0 ? 320 : 420; *h = 240; }
    else { *w = 128; *h = 128; }
}
void gx_bg_update(float dt) { (void)dt; }
void gx_bg_draw(int w, int h, float p) { R("BG\t%d\t%d\t%g\t%g\n", w, h, p, g_time_rec); }
u32 col_mix(u32 a, u32 b, float t) {      /* same math as gfx.c */
    u32 out = 0;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    for (int sh = 0; sh < 32; sh += 8) {
        float ca = (float)((a >> sh) & 0xFF), cb = (float)((b >> sh) & 0xFF);
        out |= ((u32)(ca + (cb - ca) * t) & 0xFF) << sh;
    }
    return out;
}

static void snap(const char *name) {
    settle(2);
    char path[200];
    snprintf(path, sizeof path, "tests/_shots/shot_%s.txt", name);
    FILE *f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); return; }
    fwrite(rec, 1, rec_len, f);
    fclose(f);
    printf("wrote %s (%lu bytes)\n", path, (unsigned long)rec_len);
}

static void rich_save(void) {
    for (int i = 0; i < 36; i++) { sv_setai(&g_sv, "save.sub.unlock2", (uint32_t)i, i < 17 || i == 22); sv_setai(&g_sv, "save.sub.owned", (uint32_t)i, i < 10 || i == 22); }
    for (int i = 0; i < 32; i++) sv_setai(&g_sv, "save.sub.crew.unlock", (uint32_t)i, (i % 3) != 2 && i < 26);
    for (int i = 0; i < 31; i++) sv_setai(&g_sv, "save.sub.pattern.unlock", (uint32_t)i, i < 13 || i == 20);
    sv_seti(&g_sv, "save.multi.points", 18240);
    sv_seti(&g_sv, "save.multi.wins", 214); sv_seti(&g_sv, "save.multi.games", 380); sv_seti(&g_sv, "save.multi.kills", 1432);
    sv_seti(&g_sv, "save.sub.play.time", 123456); sv_seti(&g_sv, "save.sub.gyroenabled", 1);
    sv_seti(&g_sv, "save.sub.type3.games", 41); sv_seti(&g_sv, "save.sub.type3.wins", 26);
    g_saved_rev = g_sv.rev;
}

int main(void) {
    rec = (char *)calloc(REC_CAP, 1);
    Save *gs = build_game_save();
    g_disk_len = sv_size(gs);
    g_disk = (unsigned char *)malloc(g_disk_len);
    sv_write(gs, g_disk, g_disk_len);
    views_init(); ui_init();
    views_autoload();
    settle(260);                                          /* let the 'save loaded' toast expire */
    rich_save();
    ui_rebuild();
    settle_all();

    press(KEY_RIGHT); snap("home");                       /* hover the Submarines tile */

    press(KEY_A);                                         /* subs */
    settle_all(); goto_row("04  "); settle_all(); snap("subs");

    press(KEY_A); settle_all(); goto_row("Unlocked"); press(KEY_A); settle_all(); snap("sub");
    press(KEY_B); press(KEY_B); settle_all();

    press(KEY_RIGHT); press(KEY_A);                       /* tile 2: crew */
    settle_all(); goto_row("Gunslinger"); settle_all(); snap("crew");
    press(KEY_B); settle_all();

    press(KEY_LEFT); press(KEY_LEFT); press(KEY_A);       /* tile 0: profile */
    settle_all(); goto_row("Points"); settle_all(); snap("profile");
    press(KEY_A); settle_all(); snap("numpad");
    press(KEY_B); settle_all(); press(KEY_B); settle_all();

    for (int i = 0; i < 7; i++) press(i < 2 ? KEY_DOWN : (i < 3 ? KEY_RIGHT : KEY_DOWN));
    (void)0;
    ui_push(V_RAW, 0); settle_all();
    strcpy(kb_text, "unlock"); kb_ok = 1;
    goto_row("Filter"); press(KEY_A); settle_all(); goto_row("sub.unlock2"); settle_all(); snap("raw");
    press(KEY_B); settle_all();

    ui_push(V_TOOLS, 0); settle_all(); goto_row("Unlock EVERYTHING"); settle_all(); snap("tools");
    printf("done\n");
    return 0;
}
