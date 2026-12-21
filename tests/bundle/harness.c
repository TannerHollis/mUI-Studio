// SPDX-License-Identifier: GPL-3.0-only
/* Compiles what Build Bundle writes, and reads it back with the runtime. The plain build takes the C arrays of
 * `bundle/c` and the one ui.bin. With SPLIT, it takes the descriptor in `bundle/bin/ui_bundle.c` and reads the
 * split files through a storage driver, at the addresses that Studio chose. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mui/mui_bundle.h"
#include "ui_bundle.h"
#ifndef SPLIT
#include "ui_bundle_data.h"
#endif

static uint8_t flash[4u << 20];                 /* what you would program, from the base of the memory */
static const uint32_t base = 0x90000000u;

static void read_async(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    if (addr < base || addr - base > sizeof flash || len > sizeof flash - (addr - base)) {
        mui_storage_read_failed();
        return;
    }
    memcpy(dst, flash + (addr - base), len);
    mui_storage_read_done();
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

static void flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx;
    (void)area;
    (void)pixels;
    (void)len;
    mui_display_flush_done();
}

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

/* The bytes of an entry, from memory or through the driver. */
static int same(const mui_bundle_t *a, const mui_bundle_t *b, const char *name, uint8_t kind)
{
    mui_asset_t x, y;
    uint32_t nx = 0, ny = 0;
    static uint8_t p[1u << 20], q[1u << 20];
    if (!mui_bundle_find(a, name, kind, &x, &nx) || !mui_bundle_find(b, name, kind, &y, &ny)) return 0;
    if (!nx || nx != ny || nx > sizeof p) return 0;
    mui_asset_read(&x, 0, p, nx);
    mui_asset_read(&y, 0, q, ny);
    return !memcmp(p, q, nx);
}

int main(void)
{
    mui_display_t display = { 0 };
    display.width = 320;
    display.height = 240;
    display.band_lines = 8;
    display.flush = flush;
    CHECK(mui_init(&display));
    static const mui_storage_t driver = { read_async, NULL, NULL, NULL, 0 };
    CHECK(mui_storage_init(&driver, NULL, 4096));
    memset(flash, 0xFF, sizeof flash);
#ifdef SPLIT
    CHECK(program("ui_table.bin", MUI_TABLE_ADDR) == MUI_TABLE_SIZE);
    CHECK(program("ui_screens.bin", MUI_SCREENS_ADDR) == MUI_SCREENS_SIZE);
    CHECK(program("ui_fonts.bin", MUI_FONTS_ADDR) == MUI_FONTS_SIZE);
    CHECK(program("ui_images.bin", MUI_IMAGES_ADDR) == MUI_IMAGES_SIZE);
    const mui_bundle_t *other = &mui_ui;
#else
    CHECK(program("ui.bin", MUI_UI_ADDR) == MUI_UI_SIZE);
    static mui_bundle_t file_bundle;
    const mui_asset_t file = MUI_UI_FILE;
    CHECK(mui_bundle_open(&file_bundle, &file));
    const mui_bundle_t *other = &file_bundle;
#endif
    CHECK(mui_bundle_check(&mui_ui));
    CHECK(mui_bundle_check(other));
    CHECK(mui_rt_set_bundle(other));
    CHECK(same(&mui_ui, other, MUI_SCREEN_MAIN, MUI_BUNDLE_SCREEN));
    CHECK(same(&mui_ui, other, MUI_SCREEN_MY_SCREEN, MUI_BUNDLE_SCREEN));
    CHECK(same(&mui_ui, other, "ui_font", MUI_BUNDLE_FONT));
    CHECK(same(&mui_ui, other, "logo", MUI_BUNDLE_IMAGE));
    mui_asset_t font;
    uint32_t size;
    CHECK(mui_bundle_find(other, "ui_font", MUI_BUNDLE_FONT, &font, &size));
    CHECK(mui_asset_verify(&font));

    /* The runtime builds widgets from the compiled screens. */
    static const mui_rt_tag_t *const tags[] = {
        &mui_rt_tag_mui, &mui_rt_tag_panel, &mui_rt_tag_label, &mui_rt_tag_button, &mui_rt_tag_checkbox,
        &mui_rt_tag_toggle, &mui_rt_tag_slider, &mui_rt_tag_progress, &mui_rt_tag_separator, &mui_rt_tag_textfield,
        &mui_rt_tag_image, &mui_rt_tag_row, &mui_rt_tag_column, &mui_rt_tag_grid, &mui_rt_tag_tabview, &mui_rt_tag_tab,
        &mui_rt_tag_keyboard, &mui_rt_tag_dialog,
    };
    mui_rt_register(tags, sizeof tags / sizeof tags[0]);
    const char *const screens[] = { MUI_SCREEN_MAIN, MUI_SCREEN_MY_SCREEN };
    for (int i = 0; i < 2; i++) {
        mui_asset_t screen;
        mui_rt_error_t error;
        CHECK(mui_bundle_find(other, screens[i], MUI_BUNDLE_SCREEN, &screen, &size));
        if (!mui_rt_load_screen(mui_screen(), &screen, size, &error)) {
            printf("FAIL %s: status %d, <%s>\n", screens[i], (int)error.status, error.tag);
            return 1;
        }
    }
    printf("ok\n");
    return 0;
}
