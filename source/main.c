#include <3ds.h>
#include <stdio.h>
#include "gfx.h"
#include "ui.h"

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
    views_init();
    ui_init();

    ui_splash("Opening the game save...");
    ui_splash("Opening the game save...");
    views_autoload();

    while (aptMainLoop() && !g_quit) {
        hidScanInput();
        ui_frame();
    }

    fsio_exit();
    gx_exit();
    return 0;
}
