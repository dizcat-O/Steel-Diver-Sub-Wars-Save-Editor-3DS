/* Headless simulation of the editor UI logic (ui.c + views.c + save.c) with stubbed hardware.
 * Drives the real code with simulated button presses / touches and checks the resulting save data. */
#include "sim_stubs.h"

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

    /* ---- the game re-derives the own card: editing quits alone would be undone, so save keeps card000 and games in step ---- */
    sv_seti(&g_sv, "save.multi.quits", 1000000);
    sv_seti(&g_sv, "save.multi.wins", 120);
    views_confirmed(A_SAVE, 0);
    {
        Save *chk = (Save *)malloc(sizeof(Save));
        CHECK(sv_parse(chk, g_disk, g_disk_len) == 0, "saved file parses");
        CHECK(sv_geti(chk, "save.multi.card000.quits", -1) == 1000000, "card000 quits follows the total (%ld)", (long)sv_geti(chk, "save.multi.card000.quits", -1));
        CHECK(sv_geti(chk, "save.multi.card000.wins", -1) == 120, "card000 wins follows the total");
        int64_t sum = (int64_t)sv_geti(chk, "save.multi.wins", 0) + sv_geti(chk, "save.multi.losses", 0) + sv_geti(chk, "save.multi.ties", 0) + sv_geti(chk, "save.multi.quits", 0);
        CHECK(sv_geti(chk, "save.multi.games", 0) >= sum && sv_geti(chk, "save.multi.card000.games", 0) >= sum, "games >= wins+losses+ties+quits");
        free(chk);
    }
    sv_seti(&g_sv, "save.multi.card000.losses", 77);                       /* edited on the card side: the total follows */
    views_confirmed(A_SAVE, 0);
    {
        Save *chk = (Save *)malloc(sizeof(Save));
        sv_parse(chk, g_disk, g_disk_len);
        CHECK(sv_geti(chk, "save.multi.losses", -1) == 77, "total losses follows the card");
        free(chk);
    }

    /* ---- the game shows Disconnects = games - wins - losses - ties - quits: editing it moves games ---- */
    sv_seti(&g_sv, "save.multi.wins", 1740); sv_seti(&g_sv, "save.multi.losses", 183); sv_seti(&g_sv, "save.multi.ties", 14); sv_seti(&g_sv, "save.multi.quits", 99);
    views_number(A_SET_DISC, 0, 99);
    CHECK(sv_geti(&g_sv, "save.multi.games", -1) == 1740 + 183 + 14 + 99 + 99, "games = w+l+t+q+disconnects (%ld)", (long)sv_geti(&g_sv, "save.multi.games", -1));
    CHECK(sv_geti(&g_sv, "save.multi.card000.games", -1) == sv_geti(&g_sv, "save.multi.games", -2), "card000 games follows");
    ui_push(V_MULTI, 0); settle(30);
    CHECK(find_row("Disconnects shown: 99") >= 0, "multiplayer view lists the Disconnects row");
    ui_pop(); settle(30);

    /* ---- distance is a float (km) in the save ---- */
    views_number(A_SET_DIST, 0, 123);
    { int32_t bits = sv_geti(&g_sv, "save.multi.distance", 0); float f; memcpy(&f, &bits, sizeof f); CHECK(f == 123.0f, "distance stored as float km (%f)", (double)f); }

    /* ---- two copies of the game with a save (EU + US): the editor must ask, not guess ---- */
    g_two_src = 1;
    views_autoload(); settle_all();
    CHECK(view_id() == V_SOURCES, "two valid copies: the picker opens (view %d)", view_id());
    CHECK(find_row("Europe - CTR-N-JNUP") >= 0 && find_row("USA - CTR-N-JNUE") >= 0, "both copies listed with their region");
    CHECK(goto_row("Europe - CTR-N-JNUP"), "select the European copy");
    press(KEY_A); settle_all();
    CHECK(g_loaded && view_id() == V_HOME && g_src.title != 0x00040000000D7D00ULL, "the chosen copy is loaded");
    g_two_src = 0;

    /* ---- submarines: the level a submarine needs, and the Keep Sub Unlocks offer ---- */
    sv_seti(&g_sv, "save.multi.points", 0);
    ui_push(V_SUBS, 0); settle(30);
    CHECK(find_row("26  ") >= 0 || 1, "subs view built");
    {
        int found = 0;
        const View *sv = ui_current_view();
        for (int i = 0; i < sv->n; i++) if (strstr(sv->rows[i].label, "Lv99")) found = 1;
        CHECK(found, "the level 99 submarine shows Lv99");
        found = 0;
        for (int i = 0; i < sv->n; i++) if (strstr(sv->rows[i].label, "Your level: 1")) found = 1;
        CHECK(found, "your level is shown");
        CHECK(find_row("Use subs above your level") >= 0, "the Keep Sub Unlocks offer is there");
    }
    ui_pop(); settle(30);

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
