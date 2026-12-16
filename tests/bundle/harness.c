/* Compiles what Build Bundle writes, and reads it back with the runtime. The plain build takes the C arrays of
 * `bundle/c` and the one ui.bin. With SPLIT, it takes the descriptor in `bundle/bin/ui_bundle.c` and reads the
 * split files through a storage driver, at the addresses that Studio chose. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mgui/mg_bundle.h"
#include "ui_bundle.h"
#ifndef SPLIT
#include "mgui_bundle.h"
#endif

static uint8_t flash[4u << 20];                 /* what you would program, from the base of the memory */
static const uint32_t base = 0x90000000u;

static void read_async(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    if (addr < base || addr - base > sizeof flash || len > sizeof flash - (addr - base)) {
        mg_storage_read_failed();
        return;
    }
    memcpy(dst, flash + (addr - base), len);
    mg_storage_read_done();
}

static uint32_t program(const char *name, uint32_t addr)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", BIN_DIR, name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint32_t n = (uint32_t)fread(flash + (addr - base), 1, sizeof flash - (addr - base), f);
    fclose(f);
    return n;
}

static void flush(void *ctx, const mg_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx;
    (void)area;
    (void)pixels;
    (void)len;
    mg_display_flush_done();
}

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

/* The bytes of an entry, from memory or through the driver. */
static int same(const mg_bundle_t *a, const mg_bundle_t *b, const char *name, uint8_t kind)
{
    mg_asset_t x, y;
    uint32_t nx = 0, ny = 0;
    static uint8_t p[1u << 20], q[1u << 20];
    if (!mg_bundle_find(a, name, kind, &x, &nx) || !mg_bundle_find(b, name, kind, &y, &ny)) return 0;
    if (!nx || nx != ny || nx > sizeof p) return 0;
    mg_asset_read(&x, 0, p, nx);
    mg_asset_read(&y, 0, q, ny);
    return !memcmp(p, q, nx);
}

int main(void)
{
    mg_display_t display = { 0 };
    display.width = 320;
    display.height = 240;
    display.band_lines = 8;
    display.flush = flush;
    CHECK(mg_init(&display));
    static const mg_storage_t driver = { read_async, NULL, NULL, NULL, 0 };
    CHECK(mg_storage_init(&driver, 4096));
    memset(flash, 0xFF, sizeof flash);
#ifdef SPLIT
    CHECK(program("ui_table.bin", MGUI_TABLE_ADDR) == MGUI_TABLE_SIZE);
    CHECK(program("ui_screens.bin", MGUI_SCREENS_ADDR) == MGUI_SCREENS_SIZE);
    CHECK(program("ui_fonts.bin", MGUI_FONTS_ADDR) == MGUI_FONTS_SIZE);
    CHECK(program("ui_images.bin", MGUI_IMAGES_ADDR) == MGUI_IMAGES_SIZE);
    const mg_bundle_t *other = &mgui_ui;
#else
    CHECK(program("ui.bin", MGUI_UI_ADDR) == MGUI_UI_SIZE);
    static mg_bundle_t file_bundle;
    const mg_asset_t file = MGUI_UI_FILE;
    CHECK(mg_bundle_open(&file_bundle, &file));
    const mg_bundle_t *other = &file_bundle;
#endif
    CHECK(mg_bundle_check(&mgui_ui));
    CHECK(mg_bundle_check(other));
    CHECK(mg_rt_set_bundle(other));
    CHECK(same(&mgui_ui, other, MGUI_SCREEN_MAIN, MG_BUNDLE_SCREEN));
    CHECK(same(&mgui_ui, other, MGUI_SCREEN_MY_SCREEN, MG_BUNDLE_SCREEN));
    CHECK(same(&mgui_ui, other, "ui_font", MG_BUNDLE_FONT));
    CHECK(same(&mgui_ui, other, "logo", MG_BUNDLE_IMAGE));
    mg_asset_t font;
    uint32_t size;
    CHECK(mg_bundle_find(other, "ui_font", MG_BUNDLE_FONT, &font, &size));
    CHECK(mg_asset_verify(&font));

    /* The runtime builds widgets from the compiled screens. */
    static const mg_rt_tag_t *const tags[] = {
        &mg_rt_tag_mgui, &mg_rt_tag_panel, &mg_rt_tag_label, &mg_rt_tag_button, &mg_rt_tag_checkbox,
        &mg_rt_tag_toggle, &mg_rt_tag_slider, &mg_rt_tag_progress, &mg_rt_tag_separator, &mg_rt_tag_textfield,
        &mg_rt_tag_image, &mg_rt_tag_row, &mg_rt_tag_column, &mg_rt_tag_grid, &mg_rt_tag_tabview, &mg_rt_tag_tab,
        &mg_rt_tag_keyboard, &mg_rt_tag_dialog,
    };
    mg_rt_register(tags, sizeof tags / sizeof tags[0]);
    const char *const screens[] = { MGUI_SCREEN_MAIN, MGUI_SCREEN_MY_SCREEN };
    for (int i = 0; i < 2; i++) {
        mg_asset_t screen;
        mg_rt_error_t error;
        CHECK(mg_bundle_find(other, screens[i], MG_BUNDLE_SCREEN, &screen, &size));
        if (!mg_rt_load_screen(mg_screen(), &screen, size, &error)) {
            printf("FAIL %s: status %d, line %u, <%s>\n", screens[i], (int)error.status, (unsigned)error.line, error.tag);
            return 1;
        }
    }
    printf("ok\n");
    return 0;
}
