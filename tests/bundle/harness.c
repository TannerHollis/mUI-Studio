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
    CHECK(same(&mgui_ui, other, MGUI_SCREEN_MAIN, MG_BUNDLE_XML));
    CHECK(same(&mgui_ui, other, MGUI_SCREEN_MY_SCREEN, MG_BUNDLE_XML));
    CHECK(same(&mgui_ui, other, "ui_font", MG_BUNDLE_FONT));
    CHECK(same(&mgui_ui, other, "logo", MG_BUNDLE_IMAGE));
    mg_asset_t font;
    uint32_t size;
    CHECK(mg_bundle_find(other, "ui_font", MG_BUNDLE_FONT, &font, &size));
    CHECK(mg_asset_verify(&font));
    printf("ok\n");
    return 0;
}
