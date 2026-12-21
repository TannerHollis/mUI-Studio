// SPDX-License-Identifier: GPL-3.0-only
/* Runs the C export of a project with data assets: one is a const array, and one is in the .bin of the external
 * memory. The script reads both, and reports what it read. */
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "muis_scripts.h"
#include "ui.h"
#include "ui_assets.h"
#include "ui_hooks.h"
#include "ui_port.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static int32_t g_reports[64];
static int g_count, g_external_reads;
static FILE *g_bin;

void board_report(int32_t value) { if (g_count < 64) g_reports[g_count++] = value; }
static int g_full;
void muis_print(const char *text) { if (strstr(text, "UI_COPIES")) g_full++; }
void ui_port_flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
    mui_display_flush_done();
}
void ui_port_idle(void *ctx) { (void)ctx; }
void ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    g_external_reads++;
    memset(dst, 0, len);
    if (g_bin && fseek(g_bin, (long)(addr - 0x90000000u), SEEK_SET) == 0 && fread(dst, 1, len, g_bin) != len)
        memset(dst, 0, len);
    mui_storage_read_done();
}

static uint32_t crc32_of(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

/* The bytes of an asset are followed by their CRC-32, little-endian. */
static int crc_follows(const char *name)
{
    uint8_t data[24];
    const int32_t h = muis_asset_find(name);
    if (!h || muis_asset_size(h) != 20 || !muis_asset_read(h, 0, data, sizeof data)) return 0;
    const uint32_t stored = (uint32_t)data[20] | (uint32_t)data[21] << 8 | (uint32_t)data[22] << 16 | (uint32_t)data[23] << 24;
    return stored == crc32_of(data, 20);
}

int main(void)
{
    static const int32_t each[] = { 20, 3, 60, 1, 565, 1, 500, 0, 0 };
    mui_display_t d;
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.band_lines = 16;
    d.flush = ui_port_flush;
    d.idle = ui_port_idle;
    g_bin = fopen(BIN_PATH, "rb");
    CHECK(g_bin);
    CHECK(ui_init(&d));
    mui_refresh();

    const mui_rect_t r = mui_obj_screen_rect(ui_main_go);
    mui_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), true);
    mui_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), false);
    ui_tick(20);

    CHECK(g_count == 21);
    for (int i = 0; i < 18; i++) {
        if (g_reports[i] != each[i % 9]) printf("report %d is %d\n", i, (int)g_reports[i]);
        CHECK(g_reports[i] == each[i % 9]);
    }
    CHECK(g_reports[18] == -1 && g_reports[19] == -1 && g_reports[20] == 0);
    CHECK(g_external_reads > 0);
    CHECK(muis_asset_find("nothing") == 0);
    CHECK(crc_follows("inside"));
    CHECK(crc_follows("outside"));
    /* The script adds two copies of the template "Row". The button of the second one removes it. */
    g_count = 0;
    mui_emit(ui_main_make, MUI_EV_CLICKED);
    ui_tick(20);
    CHECK(g_count == 0);
    mui_obj_t *first = ui_main_list->child;
    CHECK(first && first->next && !first->next->next);
    mui_obj_t *del = first->next->child->next;
    CHECK(del && mui_is_button(del));
    CHECK(!strcmp(mui_label_text(first->child), "one"));
    CHECK(!strcmp(mui_label_text(first->next->child), "two"));
    g_count = 0;
    mui_emit(del, MUI_EV_CLICKED);
    ui_tick(20);
    CHECK(g_count == 1 && g_reports[0] == 60);
    CHECK(ui_main_list->child == first && !first->next);
    /* A template with a dialog, added to the screen itself. Esc answers it, and its handler runs. */
    mui_emit(ui_main_q, MUI_EV_CLICKED);
    ui_tick(20);
    g_count = 0;
    mui_input_key(MUI_KEY_ESC);
    ui_tick(20);
    ui_tick(20);
    CHECK(g_count == 1 && g_reports[0] == 76);      /* Esc is choice -1 */

    /* A handler can take `self` on an element with no id. */
    g_count = 0;
    mui_obj_t *me = ui_main_note->parent->child;
    while (me && !(mui_is_button(me) && !strcmp(mui_button_text(me), "me"))) me = me->next;
    CHECK(me);
    mui_emit(me, MUI_EV_CLICKED);
    ui_tick(20);
    CHECK(g_count == 1 && g_reports[0] == 70);

    /* Without a parent, the copy goes to the screen. */
    mui_obj_t *last = ui_main_one->parent->child;
    while (last->next) last = last->next;
    mui_emit(ui_main_one, MUI_EV_CLICKED);
    ui_tick(20);
    CHECK(last->next && !strcmp(mui_label_text(last->next->child), "loose"));

    /* A screen holds 32 copies, and an add past that says so. */
    CHECK(g_full == 0);
    mui_emit(ui_main_more, MUI_EV_CLICKED);
    ui_tick(20);
    CHECK(g_full > 0);
    /* A script's animate() works, so the export turned animation on. */
    CHECK(MUI_CFG_ANIM);
    CHECK(ui_main_list->rect.x == 10);
    mui_emit(ui_main_move, MUI_EV_CLICKED);
    ui_tick(20);
    ui_tick(20);
    CHECK(ui_main_list->rect.x > 10 && ui_main_list->rect.x <= 22);     /* linear, so no faster than this */
    for (int i = 0; i < 20; i++) ui_tick(20);
    CHECK(ui_main_list->rect.x == 40);
    CHECK(!strcmp(mui_textarea_text(ui_main_note), "noted"));

    /* The methods that reach lists, charts, focus, handlers, and members by name. */
    g_count = 0;
    mui_emit(ui_main_tool, MUI_EV_CLICKED);
    ui_tick(20);
    CHECK(g_count == 5);
    CHECK(g_reports[0] == 1 && g_reports[1] == 1 && g_reports[2] == 2 && g_reports[3] == 9 && g_reports[4] == 1);
    CHECK(mui_listbox_selected(ui_main_pick) == 2);
    g_count = 0;
    mui_emit(ui_main_hook, MUI_EV_CLICKED);
    ui_tick(20);
    CHECK(g_count == 1 && g_reports[0] == 40);          /* the handler that on() attached */
    g_count = 0;
    mui_emit(ui_main_hook, MUI_EV_CLICKED);           /* which it removed with off() */
    ui_tick(20);
    CHECK(g_count == 0);

    /* on_open runs when a screen shows, and on_close while its elements are still there. */
    g_count = 0;
    CHECK(ui_show("two"));
    CHECK(g_count == 1 && g_reports[0] == 2000);
    g_count = 0;
    CHECK(ui_show("main"));
    CHECK(g_count == 1 && g_reports[0] == 1012);
    printf("OK\n");
    return 0;
}
