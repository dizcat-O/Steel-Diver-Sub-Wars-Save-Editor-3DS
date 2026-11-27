#include <3ds.h>
#include <stdio.h>
#include "gfx.h"
#include "ui.h"
#include "net.h"

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (!gx_init()) {
        gfxInitDefault();
        consoleInit(GFX_TOP, NULL);
        printf("Graphics init failed.\nPress START to exit.\n");
        while (aptMainLoop()) {
            hidScanInput();
            if (hidKeysDown() & KEY_START) break;
            gfxFlushBuffers();
            gfxSwapBuffers();
            gspWaitForVBlank();
        }
        gfxExit();
        return 1;
    }
    fsio_init();
    romfsInit();                      /* the CA bundle for the update check */
    net_init();
    views_init();
    ui_init();

    ui_splash("Opening the game save...");
    ui_splash("Opening the game save...");
    views_autoload();
    ui_splash("Checking for updates...");
    ui_splash("Checking for updates...");
    views_update_check(true);

    while (aptMainLoop() && !g_quit) {
        hidScanInput();
        ui_frame();
        views_run_pending();
    }

    net_exit();
    romfsExit();
    fsio_exit();
    gx_exit();
    return 0;
}
