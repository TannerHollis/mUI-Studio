// SPDX-License-Identifier: GPL-3.0-only
/* A firmware for the bundle that Studio builds from the fixture in this folder: it compiles the C arrays and the
 * generated board_api.c, starts the script engine with mui_rt_sc_start(), and clicks through the screens. */
#include <stdio.h>
#include <string.h>

#include "mui/mui_rt_sc.h"
#include "board_api.h"
#include "ui_bundle_data.h"

static int g_reports[16], g_count;
static int32_t g_stored = 40, g_saves;          /* the persist variable, as the storage holds it */

void board_report(int32_t value) { if (g_count < 16) g_reports[g_count++] = value; }

static bool load(uint32_t key, void *data, uint32_t size, void *user)
{
    (void)key;
    (void)user;
    if (size != sizeof g_stored) return false;
    memcpy(data, &g_stored, size);
    return true;
}

static void save(uint32_t key, const void *data, uint32_t size, void *user)
{
    (void)key;
    (void)user;
    if (size == sizeof g_stored) memcpy(&g_stored, data, size);
    g_saves++;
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

/* One turn of the main loop. A page change that was asked for happens here. */
static void turn(void)
{
    mui_tick(20);
    mui_rt_tick(20);
    mui_refresh();
}

static mui_obj_t *element(const char *id) { return mui_rt_find(mui_rt_page(), id); }

static void click(const mui_obj_t *o)
{
    const mui_rect_t r = mui_obj_screen_rect(o);
    mui_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), true);
    mui_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), false);
    turn();
}

int main(void)
{
    mui_display_t d;
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.band_lines = 16;
    d.flush = flush;
    CHECK(mui_init(&d));
    static const mui_rt_tag_t *const tags[] = { &mui_rt_tag_mui, &mui_rt_tag_label, &mui_rt_tag_button, &mui_rt_tag_slider,
                                                &mui_rt_tag_progress,
                                                &mui_rt_tag_panel,
                                                &mui_rt_tag_listbox, &mui_rt_tag_scrollview,
                                                &mui_rt_tag_combobox, &mui_rt_tag_roller, &mui_rt_tag_radio, &mui_rt_tag_textarea,
                                                &mui_rt_tag_scrollbar, &mui_rt_tag_tooltip, &mui_rt_tag_chart,
                                                &mui_rt_tag_arc, &mui_rt_tag_spinner };
    mui_rt_register(tags, 17);

    static uint32_t memory[512];
    mui_rt_sc_config_t config;
    memset(&config, 0, sizeof config);
    config.memory = memory;
    config.memory_size = sizeof memory;
    config.boards = board_api_table;
    config.board_count = BOARD_API_COUNT;
    config.load = load;
    config.save = save;
    CHECK(mui_rt_set_bundle(&mui_ui));
    CHECK(mui_rt_sc_start(&mui_ui, &config) == MUI_SC_OK);
    CHECK(mui_rt_navigate(MUI_SCREEN_MAIN));
    turn();

    click(element("go"));
    CHECK(g_count == 1 && g_reports[0] == 1 + 100 + 10 + 6);
    CHECK(!strcmp(mui_label_text(element("status")), "pressed"));
    CHECK(mui_slider_value(element("level")) == 6);

    CHECK(board_raise_alarm_raised(mui_rt_sc_vm(), 42));
    CHECK(g_count == 2 && g_reports[1] == 42);
    CHECK(!strcmp(mui_label_text(element("status")), "alarm"));

    /* The persist variable was loaded as 40, so the handler reports 41 and saves it. */
    CHECK(mui_rt_navigate(MUI_SCREEN_PLAIN));
    turn();
    click(element("only"));
    CHECK(g_count == 3 && g_reports[2] == 41);
    CHECK(g_saves >= 1 && g_stored == 41);

    /* A tap on a label reaches the handler of the panel around it. */
    click(element("hint"));
    CHECK(g_count == 4 && g_reports[3] == 42);
    g_count = 3;                                  /* the steps below count from here */

    CHECK(mui_rt_navigate(MUI_SCREEN_MAIN));
    turn();
    click(element("next"));
    CHECK(element("mark") != NULL);
    click(element("mark"));
    click(element("mark"));
    CHECK(g_count == 5 && g_reports[3] == 1002 && g_reports[4] == 1003);
    CHECK(!strcmp(mui_label_text(element("status")), "two"));

    click(element("tip"));
    CHECK(g_count == 6 && g_reports[5] == 8);       /* and not the panel's 9 */
    g_count = 5;

    click(element("pick"));
    CHECK(g_count == 6 && g_reports[5] == 303);
    click(element("rows"));
    CHECK(g_count == 7 && g_reports[6] == 202);    /* rows are 6 pixels with no font, so this is the third */
    click(element("inner"));
    CHECK(g_count == 8 && g_reports[7] == 400);
    click(element("all"));
    CHECK(g_count == 9 && g_reports[8] == 601217);
    g_count = 5;

    /* The same as in the C export: bind, find(), remove(), animate(), a timer, and back(). */
    CHECK(!strcmp(mui_label_text(element("copy")), "often"));
    click(element("more"));
    CHECK(element("gone") == NULL);
    CHECK(g_count == 5);                            /* the timer isn't due yet */
    for (int i = 0; i < 20; i++) turn();
    CHECK(g_count == 6 && g_reports[5] == 7);
    CHECK(element("go") != NULL && element("more") == NULL);
    printf("ok\n");
    return 0;
}
