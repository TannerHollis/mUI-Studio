/* Draws the exported C project once, and writes the framebuffer to a file.
 *
 * The test compares the file with what Studio's canvas draws for the same
 * screen, so it proves that the exported code and the runtime agree. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "ui.h"
#include "ui_hooks.h"
#include "ui_port.h"

#ifndef BIN_PATH
#error "BIN_PATH is the .bin file of the external memory."
#endif

static uint32_t g_frame[MG_PROJECT_WIDTH * MG_PROJECT_HEIGHT];
static FILE *g_bin;

void ui_on_on_ok(mg_obj_t *obj, mg_event_t event) { (void)obj; (void)event; }
int32_t ui_native_backlight(const char *argument) { return atoi(argument); }

void ui_port_flush(void *ctx, const mg_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
}

void ui_port_idle(void *ctx) { (void)ctx; }

/* Reads the memory image that Studio wrote, as the board's flash chip would. */
void ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    memset(dst, 0, len);
    if (g_bin && addr >= MG_MEM_QSPI_BASE) {
        fseek(g_bin, (long)(addr - MG_MEM_QSPI_BASE), SEEK_SET);
        if (fread(dst, 1, len, g_bin) == 0) memset(dst, 0, len);
    }
    mg_storage_read_done();
}

int main(int argc, char **argv)
{
    mg_display_t d;
    memset(&d, 0, sizeof d);
    d.width = MG_PROJECT_WIDTH;
    d.height = MG_PROJECT_HEIGHT;
    d.framebuffer = (uint8_t *)g_frame;
    if (argc < 2) return 2;
    g_bin = fopen(BIN_PATH, "rb");
    if (!g_bin) { fprintf(stderr, "can't open %s\n", BIN_PATH); return 1; }
    if (!ui_init(&d)) { fprintf(stderr, "ui_init failed\n"); return 1; }
    mg_refresh();
    FILE *f = fopen(argv[1], "wb");
    if (!f) return 1;
    fwrite(g_frame, sizeof g_frame, 1, f);
    fclose(f);

    /* The third screen has a tab view, a keyboard, and an open dialog. */
    if (argc > 2) {
        if (!ui_show("widgets")) { fprintf(stderr, "ui_show widgets failed\n"); return 1; }
        mg_refresh();
        f = fopen(argv[2], "wb");
        if (!f) return 1;
        fwrite(g_frame, sizeof g_frame, 1, f);
        fclose(f);
    }

    /* The second screen has scripts. It must open and survive a tick. */
    if (!ui_show("settings")) { fprintf(stderr, "ui_show failed\n"); return 1; }
    ui_tick(600);
    mg_refresh();
    ui_tick(600);
    mg_refresh();
    if (!ui_show("main")) return 1;
    return 0;
}
